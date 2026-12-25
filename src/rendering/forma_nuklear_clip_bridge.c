#include <math.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "rendering/forma_nuklear_clip_bridge_internal.h"

/*
 * Обход цепи geometric clipping. Реализация одна (см. заголовок): GPU-резолвер
 * и оба hit-test'а вызывают именно её, поэтому рассогласование невозможно по
 * самой конструкции.
 */

static float forma_clip_quantum(const struct nk_draw_list *list) {
	float q = list ? fabsf(list->config.pixel_round) : 0.0f;
	/* Вырожденный кадр (нулевая или нечисловая сетка): снап вырождается в
	 * тождество, раздутие правила отбрасывания — 1 логический px. */
	if (!(q > 0.0f) || !isfinite(q)) return 1.0f;
	return q;
}

/*
 * Снап слоя = снап граней + кламп радиуса половиной меньшей снапнутой стороны
 * — ровно то, что делает nk_draw_list_fill_shape для самого контейнера. Иной
 * путь дал бы маску, отличную от нарисованной формы, и роль BASE (её coverage
 * заменяется площадью цепи) перестала бы быть корректной.
 */
static FormaClipLayer forma_clip_layer_snap(const FormaClipRecord *rec, const struct nk_draw_list *list) {
	FormaClipLayer layer;
	struct nk_rect rect;

	layer.radius = rec->radius;
	rect = nk_rect(rec->x, rec->y, rec->w, rec->h);
	nk_draw_list_snap_clip_layer(list, &rect, &layer.radius);
	layer.x = rect.x;
	layer.y = rect.y;
	layer.w = rect.w;
	layer.h = rect.h;
	return layer;
}

/* Точка внутри rounded-области слоя; выражение совпадает со sd_round_box из
 * GLSL-чанка бэкенда, поэтому граница тестируется той же формой. */
static bool forma_clip_layer_contains(const FormaClipLayer *layer, float x, float y) {
	float qx = fabsf(x - (layer->x + layer->w * 0.5f)) - layer->w * 0.5f + layer->radius;
	float qy = fabsf(y - (layer->y + layer->h * 0.5f)) - layer->h * 0.5f + layer->radius;
	float ox = qx > 0.0f ? qx : 0.0f;
	float oy = qy > 0.0f ? qy : 0.0f;
	float mx = qx > qy ? qx : qy;
	return (mx < 0.0f ? mx : 0.0f) + sqrtf(ox * ox + oy * oy) - layer->radius <= 0.0f;
}

/*
 * Слой избытивен, если его rounded-область накрывает AABB внутреннего
 * выжившего слоя, раздутый на половину физического пикселя: внутри этого
 * конверта он никогда не связывает пересечение — ни по coverage, ни по
 * точечному тесту. Раздутие выражено квантом снапа (0.5 * q логических px),
 * а не «0.5 px»: в логических единицах это был бы целый физический пиксель
 * при 200% DPI, и маска терялась бы зря.
 *
 * Rounded-область выпукла, поэтому тест четырьмя углами точен, а не
 * консервативен; над раздутым конвертом избыточность точна и для площади
 * (шейдер), и для точки (hit-test).
 */
static bool forma_clip_layer_redundant(const FormaClipLayer *outer, const FormaClipLayer *inner, float margin) {
	float x0 = inner->x - margin, y0 = inner->y - margin;
	float x1 = inner->x + inner->w + margin, y1 = inner->y + inner->h + margin;
	return forma_clip_layer_contains(outer, x0, y0) && forma_clip_layer_contains(outer, x1, y0) &&
		forma_clip_layer_contains(outer, x0, y1) && forma_clip_layer_contains(outer, x1, y1);
}

/* Геометрически совпадающие снапнутые слои (оба уже на сетке кванта). */
static bool forma_clip_layer_same(const FormaClipLayer *a, const FormaClipLayer *b) {
	return a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h &&
		a->radius == b->radius;
}

/*
 * Обход inner -> outer с отбрасыванием избыточных слоёв. floor_slot — «этаж»:
 * слой floor_slot и выше не обрабатываются (FORMA_CLIP_SLOT_NONE — обход до
 * корня). layers != NULL — выжившие слои пишутся в порядке inner -> outer
 * (запись с компакцией на месте, innermost всегда на индексе 0 и не
 * отбрасывается никогда — это сама маска). Возвращает число выживших и альфу
 * фона ближайшего к содержимому предка с фоном.
 */
static int forma_clip_collect(const FormaClipRecord *records, size_t record_count,
	unsigned int slot, unsigned int floor_slot, const struct nk_draw_list *list,
	FormaClipLayer *layers, float *out_bg_alpha) {
	FormaClipLayer self;
	FormaClipLayer floor_layer;
	unsigned int cur = slot;
	int kept = 0;
	int have_floor = 0;
	float margin = 0.5f * forma_clip_quantum(list);

	/* Слой этажа нужен ещё до обхода: геометрически совпадающие с ним узлы
	 * цепи (собственный content-клип группы) изолированная композиция
	 * применяет на композите — дублирование в буфере давало бы m*m на
	 * AA-полосе и просачивание фона квадрата через (1-m). */
	if (floor_slot != FORMA_CLIP_SLOT_NONE && floor_slot < record_count &&
		!records[floor_slot].dead) {
		floor_layer = forma_clip_layer_snap(&records[floor_slot], list);
		have_floor = 1;
	}

	for (;;) {
		if (cur == floor_slot) break;
		FormaClipLayer layer = forma_clip_layer_snap(&records[cur], list);
		if (have_floor && forma_clip_layer_same(&layer, &floor_layer)) goto next;
		if (kept == 0) {
			self = layer;
			if (out_bg_alpha) *out_bg_alpha = records[cur].bg_alpha > 0.0f ? records[cur].bg_alpha : 0.0f;
		} else {
			if (*out_bg_alpha == 0.0f && records[cur].bg_alpha > 0.0f)
				*out_bg_alpha = records[cur].bg_alpha;
			if (forma_clip_layer_redundant(&layer, &self, margin)) goto next;
		}
		if (layers) layers[kept] = layer;
		kept++;
next:
		/* Арена дополняется в порядке регистрации, предок регистрируется
		 * раньше, значит parent_slot строго меньше индекса слота: обход
		 * конечен сам по себе; условия ниже — страховка от испорченной
		 * записи и корневого маркера, не цикл-гард. */
		if (records[cur].parent_slot >= cur || (size_t)records[cur].parent_slot >= record_count) break;
		cur = records[cur].parent_slot;
	}
	return kept;
}

bool forma_clip_chain_walk(const FormaClipRecord *records, size_t record_count,
	unsigned int clip_shape_id, const struct nk_draw_list *list,
	FormaClipLayer *out_layers, FormaClipChain *out) {
	return forma_clip_chain_walk_scoped(records, record_count, clip_shape_id,
		FORMA_CLIP_SLOT_NONE, list, out_layers, out);
}

bool forma_clip_chain_walk_scoped(const FormaClipRecord *records, size_t record_count,
	unsigned int clip_shape_id, unsigned int floor_slot,
	const struct nk_draw_list *list,
	FormaClipLayer *out_layers, FormaClipChain *out) {
	unsigned int slot;
	float bg = 0.0f;
	int kept;

	if (!out) return false;
	out->count = 0;
	out->role = FORMA_CLIP_ROLE_NONE;
	out->bg_alpha = 1.0f;

	if (!records || !record_count || !clip_shape_id) return false;
	slot = forma_clip_slot(clip_shape_id);
	if (slot == 0u || (size_t)slot >= record_count || records[slot].dead) return false;

	/* Изолированная композиция: точка резолва стоит на собственном
	 * BASE-контейнере этажа — фон в промежуточном буфере квадратный, маска
	 * к нему не применяется (её применяет композит). */
	if (slot == floor_slot && forma_clip_role(clip_shape_id) == FORMA_CLIP_ROLE_BASE) {
		out->count = 0;
		out->role = FORMA_CLIP_ROLE_BASE_SQUARE;
		out->bg_alpha = records[slot].bg_alpha > 0.0f ? records[slot].bg_alpha : 0.0f;
		return true;
	}

	kept = forma_clip_collect(records, record_count, slot, floor_slot, list, out_layers, &bg);

	/* Роль: собственный фон контейнера — BASE (шейдер заменяет coverage
	 * примитива площадью цепи); содержимое — CLIP, если в цепи есть фон
	 * (нужна нормализация), иначе NONE (clip-only группа). */
	if (forma_clip_role(clip_shape_id) == FORMA_CLIP_ROLE_BASE) {
		out->role = FORMA_CLIP_ROLE_BASE;
	} else {
		out->role = bg > 0.0f ? FORMA_CLIP_ROLE_CLIP : FORMA_CLIP_ROLE_NONE;
	}
	out->bg_alpha = bg > 0.0f ? bg : 1.0f;

	/* Контракт clip_resolve — порядок внешний -> внутренний. */
	if (out_layers) {
		int i;
		for (i = 0; i < kept / 2; i++) {
			FormaClipLayer tmp = out_layers[i];
			out_layers[i] = out_layers[kept - 1 - i];
			out_layers[kept - 1 - i] = tmp;
		}
	}
	out->count = (size_t)kept;
	return kept > 0;
}

bool forma_clip_chain_hit(const FormaClipRecord *records, size_t record_count,
	unsigned int clip_shape_id, const struct nk_draw_list *list, float x, float y) {
	FormaClipLayer self;
	unsigned int cur;
	int kept = 0;
	float margin;

	if (!records || !record_count || !clip_shape_id) return true;
	if (!isfinite(x) || !isfinite(y)) return false;
	cur = forma_clip_slot(clip_shape_id);
	if (cur == 0u || (size_t)cur >= record_count || records[cur].dead) return true;
	margin = 0.5f * forma_clip_quantum(list);

	for (;;) {
		FormaClipLayer layer = forma_clip_layer_snap(&records[cur], list);
		if (kept == 0) {
			self = layer;
			/* Самый внутренний слой — сама маска: точка вне него — вне цепи. */
			if (!forma_clip_layer_contains(&self, x, y)) return false;
		} else if (!forma_clip_layer_redundant(&layer, &self, margin) &&
			!forma_clip_layer_contains(&layer, x, y)) {
			return false;
		}
		kept++;
		if (records[cur].parent_slot >= cur || (size_t)records[cur].parent_slot >= record_count) break;
		cur = records[cur].parent_slot;
	}
	return true;
}
