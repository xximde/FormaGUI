/* B04: nk_draw_list_add_text выделяет геометрию одним блоком на весь текст
 * (одна аллокация вершин + одна индексов) вместо пары аллокаций на глиф.
 *
 * Эквивалентность: reference draw list воспроизводит прежний по-глифовый
 * путь (decode + font->query + позиции с pixel_round + push_rect_uv на
 * каждый глиф), новый - батчированный nk_draw_list_add_text. Для корпуса
 * (ASCII/кириллица/CJK/эмодзи/invalid UTF-8) x всех срезов длины
 * сравниваются число вершин/индексов/команд и содержимое буферов побайтово
 * (команды - полевым сравнением: у структуры есть незаписанный padding).
 *
 * Дополнительно: pixel_round > 0 (A14), global_alpha < 1, len=0 и текст,
 * начинающийся с invalid-руны (нулевой глиф, но push_image сохраняется).
 *
 * usage: test_nuklear_b04_add_text_batch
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

static const struct nk_draw_vertex_layout_element b04_layout[] = {
	{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, 0 },
	{ NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, 8 },
	{ NK_VERTEX_COLOR, NK_FORMAT_RGBA32, 16 },
	{ NK_VERTEX_LAYOUT_END }
};

typedef struct {
	float pos[2];
	float uv[2];
	nk_uint color;
} b04_vertex;

static struct nk_buffer b04_ref_cmds, b04_ref_vtx, b04_ref_idx;
static struct nk_buffer b04_new_cmds, b04_new_vtx, b04_new_idx;
static struct nk_draw_list b04_ref, b04_new;
static struct nk_convert_config b04_cfg;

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

	font14.config = &test_cfg;
	nk_font_init(&font14, 14.0f, '?', test_glyphs, &test_baked, nk_handle_id(0));
}

static void fixture_reset(void) {
	nk_buffer_clear(&b04_ref_cmds); nk_buffer_clear(&b04_ref_vtx); nk_buffer_clear(&b04_ref_idx);
	nk_buffer_clear(&b04_new_cmds); nk_buffer_clear(&b04_new_vtx); nk_buffer_clear(&b04_new_idx);
	memset(&b04_ref, 0, sizeof(b04_ref));
	memset(&b04_new, 0, sizeof(b04_new));
	nk_draw_list_init(&b04_ref);
	nk_draw_list_init(&b04_new);
	nk_draw_list_setup(&b04_ref, &b04_cfg, &b04_ref_cmds, &b04_ref_vtx, &b04_ref_idx,
		b04_cfg.line_AA, b04_cfg.shape_AA);
	nk_draw_list_setup(&b04_new, &b04_cfg, &b04_new_cmds, &b04_new_vtx, &b04_new_idx,
		b04_cfg.line_AA, b04_cfg.shape_AA);
}

/* Reference: прежний по-глифовый цикл nk_draw_list_add_text (до B04). */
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

	if (!len || !text) return;
	if (!NK_INTERSECT(rect.x, rect.y, rect.w, rect.h,
		list->clip_rect.x, list->clip_rect.y, list->clip_rect.w, list->clip_rect.h)) return;

	nk_draw_list_push_image(list, font->texture);
	x = rect.x;
	glyph_len = nk_utf_decode(text, &unicode, len);
	if (!glyph_len) return;

	/* Q2: альфа линейна (nk_rgba хранит a/255 без гаммы); множитель
	 * применяется в float-домене, encode в вершинном писателе RGBA32 =
	 * (v*255+0.5). Прежнее усечение (nk_byte)(a*alpha) - атавизм
	 * до-Q2 байтового домена: при a=128/255, alpha=0.5 давал 0 вместо 64. */
	fg.a = fg.a * list->config.global_alpha;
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
		nk_draw_list_push_rect_uv(list, nk_vec2(gx, gy), nk_vec2(gx + gw, gy + gh),
			g.uv[0], g.uv[1], fg);
		text_len += glyph_len;
		x += char_width;
		glyph_len = next_glyph_len;
		unicode = next;
	}
}

/* Число глифов, которые add_text нарисует из первых len байт
 * (цикл прерывается на первой invalid-рmunе). */
static int drawn_runes(const char *text, int len) {
	int count = 0;
	int pos = 0;
	nk_rune u;
	int gl = nk_utf_decode(text, &u, len);
	while (pos < len && gl) {
		if (u == NK_UTF_INVALID) break;
		count++;
		pos += gl;
		if (pos >= len) break;
		gl = nk_utf_decode(text + pos, &u, len - pos);
	}
	return count;
}

static int compare_buf(const char *label, const char *what, size_t bytes,
	const void *a, const void *b) {
	if (memcmp(a, b, bytes) != 0) {
		size_t i;
		const unsigned char *pa = a, *pb = b;
		for (i = 0; i < bytes; i++) if (pa[i] != pb[i]) break;
		printf("b04 %s %s: FAIL first differing byte at %zu (%u vs %u)\n",
			label, what, i, (unsigned)pa[i], (unsigned)pb[i]);
		return 1;
	}
	return 0;
}

static int check_case(const char *label, const char *text, int len, struct nk_color fg) {
	int fails = 0;
	unsigned drawn = (unsigned)drawn_runes(text, len);

	fixture_reset();
	reference_add_text(&b04_ref, &font14.handle, nk_rect(3, 4, 800, 600),
		text, len, font14.handle.height, fg);
	nk_draw_list_add_text(&b04_new, &font14.handle, nk_rect(3, 4, 800, 600),
		text, len, font14.handle.height, fg);

	if (b04_ref.vertex_count != b04_new.vertex_count ||
		b04_ref.element_count != b04_new.element_count) {
		printf("b04 %s: FAIL counts ref(v=%u e=%u) new(v=%u e=%u), drawn=%u\n",
			label, b04_ref.vertex_count, b04_ref.element_count,
			b04_new.vertex_count, b04_new.element_count, drawn);
		return 1;
	}
	if (b04_new.vertex_count != drawn * 4 || b04_new.element_count != drawn * 6) {
		printf("b04 %s: FAIL expected drawn=%u -> v=%u e=%u, got v=%u e=%u\n",
			label, drawn, drawn * 4, drawn * 6, b04_new.vertex_count, b04_new.element_count);
		return 1;
	}
	if (b04_ref.cmd_count != b04_new.cmd_count) {
		printf("b04 %s: FAIL commands %u != %u\n", label, b04_ref.cmd_count, b04_new.cmd_count);
		return 1;
	}
	if (b04_new.vertex_count) {
		fails += compare_buf(label, "vertices",
			(size_t)b04_new.vertex_count * sizeof(b04_vertex),
			b04_ref_vtx.memory.ptr, b04_new_vtx.memory.ptr);
	}
	if (b04_new.element_count) {
		fails += compare_buf(label, "elements",
			(size_t)b04_new.element_count * sizeof(nk_draw_index),
			b04_ref_idx.memory.ptr, b04_new_idx.memory.ptr);
	}
	/* команды: полевое сравнение (padding структур не инициализирован) */
	{
		unsigned ci;
		const struct nk_draw_command *ra = nk__draw_list_begin(&b04_ref, &b04_ref_cmds);
		const struct nk_draw_command *na = nk__draw_list_begin(&b04_new, &b04_new_cmds);
		for (ci = 0; ci < b04_ref.cmd_count && ra && na; ci++) {
			if (ra->elem_count != na->elem_count ||
				ra->clip_rect.x != na->clip_rect.x || ra->clip_rect.y != na->clip_rect.y ||
				ra->clip_rect.w != na->clip_rect.w || ra->clip_rect.h != na->clip_rect.h ||
				ra->texture.id != na->texture.id) {
				printf("b04 %s: FAIL command %u fields differ\n", label, ci);
				fails++;
				break;
			}
			ra = nk__draw_list_next(ra, &b04_ref_cmds, &b04_ref);
			na = nk__draw_list_next(na, &b04_new_cmds, &b04_new);
		}
	}
	if (!fails) printf("b04 %s: ok (v=%u e=%u cmds=%u)\n", label, b04_new.vertex_count,
		b04_new.element_count, b04_new.cmd_count);
	return fails;
}

int main(void) {
	int fails = 0;
	size_t li, cut;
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

	memset(&b04_cfg, 0, sizeof(b04_cfg));
	b04_cfg.global_alpha = 1.0f;
	b04_cfg.line_AA = NK_ANTI_ALIASING_OFF;
	b04_cfg.shape_AA = NK_ANTI_ALIASING_OFF;
	b04_cfg.circle_segment_count = 22;
	b04_cfg.arc_segment_count = 22;
	b04_cfg.curve_segment_count = 22;
	b04_cfg.vertex_size = sizeof(b04_vertex);
	b04_cfg.vertex_layout = b04_layout;

	nk_buffer_init_default(&b04_ref_cmds);
	nk_buffer_init_default(&b04_ref_vtx);
	nk_buffer_init_default(&b04_ref_idx);
	nk_buffer_init_default(&b04_new_cmds);
	nk_buffer_init_default(&b04_new_vtx);
	nk_buffer_init_default(&b04_new_idx);
	build_fixture();

	/* 1) базовый корпус: все срезы длины 0..strlen */
	for (li = 0; li < text_count; li++) {
		size_t len = strlen(texts[li]);
		for (cut = 0; cut <= len; cut++) {
			char label[64];
			snprintf(label, sizeof(label), "cut[%zu:%zu]", li, cut);
			fails += check_case(label, texts[li], (int)cut, fg);
			if (fails > 5) break;
		}
		if (fails > 5) break;
	}

	/* 2) pixel_round (A14) */
	if (!fails) {
		b04_cfg.pixel_round = 1.0f;
		for (li = 0; li < text_count; li++) {
			char label[64];
			snprintf(label, sizeof(label), "round1[%zu]", li);
			fails += check_case(label, texts[li], (int)strlen(texts[li]), fg);
		}
		b04_cfg.pixel_round = 0.0f;
	}

	/* 3) global_alpha < 1 и полупрозрачный цвет */
	if (!fails) {
		b04_cfg.global_alpha = 0.5f;
		fails += check_case("alpha", texts[0], (int)strlen(texts[0]),
			nk_rgba(255, 128, 0, 128));
		b04_cfg.global_alpha = 1.0f;
	}

	if (fails) {
		printf("test_nuklear_b04_add_text_batch: FAILED (%d)\n", fails);
		return 10 + fails;
	}
	printf("test_nuklear_b04_add_text_batch: PASS\n");
	return 0;
}
