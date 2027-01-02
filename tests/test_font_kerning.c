/* P3 §4: интеграция GPOS pair-кернинга через полный стек FormaGUI.
 *
 * Проверки:
 *  1. forma_font_load(atom.ttf) населяет nk_font->stb/kern_scale; юниты
 *     пары ('A','V') == -150; measure == draw-композиция побитово.
 *  2. forma_font_set_size пересобирает atlas и ОБНОВЛЯЕТ kern_scale:
 *     kern px масштабируется линейно (~24/13); кернинг жив после rebuild
 *     (риск: устаревший kern_scale прежнего поколения).
 *  3. forma_text_ellipsize кернинг-осведомлён: prefix+'…' помещается в
 *     available (допуск 1e-3 px — разница ассоциативности сложения между
 *     candidate и measure, не путевая); на границе ровно width(text)
 *     возвращает false.
 *  4. Control-шрифты через тот же стек: sharetech.otf/cascadia.ttf
 *     (GPOS без PairPos) и text.ttf (GPOS c 5 Extension lookup'ами,
 *     обёртки не-кернинг) — нулевой кернинг без мусора, ellipsize жив.
 *  5. '\n' не является next для query-кернинга на уровне user-font.
 *
 * usage: test_font_kerning
 * exit: 0 = pass, >0 = код упавшей проверки
 */
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <forma/forma.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "platform/platform.h"
#include "core/resources/forma_font_internal.h"
#include "core/widgets/forma_text_internal.h"

/* секция stb_truetype в nuklear.h живёт в NK_IMPLEMENTATION-области: в
 * не-impl TU виден только forward-decl типа (nuklear.h:2645), прототип
 * функции дублируем — определение приедет из FormaGUIStatic (nuklear.c) */
extern int stbtt_GetCodepointKernAdvance(const struct stbtt_fontinfo *info, int ch1, int ch2);

#define CHECK(cond) do { if (!(cond)) { \
	printf("font_kerning: FAIL %s (line %d)\n", #cond, __LINE__); \
	return 1; \
} } while (0)

/* draw-композиция бэкенда: query(cp, next) руна за руной */
static float draw_compose(const struct nk_user_font *u, const char *s, int len) {
	float total = 0.0f;
	int pos = 0;
	while (pos < len) {
		nk_rune cp = 0;
		int gl = nk_utf_decode(s + pos, &cp, len - pos);
		int np;
		nk_rune next = NK_UTF_INVALID;
		struct nk_user_font_glyph g;
		if (gl <= 0 || cp == NK_UTF_INVALID) break;
		np = pos + gl;
		if (np < len) {
			int nl = nk_utf_decode(s + np, &next, len - np);
			if (nl <= 0 || next == NK_UTF_INVALID) next = NK_UTF_INVALID;
		}
		u->query(u->userdata, u->height, &g, cp, next);
		total += g.xadvance;
		pos = np;
	}
	return total;
}

static float font_width(const struct nk_user_font *u, const char *s) {
	return u->width(u->userdata, u->height, s, (int)strlen(s));
}

static FormaWindow *window_with_font(const char *path, float size, FormaFont **out) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("font_kerning"), .width = 400, .height = 300
	));
	FormaFont *font;
	if (!window) return NULL;
	font = forma_font_load(window, path, size);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	*out = font;
	return window;
}

static const struct nk_user_font *font_user(const FormaFont *font) {
	const struct nk_font *nf = forma_platform_font_nuklear(font->platform);
	return nf ? &nf->handle : NULL;
}

/* 1+2: bake-интеграция и refresh kern_scale при set_size */
static int test_atom_load_and_resize(void) {
	FormaFont *font = NULL;
	FormaWindow *window = window_with_font("fonts/atom.ttf", 13.0f, &font);
	const struct nk_font *nf;
	const struct nk_user_font *u;
	float kp13, kp24;
	float w_av, w_a, w_v;

	CHECK(window != NULL);
	nf = forma_platform_font_nuklear(font->platform);
	CHECK(nf != NULL && nf->stb != NULL);
	CHECK(nf->kern_scale > 0.0f);
	CHECK(stbtt_GetCodepointKernAdvance(nf->stb, 'A', 'V') == -150);
	CHECK(stbtt_GetCodepointKernAdvance(nf->stb, 'L', 'T') == -200);
	u = &nf->handle;
	w_av = font_width(u, "AV");
	w_a = font_width(u, "A");
	w_v = font_width(u, "V");
	CHECK(w_av < w_a + w_v);
	CHECK(w_av == draw_compose(u, "AV", 2));
	CHECK(font_width(u, "AVLT WAY TODAY") == draw_compose(u, "AVLT WAY TODAY", 14));

	kp13 = -150.0f * nf->kern_scale * (u->height / nf->info.height);
	CHECK(kp13 < 0.0f);

	CHECK(forma_font_set_size(font, 24.0f));
	CHECK(forma_platform_font_nuklear(font->platform) != NULL);
	nf = forma_platform_font_nuklear(font->platform);
	u = &nf->handle;
	CHECK(nf->stb != NULL);
	CHECK(stbtt_GetCodepointKernAdvance(nf->stb, 'A', 'V') == -150);
	kp24 = -150.0f * nf->kern_scale * (u->height / nf->info.height);
	CHECK(kp24 < 0.0f);
	/* линейность по размеру: 24/13 с допуском на округление ScaleForPixelHeight */
	CHECK(fabsf(kp24 / kp13 - 24.0f / 13.0f) < 1e-3f);
	w_av = font_width(u, "AV");
	w_a = font_width(u, "A");
	w_v = font_width(u, "V");
	CHECK(w_av < w_a + w_v);
	CHECK(w_av == draw_compose(u, "AV", 2));

	forma_window_destroy(window);
	return 0;
}

/* 3: ellipsize с кернингом */
static int test_ellipsize(void) {
	FormaFont *font = NULL;
	FormaWindow *window = window_with_font("fonts/atom.ttf", 13.0f, &font);
	const struct nk_user_font *u = font_user(font);
	const char *text = "AVLT WAY TODAY";
	char buf[256];
	float w_full, available;
	size_t len_full, len_buf;

	CHECK(window != NULL);
	CHECK(u != NULL);
	w_full = font_width(u, text);
	len_full = strlen(text);

	available = w_full * 0.6f;
	memset(buf, 0, sizeof(buf));
	CHECK(forma_text_ellipsize(u, text, available, buf, sizeof(buf)));
	len_buf = strlen(buf);
	CHECK(len_buf >= 3 && len_buf <= len_full);
	CHECK(memcmp(buf + len_buf - 3, "\xE2\x80\xA6", 3) == 0);
	/* допуск 1e-3: candidate в ellipsize и measure префикса различаются
	 * ассоциативностью сложения, не путём вычисления */
	CHECK(font_width(u, buf) <= available + 1e-3f);
	CHECK(font_width(u, buf) < w_full);

	/* граница: ровно width(text) — уже помещается, ellipsize не нужен */
	memset(buf, 0, sizeof(buf));
	CHECK(!forma_text_ellipsize(u, text, w_full, buf, sizeof(buf)));

	/* кернинг реально сузил candidate: available чуть ниже w_full даёт
	 * укороченный префикс (LT = -2.32px) */
	available = w_full - 0.5f;
	memset(buf, 0, sizeof(buf));
	CHECK(forma_text_ellipsize(u, text, available, buf, sizeof(buf)));
	CHECK(font_width(u, buf) <= available + 1e-3f);

	/* слишком узко даже для '…' */
	CHECK(!forma_text_ellipsize(u, text, 0.01f, buf, sizeof(buf)));

	forma_window_destroy(window);
	return 0;
}

/* 4: control-шрифты через полный стек */
static int test_controls(void) {
	FormaFont *font = NULL;
	FormaWindow *window;
	const struct nk_font *nf;
	const struct nk_user_font *u;
	char buf[256];
	float w_av, w_a, w_v;
	struct nk_user_font_glyph g1, g2;

	/* GPOS есть, PairPos пуст */
	window = window_with_font("fonts/sharetech.otf", 13.0f, &font);
	CHECK(window != NULL);
	nf = forma_platform_font_nuklear(font->platform);
	CHECK(nf != NULL && nf->stb != NULL);
	u = &nf->handle;
	CHECK(stbtt_GetCodepointKernAdvance(nf->stb, 'A', 'V') == 0);
	w_av = font_width(u, "AV");
	w_a = font_width(u, "A");
	w_v = font_width(u, "V");
	CHECK(w_av == w_a + w_v);
	memset(buf, 0, sizeof(buf));
	CHECK(forma_text_ellipsize(u, "AVLT WAY TODAY", w_av * 2.0f, buf, sizeof(buf)));
	forma_window_destroy(window);

	/* GPOS v1.0, ноль PairPos подтовок */
	window = window_with_font("fonts/cascadia.ttf", 13.0f, &font);
	CHECK(window != NULL);
	nf = forma_platform_font_nuklear(font->platform);
	CHECK(nf != NULL && nf->stb != NULL);
	u = &nf->handle;
	CHECK(stbtt_GetCodepointKernAdvance(nf->stb, 'L', 'T') == 0);
	CHECK(font_width(u, "AV") == font_width(u, "A") + font_width(u, "V"));
	forma_window_destroy(window);

	/* GPOS с 5 Extension lookup'ами (не-кернинг) — walker возвращает 0 */
	window = window_with_font("fonts/text.ttf", 13.0f, &font);
	CHECK(window != NULL);
	nf = forma_platform_font_nuklear(font->platform);
	CHECK(nf != NULL && nf->stb != NULL);
	u = &nf->handle;
	CHECK(stbtt_GetCodepointKernAdvance(nf->stb, 'A', 'V') == 0);
	CHECK(font_width(u, "AV") == font_width(u, "A") + font_width(u, "V"));
	u->query(u->userdata, u->height, &g1, 'A', 'V');
	u->query(u->userdata, u->height, &g2, 'A', 0);
	CHECK(g1.xadvance == g2.xadvance);
	CHECK(font_width(u, "AVLT WAY") == draw_compose(u, "AVLT WAY", 8));
	forma_window_destroy(window);

	return 0;
}

/* 5: '\n' как next не даёт кернинга на уровне query */
static int test_newline_rule(void) {
	FormaFont *font = NULL;
	FormaWindow *window = window_with_font("fonts/atom.ttf", 13.0f, &font);
	const struct nk_user_font *u = font_user(font);
	struct nk_user_font_glyph g_nl, g_end, g_v;

	CHECK(window != NULL);
	CHECK(u != NULL);
	u->query(u->userdata, u->height, &g_v, 'A', 'V');
	u->query(u->userdata, u->height, &g_nl, 'A', '\n');
	u->query(u->userdata, u->height, &g_end, 'A', 0);
	CHECK(g_nl.xadvance == g_end.xadvance);
	CHECK(g_v.xadvance < g_end.xadvance);
	forma_window_destroy(window);
	return 0;
}

/* Проприетарные фикстуры atom.ttf/text.ttf не поставляются с репозиторием.
 * SKIP (exit 77 = ctest SKIP_RETURN_CODE) только при реальном отсутствии
 * файла (ENOENT); прочие ошибки открытия и отказ загрузки существующего
 * файла остаются FAIL. fopen + errno portable (glibc/MSVC CRT/mingw). */
static int fixture_absent(const char *path) {
	FILE *f = fopen(path, "rb");
	if (f) { fclose(f); return 0; }
	return errno == ENOENT;
}

int main(void) {
	if (fixture_absent("fonts/atom.ttf") || fixture_absent("fonts/text.ttf")) {
		printf("font_kerning: SKIP (missing fixtures: fonts/atom.ttf, fonts/text.ttf)\n");
		return 77;
	}
	if (test_atom_load_and_resize()) return 1;
	if (test_ellipsize()) return 2;
	if (test_controls()) return 3;
	if (test_newline_rule()) return 4;
	printf("font_kerning: PASS\n");
	return 0;
}
