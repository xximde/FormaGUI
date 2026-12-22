#ifndef FORMA_NUKLEAR_INTERNAL_H
#define FORMA_NUKLEAR_INTERNAL_H

#include <float.h>
#include <limits.h>
#include <math.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "core/widgets/forma_widget_internal.h"

/*
 * Внутренние адаптеры между backend-independent типами FormaGUI
 * и Nuklear primitives.
 *
 * Здесь нет layout state или ownership. Header только переводит уже
 * принятые core-решения в конкретные вызовы Nuklear.
 */

/*
 * Переводит публичный канон FormaColor (RGBA32F linear, R03) в
 * представление Nuklear: nk_color хранит линейный float, поэтому мост
 * — прямая копия каналов без промежуточного sRGB-u8 квантования
 * (encode sRGB выполняет рендер-бэкенд на выводе кадра). Не static
 * inline: определение — platform/nuklear.c.
 */
struct nk_color forma_nuklear_color(FormaColor color);

/* Фон контейнера: прозрачный, если конфигурация фон не задала. */
static inline struct nk_style_item forma_nuklear_background(FormaColor background) {
	return nk_style_item_color(forma_color_is_set(background) ? forma_nuklear_color(background) : nk_rgba(0, 0, 0, 0));
}

/*
 * AL-09: единая политика disabled-визуала — RGB умножается на
 * NK_WIDGET_DISABLED_FACTOR (0.5), alpha сохраняется. Тот же фактор
 * применяет nk_widget_disable_begin в пути button, поэтому все виджеты
 * FormaGUI приглушаются одинаково и не зависят от фона под полупрозрачным
 * элементом.
 */
static inline struct nk_color forma_nuklear_disabled(struct nk_color color, bool disabled) {
	if (!disabled) return color;
	return nk_rgb_factor(color, NK_WIDGET_DISABLED_FACTOR);
}

/*
 * P3 §4: кернинг-прибавка пары (a, b) для baked-шрифта — прибавка к advance
 * первого глифа пары в px при высоте font->height (та же арифметика, что в
 * nk_font_query_font_glyph / nk_font_text_width). 0.0f, если кернинг
 * недоступен (не baked-шрифт, нет GPOS/kern-данных, пара вне таблиц).
 *
 * Реализована в platform/nuklear.c — единственном TU с NK_IMPLEMENTATION:
 * nk_font_text_width и stbtt_* там intern/impl-области.
 */
float forma_nuklear_kern_advance(const struct nk_user_font *font, nk_rune a, nk_rune b);

/*
 * Максимальная виртуальная высота layout space, которую Nuklear ещё может
 * безопасно преобразовать в int: внутренние вычисления Nuklear приводят
 * накопленные высоты к int. Ограничение относится только к extent
 * layout space; размеры children не изменяются.
 */
static inline float forma_nuklear_scroll_extent_limit(const struct nk_context *nk, const struct nk_panel *panel) {
	if (!nk || !panel) return 0.0f;
	double overhead = (double)panel->row.height + (double)nk->style.window.spacing.y;
	/* Leave room for float rounding before Nuklear casts layout extents to int. */
	double limit = (double)INT_MAX - overhead - 4096.0;
	if (!isfinite(limit) || limit <= 0.0) return 0.0f;
	return limit > FLT_MAX ? FLT_MAX : (float)limit;
}

/*
 * Открывает Nuklear group контейнера (Box, FloatLayout) под управлением
 * прокрутки FormaGUI.
 *
 * Прокрутка всегда отключена на стороне Nuklear (NK_WINDOW_NO_SCROLLBAR):
 * offset для STATIC_FREE placement bind'ится напрямую в хранилище
 * контейнера через nk_group_scrolled_offset_begin(); значения ячеек
 * записывает forma_scroll_sync_native() до этого вызова, и только она —
 * логический offset FormaGUI является источником истины. Nuklear сохраняет
 * за собой group lifecycle, clipping, placement, hit-testing и rendering;
 * limits, wheel и keyboard этих групп обрабатывает FormaGUI (этап 2).
 *
 * Стили толкаются точечно вокруг begin(): nk_panel_begin() запекает
 * group_padding в layout->bounds, а удержание push на уровень вложенности
 * исчерпывает 16-слотовый vec2/style_item стек конфигурации.
 *
 * Эффекты контейнера рисуются вызывающей стороной до этого вызова.
 *
 * Возвращает true, если group открыта; при неуспехе (culling) вызывающая
 * сторона обязана вернуть FORMA_SKIP_CHILDREN, чтобы traversal не вызвал
 * leave — баланс begin/end сохраняется.
 */
static inline bool forma_nuklear_group_begin(struct nk_context *nk, const char *name,
	nk_uint *native_offset_x, nk_uint *native_offset_y,
	FormaColor background, float radius, float padding_x, float padding_y) {
	bool padding_pushed = nk_style_push_vec2(nk, &nk->style.window.group_padding, nk_vec2(padding_x, padding_y));

	unsigned floats = 0, items = 0;
	floats += nk_style_push_float(nk, &nk->style.window.group_border, 0.0f);
	floats += nk_style_push_float(nk, &nk->style.window.rounding, radius);
	items += nk_style_push_style_item(nk, &nk->style.window.fixed_background, forma_nuklear_background(background));

	bool opened = nk_group_scrolled_offset_begin(nk, native_offset_x, native_offset_y, name, NK_WINDOW_NO_SCROLLBAR) != 0;

	while (items--) nk_style_pop_style_item(nk);
	while (floats--) nk_style_pop_float(nk);
	if (padding_pushed) nk_style_pop_vec2(nk);
	return opened;
}

/*
 * Закрывает Nuklear group, открытую forma_nuklear_group_begin().
 *
 * group_padding толкается точечно вокруг nk_group_end(): именно там
 * Nuklear читает его (nk_group_scrolled_end). Между begin и end
 * конфигурационные стеки свободны, поэтому глубина вложенности их
 * не расходует.
 */
static inline void forma_nuklear_group_end(struct nk_context *nk, float padding_x, float padding_y, bool *layout_space_open) {
	if (*layout_space_open) {
		nk_layout_space_end(nk);
		*layout_space_open = false;
	}

	bool padding_pushed = nk_style_push_vec2(nk, &nk->style.window.group_padding, nk_vec2(padding_x, padding_y));

	nk_group_end(nk);

	if (padding_pushed) nk_style_pop_vec2(nk);
}

#endif