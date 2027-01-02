#include <math.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "core/scroll/forma_scroll_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "rendering/forma_pixel_snap_internal.h"

/*
 * Собственные scrollbars FormaGUI (этап 3): reserved-space полосы Box и
 * FloatLayout поверх гибридной прокрутки этапа 2.
 *
 * Видимость полос. bar_v/bar_h следующего кадра решаются в leave() тестом
 * overflow против нерезервированного viewport минус резерв перпендикулярной
 * полосы (спецификационный случай "вторая полоса из-за первой": контент,
 * скрытый вертикальной полосой, обязан вызвать горизонтальную). Оба порога
 * вычитают резерв по флагам, применённым в layout этого кадра, поэтому
 * сравнение согласовано с измерением content и инвариант
 * "полоса <=> scroll_max > 0" выполняется в каждом кадре. Исключение -
 * кадр включения полосы: content ещё измерен без свежего резерва, вычет
 * дал бы ложную перпендикулярную полосу, поэтому порог берётся
 * нерезервированным (см. комментарий в forma_scrollbar_leave). Переходная
 * функция детерминирована по (content, viewport), поэтому при
 * viewport-зависимом контенте возможны циклы {0,1}² вместо точки покоя;
 * их перехватывает бар-защёлка (см. комментарий у перехода в
 * forma_scrollbar_leave): детект по 3-кадровой истории, удержание более
 * резервного состояния, снятие при изменении viewport/content. Полосы
 * исчезают при уменьшении контента/окна тем же правилом.
 *
 * Согласованность layout и пределов. scroll_max считается от viewport,
 * зарезервированного только на осях с активной полосой: на оси без полосы
 * прокрутка невозможна (scroll_max = 0), на оси с полосой scroll_max > 0
 * всегда (bar_v => content.y > unreserved.y >= reserved.y). Расхождения
 * «полоса без overflow» и «overflow без полосы» в установившемся режиме
 * нет.
 *
 * Геометрия. Полоса занимает strip толщиной style.window.scrollbar_size
 * у края bounds; вдоль оси прокрутки track выровнен по content area кадра
 * (state->content_rect — viewport без отступов контейнера TRBL): вертикальный
 * — от content_rect.y до content bottom, горизонтальный — по content_rect.x/w;
 * нижний край горизонтального track — у нижней границы group. При двух полосах
 * нижний правый угол не принадлежит ни одному track. Хит-зона — весь видимый strip
 * (track ∩ visible_rect); бегунок отображается через forma_scroll_thumb()
 * и занимает track вдоль оси целиком — при offset 0 верх бегунка совпадает
 * с верхней границей области детей (along-axis inset стиля убран), поперёк
 * оси сохранён inset стиля.
 *
 * Ввод. Полоса не является Nuklear-виджетом. Свежий клик по strip
 * перехватывается до traversal (forma_scroll_route_press_intercept:
 * подавление виджетов окна на кадр через подавление активного скоупа,
 * см. forma_scope_set_input_enabled), а захват
 * и drag выполняются в apply-фазе после traversal по полосе текущего
 * кадра — визуально верхняя полоса получает ввод независимо от порядка
 * вызовов. Захват sticky: продолжается при выходе курсора за пределы
 * полосы и прекращается при mouse up, потере фокуса (кнопку отпускает
 * nk_sdl3_release_input), удалении контейнера, detach/переключении экрана
 * (невидимость) и overlay поверх курсора. Drag обновляет только логический
 * offset (источник истины), native-представление синхронизируется в
 * enter() следующего кадра.
 */

#define FORMA_SCROLLBAR_MIN_THUMB 16.0f
#define FORMA_SCROLLBAR_EPSILON 0.01f

static float forma_scrollbar_thickness_x(const struct nk_context *nk) {
	float value = nk ? forma_scroll_sanitize(nk->style.window.scrollbar_size.x) : 0.0f;
	return value > 0.0f ? value : 0.0f;
}

static float forma_scrollbar_thickness_y(const struct nk_context *nk) {
	float value = nk ? forma_scroll_sanitize(nk->style.window.scrollbar_size.y) : 0.0f;
	return value > 0.0f ? value : 0.0f;
}

float forma_scrollbar_reserve_x(const FormaScrollState *state, const struct nk_context *nk) {
	return state && state->bar_v ? forma_scrollbar_thickness_x(nk) : 0.0f;
}

float forma_scrollbar_reserve_y(const FormaScrollState *state, const struct nk_context *nk) {
	return state && state->bar_h ? forma_scrollbar_thickness_y(nk) : 0.0f;
}

static bool forma_scrollbar_hit_rect(const struct nk_rect *track, const struct nk_rect *visible, float x, float y) {
	float left = track->x > visible->x ? track->x : visible->x;
	float top = track->y > visible->y ? track->y : visible->y;
	float track_right = track->x + track->w;
	float visible_right = visible->x + visible->w;
	float right = track_right < visible_right ? track_right : visible_right;
	float track_bottom = track->y + track->h;
	float visible_bottom = visible->y + visible->h;
	float bottom = track_bottom < visible_bottom ? track_bottom : visible_bottom;

	if (!(right > left) || !(bottom > top)) return false;
	return x >= left && x < right && y >= top && y < bottom;
}

bool forma_scrollbar_hit(const FormaScrollState *state, FormaScrollAxis axis, float x, float y) {
	if (!state) return false;
	return forma_scrollbar_hit_rect(axis == FORMA_SCROLL_Y ? &state->track_v : &state->track_h,
		&state->visible_rect, x, y);
}

/* Эффективная длина track вдоль оси прокрутки. Бегунок занимает track
 * целиком: along-axis inset стиля убран, иначе при offset 0 видимый верх
 * бегунка висел бы ниже верхней границы области размещения детей
 * (track при этом выровнен по ней). */
static float forma_scrollbar_span(const struct nk_rect *track, FormaScrollAxis axis) {
	float span = axis == FORMA_SCROLL_Y ? track->h : track->w;
	return span > 0.0f ? span : 0.0f;
}

static const FormaScrollbarThumb *forma_scrollbar_thumb(const FormaScrollState *state, FormaScrollAxis axis) {
	return axis == FORMA_SCROLL_Y ? &state->thumb_v : &state->thumb_h;
}

bool forma_scrollbar_press_track(FormaScrollState *state, const struct nk_context *nk,
	FormaScrollAxis axis, float x, float y, const struct nk_rect *track) {
	if (!state || !nk) return false;
	/* LAY-36: ось без ёмкости прокрутки (dead-latch, scroll_max ~ 0) press
	 * не захватывает: иначе sticky-drag на невидимой полосе съедал бы
	 * следующие кадры ввода. */
	float scroll_max = axis == FORMA_SCROLL_Y ? state->scroll_max.y : state->scroll_max.x;
	if (scroll_max <= FORMA_SCROLLBAR_EPSILON) return false;

	if (!track) track = axis == FORMA_SCROLL_Y ? &state->track_v : &state->track_h;
	const FormaScrollbarThumb *thumb = forma_scrollbar_thumb(state, axis);
	float track_origin = axis == FORMA_SCROLL_Y ? track->y : track->x;
	float pointer_local = (axis == FORMA_SCROLL_Y ? y : x) - track_origin;

	if (thumb->visible && pointer_local >= thumb->offset - FORMA_SCROLLBAR_EPSILON &&
		pointer_local <= thumb->offset + thumb->size + FORMA_SCROLLBAR_EPSILON) {
		state->scrollbar_dragging = true;
		state->drag_axis = axis;
		state->drag_grab_offset = pointer_local - thumb->offset;
		return true;
	}

	/* Клик по пустому track — прокрутка на страницу (viewport оси) в
	 * сторону клика, паритет нативному nk_scrollbar_behavior. */
	float viewport = axis == FORMA_SCROLL_Y ? state->viewport.y : state->viewport.x;
	float offset = forma_scroll_offset_px(state, axis);
	float beyond = thumb->visible ? thumb->offset + thumb->size : 0.0f;
	forma_scroll_set_offset(state, axis, pointer_local > beyond ? offset + viewport : offset - viewport);
	return false;
}

bool forma_scrollbar_press(FormaScrollState *state, const struct nk_context *nk, FormaScrollAxis axis, float x, float y) {
	return forma_scrollbar_press_track(state, nk, axis, x, y, NULL);
}

void forma_scrollbar_drag(FormaScrollState *state, const struct nk_context *nk, float x, float y) {
	if (!state || !nk || !state->scrollbar_dragging) return;

	FormaScrollAxis axis = state->drag_axis;
	const struct nk_rect *track = axis == FORMA_SCROLL_Y ? &state->track_v : &state->track_h;
	const FormaScrollbarThumb *thumb = forma_scrollbar_thumb(state, axis);

	float span = forma_scrollbar_span(track, axis);
	float movable = span - thumb->size;
	if (movable < FORMA_SCROLLBAR_EPSILON) return;

	float track_origin = axis == FORMA_SCROLL_Y ? track->y : track->x;
	float pointer_local = (axis == FORMA_SCROLL_Y ? y : x) - track_origin;

	float position = pointer_local - state->drag_grab_offset;
	if (position < 0.0f) position = 0.0f;
	if (position > movable) position = movable;

	float scroll_max = axis == FORMA_SCROLL_Y ? state->scroll_max.y : state->scroll_max.x;
	forma_scroll_set_offset(state, axis, position * scroll_max / movable);
}

/*
 * Полный strip полосы текущего кадра; угол при двух полосах исключён.
 * Вдоль оси прокрутки track выровнен по области размещения детей
 * (content_rect кадра — viewport без отступов контейнера TRBL).
 * Вертикаль: top = content_rect.y, низ — за bottom-вставку контейнера.
 * Горизонталь: по content_rect.x/w. Нижний край горизонтального track
 * остаётся у нижней границы group (не content area) — паритет с прежней
 * геометрией, где track лежал у края panel независимо от padding.
 */
static struct nk_rect forma_scrollbar_track_v(const FormaScrollState *state, float thickness_x, float thickness_y) {
	struct nk_rect content = state->content_rect;
	float height = content.h - (state->bar_h ? thickness_y : 0.0f);
	if (height < 0.0f) height = 0.0f;
	return nk_rect(content.x + content.w - thickness_x, content.y, thickness_x, height);
}

static struct nk_rect forma_scrollbar_track_h(const FormaScrollState *state, float thickness_x, float thickness_y) {
	struct nk_rect content = state->content_rect;
	struct nk_rect bounds = state->group_bounds;
	float width = state->bar_v ? content.w - thickness_x : content.w;
	if (width < 0.0f) width = 0.0f;
	return nk_rect(content.x, bounds.y + bounds.h - thickness_y, width, thickness_y);
}

/* Видимая часть track: пересечение с clip группы. */
static struct nk_rect forma_scrollbar_visible_track(const FormaScrollState *state, FormaScrollAxis axis) {
	struct nk_rect track = axis == FORMA_SCROLL_Y ? state->track_v : state->track_h;
	struct nk_rect visible = state->visible_rect;

	float left = track.x > visible.x ? track.x : visible.x;
	float top = track.y > visible.y ? track.y : visible.y;
	float track_right = track.x + track.w;
	float visible_right = visible.x + visible.w;
	float right = track_right < visible_right ? track_right : visible_right;
	float track_bottom = track.y + track.h;
	float visible_bottom = visible.y + visible.h;
	float bottom = track_bottom < visible_bottom ? track_bottom : visible_bottom;

	if (right <= left || bottom <= top) return nk_rect(0.0f, 0.0f, 0.0f, 0.0f);
	return nk_rect(left, top, right - left, bottom - top);
}

static struct nk_color forma_scrollbar_track_color(const struct nk_style_scrollbar *style, bool dragging, bool hovered) {
	const struct nk_style_item *item = dragging ? &style->active : hovered ? &style->hover : &style->normal;
	return item->type == NK_STYLE_ITEM_COLOR ? item->data.color : nk_rgba(0, 0, 0, 0);
}

static struct nk_color forma_scrollbar_cursor_color(const struct nk_style_scrollbar *style, bool dragging, bool hovered) {
	const struct nk_style_item *item = dragging ? &style->cursor_active : hovered ? &style->cursor_hover : &style->cursor_normal;
	return item->type == NK_STYLE_ITEM_COLOR ? item->data.color : nk_rgba(0, 0, 0, 0);
}

static void forma_scrollbar_draw_track(struct nk_command_buffer *out, const struct nk_style_scrollbar *style,
	const struct nk_rect *track, struct nk_color color) {
	if (track->w <= 0.0f || track->h <= 0.0f || !color.a) return;
	nk_fill_rect(out, *track, forma_scroll_sanitize(style->rounding), color);
}

static void forma_scrollbar_draw_cursor(struct nk_command_buffer *out, const struct nk_style_scrollbar *style,
	const struct nk_rect *track, const FormaScrollbarThumb *thumb, FormaScrollAxis axis,
	struct nk_color color, float px, float py) {
	if (!thumb->visible || track->w <= 0.0f || track->h <= 0.0f || !color.a) return;

	/* Along-axis inset не применяется: бегунок движется от края до края
	 * track (при offset 0 верх совпадает с верхом области детей). Поперёк
	 * оси сохранён inset стиля. */
	float inset_x = forma_scroll_sanitize(style->padding.x);
	float inset_y = forma_scroll_sanitize(style->padding.y);
	struct nk_rect cursor = axis == FORMA_SCROLL_Y
		? nk_rect(track->x + inset_x, track->y + thumb->offset,
			track->w - 2.0f * inset_x, thumb->size)
		: nk_rect(track->x + thumb->offset, track->y + inset_y,
			thumb->size, track->h - 2.0f * inset_y);
	if (cursor.w <= 0.0f || cursor.h <= 0.0f) return;

	bool hovered = px >= cursor.x && px < cursor.x + cursor.w && py >= cursor.y && py < cursor.y + cursor.h;
	if (!hovered && !color.a) return;
	nk_fill_rect(out, cursor, forma_scroll_sanitize(style->rounding_cursor), color);
}

static void forma_scrollbar_draw(struct FormaWindow *window, struct nk_context *nk, const FormaScrollState *state, float px, float py) {
	struct nk_command_buffer *out = forma_scope_canvas(window);
	if (!out) return;

	const struct nk_style_scrollbar *vertical = &nk->style.scrollv;
	const struct nk_style_scrollbar *horizontal = &nk->style.scrollh;
	bool dragging_y = state->scrollbar_dragging && state->drag_axis == FORMA_SCROLL_Y;
	bool dragging_x = state->scrollbar_dragging && state->drag_axis == FORMA_SCROLL_X;

	if (state->bar_v && state->track_v.w > 0.0f && state->track_v.h > 0.0f) {
		bool hovered = forma_scrollbar_hit(state, FORMA_SCROLL_Y, px, py);
		forma_scrollbar_draw_track(out, vertical, &state->track_v,
			forma_scrollbar_track_color(vertical, dragging_y, hovered));
		forma_scrollbar_draw_cursor(out, vertical, &state->track_v, &state->thumb_v, FORMA_SCROLL_Y,
			forma_scrollbar_cursor_color(vertical, dragging_y, hovered), px, py);
	}
	if (state->bar_h && state->track_h.w > 0.0f && state->track_h.h > 0.0f) {
		bool hovered = forma_scrollbar_hit(state, FORMA_SCROLL_X, px, py);
		forma_scrollbar_draw_track(out, horizontal, &state->track_h,
			forma_scrollbar_track_color(horizontal, dragging_x, hovered));
		forma_scrollbar_draw_cursor(out, horizontal, &state->track_h, &state->thumb_h, FORMA_SCROLL_X,
			forma_scrollbar_cursor_color(horizontal, dragging_x, hovered), px, py);
	}
}

void forma_scrollbar_leave(FormaWindow *window, struct nk_context *nk, const FormaWidget *widget, FormaScrollState *state) {
	if (!window || !nk || !widget || !state) return;

	float unreserved_x = forma_scroll_sanitize(state->content_rect.w);
	float unreserved_y = forma_scroll_sanitize(state->content_rect.h);
	if (unreserved_y < 0.0f) unreserved_y = 0.0f;
	float thickness_x = forma_scrollbar_thickness_x(nk);
	float thickness_y = forma_scrollbar_thickness_y(nk);

	/* Viewport для scroll_max резервируется только на осях с активной
	 * полосой (флаги прошлого кадра - они же применены в layout этого
	 * кадра): без полосы прокрутка невозможна, с полосой scroll_max > 0. */
	float applied_x_before = state->offset.x;
	float applied_y_before = state->offset.y;
	forma_scroll_update_geometry(state,
		state->bar_v ? NK_MAX(unreserved_x - thickness_x, 0.0f) : unreserved_x,
		state->bar_h ? NK_MAX(unreserved_y - thickness_y, 0.0f) : unreserved_y,
		state->content.x, state->content.y);

	/* Флаги следующего кадра: overflow против нерезервированного viewport
	 * минус резерв перпендикулярной полосы. Оба порога вычитают резерв по
	 * флагам, ПРИМЕНЁННЫМ в layout этого кадра (они же - входные флаги
	 * кадра), поэтому сравнение согласовано с измерением content: FILL
	 * -children измерены под тем же резервом, и инвариант
	 * "полоса <=> scroll_max > 0" выполняется в каждом кадре, а не только
	 * в неподвижной точке. Вычет свежего bar_v (Гаусс-Зейдель) здесь даёт
	 * ложную перпендикулярную полосу на кадр появления bar_v: content.x
	 * ещё измерен без резерва.
	 *
	 * Единственное исключение - полоса, только что включившаяся (fresh-on,
	 * bar_v_applied = 0, свежий bar_v = 1): content.x измерен без резерва,
	 * и вычет толщины дал бы ложную полосу; порог берётся нерезервированным,
	 * полоса появится следующим кадром (фиксированный контент, сценарий
	 * "вторая полоса из-за первой") или не появится вовсе (FILL-контент
	 * занимает весь viewport по определению и не переполняется).
	 *
	 * SONUS B2: при контенте, зависящем от viewport (percent/wrap-связка),
	 * переходная функция перестаёт быть чистой на решётке {0,1}^2 - перебор
	 * её режимов больше не гарантирует неподвижную точку, возможен подлинный
	 * 2-цикл "обе полосы <-> ни одной" (child percent(1.05) + отрицательный
	 * position). Циклы ловятся историей применённых состояний: совпадение
	 * свежего состояния с любым из трёх предыдущих применённых означает
	 * цикл длины 2-4 (длиннее не бывает на решётке из 4 состояний, а
	 * совпадение с A_t было бы неподвижной точкой). Детерминированное
	 * отображение на конечной решётке достигает неподвижной точки или цикла,
	 * поэтому окно истории из 3 состояний гарантирует остановку.
	 *
	 * Фиксация: флаги застывают в более резервящем из {применённое, свежее}
	 * - контент гарантированно полностью виден (мертвая полоса с
	 * scroll_max = 0 лучше мигания) - пока не изменятся viewport
	 * (content_rect) или extent контента; смена offset фиксацию не снимает,
	 * extent от offset не зависит. */
	bool bar_v_applied = state->bar_v;
	bool bar_h_applied = state->bar_h;
	uint8_t applied_bits = (uint8_t)((bar_v_applied ? 1u : 0u) | (bar_h_applied ? 2u : 0u));

	if (state->bar_latch_active) {
		bool viewport_changed = state->bar_latch_unreserved.x != unreserved_x ||
			state->bar_latch_unreserved.y != unreserved_y;
		bool content_changed = state->bar_latch_content_valid &&
			(state->bar_latch_content.x != state->content.x || state->bar_latch_content.y != state->content.y);
		if (viewport_changed || content_changed) {
			state->bar_latch_active = false;
			state->bar_history_len = 0;
		}
	}

	if (state->bar_latch_active) {
		state->bar_v = state->bar_latch_v;
		state->bar_h = state->bar_latch_h;
		if (!state->bar_latch_content_valid) {
			/* Первый кадр под зафиксированным резервом: content этого кадра
			 * измерен уже с ним - с этого момента он контролирует release. */
			state->bar_latch_content = state->content;
			state->bar_latch_content_valid = true;
		}
	} else {
		bool bar_v_fresh = state->content.y > NK_MAX(unreserved_y - (state->bar_h ? thickness_y : 0.0f), 0.0f);
		bool bar_h_fresh = state->content.x >
			NK_MAX(unreserved_x - ((bar_v_applied && bar_v_fresh) ? thickness_x : 0.0f), 0.0f);
		uint8_t fresh_bits = (uint8_t)((bar_v_fresh ? 1u : 0u) | (bar_h_fresh ? 2u : 0u));

		bool cycle = false;
		if (fresh_bits != applied_bits) {
			for (uint8_t i = 0; i < state->bar_history_len; i++) {
				if (state->bar_history[i] == fresh_bits) {
					cycle = true;
					break;
				}
			}
		}

		/* Защита от ложного цикла на смене карты (resize, изменение контента):
		 * история переживает смену порогов, поэтому совпадение с устаревшим
		 * состоянием не обязательно цикл. Фиксация разрешена только в
		 * состояние с реальным overflow: включённая ось обязана переполнять
		 * viewport ПОД фиксируемым резервом (для latch == applied это в точности
		 * scroll_max этого кадра, для latch == fresh - оценка по content,
		 * измеренному под applied). Неоправданный цикл пропускается: флаги
		 * берутся свежие; настоящий цикл детектируется заново на следующем
		 * кадре уже с оправданным более резервящим состоянием. */
		bool latched = false;
		if (cycle) {
			int applied_pop = (applied_bits & 1u ? 1 : 0) + (applied_bits & 2u ? 1 : 0);
			int fresh_pop = (fresh_bits & 1u ? 1 : 0) + (fresh_bits & 2u ? 1 : 0);
			uint8_t latch_bits = applied_pop >= fresh_pop ? applied_bits : fresh_bits;
			float latch_v_threshold = NK_MAX(unreserved_y - ((latch_bits & 2u) ? thickness_y : 0.0f), 0.0f);
			float latch_h_threshold = NK_MAX(unreserved_x - ((latch_bits & 1u) ? thickness_x : 0.0f), 0.0f);
			bool justified = (!(latch_bits & 1u) || state->content.y > latch_v_threshold) &&
				(!(latch_bits & 2u) || state->content.x > latch_h_threshold);
			if (justified) {
				state->bar_latch_active = true;
				state->bar_latch_v = (latch_bits & 1u) != 0;
				state->bar_latch_h = (latch_bits & 2u) != 0;
				state->bar_v = state->bar_latch_v;
				state->bar_h = state->bar_latch_h;
				state->bar_latch_unreserved.x = unreserved_x;
				state->bar_latch_unreserved.y = unreserved_y;
				state->bar_latch_content = state->content;
				/* content этого кадра измерен под резервом applied: он валиден
				 * для release-проверки только при latch == applied; иначе
				 * заполняется первым кадром под зафиксированным резервом. */
				state->bar_latch_content_valid = latch_bits == applied_bits;
				state->bar_history_len = 0;
				latched = true;
			}
		}

		if (!latched) {
			state->bar_v = bar_v_fresh;
			state->bar_h = bar_h_fresh;
			if (state->bar_history_len < 3) {
				state->bar_history[state->bar_history_len++] = applied_bits;
			} else {
				state->bar_history[0] = state->bar_history[1];
				state->bar_history[1] = state->bar_history[2];
				state->bar_history[2] = applied_bits;
			}
		}
	}

	/* L2: смена флагов полос меняет резерв viewport в layout следующего
	 * кадра — кадр нужен даже без ввода (иначе остановленный цикл оставляет
	 * устаревший layout до следующего события). Решётка {0,1}^2 сходится
	 * за <=2 шага, поэтому контрольный кадр не порождает серии. */
	if (state->bar_v != bar_v_applied || state->bar_h != bar_h_applied) window->needs_render = true;

	/* L2b (SONUS D06): clamp offset при новой геометрии меняет применённый
	 * offset без смены флагов полос — layout этого кадра ушёл со старым
	 * смещением (push в Nuklear был на enter), и event-driven окно спит
	 * до внешнего события. Корректирующий кадр переносит layout на
	 * ограниченный offset; повторный clamp идемпотентен, серия не растёт. */
	if (state->offset.x != applied_x_before || state->offset.y != applied_y_before)
		window->needs_render = true;

	/* Track вычисляется только при активной полосе и обнуляется иначе:
	 * устаревший strip создал бы фантомные hit-регионы и hover после
	 * исчезновения overflow. */
	if (state->bar_v) {
		state->track_v = forma_scrollbar_track_v(state, thickness_x, thickness_y);
		state->thumb_v = forma_scroll_thumb(state->offset.y, state->viewport.y, state->scroll_max.y,
			forma_scrollbar_span(&state->track_v, FORMA_SCROLL_Y), FORMA_SCROLLBAR_MIN_THUMB);
	} else {
		state->track_v = nk_rect(0.0f, 0.0f, 0.0f, 0.0f);
		state->thumb_v.visible = false;
	}
	if (state->bar_h) {
		state->track_h = forma_scrollbar_track_h(state, thickness_x, thickness_y);
		state->thumb_h = forma_scroll_thumb(state->offset.x, state->viewport.x, state->scroll_max.x,
			forma_scrollbar_span(&state->track_h, FORMA_SCROLL_X), FORMA_SCROLLBAR_MIN_THUMB);
	} else {
		state->track_h = nk_rect(0.0f, 0.0f, 0.0f, 0.0f);
		state->thumb_h.visible = false;
	}

	/* Hover-регистрация: последний в post-order leave, чей видимый track
	 * содержит курсор, — верхняя полоса кадра. Попутно hit-regions полос,
	 * чтобы strip перекрывал draggable-области (курсор и drag окна). */
	float px = window->event_core.mouse_x;
	float py = window->event_core.mouse_y;
	state->scrollbar_hovered = false;
	if (forma_scrollbar_hit(state, FORMA_SCROLL_Y, px, py) || forma_scrollbar_hit(state, FORMA_SCROLL_X, px, py)) {
		state->scrollbar_hovered = true;
		window->scroll_routing.scrollbar_scope = forma_object_id(&widget->object);
		/* R01: полоса popup-контента рисуется в overlay render НА своей
		 * панели; признак учитывается blocked-проверками клика и drag. */
		window->scroll_routing.scrollbar_scope_overlay = window->overlays.rendering;

		/* LAY-15 (owner Q1): рёбра strip-региона квантуются тем же
		 * контрактом (forma_pixel_snap_edge), что виджет-регионы и
		 * растеризация полосы — владение пограничным пикселем
		 * переворачивается синхронно с отрисовкой. */
		float quantum = forma_widget_hit_quantum(window);
		struct nk_rect visible_v = forma_scrollbar_visible_track(state, FORMA_SCROLL_Y);
		if (visible_v.w > 0.0f && visible_v.h > 0.0f) {
			float vl = forma_pixel_snap_edge(visible_v.x, quantum);
			float vt = forma_pixel_snap_edge(visible_v.y, quantum);
			float vr = forma_pixel_snap_edge(visible_v.x + visible_v.w, quantum);
			float vb = forma_pixel_snap_edge(visible_v.y + visible_v.h, quantum);
			if (vr > vl && vb > vt)
				(void)forma_window_add_hit_region(window, vl, vt, vr - vl, vb - vt, false, forma_object_id(&widget->object));
		}
		struct nk_rect visible_h = forma_scrollbar_visible_track(state, FORMA_SCROLL_X);
		if (visible_h.w > 0.0f && visible_h.h > 0.0f) {
			float hl = forma_pixel_snap_edge(visible_h.x, quantum);
			float ht = forma_pixel_snap_edge(visible_h.y, quantum);
			float hr = forma_pixel_snap_edge(visible_h.x + visible_h.w, quantum);
			float hb = forma_pixel_snap_edge(visible_h.y + visible_h.h, quantum);
			if (hr > hl && hb > ht)
				(void)forma_window_add_hit_region(window, hl, ht, hr - hl, hb - ht, false, forma_object_id(&widget->object));
		}
	}

	forma_scrollbar_draw(window, nk, state, px, py);
}
