#ifndef FORMA_NUKLEAR_INTERNAL_H
#define FORMA_NUKLEAR_INTERNAL_H

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "core/widgets/forma_widget_internal.h"
#include "core/scope/forma_scope.h"
#include "rendering/forma_nuklear_clip_bridge_internal.h"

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
 * Geometric clipping (clipping §4.2 п.7): вьюха клип-арены FormaWindow для
 * funnel'а групп. Заголовок не знает FormaWindow (граф включений направлен
 * window -> widget), поэтому окно собирает вьюху из указателей на свои
 * арена-поля в точке вызова.
 */
typedef struct FormaClipFunnelView {
	FormaClipRecord **records; /* &window->clip_records */
	size_t *count;             /* &window->clip_record_count */
	size_t *capacity;          /* &window->clip_record_capacity */
	unsigned int *current_id;  /* &window->clip_current_id */
	uint32_t *open_depth;      /* &window->clip_open_depth */
	bool *arena_fail_reported; /* &window->clip_arena_fail_reported */
} FormaClipFunnelView;

/* Сборка вьюхи из окна без знания FormaWindow в этом заголовке (граф
 * включений направлен window -> widget). */
#define FORMA_CLIP_FUNNEL_VIEW(win) \
	(FormaClipFunnelView){ \
		.records = &(win)->clip_records, \
		.count = &(win)->clip_record_count, \
		.capacity = &(win)->clip_record_capacity, \
		.current_id = &(win)->clip_current_id, \
		.open_depth = &(win)->clip_open_depth, \
		.arena_fail_reported = &(win)->clip_arena_fail_reported}

/* restore_id-маркер «цепи группа не создала»: group_end ничего не пушит
 * (командный поток байт-идентичен пути без clipping). */
#define FORMA_NUKLEAR_GROUP_CLIP_OFF 0xFFFFFFFFu

/*
 * Резервирует слот арены под цепь группы. Слоты внутри кадра не
 * переиспользуются: отказавший (culled) резерв помечается dead. OOM и
 * исчерпание кодируемого слота - отказ цепи (контейнер кадра ведёт себя
 * как без маски, рендер и hit-test согласованно) с одной diag-записью
 * на streak (latch до успеха, как у hit-регионов).
 *
 * Определение - forma_nuklear_clip_funnel.c: diag-запись тянет platform.h,
 * который не может быть в этом заголовке (собственные одноимённые типы
 * виджетов конфликтуют с платформенными в TU без platform.h).
 */
bool forma_nuklear_clip_reserve(const FormaClipFunnelView *view, unsigned int *out_slot);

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
 * Geometric clipping (clip=true, radius>0): фон группы рисуется до возврата
 * nk_panel_begin, поэтому BASE-id цепи ставится в буфер ДО begin (структурная
 * копия panel.buffer = win->buffer приносит его в фон). После успешного
 * begin запись коммитится по bounds панели (прямоугольник закрашенного
 * фона, до снапа) и содержимому ставится CLIP-id; restore_id несёт
 * родительский id - group_end восстанавливает его ПОСЛЕ nk_group_end
 * (скроллбары рисуются внутри group_end и уходят с id группы: полосы
 * остаются под маской контейнера). При culling/OOM слот помечается dead,
 * цепь не создаётся, restore_id = CLIP_OFF.
 *
 * Возвращает true, если group открыта; при неуспехе (culling) вызывающая
 * сторона обязана вернуть FORMA_SKIP_CHILDREN, чтобы traversal не вызвал
 * leave — баланс begin/end сохраняется.
 */
static inline bool forma_nuklear_group_begin(FormaWindow *window, struct nk_context *nk, const char *name,
	nk_uint *native_offset_x, nk_uint *native_offset_y,
	FormaColor background, float radius, float padding_x, float padding_y,
	const FormaClipFunnelView *clip_view, bool clip, unsigned int *restore_id) {
	bool padding_pushed = nk_style_push_vec2(nk, &nk->style.window.group_padding, nk_vec2(padding_x, padding_y));

	unsigned floats = 0, items = 0;
	floats += nk_style_push_float(nk, &nk->style.window.group_border, 0.0f);
	floats += nk_style_push_float(nk, &nk->style.window.rounding, radius);
	items += nk_style_push_style_item(nk, &nk->style.window.fixed_background, forma_nuklear_background(background));

	/* K1: буфер активного скоупа спрашивается у окна, а не у ctx->current;
	 * группа меняет панель носителя, но не его адрес (nk_group_scrolled_*). */
	struct nk_command_buffer *buffer = nk ? forma_scope_canvas(window) : NULL;
	bool chain = clip && clip_view && restore_id && radius > 0.0f && buffer;
	unsigned int slot = 0;
	unsigned int parent_id = 0;
	if (chain) {
		parent_id = buffer->clip_shape_id;
		chain = forma_nuklear_clip_reserve(clip_view, &slot);
	}
	if (chain) {
		nk_push_scissor_clipped(buffer, buffer->clip, forma_clip_encode(slot, FORMA_CLIP_ROLE_BASE));
	}

	bool opened = nk_group_scrolled_offset_begin(nk, native_offset_x, native_offset_y, name, NK_WINDOW_NO_SCROLLBAR) != 0;

	while (items--) nk_style_pop_style_item(nk);
	while (floats--) nk_style_pop_float(nk);
	if (padding_pushed) nk_style_pop_vec2(nk);

	if (chain && !opened) {
		/* Culled: слот остаётся мёртвым (walk читает dead первым), буфер
		 * восстанавливается в родительский id прямо здесь. */
		(*clip_view->records)[slot].dead = 1;
		nk_push_scissor_clipped(buffer, buffer->clip, parent_id);
		return false;
	}
	if (chain && opened) {
		struct nk_panel *panel = forma_scope_layout(window);
		unsigned int clip_id = forma_clip_encode(slot, FORMA_CLIP_ROLE_CLIP);

		/* Запись = рект закрашенного фона. Тело фона группы Nuklear рисует
		 * по слоту (win->bounds fake-окна), но panel->bounds к этому моменту
		 * запёк group_padding только по X (nk_panel_begin инсетит x/w, y/h
		 * не трогает); обратный ход восстанавливает слот байт-в-байт.
		 * Радиус - собственный, до клампа; снап выполняется в обходе цепи. */
		(*clip_view->records)[slot] = (FormaClipRecord){
			.x = panel->bounds.x - padding_x,
			.y = panel->bounds.y,
			.w = panel->bounds.w + 2.0f * padding_x,
			.h = panel->bounds.h,
			.radius = radius,
			.bg_alpha = background.set ? background.a : 0.0f,
			.parent_slot = parent_id ? forma_clip_slot(parent_id) : FORMA_CLIP_SLOT_NONE,
			.dead = 0};
		nk_push_scissor_clipped(buffer, buffer->clip, clip_id);
		*clip_view->current_id = clip_id;
		(*clip_view->open_depth)++;
		*restore_id = parent_id;
	} else if (restore_id) {
		*restore_id = FORMA_NUKLEAR_GROUP_CLIP_OFF;
	}
	return opened;
}

/*
 * Закрывает Nuklear group, открытую forma_nuklear_group_begin().
 *
 * group_padding толкается точечно вокруг nk_group_end(): именно там
 * Nuklear читает его (nk_group_scrolled_end). Между begin и end
 * конфигурационные стеки свободны, поэтому глубина вложенности их
 * не расходует.
 *
 * restore_id - родительский id, полученный от begin (CLIP_OFF, если цепь
 * группа не создала или culled). Восстановление ставится после
 * nk_group_end: панель группы - sub-панель, её id утекает в буфер
 * (nk_panel_is_sub не чистит цепь), а скроллбары рисуются внутри
 * group_end с этим id - под маской собственного контейнера.
 */
static inline void forma_nuklear_group_end(FormaWindow *window, struct nk_context *nk, float padding_x, float padding_y, bool *layout_space_open,
	const FormaClipFunnelView *clip_view, unsigned int restore_id) {
	if (*layout_space_open) {
		nk_layout_space_end(nk);
		*layout_space_open = false;
	}

	bool padding_pushed = nk_style_push_vec2(nk, &nk->style.window.group_padding, nk_vec2(padding_x, padding_y));

	nk_group_end(nk);

	if (padding_pushed) nk_style_pop_vec2(nk);

	struct nk_command_buffer *buffer = nk ? forma_scope_canvas(window) : NULL;
	if (restore_id != FORMA_NUKLEAR_GROUP_CLIP_OFF && buffer) {
		nk_push_scissor_clipped(buffer, buffer->clip, restore_id);
		if (clip_view) {
			*clip_view->current_id = restore_id;
			if (*clip_view->open_depth) (*clip_view->open_depth)--;
		}
	}
}

#endif