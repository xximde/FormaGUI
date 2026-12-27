/*
 * twin_ex14_images.c — C-двойник примера 14 (изображения).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex14_images.rs: forma_window_create ->
 * forma_font_load + forma_window_set_font -> forma_image_load (генерируемый
 * PNG 6x4 в temp) + отказ на отсутствующем/недекодируемом файле ->
 * forma_ui_build (FuiImage badge) -> forma_image_get (декларативное чтение) ->
 * forma_image_create (badge2) + forma_widget_add -> forma_image_set/get ->
 * 3 кадра -> bounds -> forma_image_clear_source -> destroy.
 *
 * Дополнительно (то, чего безопасный слой Rust не выражает):
 *    region с корректным set=true: нормализованный регион (0..1) возвращается
 *      из forma_image_get бит-в-бит; «пиксельный» регион (0,0,6,4), который
 *      обещает комментарий forma_image.h, ядро ОТКЛОНЯЕТ — create возвращает
 *      NULL. Нормализованная семантика противоречит заголовку (лакуна
 *      документации, см. EXAMPLES-I.md);
 *    forma_image_get отдаёт указатель источника (config.source == img),
 *      Rust-чтение его выбрасывает;
 *   forma_image_destroy — честный bool-результат порядка освобождения.
 *
 * Сборка (из корня репозитория):
 *   gcc ../c/twin_ex14_images.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o ../c/twin_ex14_images.exe
 * Окно не показывается, мышь не перехватывается.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "forma/forma.h"

static int fail(const char *what) {
	fprintf(stderr, "Отказ/несовпадение: %s\n", what);
	return 1;
}

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

/* PNG 6x4 RGBA (bit depth 8, filter 0 на строку): pixel(x,y) =
 * (x*40, y*60, (x+y)*30, 255). Те же байты, что в ex14_images.rs. */
static const unsigned char PNG[] = {
	0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44,
	0x52, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x04, 0x08, 0x06, 0x00, 0x00, 0x00, 0xad,
	0x04, 0x4e, 0x43, 0x00, 0x00, 0x00, 0x4e, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0x05, 0xc1,
	0x31, 0x01, 0xc0, 0x20, 0x00, 0x03, 0xc1, 0x28, 0xe9, 0x8c, 0x88, 0x88, 0x60, 0x46, 0x49,
	0x94, 0x30, 0x23, 0x22, 0x22, 0x98, 0xab, 0xa4, 0x0e, 0xbe, 0x77, 0x92, 0xc4, 0xd0, 0xc3,
	0x94, 0x89, 0x16, 0x47, 0xe1, 0x6a, 0x23, 0xf9, 0x61, 0xd8, 0x4c, 0x2f, 0xe2, 0x70, 0xbc,
	0xb9, 0x2e, 0x52, 0xcc, 0xc8, 0x62, 0x26, 0x24, 0x9b, 0x93, 0x72, 0xf3, 0x22, 0x75, 0x31,
	0x1a, 0x66, 0x37, 0x69, 0x39, 0x7d, 0xb9, 0xfd, 0xf8, 0x01, 0xed, 0xdc, 0x34, 0xf9, 0xc4,
	0x15, 0x12, 0xb8, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82
};

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — cargo images"),
		.width = 460,
		.height = 320,
		.root_color = forma_color_hex("#0b1020")));
	if (!win) return fail("forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) {
		if (!forma_window_set_font(win, font)) return fail("forma_window_set_font");
	} else {
		fprintf(stderr, "[skip] шрифт %s не найден\n", fontpath);
	}

	/* Артефакт — в temp: путь не зависит от CWD сборки. */
	const char *tmp = getenv("TMP");
	if (!tmp || !*tmp) tmp = getenv("TEMP");
	if (!tmp || !*tmp) tmp = ".";
	char probepath[4096];
	snprintf(probepath, sizeof probepath, "%s\\forma_ex14_probe.png", tmp);
	FILE *f = fopen(probepath, "wb");
	if (!f) return fail("запись probe.png");
	if (fwrite(PNG, 1, sizeof PNG, f) != sizeof PNG) { fclose(f); return fail("fwrite probe.png"); }
	fclose(f);

	/* Декод даёт точные размеры. */
	FormaImage *img = forma_image_load(win, probepath);
	if (!img) return fail("forma_image_load(валидный PNG)");
	if (forma_image_get_width(img) != 6 || forma_image_get_height(img) != 4)
		return fail("размеры после декода неверны");
	printf("[ok] decoded = %dx%d\n", forma_image_get_width(img), forma_image_get_height(img));

	/* Branch «ресурс отсутствует»: отсутствующий файл и не-изображение —
	 * честный NULL, без паники. */
	if (forma_image_load(win, "Z:/forma/no/such-image-9f3a.png") != NULL)
		return fail("forma_image_load не вернул NULL для несуществующего файла");
	if (forma_image_load(win, fontpath) != NULL)
		return fail("forma_image_load не отказал на не-изображении");

	FormaWidget *root_slot = NULL, *badge_slot = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(16.0f),
		.spacing = forma_spacing(10.0f),
		.out = &root_slot,
		FuiChildren(
			FuiImage(.name = forma_string("badge"), .source = img,
				.size.width = forma_size_fixed(60.0f), .size.height = forma_size_fixed(40.0f),
				.fit = FORMA_IMAGE_FIT_CONTAIN, .tooltip = forma_string("6x4 probe"),
				.out = &badge_slot)))) ;
	if (built.error != FORMA_UI_OK) return fail(forma_ui_error_name(built.error));
	if (!badge_slot || forma_window_find_widget(win, "badge") != badge_slot)
		return fail("forma_window_find_widget(badge) != .out");

	/* Декларативное чтение: заданные поля возвращаются, дефолты ядра видимы. */
	FormaImageConfig ic = {0};
	if (!forma_image_get(badge_slot, &ic)) return fail("forma_image_get(badge)");
	if (ic.fit != FORMA_IMAGE_FIT_CONTAIN) return fail("fit не вернулся");
	if (!ic.size.width.set || ic.size.width.mode != FORMA_SIZE_FIXED || ic.size.width.value != 60.0f)
		return fail("width Fixed(60) не вернулся");
	if (!ic.size.height.set || ic.size.height.value != 40.0f) return fail("height не вернулся");
	/* UNSET-выравнивания ядро показывает CENTER (forma_image.c:452-458). */
	if (ic.horizontal_alignment != FORMA_HORIZONTAL_ALIGN_CENTER
		|| ic.vertical_alignment != FORMA_VERTICAL_ALIGN_CENTER)
		return fail("дефолтное выравнивание не CENTER");
	/* Tint по умолчанию — белый непрозрачный (FORMA_IMAGE_DEFAULT_TINT). */
	if (!ic.tint.set || fabsf(ic.tint.r - 1.0f) > 1e-3f || fabsf(ic.tint.g - 1.0f) > 1e-3f
		|| fabsf(ic.tint.b - 1.0f) > 1e-3f || fabsf(ic.tint.a - 1.0f) > 1e-3f)
		return fail("дефолтный tint не белый/непрозрачный");
	if (!ic.name.set || strcmp(ic.name.value, "badge") != 0) return fail("name не вернулся");
	/* Только C: ядро отдаёт указатель источника наружу (Rust-чтение его
	 * выбрасывает — лакуна round-trip ресурсов). */
	if (ic.source != img) return fail("forma_image_get не вернул source-указатель");
	printf("[ok] declarative get: fit=contain, 60x40, align=center, tint=#ffffff, source echoed\n");

	/* Императивный путь: badge2 живёт на img (ядро хранит сырой указатель). */
	FormaWidget *badge2 = forma_image_create(win, forma_image_config(
		.name = forma_string("badge2"),
		.source = img,
		.size = { .width = forma_size_fixed(120.0f), .height = forma_size_fixed(80.0f) },
		.fit = FORMA_IMAGE_FIT_COVER,
		.tint = forma_color_hex("#ff8080")));
	if (!badge2) return fail("forma_image_create(badge2)");
	if (!forma_widget_add(root_slot, badge2)) return fail("forma_widget_add");
	ic = (FormaImageConfig){0};
	if (!forma_image_get(badge2, &ic)) return fail("forma_image_get(badge2)");
	if (ic.fit != FORMA_IMAGE_FIT_COVER) return fail("badge2 fit != cover");
	if (!forma_color_eq(ic.tint, forma_color_hex("#ff8080"))) return fail("tint не вернулся бит-в-бит");

	/*  Только C: регион с корректным set=true. Нормализованный (0..1) —
	 * round-trip; «пиксельный», как обещает комментарий forma_image.h, —
	 * отказ create. */
	FormaWidget *badged = forma_image_create(win, forma_image_config(
		.name = forma_string("badgenorm"),
		.source = img,
		.region = forma_image_region(0.25f, 0.25f, 0.5f, 0.5f)));
	if (!badged) return fail("forma_image_create(нормализованный region)");
	ic = (FormaImageConfig){0};
	if (!forma_image_get(badged, &ic) || !ic.region.set
		|| ic.region.x != 0.25f || ic.region.y != 0.25f
		|| ic.region.width != 0.5f || ic.region.height != 0.5f)
		return fail("region round-trip рассогласован");
	if (forma_image_create(win, forma_image_config(
			.name = forma_string("badgergb"),
			.source = img,
			.region = forma_image_region(0.0f, 0.0f, 6.0f, 4.0f))) != NULL)
		return fail("пиксельный регион принят (валидация не нормализованная?)");
	printf("[ok] region: normalized 0.25/0.25/0.5/0.5 round-trip; pixel-style (0,0,6,4) отклонён\n");

	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}

	/* Масштаб из конфига дошёл до layout. */
	FormaRect b1, b2;
	if (!forma_widget_get_bounds(badge_slot, &b1) || fabsf(b1.width - 60.0f) >= 1.0f)
		return fail("Fixed(60) не сошёлся");
	if (!forma_widget_get_bounds(badge2, &b2) || fabsf(b2.width - 120.0f) >= 1.0f)
		return fail("Fixed(120) не сошёлся");
	printf("[ok] badge = %gx%g, badge2 = %gx%g\n",
		(double)b1.width, (double)b1.height, (double)b2.width, (double)b2.height);

	/*  Чистка источника: виджет остаётся живым и настраиваемым. */
	if (!forma_image_clear_source(badge2)) return fail("forma_image_clear_source отказал");
	ic = (FormaImageConfig){0};
	if (!forma_image_get(badge2, &ic) || ic.source != NULL)
		return fail("source не обнулён");
	if (!forma_image_set(badge2, &(FormaImageConfig){ .fit = FORMA_IMAGE_FIT_NONE }))
		return fail("forma_image_set без источника отказал");
	ic = (FormaImageConfig){0};
	if (!forma_image_get(badge2, &ic) || ic.fit != FORMA_IMAGE_FIT_NONE)
		return fail("fit=NONE не применился после clear_source");
	printf("[ok] clear_source -> get.source == NULL, set без источника жив\n");

	/* Ресурс window-owned: окно при destroy зовёт forma_image_destroy_all и
	 * forma_font_destroy_all (forma_window.c:287-288), освобождающие сами
	 * структуры. Значит явные destroy обязаны идти ДО forma_window_destroy —
	 * иначе вызов читает freed-память (image->window/font->window). */
	if (!forma_image_destroy(img)) return fail("forma_image_destroy отказал");
	if (font) forma_font_destroy(font);
	forma_window_request_close(win);
	forma_window_render(win);
	forma_window_destroy(win);
	remove(probepath);
	printf("PASS twin_ex14_images\n");
	return 0;
}
