#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_box.h>
#include <forma/forma_event.h>
#include <forma/forma_label.h>
#include <forma/forma_tooltip.h>
#include <forma/forma_widget.h>

#include "core/components/popup/forma_popup_internal.h"
#include "core/components/tooltip/forma_tooltip_internal.h"
#include "core/events/forma_event_internal.h"
#include "core/forma_internal.h"
#include "core/forma_validate_internal.h"
#include "core/resources/forma_font_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/* Tooltip-компонент Window: один переиспользуемый overlay, созданный лениво.
 * Панель неинтерактивна (forma_overlay_set_non_interactive): без подложки и
 * без hit-регионов контента — прозрачна для ввода целиком. Позиция
 * выражается anchor-смещением от владельца: при показе вычисляется из точки
 * курсора (cursor + 12,12) против границ окна (flip/clamp через
 * forma_overlay_place_in_rect) и фиксируется относительно владельца. */

#define FORMA_TOOLTIP_CURSOR_OFFSET 12.0f

#define FORMA_TOOLTIP_DEFAULT_PADDING 6.0f
#define FORMA_TOOLTIP_DEFAULT_RADIUS 3.0f
#define FORMA_TOOLTIP_DEFAULT_MAX_WIDTH 280.0f
#define FORMA_TOOLTIP_DEFAULT_DELAY_MS 500.0f

static FormaColor forma_tooltip_background(const FormaWindow *window) {
	const FormaTooltipStyle *style = &window->tooltip_style;
	return forma_color_is_set(style->background) ? style->background : forma_color_rgb(38, 38, 38);
}

static FormaColor forma_tooltip_text_color(const FormaWindow *window) {
	const FormaTooltipStyle *style = &window->tooltip_style;
	return forma_color_is_set(style->text_color) ? style->text_color : forma_color_rgb(235, 235, 235);
}

static float forma_tooltip_padding_x(const FormaWindow *window) {
	const FormaTooltipStyle *style = &window->tooltip_style;
	if (!forma_padding_is_set(style->padding)) return FORMA_TOOLTIP_DEFAULT_PADDING;
	return (style->padding.left + style->padding.right) * 0.5f;
}

static float forma_tooltip_padding_y(const FormaWindow *window) {
	const FormaTooltipStyle *style = &window->tooltip_style;
	if (!forma_padding_is_set(style->padding)) return FORMA_TOOLTIP_DEFAULT_PADDING;
	return (style->padding.top + style->padding.bottom) * 0.5f;
}

static float forma_tooltip_radius(const FormaWindow *window) {
	const FormaTooltipStyle *style = &window->tooltip_style;
	return forma_rounding_is_set(style->rounding) ? style->rounding.value : FORMA_TOOLTIP_DEFAULT_RADIUS;
}

static float forma_tooltip_max_width(const FormaWindow *window) {
	const FormaTooltipStyle *style = &window->tooltip_style;
	return forma_metric_is_set(style->max_width) ? style->max_width.value : FORMA_TOOLTIP_DEFAULT_MAX_WIDTH;
}

/* FormaDuration хранится в секундах (SI); SDL-граница принимает миллисекунды
 * — конвертация на границе (P17). */
static uint64_t forma_tooltip_delay_ms(const FormaWindow *window) {
	const FormaTooltipStyle *style = &window->tooltip_style;
	double delay = forma_duration_is_set(style->delay) ? style->delay.seconds * 1000.0 : (double)FORMA_TOOLTIP_DEFAULT_DELAY_MS;
	if (delay < 0.0) return 0;
	if (delay > 1.0e9) delay = 1.0e9;
	return (uint64_t)delay;
}

/* Эффективный шрифт панели: style->font, при заданном font_size — size-
 * вариант из кэша Window (lookup без создания: в render-фазе создание
 * запрещено; отсутствующий вариант — деградация к базовому шрифту кадра). */
static FormaFont *forma_tooltip_effective_font(FormaWindow *window) {
	const FormaTooltipStyle *style = &window->tooltip_style;
	FormaFont *font = style->font.value ? style->font.value : window->font;
	if (font && forma_metric_is_set(style->font_size) && style->font_size.value > 0.0f) {
		FormaFont *variant = forma_font_variant_lookup(window, font, style->font_size.value);
		if (variant) font = variant;
	}
	return font;
}

static FormaWidget *forma_tooltip_resolve(FormaWindow *window, FormaObjectId id) {
	if (!id) return NULL;
	FormaNodeIndex node = forma_tree_find(&window->tree, id);
	return node == FORMA_NODE_INVALID ? NULL : forma_tree_widget(&window->tree, node);
}

/* Hover-кандидат кадра: живая, видимая, enabled-цель Event Core с
 * непустым текстом tooltip. Иначе NULL. */
static FormaWidget *forma_tooltip_hover_candidate(FormaWindow *window) {
	FormaEventCore *core = &window->event_core;
	if (!core->hover) return NULL;
	FormaNodeIndex node = forma_tree_find(&window->tree, core->hover);
	if (node == FORMA_NODE_INVALID || forma_tree_is_pending_delete(&window->tree, node) ||
		!forma_tree_is_visible(&window->tree, node)) return NULL;
	FormaWidget *widget = forma_tree_widget(&window->tree, node);
	if (!widget || !forma_event_widget_enabled(widget)) return NULL;
	if (!widget->tooltip || !widget->tooltip[0]) return NULL;
	return widget;
}

static bool forma_tooltip_subtree_contains(FormaTree *tree, FormaObjectId ancestor_id, FormaObjectId id) {
	FormaNodeIndex node = forma_tree_find(tree, id);
	FormaNodeIndex ancestor = forma_tree_find(tree, ancestor_id);
	if (node == FORMA_NODE_INVALID || ancestor == FORMA_NODE_INVALID) return false;
	while (node != FORMA_NODE_INVALID) {
		if (node == ancestor) return true;
		node = forma_tree_parent(tree, node);
	}
	return false;
}

/* Модальный гейт: открытая модальная панель владеет областью кадра — tooltip
 * виден только для владельцев внутри content верхней модалки (панель над
 * своим контентом корректна по z-order), для остальных скрывается. */
static bool forma_tooltip_modal_allows(FormaWindow *window, FormaObjectId owner_id) {
	FormaPopup *topmost = NULL;
	uint64_t best = 0;
	for (FormaPopup *popup = window->popups_head; popup; popup = popup->next_popup) {
		if (!popup->modal || !popup->overlay_id) continue;
		if (!forma_overlay_is_open(&window->overlays, popup->overlay_id)) continue;
		uint64_t seq = forma_overlay_order_seq(&window->overlays, popup->overlay_id);
		if (seq > best) {
			best = seq;
			topmost = popup;
		}
	}
	if (!topmost) return true;
	return forma_tooltip_subtree_contains(&window->tree, topmost->content_id, owner_id);
}

static void forma_tooltip_hide(FormaTooltip *tooltip) {
	if (tooltip->visible && tooltip->overlay_id)
		(void)forma_overlay_set_open(&tooltip->window->overlays, tooltip->overlay_id, false);
	tooltip->visible = false;
}

static void forma_tooltip_style_before_begin(FormaWindow *window, struct nk_context *nk, void *userdata) {
	(void)userdata;
	/* Контракт forma_overlay_render_content: нулевые padding/border окна,
	 * иначе content-регион разъезжается с resolved bounds (at_y уезжает на
	 * начальный row.height = panel_padding.y из nk_panel_begin). Отступ
	 * стиля применяется инсетом content-слота в forma_tooltip_render. */
	(void)nk_style_push_vec2(nk, &nk->style.window.padding, nk_vec2(0.0f, 0.0f));
	(void)nk_style_push_float(nk, &nk->style.window.border, 0.0f);
	(void)nk_style_push_style_item(nk, &nk->style.window.fixed_background,
		nk_style_item_color(forma_nuklear_color(forma_tooltip_background(window))));
	(void)nk_style_push_float(nk, &nk->style.window.rounding, forma_tooltip_radius(window));
}

static void forma_tooltip_style_after_end(FormaWindow *window, struct nk_context *nk, void *userdata) {
	(void)window;
	(void)userdata;
	nk_style_pop_float(nk);
	nk_style_pop_style_item(nk);
	nk_style_pop_float(nk);
	nk_style_pop_vec2(nk);
}

static void forma_tooltip_render(FormaWindow *window, struct nk_context *nk, void *userdata) {
	FormaTooltip *tooltip = (FormaTooltip *)userdata;
	if (!tooltip || !window || !tooltip->content_id) return;
	/* Scoped подавление hit-регионов: только traversal контента этой панели.
	 * Подложка неинтерактивного overlay также не добавляется (overlay layer). */
	window->suppress_hit_regions = true;
	float pad_x = forma_tooltip_padding_x(window);
	float pad_y = forma_tooltip_padding_y(window);
	forma_overlay_render_content(window, nk, tooltip->content_id, pad_x, pad_y);
	window->suppress_hit_regions = false;
}

/* Свойства font/font_size/text_color на Label: traversal панели применяет
 * эффективный шрифт метки как обычное свойство виджета, не требуя
 * push/pop шрифта вокруг overlay-рендера. */
static void forma_tooltip_apply_label_style(FormaWindow *window, FormaTooltip *tooltip) {
	FormaWidget *label = forma_tooltip_resolve(window, tooltip->label_id);
	if (!label) return;
	const FormaTooltipStyle *style = &window->tooltip_style;
	(void)forma_widget_set_font(label, style->font.value);
	(void)forma_widget_set_font_size(label, forma_metric_is_set(style->font_size) ? style->font_size.value : 0.0f);
	FormaLabelConfig config = {0};
	config.text_color = forma_tooltip_text_color(window);
	(void)forma_label_set(label, &config);
}

/* Overlay-запись панели снимается менеджером вне воли компонента: гибель
 * anchor/owner (уничтожение виджета-владельца, модальной кнопки под курсором)
 * помечает её pending_remove и forma_overlay_collect удаляет. Content-Box/Label
 * как отдельные корни леса живут независимо — теряется только overlay-запись,
 * которая пересоздаётся лениво при следующем показе. */
static bool forma_tooltip_ensure_overlay(FormaWindow *window, FormaTooltip *tooltip) {
	if (tooltip->overlay_id && forma_overlay_exists(&window->overlays, tooltip->overlay_id)) return true;
	tooltip->overlay_id = 0;
	if (!tooltip->content_id) return false;
	FormaOverlayId id = forma_overlay_add(&window->overlays, tooltip->content_id,
		(FormaOverlayBounds){0.0f, 0.0f, 1.0f, 1.0f}, forma_tooltip_render, tooltip);
	if (!id) return false;
	tooltip->overlay_id = id;
	(void)forma_overlay_set_flags(&window->overlays, id,
		FORMA_SCOPE_NO_STRIP | FORMA_SCOPE_CHROME_SELF);
	(void)forma_overlay_set_non_interactive(&window->overlays, id, true);
	(void)forma_overlay_set_style_callbacks(&window->overlays, id,
		forma_tooltip_style_before_begin, forma_tooltip_style_after_end);
	forma_tooltip_apply_label_style(window, tooltip);
	return true;
}

/* Контент-хост и overlay создаются один раз за жизнь окна (лениво). Box —
 * отдельный корень леса (основной traversal его не достигает), Label —
 * child Box'а. Деревянные attach напрямую через forma_tree_attach: render-
 * гейт forma_widget_add распространяется на публичный API, компонентные
 * forest-корни popup ставит так же (forma_popup_create). */
static bool forma_tooltip_ensure_content(FormaWindow *window, FormaTooltip *tooltip) {
	if (tooltip->content_id && forma_tree_find(&window->tree, tooltip->content_id) != FORMA_NODE_INVALID)
		return forma_tooltip_ensure_overlay(window, tooltip);
	tooltip->content_id = 0;
	tooltip->label_id = 0;
	tooltip->overlay_id = 0;

	FormaWidget *box = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size = {.width = forma_size_fill(), .height = forma_size_fill()}
	));
	if (!box) return false;
	if (forma_tree_attach(&window->tree, box, FORMA_NODE_INVALID) == FORMA_NODE_INVALID) {
		(void)forma_widget_destroy_unchecked(box);
		return false;
	}

	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(""),
		.size = {.width = forma_size_fill(), .height = forma_size_fill()},
		.overflow = FORMA_TEXT_OVERFLOW_WRAP
	));
	if (!label) {
		(void)forma_widget_destroy_unchecked(box);
		return false;
	}
	FormaNodeIndex box_node = forma_tree_find(&window->tree, forma_object_id(&box->object));
	if (box_node == FORMA_NODE_INVALID || forma_tree_attach(&window->tree, label, box_node) == FORMA_NODE_INVALID) {
		(void)forma_widget_destroy_unchecked(label);
		(void)forma_widget_destroy_unchecked(box);
		return false;
	}
	tooltip->content_id = forma_object_id(&box->object);
	tooltip->label_id = forma_object_id(&label->object);

	if (!forma_tooltip_ensure_overlay(window, tooltip)) {
		(void)forma_widget_destroy_unchecked(box);
		tooltip->content_id = 0;
		tooltip->label_id = 0;
		return false;
	}
	return true;
}

/* Показ/обновление панели: текст, измерение, позиция у курсора против
 * границ окна, anchor-смещение от владельца, open + promote. Замеры идут
 * при активном эффективном шрифте панели; traversal следующим кадрам
 * применяет шрифт Label как обычно. Аллокаций на кадр нет: переиспользуется
 * один overlay/Box/Label, forma_label_set не перераспределяет тот же текст. */
static bool forma_tooltip_present(FormaWindow *window, FormaTooltip *tooltip, struct nk_context *nk) {
	FormaWidget *owner = forma_tooltip_resolve(window, tooltip->owner_id);
	if (!owner || !owner->tooltip || !owner->tooltip[0]) return false;
	if (!forma_tooltip_ensure_content(window, tooltip)) return false;
	FormaWidget *label = forma_tooltip_resolve(window, tooltip->label_id);
	if (!label) return false;

	forma_tooltip_apply_label_style(window, tooltip);
	FormaLabelConfig text_config = {0};
	text_config.text = forma_string(owner->tooltip);
	if (!forma_label_set(label, &text_config)) return false;

	FormaFont *font = forma_tooltip_effective_font(window);
	/* Замер при шрифте панели; после traversal шрифт переустанавливается
	 * обычным enter-путём каждого виджета, восстановления не требуется. */
	if (!forma_platform_font_set(window->platform, font ? font->platform : NULL)) return false;

	const float pad_x = forma_tooltip_padding_x(window);
	const float pad_y = forma_tooltip_padding_y(window);
	float panel_w;
	float panel_h;
	FormaWidgetSize natural = label->klass->measure(label, nk);
	float inner_max = forma_tooltip_max_width(window) - 2.0f * pad_x;
	if (natural.width <= inner_max) {
		panel_w = natural.width + 2.0f * pad_x;
		panel_h = natural.height + 2.0f * pad_y;
	} else {
		FormaWidgetSize wrapped = label->klass->measure_constrained(label, nk, inner_max);
		panel_w = forma_tooltip_max_width(window);
		panel_h = wrapped.height + 2.0f * pad_y;
	}
	if (!isfinite(panel_w) || !isfinite(panel_h) || panel_w <= 0.0f || panel_h <= 0.0f) return false;

	FormaRect anchor_rect;
	if (!forma_widget_get_bounds(owner, &anchor_rect)) return false;

	float window_width = 0.0f;
	float window_height = 0.0f;
	(void)forma_platform_window_logical_size(window->platform, &window_width, &window_height);
	if (window_width <= 0.0f) window_width = panel_w;
	if (window_height <= 0.0f) window_height = panel_h;
	FormaEventCore *core = &window->event_core;
	FormaOverlayBounds area = {0.0f, 0.0f, window_width, window_height};
	FormaOverlayBounds preferred = {core->mouse_x + FORMA_TOOLTIP_CURSOR_OFFSET, core->mouse_y + FORMA_TOOLTIP_CURSOR_OFFSET, 0.0f, 0.0f};
	FormaOverlayBounds placed = forma_overlay_place_in_rect(preferred, panel_w, panel_h, area);

	FormaOverlayManager *manager = &window->overlays;
	if (!forma_overlay_set_anchor(manager, tooltip->overlay_id, tooltip->owner_id)) return false;
	/* Backfill: захват anchor этого виджета в traversal кадра ещё не прошёл,
	 * без anchor_seen render той же фазы закрыл бы панель. */
	(void)forma_overlay_apply_anchor_bounds(manager, tooltip->overlay_id,
		(FormaOverlayBounds){anchor_rect.x, anchor_rect.y, anchor_rect.width, anchor_rect.height});
	if (!forma_overlay_set_bounds(manager, tooltip->overlay_id,
		(FormaOverlayBounds){placed.x - anchor_rect.x, placed.y - anchor_rect.y, placed.width, placed.height})) return false;
	if (!forma_overlay_set_open(manager, tooltip->overlay_id, true)) return false;
	(void)forma_overlay_promote(manager, tooltip->overlay_id);
	return true;
}

static void forma_tooltip_observer(FormaEvent *event, void *userdata) {
	FormaTooltip *tooltip = (FormaTooltip *)userdata;
	if (event->type == FORMA_EVENT_MOUSE_DOWN || event->type == FORMA_EVENT_DRAG_START)
		tooltip->suppress_frame = true;
	else if (event->type == FORMA_EVENT_WINDOW_FOCUS && !event->as.window_focus.gained)
		tooltip->suppress_frame = true;
}

static bool forma_tooltip_ensure(FormaWindow *window) {
	if (window->tooltip) return true;
	FormaTooltip *tooltip = calloc(1, sizeof(*tooltip));
	if (!tooltip) return false;
	tooltip->window = window;
	/* Observers получают события до подписочного уровня независимо от цели:
	 * клик по BLOCKED-области тоже подавляет tooltip. Отказ роста очереди
	 * observers атомарен внутри одного add; частичный набор из трёх
	 * откатывается явно. */
	if (!forma_event_core_observer_add(window, FORMA_EVENT_MOUSE_DOWN, forma_tooltip_observer, tooltip) ||
		!forma_event_core_observer_add(window, FORMA_EVENT_DRAG_START, forma_tooltip_observer, tooltip) ||
		!forma_event_core_observer_add(window, FORMA_EVENT_WINDOW_FOCUS, forma_tooltip_observer, tooltip)) {
		/* observer_remove снимает одну запись за вызов — до трёх на откат. */
		for (int i = 0; i < 3; i++)
			forma_event_core_observer_remove(window, forma_tooltip_observer, tooltip);
		free(tooltip);
		return false;
	}
	window->tooltip = tooltip;
	return true;
}

void forma_tooltip_tick(FormaWindow *window, struct nk_context *nk) {
	if (!window || !nk || window->destroy_pending) return;
	FormaTooltip *tooltip = window->tooltip;
	if (!tooltip) {
		FormaWidget *candidate = forma_tooltip_hover_candidate(window);
		if (!candidate || !forma_tooltip_ensure(window)) return;
		tooltip = window->tooltip;
	}

	bool suppress = tooltip->suppress_frame;
	tooltip->suppress_frame = false;

	if (suppress) {
		/* Клик/drag/потеря фокуса: закрыть и не пере-планировать, пока hover
		 * не сменится (переход в Idle с сохранением owner_id). Ветер подавления
		 * старше смены владельца: hover-кандидат подавленного кадра не читается
		 * вовсе, иначе клик по виджету под курсором сбросил бы owner_id в 0 и
		 * следующий кадр пере-планировал показ без движения мыши. */
		tooltip->pending = false;
		forma_tooltip_hide(tooltip);
		return;
	}

	FormaWidget *owner = forma_tooltip_hover_candidate(window);
	FormaObjectId hover_id = owner ? forma_object_id(&owner->object) : 0;

	if (hover_id != tooltip->owner_id) {
		forma_tooltip_hide(tooltip);
		tooltip->owner_id = hover_id;
		tooltip->pending = hover_id != 0;
		if (hover_id) tooltip->deadline_ms = forma_platform_now_ms() + forma_tooltip_delay_ms(window);
		return;
	}

	if (tooltip->text_changed) {
		tooltip->text_changed = false;
		if (tooltip->visible) {
			if (!forma_tooltip_present(window, tooltip, nk)) {
				forma_tooltip_hide(tooltip);
				tooltip->pending = false;
			}
			return;
		}
		/* Панель скрыта: текст прочитается при показе; pending сохраняется. */
	}

	if (tooltip->style_changed) {
		tooltip->style_changed = false;
		/* Стиль Label применит present; скрытая панель подхватит стиль при
		 * следующем показе без отдельного действия. */
		if (tooltip->visible && !forma_tooltip_present(window, tooltip, nk)) {
			forma_tooltip_hide(tooltip);
			tooltip->pending = false;
			return;
		}
	}

	if (tooltip->visible) {
		if (!forma_tooltip_modal_allows(window, tooltip->owner_id)) {
			tooltip->pending = false;
			forma_tooltip_hide(tooltip);
		}
		return;
	}

	if (tooltip->pending && forma_platform_now_ms() >= tooltip->deadline_ms) {
		if (!forma_tooltip_modal_allows(window, tooltip->owner_id)) return;
		if (forma_tooltip_present(window, tooltip, nk)) {
			tooltip->pending = false;
			tooltip->visible = true;
		} else {
			/* Показ не состоялся (OOM/нет геометрии): повтор — после смены
			 * hover; бесконечных retry-кадров нет. */
			tooltip->pending = false;
		}
	}
}

uint64_t forma_tooltip_next_wake_ms(FormaWindow *window) {
	if (!window || window->destroy_pending || window->hidden) return 0;
	/* WIN-15: нативно невидимое окно группы (root minimized/hidden,
	 * спутник при скрытом root) не пробуждает дежурство - deadline
	 * размораживается при восстановлении эффективной видимости. */
	if (!forma_window_effectively_visible(window)) return 0;
	FormaTooltip *tooltip = window->tooltip;
	if (!tooltip || !tooltip->pending || !tooltip->owner_id) return 0;
	return tooltip->deadline_ms;
}

void forma_tooltip_window_cleanup(FormaWindow *window) {
	if (!window || !window->tooltip) return;
	FormaTooltip *tooltip = window->tooltip;
	if (tooltip->overlay_id) (void)forma_overlay_remove(&window->overlays, tooltip->overlay_id);
	free(tooltip);
	window->tooltip = NULL;
}

void forma_tooltip_on_widget_destroy(FormaWindow *window, FormaObjectId widget_id) {
	if (!window) return;
	FormaTooltip *tooltip = window->tooltip;
	if (!tooltip || tooltip->owner_id != widget_id) return;
	tooltip->owner_id = 0;
	tooltip->pending = false;
	forma_tooltip_hide(tooltip);
}

void forma_tooltip_on_widget_tooltip_changed(FormaWindow *window, const FormaWidget *widget) {
	if (!window || !widget) return;
	if (!widget->tooltip || !widget->tooltip[0]) return;
	/* Первый tooltip окна: ленивая инициализация состояния и observers. */
	if (!forma_tooltip_ensure(window)) return;
	FormaTooltip *tooltip = window->tooltip;
	if (tooltip->owner_id != forma_object_id(&widget->object)) return;
	tooltip->text_changed = true;
}

/* --- Публичный стиль Window (forma_window_set/get_tooltip_style) --- */

static bool forma_tooltip_style_valid(const FormaTooltipStyle *style) {
	if (forma_metric_is_set(style->font_size) &&
		(!isfinite(style->font_size.value) || style->font_size.value <= 0.0f)) return false;
	if (!forma_padding_nonnegative_valid(style->padding)) return false;
	if (!forma_rounding_nonnegative_valid(style->rounding)) return false;
	if (forma_metric_is_set(style->max_width) &&
		(!isfinite(style->max_width.value) || style->max_width.value <= 0.0f)) return false;
	if (forma_duration_is_set(style->delay) &&
		(!isfinite(style->delay.seconds) || style->delay.seconds < 0.0)) return false;
	return true;
}

bool forma_window_set_tooltip_style(FormaWindow *window, const FormaTooltipStyle *style) {
	FORMA_THREAD_REJECT(false);
	if (!window || window->destroy_pending) return false;
	FormaTooltipStyle defaults = {0};
	if (!style) style = &defaults;
	/* MEM-11: тултипы спутника резолвятся на шрифты root группы, но шрифт
	 * принадлежит owner'у (font->window = root группы) — пер-окно сравнение
	 * отклоняло корректное назначение. Тот же предикат, что у
	 * forma_window_set_font/forma_widget_set_font: same-or-share-group. */
	if (style->font.value && style->font.value->window != window &&
		!forma_window_font_cross_group_allowed(window, style->font.value)) return false;
	if (!forma_tooltip_style_valid(style)) return false;

	window->tooltip_style = *style;
	if (window->tooltip) {
		window->tooltip->style_changed = true;
		window->tooltip->text_changed = true;
	}
	return true;
}

bool forma_window_get_tooltip_style(const FormaWindow *window, FormaTooltipStyle *style) {
	FORMA_THREAD_REJECT(false);
	if (!window || !style) return false;
	*style = window->tooltip_style;
	return true;
}
