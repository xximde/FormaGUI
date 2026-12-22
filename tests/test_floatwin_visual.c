/* Этап 5 (FloatWin): Gaussian blur в спутниках, прозрачность и скругление.
 * Проверяется: (1) bit-exact паритет кадра blur-сцены root ↔ спутник (per-device
 * Gaussian-инстансы, один и тот же конвейер, share-group атлас); (2) гейт
 * применимости скругления root: с системным титлбаром rounding игнорируется
 * (INFO в journal один раз, форма прямоугольная), включение кастомного
 * титлбара применяет скругление, отключение возвращает прямоугольную форму;
 * у root без прозрачности при создании скругление неприменимо вовсе (SDL-прозрачность
 * нельзя включить после создания); (3) erase-пасс скругления прозрачного окна —
 * альфа углов 0, альфа интерьера 255 (post-swap readback, контекст окна остаётся
 * current после forma_window_render); (4) SDL_SetWindowShape: свойство
 * SDL_PROP_WINDOW_SHAPE_POINTER содержит маску с ожидаемыми альфами,
 * re-apply при изменившемся пиксельном размере (кастомный титлбар активен);
 * (5) изоляция инстансов: destroy спутника не влияет на blur root (GL-ошибок
 * нет, кадр бит-в-бит совпадает с до-destroy); (6) валидация конфига
 * (невалидный rounding отвергает конфигурацию); transparent без rounding не
 * запускает erase (alpha=255 по всему кадру); (7) переход видимости root
 * (hide/show) взводит dirty спутника — кадр с present после restore. Пиксельные пробы пропускаются,
 * если платформа не подтвердила прозрачность (getter). BMP-дампы кадров —
 * при FORMA_STAGE5_DUMP=<dir> (визуальная ревью владельца). */
#include <SDL3/SDL.h>
#include <glad/gl.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma.h>
#include <forma/forma_floatwin.h>

#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_floatwin_visual: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

/* --- readback ---------------------------------------------------------------- */
/* RGBA top-down снимок текущего GL кадрового буфера (post-swap readback:
 * WGL сохраняет presented-кадр в backbuffer, контекст current после render).
 * После resize GL viewport устаревает до следующего кадра — размер буфера
 * передаётся явно (SDL_GetWindowSizeInPixels), не из GL_VIEWPORT. */
static unsigned char *read_frame_pixels_ex(int req_w, int req_h, int *out_w, int *out_h) {
	int w = req_w, h = req_h;
	if (w <= 0 || h <= 0) {
		GLint vp[4];
		glGetIntegerv(GL_VIEWPORT, vp);
		w = vp[2], h = vp[3];
	}
	if (w <= 0 || h <= 0) return NULL;
	unsigned char *pix = malloc((size_t)w * h * 4);
	if (!pix) return NULL;
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glPixelStorei(GL_PACK_ROW_LENGTH, 0);
	glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pix);
	GLenum read_err = glGetError();
	if (read_err != GL_NO_ERROR) {
		printf("read_frame_pixels: glReadPixels err=0x%04X vp=%dx%d\n", read_err, w, h);
		free(pix);
		return NULL;
	}
	unsigned char *flip = malloc((size_t)w * h * 4);
	if (!flip) {
		free(pix);
		return NULL;
	}
	for (int y = 0; y < h; y++)
		memcpy(flip + (size_t)y * w * 4, pix + (size_t)(h - 1 - y) * w * 4, (size_t)w * 4);
	free(pix);
	*out_w = w;
	*out_h = h;
	return flip;
}

static unsigned char *read_frame_pixels(int *out_w, int *out_h) {
	return read_frame_pixels_ex(0, 0, out_w, out_h);
}

static unsigned char pix_alpha(const unsigned char *pix, int w, int x, int y) {
	return pix[((size_t)y * w + x) * 4 + 3];
}

/* BMP-дамп (RGBA→BGRA) для визуальной ревью; выключен без переменной окружения. */
static void dump_bmp(const char *name, const unsigned char *pix, int w, int h) {
	const char *dir = SDL_getenv("FORMA_STAGE5_DUMP");
	if (!dir || !*dir) return;
	char path[512];
	snprintf(path, sizeof(path), "%s/%s.bmp", dir, name);
	FILE *f = fopen(path, "wb");
	if (!f) return;
	size_t row_bytes = (size_t)w * 4;
	size_t image_size = row_bytes * (size_t)h;
	unsigned char header[54] = {0};
	unsigned char *row = malloc(row_bytes);
	if (!row) {
		fclose(f);
		return;
	}
	header[0] = 'B';
	header[1] = 'M';
	header[10] = 54;
	header[14] = 40;
	for (int i = 0; i < 4; i++) {
		header[2 + i] = (unsigned char)((54 + image_size) >> (8 * i));
		header[18 + i] = (unsigned char)(w >> (8 * i));
		header[22 + i] = (unsigned char)(h >> (8 * i));
		header[34 + i] = (unsigned char)(image_size >> (8 * i));
	}
	header[26] = 1;
	header[28] = 32;
	fwrite(header, 1, 54, f);
	for (int y = h - 1; y >= 0; y--) {
		const unsigned char *src = pix + (size_t)y * row_bytes;
		for (int x = 0; x < w; x++) {
			row[x * 4 + 0] = src[x * 4 + 2];
			row[x * 4 + 1] = src[x * 4 + 1];
			row[x * 4 + 2] = src[x * 4 + 0];
			row[x * 4 + 3] = src[x * 4 + 3];
		}
		fwrite(row, 1, row_bytes, f);
	}
	free(row);
	fclose(f);
}

/* SDL-окно заданного размера из реестра SDL (порядок не гарантирован). */
static SDL_Window *find_sdl_window(int w, int h) {
	int count = 0;
	SDL_Window **wins = SDL_GetWindows(&count);
	if (!wins) return NULL;
	SDL_Window *found = NULL;
	for (int i = 0; i < count; i++) {
		int ww, wh;
		if (SDL_GetWindowSize(wins[i], &ww, &wh) && ww == w && wh == h) {
			found = wins[i];
			break;
		}
	}
	SDL_free(wins);
	return found;
}

/* --- blur-сцена (общая для root и спутника) ---------------------------------- */
static bool build_blur_scene(FormaWindow *window) {
	FormaWidget *root = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = forma_color_rgb(28, 30, 38)));
	if (!root) return false;

	for (int row = 0; row < 2; row++) {
		for (int col = 0; col < 3; col++) {
			FormaColor c = (row + col) % 2 ? forma_color_rgb(230, 120, 40) : forma_color_rgb(30, 60, 160);
			FormaWidget *tile = forma_label_create(window, forma_label_config(
				.text = forma_string((row * 3 + col) % 3 == 0 ? "BLUR SRC TEXT" : "текст фон"),
				.size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(80.0f),
				.background = c, .text_color = forma_color_rgb(255, 255, 255)));
			if (!tile || !forma_widget_add(root, tile)) return false;
			forma_widget_set_position(tile, forma_pos_px(20.0f + col * 125.0f),
				forma_pos_px(20.0f + row * 90.0f));
		}
	}

	FormaWidget *glass = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(140.0f), .size.height = forma_size_fixed(70.0f),
		.background = forma_color_rgba(255, 255, 255, 60),
		.rounding = forma_rounding(8.0f),
		.effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(16.0f)))));
	if (!glass || !forma_widget_add(root, glass)) return false;
	forma_widget_set_position(glass, forma_pos_px(200.0f), forma_pos_px(90.0f));
	return !!forma_window_set_root(window, root);
}

/* --- 1: bit-exact паритет blur root ↔ спутник -------------------------------- */
static int test_blur_parity_root_satellite(void) {
	FormaWindow *root = forma_window_create(forma_window_config(
		.title = forma_string("stage5 parity root"),
		.width = 400, .height = 300,
		.root_color = forma_color_rgb(28, 30, 38)));
	CHECK(root != NULL);
	CHECK(build_blur_scene(root));
	forma_window_render(root);

	FormaWindow *sat = forma_floatwin_create(root, forma_floatwin_config(
		.window = {
			.title = forma_string("stage5 parity sat"),
			.width = 400, .height = 300,
			.root_color = forma_color_rgb(28, 30, 38)
		}));
	CHECK(sat != NULL);
	CHECK(forma_floatwin_get_owner(sat) == root);
	CHECK(build_blur_scene(sat));
	forma_window_show(sat);

	/* Settle: root рендерится каждым вызовом; спутник — dirty-кадром.
	 * После settle контекст = root (спутник пропускает кадры без изменений). */
	for (int i = 0; i < 3; i++) forma_window_render(root);

	int w = 0, h = 0;
	unsigned char *pix_root = read_frame_pixels(&w, &h);
	CHECK(pix_root != NULL);
	CHECK(w > 0 && h > 0);
	dump_bmp("stage5-parity-root", pix_root, w, h);

	/* Кадр спутника: invalidate → каскад рендерит спутник, контекст = спутник. */
	forma_window_invalidate(sat);
	forma_window_render(root);
	unsigned char *pix_sat = read_frame_pixels(&w, &h);
	CHECK(pix_sat != NULL);
	dump_bmp("stage5-parity-sat", pix_sat, w, h);

	CHECK(memcmp(pix_root, pix_sat, (size_t)w * h * 4) == 0);

	CHECK(forma_platform_gl_error_check(root->platform));
	CHECK(forma_platform_gl_error_check(sat->platform));

	free(pix_root);
	free(pix_sat);
	forma_window_destroy(sat);
	forma_window_destroy(root);
	int tail = 0;
	SDL_Window **tail_wins = SDL_GetWindows(&tail);
	SDL_free(tail_wins);   /* массив выделяется и при нуле окон */
	CHECK(tail == 0);
	printf("stage5 blur parity root<->satellite: OK\n");
	return 0;
}

/* Количество записей с заданной причиной в журнале (кольцо 4096 > объёма
 * всего прогона — счётчики надёжны). */
static size_t count_diag_reason(uint16_t reason) {
	static FormaDiagRecord recs[4096];
	uint32_t n = forma_diag_journal_snapshot(recs, 4096);
	size_t count = 0;
	for (uint32_t i = 0; i < n; i++)
		if (recs[i].reason == reason) count++;
	return count;
}

/* Альфа-байт маски SDL_PROP_WINDOW_SHAPE_POINTER (SDL конвертирует в
 * SDL_PIXELFORMAT_ARGB32 — на LE это BGRA8888, альфа в байте 0): смещение
 * выводится из Amask формата, не из имени формата. */
static int shape_alpha_byte(const SDL_Surface *shape) {
	const SDL_PixelFormatDetails *fmt = SDL_GetPixelFormatDetails(shape->format);
	if (!fmt) return -1;
	switch (fmt->Amask) {
		case 0x000000FFu: return 0;
		case 0x0000FF00u: return 1;
		case 0x00FF0000u: return 2;
		default: return 3;
	}
}

/* --- 2: rounding root — гейт по титлбару + recompute -------------------------- */
static int test_rounding_root_erase_shape(void) {
	/* Явный transparent: прозрачность активна независимо от применимости
	 * rounding (системный титлбар). Окно прямоугольное: маски нет, erase
	 * не выполняется, диаг ROUNDING_IGNORED — один раз на окно. */
	size_t diag_before = count_diag_reason(FORMA_DIAG_REASON_WINDOW_ROUNDING_IGNORED);
	/* INFO-записи фильтруются на дефолтном FORMA_DIAG_ERRORS — поднимаем
	 * уровень только внутри секции. */
	forma_diag_set_level(FORMA_DIAG_FULL);
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("stage5 rounding root"),
		.width = 400, .height = 300,
		.transparent = forma_bool(true),
		.rounding = forma_rounding(24.0f)));
	CHECK(window != NULL);
	CHECK(count_diag_reason(FORMA_DIAG_REASON_WINDOW_ROUNDING_IGNORED) == diag_before + 1);

	if (!forma_platform_window_is_transparent(window->platform)) {
		/* Платформа без прозрачности: прямоугольный fallback (mandate) —
		 * пиксельные пробы скругления неприменимы. */
		printf("stage5 rounding root: transparency unavailable, fallback OK\n");
		CHECK(forma_platform_gl_error_check(window->platform));
		forma_window_destroy(window);
		forma_diag_set_level(FORMA_DIAG_ERRORS);
		return 0;
	}

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = forma_color_rgb(40, 44, 60)));
	CHECK(root != NULL);
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("rounded transparent window"),
		.size.width = forma_size_fixed(220.0f), .size.height = forma_size_fixed(40.0f),
		.background = forma_color_rgb(60, 70, 110)));
	CHECK(label != NULL);
	CHECK(forma_widget_add(root, label));
	CHECK(forma_window_set_root(window, root));

	forma_window_render(window);
	forma_window_render(window);

	/* Системный титлбар: маски нет, erase не выполнялся (alpha 255). */
	SDL_Window *sdl = find_sdl_window(400, 300);
	CHECK(sdl != NULL);
	CHECK(SDL_GetPointerProperty(SDL_GetWindowProperties(sdl),
		SDL_PROP_WINDOW_SHAPE_POINTER, NULL) == NULL);
	int w = 0, h = 0;
	unsigned char *pix = read_frame_pixels(&w, &h);
	CHECK(pix != NULL);
	CHECK(pix_alpha(pix, w, 2, 2) == 255);
	CHECK(pix_alpha(pix, w, w / 2, h / 2) == 255);
	free(pix);

	/* Кастомный титлбар после создания: recompute применимости — маска
	 * применяется немедленно (прозрачность доступна), erase-пасс включается
	 * гейтом frame_end. Новых записей диаг нет (одна на окно). */
	CHECK(forma_window_set_custom_titlebar(window, label));
	CHECK(count_diag_reason(FORMA_DIAG_REASON_WINDOW_ROUNDING_IGNORED) == diag_before + 1);
	forma_window_render(window);
	forma_window_render(window);

	CHECK(SDL_GetWindowSizeInPixels(sdl, &w, &h));
	int px_w = w;
	float scale = (float)px_w / 400.0f;
	int r = (int)ceilf(24.0f * scale);

	SDL_Surface *shape = SDL_GetPointerProperty(SDL_GetWindowProperties(sdl),
		SDL_PROP_WINDOW_SHAPE_POINTER, NULL);
	CHECK(shape != NULL);
	CHECK(shape->w == px_w);
	CHECK(SDL_LockSurface(shape) != 0);
	{
		const unsigned char *bytes = shape->pixels;
		int alpha_byte = shape_alpha_byte(shape);
		CHECK(alpha_byte >= 0);
		CHECK(bytes[(size_t)(shape->h / 2) * shape->pitch + (size_t)(shape->w / 2) * 4 + alpha_byte] == 255);
		CHECK(bytes[4 + alpha_byte] == 0);
		CHECK(bytes[(size_t)(r / 2) * shape->pitch + (size_t)(r / 2) * 4 + alpha_byte] == 255); /* внутри дуги */
	}
	SDL_UnlockSurface(shape);

	/* Erase-пасс: углы за дугой затёрты. */
	CHECK(SDL_GetWindowSizeInPixels(sdl, &px_w, &h));
	unsigned char *pix2 = read_frame_pixels_ex(px_w, h, &w, &h);
	CHECK(pix2 != NULL);
	dump_bmp("stage5-rounding-root", pix2, w, h);
	CHECK(pix_alpha(pix2, w, 2, 2) == 0);
	CHECK(pix_alpha(pix2, w, w / 2, 2) == 255);
	CHECK(pix_alpha(pix2, w, w / 2, h / 2) == 255);
	CHECK(pix_alpha(pix2, w, 2, h - 3) == 0);
	free(pix2);

	/* Отключение титлбара: recompute в обратную сторону — окно снова
	 * прямоугольное (маска полная), erase выключен. */
	CHECK(forma_window_set_custom_titlebar(window, NULL));
	CHECK(count_diag_reason(FORMA_DIAG_REASON_WINDOW_ROUNDING_IGNORED) == diag_before + 1);
	forma_window_render(window);
	forma_window_render(window);
	shape = SDL_GetPointerProperty(SDL_GetWindowProperties(sdl),
		SDL_PROP_WINDOW_SHAPE_POINTER, NULL);
	CHECK(shape != NULL);
	CHECK(SDL_LockSurface(shape) != 0);
	{
		int alpha_byte = shape_alpha_byte(shape);
		CHECK(alpha_byte >= 0);
		CHECK(((const unsigned char *)shape->pixels)[4 + alpha_byte] == 255);
	}
	SDL_UnlockSurface(shape);
	CHECK(SDL_GetWindowSizeInPixels(sdl, &px_w, &h));
	unsigned char *pix3 = read_frame_pixels_ex(px_w, h, &w, &h);
	CHECK(pix3 != NULL);
	CHECK(pix_alpha(pix3, w, 2, 2) == 255);
	CHECK(pix_alpha(pix3, w, w / 2, h / 2) == 255);
	free(pix3);
	CHECK(forma_platform_gl_error_check(window->platform));

	forma_window_destroy(window);
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	int tail = 0;
	SDL_Window **tail_wins = SDL_GetWindows(&tail);
	SDL_free(tail_wins);   /* массив выделяется и при нуле окон */
	CHECK(tail == 0);
	printf("stage5 rounding root gate+recompute: OK\n");
	return 0;
}

/* --- 2b: root без transparent — rounding не включает прозрачность -------------
 * Runtime допускает ровно один root: секция выполняется без живых окон.
 * SDL-прозрачность нельзя включить после создания, поэтому поздний титлбар
 * не даёт маски. */
static int test_rounding_root_no_transparency(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	size_t diag_before = count_diag_reason(FORMA_DIAG_REASON_WINDOW_ROUNDING_IGNORED);
	FormaWindow *opaque = forma_window_create(forma_window_config(
		.title = forma_string("stage5 rounding opaque root"),
		.width = 300, .height = 200,
		.rounding = forma_rounding(16.0f)));
	CHECK(opaque != NULL);
	CHECK(count_diag_reason(FORMA_DIAG_REASON_WINDOW_ROUNDING_IGNORED) == diag_before + 1);
	CHECK(!forma_platform_window_is_transparent(opaque->platform));
	FormaWidget *oroot = forma_box_create(opaque, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = forma_color_rgb(40, 44, 60)));
	CHECK(oroot != NULL);
	CHECK(forma_window_set_root(opaque, oroot));
	forma_window_render(opaque);
	forma_window_render(opaque);
	SDL_Window *osdl = find_sdl_window(300, 200);
	CHECK(osdl != NULL);
	CHECK(forma_window_set_custom_titlebar(opaque, oroot));
	forma_window_render(opaque);
	forma_window_render(opaque);
	CHECK(SDL_GetPointerProperty(SDL_GetWindowProperties(osdl),
		SDL_PROP_WINDOW_SHAPE_POINTER, NULL) == NULL);
	CHECK(forma_platform_gl_error_check(opaque->platform));
	forma_window_destroy(opaque);
	forma_diag_set_level(FORMA_DIAG_ERRORS);
	printf("stage5 rounding root no-transparency: OK\n");
	return 0;
}

/* --- 3: resize → re-apply shape (кастомный титлбар) --------------------------- */
static int test_rounding_shape_reapply_resize(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("stage5 rounding resize"),
		.width = 360, .height = 280,
		.transparent = forma_bool(true),
		.rounding = forma_rounding(20.0f)));
	CHECK(window != NULL);

	if (!forma_platform_window_is_transparent(window->platform)) {
		printf("stage5 resize reapply: transparency unavailable, skip\n");
		forma_window_destroy(window);
		return 0;
	}

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = forma_color_rgb(40, 44, 60)));
	CHECK(root != NULL);
	CHECK(forma_window_set_root(window, root));
	forma_window_render(window);
	forma_window_render(window);

	SDL_Window *sdl = find_sdl_window(360, 280);
	CHECK(sdl != NULL);
	/* Скругление применимо только с кастомным титлбаром: включаем до resize. */
	CHECK(forma_window_set_custom_titlebar(window, root));
	forma_window_render(window);
	forma_window_render(window);
	SDL_PropertiesID props = SDL_GetWindowProperties(sdl);
	SDL_Surface *shape = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_SHAPE_POINTER, NULL);
	CHECK(shape != NULL);

	CHECK(SDL_SetWindowSize(sdl, 460, 360));
	forma_window_render(window);
	forma_window_render(window);

	int px_w = 0, px_h = 0;
	CHECK(SDL_GetWindowSizeInPixels(sdl, &px_w, &px_h));
	CHECK(px_w == 460 && px_h == 360);
	shape = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_SHAPE_POINTER, NULL);
	CHECK(shape != NULL);
	CHECK(shape->w == px_w && shape->h == px_h);
	CHECK(SDL_LockSurface(shape) != 0);
	{
		int alpha_byte = shape_alpha_byte(shape);
		CHECK(alpha_byte >= 0);
		const unsigned char *bytes = shape->pixels;
		CHECK(bytes[(size_t)(px_h / 2) * shape->pitch + (size_t)(px_w / 2) * 4 + alpha_byte] == 255);
		CHECK(bytes[4 + alpha_byte] == 0);
	}
	SDL_UnlockSurface(shape);

	int w = 0, h = 0;
	unsigned char *pix = read_frame_pixels_ex(px_w, px_h, &w, &h);
	CHECK(pix != NULL);
	CHECK(w == px_w && h == px_h);
	CHECK(pix_alpha(pix, w, 2, 2) == 0);
	CHECK(pix_alpha(pix, w, w / 2, h / 2) == 255);
	free(pix);
	CHECK(forma_platform_gl_error_check(window->platform));

	forma_window_destroy(window);
	printf("stage5 shape reapply on resize: OK\n");
	return 0;
}

/* --- 4: transparent без rounding — erase не запускается ----------------------- */
static int test_transparent_no_rounding(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("stage5 transparent only"),
		.width = 400, .height = 300,
		.transparent = forma_bool(true)));
	CHECK(window != NULL);

	if (forma_platform_window_is_transparent(window->platform)) {
		FormaWidget *root = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.background = forma_color_rgb(30, 34, 44)));
		CHECK(root != NULL);
		CHECK(forma_window_set_root(window, root));
		forma_window_render(window);
		forma_window_render(window);

		int w = 0, h = 0;
		unsigned char *pix = read_frame_pixels(&w, &h);
		CHECK(pix != NULL);
		/* Альфа кадрового буфера непрозрачна по всему кадру: erase gated на
		 * rounding > 0 и не выполнялся. */
		CHECK(pix_alpha(pix, w, 2, 2) == 255);
		CHECK(pix_alpha(pix, w, w / 2, h / 2) == 255);
		free(pix);
	}
	CHECK(forma_platform_gl_error_check(window->platform));
	forma_window_destroy(window);
	printf("stage5 transparent without rounding: OK\n");
	return 0;
}

/* --- 5: спутник со скруглением ------------------------------------------------ */
static int test_rounding_satellite(void) {
	FormaWindow *root = forma_window_create(forma_window_config(
		.title = forma_string("stage5 sat rounding root"),
		.width = 400, .height = 300));
	CHECK(root != NULL);
	FormaWindow *sat = forma_floatwin_create(root, forma_floatwin_config(
		.window = {.title = forma_string("stage5 sat rounding"), .width = 360, .height = 240,
			.rounding = forma_rounding(12.0f)}));
	CHECK(sat != NULL);
	forma_window_show(sat);

	if (forma_platform_window_is_transparent(sat->platform)) {
		FormaWidget *sroot = forma_box_create(sat, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.background = forma_color_rgb(44, 40, 60)));
		CHECK(sroot != NULL);
		CHECK(forma_window_set_root(sat, sroot));

		forma_window_render(root); /* каскад: кадр спутника */
		forma_window_render(root);

		/* После второго render контекст = root (спутник не dirty и кадр
		 * пропущен до MakeCurrent). Форсируем кадр спутника: invalidate →
		 * каскад исполняет его → контекст = спутник. */
		forma_window_invalidate(sat);
		forma_window_render(root);

		SDL_Window *sdl = find_sdl_window(360, 240);
		CHECK(sdl != NULL);
		SDL_Surface *shape = SDL_GetPointerProperty(
			SDL_GetWindowProperties(sdl), SDL_PROP_WINDOW_SHAPE_POINTER, NULL);
		CHECK(shape != NULL); /* popup безрамочный: маска применяется */
		CHECK(SDL_LockSurface(shape) != 0);
		{
			const SDL_PixelFormatDetails *fmt = SDL_GetPixelFormatDetails(shape->format);
			CHECK(fmt != NULL);
			int alpha_byte = fmt->Amask == 0x000000FFu ? 0
				: fmt->Amask == 0x0000FF00u ? 1 : fmt->Amask == 0x00FF0000u ? 2 : 3;
			const unsigned char *bytes = shape->pixels;
			CHECK(bytes[4 + alpha_byte] == 0);      /* угол за дугой */
			CHECK(bytes[(size_t)(shape->h / 2) * shape->pitch + (size_t)(shape->w / 2) * 4 + alpha_byte] == 255);
		}
		SDL_UnlockSurface(shape);

		/* Контекст после каскада = спутник: readback — backbuffer спутника. */
		int w = 0, h = 0;
		unsigned char *pix = read_frame_pixels(&w, &h);
		CHECK(pix != NULL);
		dump_bmp("stage5-rounding-sat", pix, w, h);
		CHECK(pix_alpha(pix, w, 2, 2) == 0);
		CHECK(pix_alpha(pix, w, w / 2, h / 2) == 255);
		free(pix);
		CHECK(forma_platform_gl_error_check(sat->platform));
	} else {
		printf("stage5 satellite rounding: transparency unavailable, skip pixels\n");
	}

	forma_window_destroy(sat);
	forma_window_destroy(root);
	printf("stage5 rounding satellite: OK\n");
	return 0;
}

/* --- 7: пере-презентация спутника после перехода видимости root --------------
 * Hide/show root (sync эффективной видимости) должен открывать кадр спутника:
 * после OS-hide presented-буфер прозрачного окна не гарантирован, а dirty-gate
 * без флага пропускает traversal/swap — окно видно, но без present до ввода.
 * Прокси traversal — layout_frame спутника (инкремент на открытии). */
static int test_satellite_represent_after_show(void) {
	FormaWindow *root = forma_window_create(forma_window_config(
		.title = forma_string("stage5 represent root"),
		.width = 400, .height = 300,
		.root_color = forma_color_rgb(28, 30, 38)));
	CHECK(root != NULL);
	CHECK(build_blur_scene(root));

	FormaWindow *sat = forma_floatwin_create(root, forma_floatwin_config(
		.window = {.title = forma_string("stage5 represent sat"), .width = 360, .height = 240,
			.root_color = forma_color_rgb(28, 30, 38)}));
	CHECK(sat != NULL);
	CHECK(build_blur_scene(sat));
	forma_window_show(sat);

	forma_window_render(root);
	forma_window_render(root);
	uint64_t traversals_before = sat->layout_frame;
	CHECK(traversals_before > 0); /* стартовые кадры прошли */

	/* Минимизация root: sync скрывает спутник (эффективная видимость false). */
	forma_window_hide(root);
	CHECK(!sat->floatwin_effective_visible);

	forma_window_show(root);
	CHECK(sat->floatwin_effective_visible);
	/* Переход к видимости обязан взвести dirty: ближайший каскад открывает
	 * кадр спутника (traversal + swap), иначе окно без present до ввода. */
	CHECK(sat->needs_render);
	forma_window_render(root);
	CHECK(sat->layout_frame == traversals_before + 1);
	/* Флаг обязан потребиться на открытии traversal; X11 может доставить
	 * позднее событие (focus/expose после show root) в кадр перехода и
	 * легитимно взвести dirty повторно - ждём тихую итерацию. */
	bool settled = false;
	for (int i = 0; i < 24 && !settled; i++) {
		forma_window_wait_event(root, 20);
		forma_window_render(root);
		settled = !sat->needs_render;
	}
	CHECK(settled);

	/* Повторный render без мутаций: dirty-gate снова пропускает спутник. */
	uint64_t settled_frame = sat->layout_frame;
	forma_window_render(root);
	CHECK(sat->layout_frame == settled_frame);
	CHECK(forma_platform_gl_error_check(sat->platform));
	CHECK(forma_platform_gl_error_check(root->platform));

	forma_window_destroy(sat);
	forma_window_destroy(root);
	int tail = 0;
	SDL_Window **tail_wins = SDL_GetWindows(&tail);
	SDL_free(tail_wins);   /* массив выделяется и при нуле окон */
	CHECK(tail == 0);
	printf("stage5 satellite re-present after visibility transition: OK\n");
	return 0;
}

/* --- 6: изоляция per-device инстансов ----------------------------------------- */
static int test_gaussian_instances_isolation(void) {
	FormaWindow *root = forma_window_create(forma_window_config(
		.title = forma_string("stage5 isolation root"),
		.width = 400, .height = 300,
		.root_color = forma_color_rgb(28, 30, 38)));
	CHECK(root != NULL);
	CHECK(build_blur_scene(root));

	FormaWindow *sat = forma_floatwin_create(root, forma_floatwin_config(
		.window = {.title = forma_string("stage5 isolation sat"), .width = 400, .height = 300,
			.root_color = forma_color_rgb(28, 30, 38)}));
	CHECK(sat != NULL);
	CHECK(build_blur_scene(sat));
	forma_window_show(sat);

	for (int i = 0; i < 3; i++) forma_window_render(root); /* blur в обоих контекстах */

	forma_window_invalidate(root);
	forma_window_render(root); /* спутник пропускает кадр — контекст root */
	int w = 0, h = 0;
	unsigned char *pix_before = read_frame_pixels(&w, &h);
	CHECK(pix_before != NULL);

	forma_window_destroy(sat); /* освобождение Gaussian-инстанса спутника */

	forma_window_invalidate(root);
	forma_window_render(root); /* blur root снова выполняется */
	unsigned char *pix_after = read_frame_pixels(&w, &h);
	CHECK(pix_after != NULL);

	CHECK(memcmp(pix_before, pix_after, (size_t)w * h * 4) == 0);
	CHECK(forma_platform_gl_error_check(root->platform));

	free(pix_before);
	free(pix_after);
	forma_window_destroy(root);
	int tail = 0;
	SDL_Window **tail_wins = SDL_GetWindows(&tail);
	SDL_free(tail_wins);   /* массив выделяется и при нуле окон */
	CHECK(tail == 0);
	printf("stage5 gaussian instance isolation: OK\n");
	return 0;
}

/* --- 7: валидация конфига ------------------------------------------------------ */
static int test_rounding_config_validation(void) {
	struct { float rounding; const char *name; } invalid[] = {
		{-1.0f, "negative"}, {NAN, "nan"}, {INFINITY, "inf"}
	};
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
		FormaWindow *window = forma_window_create(forma_window_config(
			.title = forma_string("stage5 invalid rounding"),
			.width = 200, .height = 150,
			.rounding = forma_rounding(invalid[i].rounding)));
		if (window) {
			printf("stage5 config: invalid rounding accepted: %s\n", invalid[i].name);
			forma_window_destroy(window);
			return 10 + (int)i;
		}
	}
	/* Спутник: та же валидация config.window. */
	FormaWindow *root = forma_window_create(forma_window_config(
		.title = forma_string("stage5 validation root"), .width = 200, .height = 150));
	CHECK(root != NULL);
	FormaWindow *sat = forma_floatwin_create(root, forma_floatwin_config(
		.window = {.title = forma_string("invalid"), .width = 100, .height = 80, .rounding = forma_rounding(-3.0f)}));
	CHECK(sat == NULL);
	forma_window_destroy(root);
	printf("stage5 rounding config validation: OK\n");
	return 0;
}

int forma_test_entry_test_floatwin_visual(int argc, char **argv) {
    (void)argc; (void)argv;
	int status = test_rounding_config_validation();
	if (status) return status;
	status = test_blur_parity_root_satellite();
	if (status) { fprintf(stderr, "blur parity FAIL %d\n", status); return status; }
	status = test_rounding_root_erase_shape();
	if (status) { fprintf(stderr, "root erase+shape FAIL %d\n", status); return status; }
	status = test_rounding_root_no_transparency();
	if (status) { fprintf(stderr, "root no-transparency FAIL %d\n", status); return status; }
	status = test_rounding_shape_reapply_resize();
	if (status) { fprintf(stderr, "shape reapply FAIL %d\n", status); return status; }
	status = test_transparent_no_rounding();
	if (status) { fprintf(stderr, "transparent no rounding FAIL %d\n", status); return status; }
	status = test_rounding_satellite();
	if (status) { fprintf(stderr, "satellite rounding FAIL %d\n", status); return status; }
	status = test_gaussian_instances_isolation();
	if (status) { fprintf(stderr, "instance isolation FAIL %d\n", status); return status; }
	status = test_satellite_represent_after_show();
	if (status) { fprintf(stderr, "satellite re-present FAIL %d\n", status); return status; }
	printf("stage5 floatwin visual: OK\n");
	return 0;
}
