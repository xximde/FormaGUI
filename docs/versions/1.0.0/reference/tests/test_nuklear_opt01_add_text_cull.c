/* OPT-01: culling невидимых глифов в nk_draw_list_add_text.
 *
 * Контракт: аллокация остаётся верхней границей под весь текст (один блок,
 * B04), но quad пишется только при NK_INTERSECT(glyph quad, clip); хвост
 * возвращается буферам и последней команде. Проверки:
 *   1. clip по умолчанию (null_rect) - побайтовая эквивалентность с прежним
 *      по-глифовым циклом без culling (B04-инвариант не нарушен);
 *   2. тесный clip справа/слева/сверху/снизу - эквивалентность с reference
 *      с per-glyph intersect (вершины, индексы, поля команды);
 *   3. весь текст вне clip при пересекающемся rect - ноль геометрии,
 *      elem_count команды ровно 0, включая два вызова подряд (защита от
 *      underflow на переиспользованной команде);
 *   4. pixel_round > 0 - culling по snapped-позициям;
 *   5. UTF-8 (кириллица/CJK/эмодзи/invalid) при тесном clip;
 *   6. учёт буферов: vertices/elements allocated == written bytes,
 *      needed == allocated (upload-bytes контракт), elem_count % 6 == 0.
 *
 * usage: test_nuklear_opt01_add_text_cull
 * exit: 0 = pass, >0 = число упавших проверок
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <string.h>

static const nk_rune test_ranges[] = {
	0x20, 0x7E,       /* ASCII: 95 */
	0x400, 0x4FF,     /* кириллица: 256 */
	0x4E00, 0x4E1F,   /* 3-байтный срез CJK: 32 */
	0x1F600, 0x1F60F, /* 4-байтный срез эмодзи: 16 */
	0
};
#define TEST_GLYPH_COUNT (95 + 256 + 32 + 16)

static struct nk_font_glyph test_glyphs[TEST_GLYPH_COUNT];
static struct nk_baked_font test_baked;
static struct nk_font_config test_cfg;
static struct nk_font font14;

static const struct nk_draw_vertex_layout_element opt01_layout[] = {
	{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, 0 },
	{ NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, 8 },
	{ NK_VERTEX_COLOR, NK_FORMAT_RGBA32, 16 },
	{ NK_VERTEX_LAYOUT_END }
};

typedef struct {
	float pos[2];
	float uv[2];
	nk_uint color;
} opt01_vertex;

static struct nk_buffer ref_cmds, ref_vtx, ref_idx;
static struct nk_buffer new_cmds, new_vtx, new_idx;
static struct nk_draw_list ref, cur;
static struct nk_convert_config opt01_cfg;

static void build_fixture(void) {
	int i;
	test_baked.height = 14.0f;
	test_baked.ascent = 11.0f;
	test_baked.descent = 3.0f;
	test_baked.glyph_offset = 0;
	test_baked.glyph_count = TEST_GLYPH_COUNT;
	test_baked.ranges = test_ranges;

	test_cfg.range = test_ranges;
	test_cfg.n = &test_cfg;
	test_cfg.p = &test_cfg;

	for (i = 0; i < TEST_GLYPH_COUNT; i++) {
		memset(&test_glyphs[i], 0, sizeof(test_glyphs[i]));
		test_glyphs[i].xadvance = 2.0f + (float)(i % 9) * 1.75f;
		test_glyphs[i].x0 = (float)(i % 7) * 0.5f;
		test_glyphs[i].y0 = (float)(i % 5) * 0.25f;
		test_glyphs[i].x1 = test_glyphs[i].x0 + 4.0f + (float)(i % 6);
		test_glyphs[i].y1 = test_glyphs[i].y0 + 8.0f + (float)(i % 4);
		test_glyphs[i].u0 = 0.01f * (float)(i % 37);
		test_glyphs[i].v0 = 0.02f * (float)(i % 23);
		test_glyphs[i].u1 = test_glyphs[i].u0 + 0.031f;
		test_glyphs[i].v1 = test_glyphs[i].v0 + 0.047f;
	}
	/* вырожденный глиф: нулевая ширина (отсутствующий в атласе символ);
	 * решение intersects/не intersects должно совпадать с reference (один и
	 * тот же макрос NK_INTERSECT) */
	test_glyphs[10].x1 = test_glyphs[10].x0;
	test_glyphs[10].y1 = test_glyphs[10].y0;

	font14.config = &test_cfg;
	nk_font_init(&font14, 14.0f, '?', test_glyphs, &test_baked, nk_handle_id(0));
}

static void fixture_reset(struct nk_draw_list *list, struct nk_buffer *cmds,
	struct nk_buffer *vtx, struct nk_buffer *idx) {
	nk_buffer_clear(cmds); nk_buffer_clear(vtx); nk_buffer_clear(idx);
	memset(list, 0, sizeof(*list));
	nk_draw_list_init(list);
	nk_draw_list_setup(list, &opt01_cfg, cmds, vtx, idx,
		opt01_cfg.line_AA, opt01_cfg.shape_AA);
}

/* Reference: прежний по-глифовый цикл + per-glyph culling по clip.
 * Совпадает с новым кодом по решению пересечения (тот же NK_INTERSECT и
 * тот же pixel_round snap) и по содержимому quads (b04 доказал эквивалент
 * push_rect_uv и батч-записи). */
static void reference_add_text(struct nk_draw_list *list, const struct nk_user_font *font,
	struct nk_rect rect, const char *text, int len, float font_height, struct nk_color fg)
{
	float x = 0;
	int text_len = 0;
	nk_rune unicode = 0;
	nk_rune next = 0;
	int glyph_len = 0;
	int next_glyph_len = 0;
	struct nk_user_font_glyph g;
	const struct nk_rect clip = list->clip_rect;

	if (!len || !text) return;
	if (!NK_INTERSECT(rect.x, rect.y, rect.w, rect.h,
		clip.x, clip.y, clip.w, clip.h)) return;

	nk_draw_list_push_image(list, font->texture);
	x = rect.x;
	glyph_len = nk_utf_decode(text, &unicode, len);
	if (!glyph_len) return;

	fg.a = (nk_byte)((float)fg.a * list->config.global_alpha);
	while (text_len < len && glyph_len) {
		float gx, gy, gh, gw;
		float char_width = 0;
		if (unicode == NK_UTF_INVALID) break;
		if (text_len + glyph_len >= len) {
			next_glyph_len = 0;
			next = NK_UTF_INVALID;
		} else {
			next_glyph_len = nk_utf_decode(text + text_len + glyph_len, &next,
				(int)len - text_len - glyph_len);
		}
		font->query(font->userdata, font_height, &g, unicode,
					(next == NK_UTF_INVALID) ? '\0' : next);
		gx = x + g.offset.x;
		gy = rect.y + g.offset.y;
		gw = g.width; gh = g.height;
		char_width = g.xadvance;
		if (list->config.pixel_round > 0.0f) {
			const float q = list->config.pixel_round;
			gx = nk_roundf(gx / q) * q;
			gy = nk_roundf(gy / q) * q;
		}
		if (NK_INTERSECT(gx, gy, gw, gh, clip.x, clip.y, clip.w, clip.h))
			nk_draw_list_push_rect_uv(list, nk_vec2(gx, gy), nk_vec2(gx + gw, gy + gh),
				g.uv[0], g.uv[1], fg);
		text_len += glyph_len;
		x += char_width;
		glyph_len = next_glyph_len;
		unicode = next;
	}
}

static int compare_buf(const char *label, const char *what, size_t bytes,
	const void *a, const void *b) {
	if (memcmp(a, b, bytes) != 0) {
		size_t i;
		const unsigned char *pa = a, *pb = b;
		for (i = 0; i < bytes; i++) if (pa[i] != pb[i]) break;
		printf("opt01 %s %s: FAIL first differing byte at %zu (%u vs %u)\n",
			label, what, i, (unsigned)pa[i], (unsigned)pb[i]);
		return 1;
	}
	return 0;
}

/* Полная проверка одного случая: reference vs текущая реализация. */
static int check_case(const char *label, struct nk_rect rect, const char *text, int len,
	struct nk_color fg) {
	int fails = 0;
	unsigned ci;
	const struct nk_draw_command *ra, *na;

	fixture_reset(&ref, &ref_cmds, &ref_vtx, &ref_idx);
	fixture_reset(&cur, &new_cmds, &new_vtx, &new_idx);

	reference_add_text(&ref, &font14.handle, rect, text, len, font14.handle.height, fg);
	nk_draw_list_add_text(&cur, &font14.handle, rect, text, len, font14.handle.height, fg);

	if (ref.vertex_count != cur.vertex_count ||
		ref.element_count != cur.element_count) {
		printf("opt01 %s: FAIL counts ref(v=%u e=%u) new(v=%u e=%u)\n",
			label, ref.vertex_count, ref.element_count, cur.vertex_count, cur.element_count);
		return 1;
	}
	if (ref.cmd_count != cur.cmd_count) {
		printf("opt01 %s: FAIL cmd_count %u != %u\n", label, ref.cmd_count, cur.cmd_count);
		return 1;
	}
	if (cur.vertex_count) {
		fails += compare_buf(label, "vertices",
			(size_t)cur.vertex_count * sizeof(opt01_vertex),
			ref_vtx.memory.ptr, new_vtx.memory.ptr);
		fails += compare_buf(label, "elements",
			(size_t)cur.element_count * sizeof(nk_draw_index),
			ref_idx.memory.ptr, new_idx.memory.ptr);
	}
	/* команды: полевое сравнение (padding структур не инициализирован) */
	ra = nk__draw_list_begin(&ref, &ref_cmds);
	na = nk__draw_list_begin(&cur, &new_cmds);
	for (ci = 0; ci < ref.cmd_count && ra && na; ci++) {
		if (ra->elem_count != na->elem_count ||
			ra->clip_rect.x != na->clip_rect.x || ra->clip_rect.y != na->clip_rect.y ||
			ra->clip_rect.w != na->clip_rect.w || ra->clip_rect.h != na->clip_rect.h ||
			ra->texture.id != na->texture.id) {
			printf("opt01 %s: FAIL command %u fields differ (elem %u vs %u)\n",
				label, ci, ra->elem_count, na->elem_count);
			fails++;
			break;
		}
		ra = nk__draw_list_next(ra, &ref_cmds, &ref);
		na = nk__draw_list_next(na, &new_cmds, &cur);
	}
	if (!fails) printf("opt01 %s: ok (v=%u e=%u cmds=%u)\n", label,
		cur.vertex_count, cur.element_count, cur.cmd_count);
	return fails;
}

/* Учёт буферов и согласованность счётчиков после culling (тесный clip). */
static int check_accounting(const char *label, const char *text,
	int len, unsigned expect_v, unsigned expect_e) {
	int fails = 0;
	unsigned cmd_e;
	const struct nk_draw_command *c;

	fixture_reset(&cur, &new_cmds, &new_vtx, &new_idx);
	cur.clip_rect = nk_rect(3, 4, 40, 600);
	nk_draw_list_add_text(&cur, &font14.handle, nk_rect(3, 4, 800, 600), text, len,
		font14.handle.height, nk_rgba(255, 255, 255, 255));

	if (cur.vertex_count != expect_v || cur.element_count != expect_e) {
		printf("opt01 %s: FAIL accounting v=%u/%u e=%u/%u\n", label,
			cur.vertex_count, expect_v, cur.element_count, expect_e);
		return 1;
	}
	if (cur.vertices->allocated != (nk_size)cur.vertex_count * opt01_cfg.vertex_size ||
		cur.vertices->needed != cur.vertices->allocated) {
		printf("opt01 %s: FAIL vertex buffer alloc=%zu need=%zu expected=%zu\n", label,
			(size_t)cur.vertices->allocated, (size_t)cur.vertices->needed,
			(nk_size)cur.vertex_count * opt01_cfg.vertex_size);
		fails++;
	}
	if (cur.elements->allocated != (nk_size)cur.element_count * sizeof(nk_draw_index) ||
		cur.elements->needed != cur.elements->allocated) {
		printf("opt01 %s: FAIL element buffer alloc=%zu need=%zu expected=%zu\n", label,
			(size_t)cur.elements->allocated, (size_t)cur.elements->needed,
			(nk_size)cur.element_count * sizeof(nk_draw_index));
		fails++;
	}
	for (c = nk__draw_list_begin(&cur, &new_cmds); c;
		 c = nk__draw_list_next(c, &new_cmds, &cur)) {
		cmd_e = c->elem_count;
		if (cmd_e % 6 != 0) {
			printf("opt01 %s: FAIL command elem_count %u not multiple of 6\n", label, cmd_e);
			fails++;
		}
	}
	if (!fails) printf("opt01 %s: accounting ok (v=%u e=%u)\n", label,
		cur.vertex_count, cur.element_count);
	return fails;
}

int main(void) {
	int fails = 0;
	static const char *texts[] = {
		"Hello, World! 123",
		"\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82, \xD0\xBC\xD0\xB8\xD1\x80", /* Привет, мир */
		"\xE4\xB8\x80\xE4\xBA\x8C\xE4\xB8\x89\xE4\xB8\x89\xE4\xBA\x8C\xE4\xB8\x80",   /* CJK */
		"\xF0\x9F\x98\x80\xF0\x9F\x98\x81\xF0\x9F\x98\x82",                            /* эмодзи */
		"a\xFF\xFE" "b",                                                                /* invalid в начале/середине */
		"ok\xC3\x28mix",                                                                /* обрубленная 2-байтная */
		"tail4\xF0\x9F\x98",                                                            /* обрубленная 4-байтная */
		"\xFF\xFF\xFF",                                                                 /* только invalid */
		"x"
	};
	const size_t text_count = sizeof(texts) / sizeof(texts[0]);
	struct nk_color fg = nk_rgba(255, 255, 255, 255);

	memset(&opt01_cfg, 0, sizeof(opt01_cfg));
	opt01_cfg.global_alpha = 1.0f;
	opt01_cfg.line_AA = NK_ANTI_ALIASING_OFF;
	opt01_cfg.shape_AA = NK_ANTI_ALIASING_OFF;
	opt01_cfg.circle_segment_count = 22;
	opt01_cfg.arc_segment_count = 22;
	opt01_cfg.curve_segment_count = 22;
	opt01_cfg.vertex_size = sizeof(opt01_vertex);
	opt01_cfg.vertex_layout = opt01_layout;

	nk_buffer_init_default(&ref_cmds);
	nk_buffer_init_default(&ref_vtx);
	nk_buffer_init_default(&ref_idx);
	nk_buffer_init_default(&new_cmds);
	nk_buffer_init_default(&new_vtx);
	nk_buffer_init_default(&new_idx);
	build_fixture();

	/* 1) clip по умолчанию (null_rect после setup) - B04-инвариант:
	 * каждый глиф виден, содержимое совпадает с прежним циклом */
	if (!fails) {
		size_t li;
		for (li = 0; li < text_count; li++) {
			char label[64];
			snprintf(label, sizeof(label), "noclip[%zu]", li);
			fails += check_case(label, nk_rect(3, 4, 800, 600), texts[li],
				(int)strlen(texts[li]), fg);
			if (fails > 5) break;
		}
	}

	/* 2) тесный clip: правый край режет середину текста, левый - начало,
	 * верхний/нижний - строки целиком */
	if (!fails) {
		struct nk_rect clips[4];
		unsigned k;
		clips[0] = nk_rect(3, 4, 40, 600);   /* правый край через ~15 глифов */
		clips[1] = nk_rect(30, 4, 800, 600); /* левый край внутри первых глифов */
		clips[2] = nk_rect(3, 4, 800, 6);    /* верхний - глифы уходят вниз из clip */
		clips[3] = nk_rect(3, 12, 800, 600); /* нижний - глифы выше clip */
		for (k = 0; k < 4; k++) {
			char label[64];
			int f2 = 0;
			snprintf(label, sizeof(label), "clip%u", k);
			fixture_reset(&ref, &ref_cmds, &ref_vtx, &ref_idx);
			fixture_reset(&cur, &new_cmds, &new_vtx, &new_idx);
			ref.clip_rect = clips[k];
			cur.clip_rect = clips[k];
			reference_add_text(&ref, &font14.handle, nk_rect(3, 4, 800, 600),
				texts[0], (int)strlen(texts[0]), font14.handle.height, fg);
			nk_draw_list_add_text(&cur, &font14.handle, nk_rect(3, 4, 800, 600),
				texts[0], (int)strlen(texts[0]), font14.handle.height, fg);
			if (ref.vertex_count != cur.vertex_count ||
				ref.element_count != cur.element_count ||
				ref.cmd_count != cur.cmd_count) {
				printf("opt01 %s-tight: FAIL counts ref(v=%u e=%u c=%u) new(v=%u e=%u c=%u)\n",
					label, ref.vertex_count, ref.element_count, ref.cmd_count,
					cur.vertex_count, cur.element_count, cur.cmd_count);
				f2 = 1;
			} else if (cur.vertex_count &&
				(compare_buf(label, "tight vertices",
					(size_t)cur.vertex_count * sizeof(opt01_vertex),
					ref_vtx.memory.ptr, new_vtx.memory.ptr) ||
				 compare_buf(label, "tight elements",
					(size_t)cur.element_count * sizeof(nk_draw_index),
					ref_idx.memory.ptr, new_idx.memory.ptr))) {
				f2 = 1;
			}
			if (!f2) printf("opt01 %s-tight: ok (v=%u e=%u)\n", label,
				cur.vertex_count, cur.element_count);
			fails += f2;
			if (fails > 5) break;
		}
	}

	/* 3) весь текст вне clip при пересекающемся rect: глифы выше/ниже clip,
	 * rect пересекает его нижнюю/верхнюю кромку; два вызова подряд с одним
	 * texture - защита от underflow elem_count переиспользованной команды */
	if (!fails) {
		unsigned expect;
		/* глифы fixture: y0 <= 1.0, высота <= 12, offset.y = y0;
		 * rect высотой 14 на y=-13: quad глифов [y0-13, y0-13+h] при clip.y=0
		 * заканчивается <= 0 - весь текст выше clip */
		fixture_reset(&cur, &new_cmds, &new_vtx, &new_idx);
		/* clip задаётся перед каждым вызовом: push_command при создании
		 * команды перезаписывает list->clip_rect (протокол draw list, как
		 * nk_draw_list_add_scissor в convert), поэтому между вызовами он
		 * не сохраняется */
		cur.clip_rect = nk_rect(0, 0, 800, 600);
		nk_draw_list_add_text(&cur, &font14.handle, nk_rect(3, -13, 800, 14),
			texts[0], (int)strlen(texts[0]), font14.handle.height, fg);
		expect = cur.vertex_count;
		cur.clip_rect = nk_rect(0, 0, 800, 600);
		nk_draw_list_add_text(&cur, &font14.handle, nk_rect(3, -13, 800, 14),
			texts[0], (int)strlen(texts[0]), font14.handle.height, fg);
		if (expect != 0 || cur.vertex_count != 0 || cur.element_count != 0) {
			printf("opt01 all-out: FAIL v=%u e=%u (expected 0)\n",
				expect, cur.element_count);
			fails++;
		} else {
			const struct nk_draw_command *c = nk__draw_list_begin(&cur, &new_cmds);
			if (c && c->elem_count != 0) {
				printf("opt01 all-out: FAIL command elem_count %u (expected 0)\n", c->elem_count);
				fails++;
			} else printf("opt01 all-out: ok (v=0 e=0, no underflow)\n");
		}
	}

	/* 4) pixel_round: culling по snapped-позициям (дробный rect.x) */
	if (!fails) {
		int f2 = 0;
		opt01_cfg.pixel_round = 1.0f;
		fixture_reset(&ref, &ref_cmds, &ref_vtx, &ref_idx);
		fixture_reset(&cur, &new_cmds, &new_vtx, &new_idx);
		ref.clip_rect = nk_rect(30.5f, 4, 60, 600);
		cur.clip_rect = nk_rect(30.5f, 4, 60, 600);
		reference_add_text(&ref, &font14.handle, nk_rect(3.25f, 4.5f, 800, 600),
			texts[1], (int)strlen(texts[1]), font14.handle.height, fg);
		nk_draw_list_add_text(&cur, &font14.handle, nk_rect(3.25f, 4.5f, 800, 600),
			texts[1], (int)strlen(texts[1]), font14.handle.height, fg);
		if (ref.vertex_count != cur.vertex_count ||
			ref.element_count != cur.element_count ||
			(cur.vertex_count && (compare_buf("round", "vertices",
				(size_t)cur.vertex_count * sizeof(opt01_vertex),
				ref_vtx.memory.ptr, new_vtx.memory.ptr) ||
			 compare_buf("round", "elements",
				(size_t)cur.element_count * sizeof(nk_draw_index),
				ref_idx.memory.ptr, new_idx.memory.ptr)))) f2 = 1;
		if (!f2) printf("opt01 round: ok (v=%u e=%u)\n", cur.vertex_count, cur.element_count);
		fails += f2;
		opt01_cfg.pixel_round = 0.0f;
	}

	/* 5) учёт буферов: хвост возвращён, needed == allocated, elem_count % 6 */
	if (!fails) {
		size_t li;
		for (li = 0; li < text_count; li++) {
			char label[64];
			unsigned visible, expect_v, expect_e;
			snprintf(label, sizeof(label), "accounting[%zu]", li);
			/* ожидание: reference-прогон с тем же тесным clip */
			fixture_reset(&ref, &ref_cmds, &ref_vtx, &ref_idx);
			ref.clip_rect = nk_rect(3, 4, 40, 600);
			reference_add_text(&ref, &font14.handle, nk_rect(3, 4, 800, 600),
				texts[li], (int)strlen(texts[li]), font14.handle.height, fg);
			visible = ref.vertex_count / 4;
			expect_v = visible * 4;
			expect_e = visible * 6;
			fails += check_accounting(label, texts[li],
				(int)strlen(texts[li]), expect_v, expect_e);
			if (fails > 5) break;
		}
	}

	/* 6) len=0 и NULL-text: no-op без записи */
	if (!fails) {
		fixture_reset(&cur, &new_cmds, &new_vtx, &new_idx);
		nk_draw_list_add_text(&cur, &font14.handle, nk_rect(3, 4, 800, 600),
			texts[0], 0, font14.handle.height, fg);
		nk_draw_list_add_text(&cur, &font14.handle, nk_rect(3, 4, 800, 600),
			NULL, 5, font14.handle.height, fg);
		if (cur.vertex_count || cur.element_count || cur.cmd_count) {
			printf("opt01 noop: FAIL v=%u e=%u c=%u (expected 0)\n",
				cur.vertex_count, cur.element_count, cur.cmd_count);
			fails++;
		} else printf("opt01 noop: ok\n");
	}

	if (fails) {
		printf("test_nuklear_opt01_add_text_cull: FAILED (%d)\n", fails);
		return 10 + fails;
	}
	printf("test_nuklear_opt01_add_text_cull: PASS\n");
	return 0;
}
