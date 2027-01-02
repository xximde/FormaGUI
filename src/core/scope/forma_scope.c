#include <stdlib.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "core/scope/forma_scope.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/window/forma_window_internal.h"

/* K1: Forma владеет записью скоупа. Носитель (struct nk_window) выделяется на
 * куче и живёт у владельца, а не в пуле контекста: адрес стабилен всё время
 * жизни скоупа, поэтому состояние виджетов переживает кадр, второй цикл
 * отрисовки и рост реестра. Этот файл — переходный слой: единственное место
 * production, где читаются ctx->current и поля носителя. Снимается в K3/K5
 * вместе с формой записи, сигнатуры аксессоров при этом не меняются. */

/* Переходный словарь: решения скоупа (FormaScopeFlag) -> контракт форка.
 * Единственная точка, где NK_WINDOW_* появляются в Forma-слое скоупов. */
static nk_flags forma_scope_nk_flags(unsigned flags, bool chrome_self) {
	nk_flags out = 0;
	if (flags & FORMA_SCOPE_BORDER) out |= NK_WINDOW_BORDER;
	if (flags & FORMA_SCOPE_NO_INPUT) out |= NK_WINDOW_NO_INPUT;
	if (flags & FORMA_SCOPE_NO_STRIP) out |= NK_WINDOW_NO_SCROLLBAR;
	if (flags & FORMA_SCOPE_UNDERLAY) out |= NK_WINDOW_BACKGROUND;
	/* Подложку рисует владелец: заливку по style.window.fixed_background
	 * форк не emit-ит. Только при нулевых инсатах — иначе регион (и клип
	 * подложки) считает панель, и явная команда легла бы в другой клип. */
	if (chrome_self) out |= NK_WINDOW_NO_BACKGROUND;
	return out;
}

/* Несущий контракт zero-inset (§4.5) как предикат: владелец обнулил
 * style.window.padding и не оставил обводке ширины, и нативная полоса не
 * резервируется ⇒ у панельного пути нет инсетов, сужающих регион.
 * Заголовок, dynamic-fit и scaler словарём FormaScopeFlag не выражаются,
 * поэтому и не влияют. Решение принимается до открытия: nk_panel_begin
 * рисует подложку в момент открытия, отменить команду позже нельзя. */
static bool forma_scope_zero_inset(const struct nk_context *nk, unsigned flags) {
	const struct nk_style_window *style = &nk->style.window;
	if (!(flags & FORMA_SCOPE_NO_STRIP)) return false;
	if ((flags & FORMA_SCOPE_BORDER) && style->border != 0.0f) return false;
	return style->padding.x == 0.0f && style->padding.y == 0.0f;
}

bool forma_scope_open(struct FormaWindow *window, struct nk_context *nk, FormaScope *scope,
	float x, float y, float w, float h, unsigned flags) {
	struct nk_window *carrier;
	nk_bool opened;
	bool chrome_self;
	bool inert;
	bool read_only;
	if (!window || !nk || !scope) return false;
	if (!scope->carrier) {
		carrier = (struct nk_window *)calloc(1, sizeof(*carrier));
		if (!carrier) return false;
		scope->carrier = carrier;
	}
	carrier = scope->carrier;
	chrome_self = (flags & FORMA_SCOPE_CHROME_SELF) != 0 && forma_scope_zero_inset(nk, flags);
	inert = (flags & FORMA_SCOPE_NO_INPUT) != 0;
	read_only = (flags & FORMA_SCOPE_READ_ONLY) != 0;
	scope->region = (FormaRect){x, y, w, h};
	scope->region_is_bounds = false;
	scope->frame_flags = flags;
	scope->chrome_self = chrome_self;
	scope->editor_override = false;
	/* Публикация предшествует записи решений: порядок списка
	 * — источник z-семантики пинов, и он же — порядок открытий кадра. */
	nk_scope_publish(nk, carrier);
	/* K1/WP2d: ROM и ctx->active — решения Forma, записываемые явно при каждом
	 * открытии, а не побочный эффект публикации носителя. Получатель ввода
	 * кадра — верхний по порядку отрисовки интерактивный скоуп, и всё, что под
	 * ним, читается уже при его открытии (FORMA_SCOPE_READ_ONLY): порядок
	 * known владельцу до первой команды кадра, поэтому ROM пишется этому
	 * носителю, а не «прежней вершине списка» — та могла быть закрытой ниже
	 * панеляю, и нижний скоуп отрисовался бы живым под модальной.
	 * Неинтерактивный слой (FORMA_SCOPE_NO_INPUT — tooltip) в споре не
	 * участвует: ни чужого ROM, ни себе active (наследие EVT-31 — подсказка не
	 * имеет права гасить панель под собой). ROM — бит приватный
	 * (>= NK_WINDOW_PRIVATE), маску nk_scope_open не снимает, поэтому пишется
	 * именно здесь, до открытия: nk_panel_begin сеет layout->flags из
	 * win->flags, и гейт форка (nk_widget) читает уже layout->flags. */
	nk_scope_set_read_only(carrier, read_only ? nk_true : nk_false);
	if (!inert) nk_scope_set_active(nk, carrier);
	/* NO_BACKGROUND — приватный бит (>= NK_WINDOW_PRIVATE), поэтому маска
	 * nk_scope_open его не снимает: установка идёт через flags, а снятие
	 * обязано быть явным, иначе заливка осталась бы выключенной и в кадре,
	 * где подложку не забирали. */
	if (!chrome_self) carrier->flags &= ~(nk_flags)NK_WINDOW_NO_BACKGROUND;
	opened = nk_scope_open(nk, carrier, nk_rect(x, y, w, h), forma_scope_nk_flags(flags, chrome_self));
	/* Отказы различаются: скрытый скоуп занимает ctx->current (парный close
	 * обязателен), повтор в том же кадре и чужий активный скоуп — нет.
	 * Форма-носитель ещё решает, поэтому состояние читается от контекста. */
	window->scope_current = (nk->current == carrier) ? scope : NULL;
	if (!opened || nk->current != carrier || !carrier->layout) return opened != 0;
	/* Смещения прокрутки принадлежат Forma (K1): панель указывает на ячейки
	 * скоупа вместо win->scrollbar, поэтому значение живёт у владельца
	 * скоупа и внешний сеттер скролла production-коду не нужен. Полосы пока
	 * рисует форк (до K5) и пишет по тем же указателям. */
	carrier->layout->offset_x = (nk_uint *)&scope->scroll_x;
	carrier->layout->offset_y = (nk_uint *)&scope->scroll_y;
	/* Перехват полосы — решение кадра, а не поля носителя: носитель живёт
	 * дольше, поэтому зеркало обновляется при каждом открытии. */
	carrier->widgets_disabled = scope->input_suppressed ? nk_true : nk_false;
	/* Теорема §4.5 проверяется фактическим совпадением клипа панели с
	 * объявленным регионом: там, где compensation-математика инсетов нулевая,
	 * регион принадлежит Forma, иначе его продолжает считать носитель (K5). */
	scope->region_is_bounds = carrier->layout->clip.x == x &&
		carrier->layout->clip.y == y &&
		carrier->layout->clip.w == w &&
		carrier->layout->clip.h == h;
	return true;
}

void forma_scope_close(struct FormaWindow *window, struct nk_context *nk, FormaScope *scope) {
	if (window && scope && window->scope_current == scope) window->scope_current = NULL;
	if (nk) nk_scope_close(nk);
	/* Решение кадра не переживает закрытие: следующее открытие обязано
	 * получить его заново, иначе подавление или override редактора
	 * протёк бы в кадр, где его никто не просил. */
	if (scope) {
		scope->input_suppressed = false;
		scope->editor_override = false;
		scope->chrome_self = false;
		scope->region_is_bounds = false;
	}
}

bool forma_scope_dispose(struct FormaWindow *window, struct nk_context *nk, FormaScope *scope) {
	if (!scope || !scope->carrier) return true;
	/* Открытый скоуп освобождать нельзя: его носитель — ctx->current, и парный
	 * close ещё читает его панель. Отказ — сигнал владельцу повторить после
	 * закрытия кадра, а не тихая потеря памяти. */
	if (window && window->scope_current == scope) return false;
	if (nk) nk_scope_unlink(nk, scope->carrier);
	free(scope->carrier);
	scope->carrier = NULL;
	scope->scroll_x = 0;
	scope->scroll_y = 0;
	return true;
}

static struct nk_window *forma_scope_carrier(const struct FormaWindow *window) {
	if (!window || !window->scope_current) return NULL;
	return window->scope_current->carrier;
}

static const struct FormaScope *forma_scope_current(const struct FormaWindow *window) {
	if (!window) return NULL;
	return (const struct FormaScope *)window->scope_current;
}

bool forma_scope_is_open(const struct FormaWindow *window) {
	return forma_scope_carrier(window) != NULL;
}

struct nk_command_buffer *forma_scope_canvas(const struct FormaWindow *window) {
	struct nk_window *carrier = forma_scope_carrier(window);
	return carrier ? &carrier->buffer : NULL;
}

struct nk_panel *forma_scope_layout(const struct FormaWindow *window) {
	struct nk_window *carrier = forma_scope_carrier(window);
	return carrier ? carrier->layout : NULL;
}

struct nk_edit_state *forma_scope_edit(const struct FormaWindow *window) {
	struct nk_window *carrier = forma_scope_carrier(window);
	return carrier ? &carrier->edit : NULL;
}

FormaRect forma_scope_content_region(const struct FormaWindow *window) {
	const struct FormaScope *scope = forma_scope_current(window);
	const struct nk_panel *panel;
	FormaRect empty = {0.0f, 0.0f, 0.0f, 0.0f};
	if (!scope || !scope->carrier) return empty;
	panel = scope->carrier->layout;
	if (!panel) return empty;
	/* Вложенная панель (группа) — механика носителя до K5. */
	if (panel->parent || !scope->region_is_bounds) {
		return (FormaRect){panel->clip.x, panel->clip.y, panel->clip.w, panel->clip.h};
	}
	return scope->region;
}

bool forma_scope_region_is_bounds(const struct FormaWindow *window) {
	const struct FormaScope *scope = forma_scope_current(window);
	const struct nk_panel *panel;
	if (!scope || !scope->region_is_bounds || !scope->carrier) return false;
	panel = scope->carrier->layout;
	return panel && !panel->parent;
}

void forma_scope_draw_background(struct FormaWindow *window, struct nk_context *nk) {
	struct FormaScope *scope = (struct FormaScope *)forma_scope_current(window);
	struct nk_command_buffer *canvas;
	struct nk_rect body;
	const struct nk_style_window *style;
	if (!scope || !scope->chrome_self || !nk) return;
	canvas = forma_scope_canvas(window);
	if (!canvas || !scope->carrier->layout) return;
	/* Геометрия и примитивы — те же, что у панельного пути форка: тело =
	 * bounds минус заголовок (у скоупа без заголовка header_height = 0),
	 * цвет и радиус берутся из того же style-элемента. Отличие только в
	 * позиции в потоке: команда идёт после push-а клипа панели, а при
	 * контракте zero-inset клип равен телу, поэтому растровый результат
	 * совпадает побитово. */
	body.x = scope->region.x;
	body.w = scope->region.width;
	body.y = scope->region.y + scope->carrier->layout->header_height;
	body.h = scope->region.height - scope->carrier->layout->header_height;
	style = &nk->style.window;
	/* nk_white — NK_GLOBAL-константа реализации, в translation unit Forma её
	 * нет; значение то же (nk_rgba даёт тот же struct nk_color). */
	switch (style->fixed_background.type) {
		case NK_STYLE_ITEM_IMAGE:
			nk_draw_image(canvas, body, &style->fixed_background.data.image, nk_rgba(255, 255, 255, 255));
			break;
		case NK_STYLE_ITEM_NINE_SLICE:
			nk_draw_nine_slice(canvas, body, &style->fixed_background.data.slice, nk_rgba(255, 255, 255, 255));
			break;
		case NK_STYLE_ITEM_COLOR:
			nk_fill_rect(canvas, body, style->rounding, style->fixed_background.data.color);
			break;
	}
}

void forma_scope_set_scroll(const struct FormaWindow *window, unsigned offset_x, unsigned offset_y) {
	struct FormaScope *scope = (struct FormaScope *)forma_scope_current(window);
	if (!scope) return;
	scope->scroll_x = offset_x;
	scope->scroll_y = offset_y;
}

unsigned forma_scope_scroll_y(const struct FormaWindow *window) {
	const struct FormaScope *scope = forma_scope_current(window);
	return scope ? scope->scroll_y : 0u;
}

bool forma_scope_scrollable(const struct FormaWindow *window) {
	const struct FormaScope *scope = forma_scope_current(window);
	if (!scope) return false;
	return (scope->frame_flags & FORMA_SCOPE_NO_STRIP) == 0;
}

bool forma_scope_widgets_disabled(const struct FormaWindow *window) {
	const struct FormaScope *scope = forma_scope_current(window);
	return scope && scope->input_suppressed;
}

void forma_scope_set_input_enabled(const struct FormaWindow *window, bool enabled) {
	struct FormaScope *scope = (struct FormaScope *)forma_scope_current(window);
	struct nk_window *carrier;
	if (!scope) return;
	scope->input_suppressed = !enabled;
	/* Переходное зеркало: гейт форка (nk_widget, nk_do_edit) читает поле
	 * носителя. Владелец значения — Forma, канал уходит в K5 вместе с
	 * нативными полосами. */
	carrier = scope->carrier;
	if (carrier) carrier->widgets_disabled = scope->input_suppressed ? nk_true : nk_false;
}

void forma_scope_set_editor_override(const struct FormaWindow *window, bool enabled) {
	struct FormaScope *scope = (struct FormaScope *)forma_scope_current(window);
	struct nk_panel *panel = forma_scope_layout(window);
	if (!scope || !panel) return;
	if (enabled) {
		/* Override имеет смысл только над ROM: панель без ROM принимает
		 * клавиатуру и сама, решение тогда ничего не меняет. */
		if (!(panel->flags & NK_WINDOW_ROM)) return;
		scope->editor_override = true;
		panel->flags &= ~(nk_flags)NK_WINDOW_ROM;
	} else if (scope->editor_override) {
		/* Снимать ROM вне нашего решения нельзя: панель могла войти в кадр
		 * в ROM и обязана в него вернуться после нативного edit-пути. */
		scope->editor_override = false;
		panel->flags |= (nk_flags)NK_WINDOW_ROM;
	}
}

bool forma_scope_editor_override(const struct FormaWindow *window) {
	const struct FormaScope *scope = forma_scope_current(window);
	return scope && scope->editor_override;
}
