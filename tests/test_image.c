/* Покрытие image API (A6): forma_image_load/get_width/get_height/destroy,
 * forma_image_create/set/get/clear_source, fit/alignment/region конфигурация.
 *
 * Кодировка — stb_image (PNG) через forma_platform_image_load; для GL-текстуры
 * нужен живой контекст: окно создаётся штатно, загрузка выполняется до первого
 * render (context делает сам forma_platform_image_load).
 *
 * usage: test_image
 * exit: 0 = pass, >0 = код упавшей проверки
 */
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>

#include <forma/forma.h>

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static FormaWindow *test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

/* --- 1. load: размеры, отказы, destroy -------------------------------------- */

static int test_load_destroy(void) {
	FormaWindow *window = test_window("image load");
	CHECK(window != NULL, 10, "window");

	CHECK(forma_image_load(window, NULL) == NULL, 11, "load(NULL path)");
	CHECK(forma_image_load(window, "") == NULL, 12, "load(empty path)");
	CHECK(forma_image_load(window, "fonts/missing.png") == NULL, 13, "load(missing file)");
	CHECK(forma_image_load(window, "fonts/sharetech.otf") == NULL, 14, "load(not an image)");

	FormaImage *image = forma_image_load(window, "demos/assets/studio_image.png");
	CHECK(image != NULL, 15, "load png");
	CHECK(forma_image_get_width(image) == 64, 16, "width 64");
	CHECK(forma_image_get_height(image) == 64, 17, "height 64");
	CHECK(forma_image_get_width(NULL) == 0, 18, "width(NULL)");
	CHECK(forma_image_get_height(NULL) == 0, 19, "height(NULL)");

	/* 1200x800: размер из real-заголовка PNG. */
	FormaImage *big = forma_image_load(window, "demos/forma_studio/assets/hero_nebula.png");
	CHECK(big != NULL, 20, "load big png");
	CHECK(forma_image_get_width(big) == 1200 && forma_image_get_height(big) == 800, 21, "1200x800");

	CHECK(forma_image_destroy(big), 22, "destroy big");
	CHECK(forma_image_destroy(NULL) == false, 23, "destroy(NULL)");
	CHECK(forma_image_destroy(image), 24, "destroy image");

	forma_window_destroy(window);
	return 0;
}

/* --- 2. widget: create/set/get, fit/alignment, clear_source ----------------- */

static int test_widget_config(void) {
	FormaWindow *window = test_window("image widget");
	CHECK(window != NULL, 30, "window");
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	CHECK(root && forma_window_set_root(window, root), 31, "root");

	FormaImage *image = forma_image_load(window, "demos/assets/studio_image.png");
	CHECK(image != NULL, 32, "load");

	FormaWidget *widget = forma_image_create(window, forma_image_config(
		.source = image, .size.width = forma_size_fixed(64.0f), .size.height = forma_size_fixed(64.0f),
		.fit = FORMA_IMAGE_FIT_CONTAIN));
	CHECK(widget != NULL, 33, "create");
	CHECK(forma_widget_add(root, widget), 34, "add");

	FormaImageConfig read;
	CHECK(forma_image_get(widget, &read), 35, "get");
	CHECK(read.source == image, 36, "source сохранена");
	CHECK(read.fit == FORMA_IMAGE_FIT_CONTAIN, 37, "fit roundtrip");
	CHECK(read.size.width.value == 64.0f, 38, "width roundtrip");

	/* Чужой window у источника недостижим: runtime singleton, второй
	 * forma_window_create отклоняется; source другого Window невозможен. */

	/* Невалидная region (за пределами [0,1]) отклоняется. */
	FormaImageConfig bad_region = read;
	bad_region.region = forma_image_region(0.5f, 0.5f, 0.75f, 0.75f);
	CHECK(forma_image_set(widget, &bad_region) == false, 43, "region > 1 отклонён");
	FormaImageConfig ok_region = read;
	ok_region.region = forma_image_region(0.25f, 0.25f, 0.5f, 0.5f);
	CHECK(forma_image_set(widget, &ok_region), 44, "region ok");
	CHECK(forma_image_get(widget, &read) && read.region.set && read.region.width == 0.5f,
		45, "region roundtrip");

	/* NULL-виджет / не-image виджет. */
	CHECK(forma_image_get(NULL, &read) == false, 46, "get(NULL)");
	CHECK(forma_image_set(NULL, &read) == false, 47, "set(NULL)");
	FormaWidget *label = forma_label_create(window, forma_label_config(.text = forma_string("no")));
	CHECK(label && forma_image_get(label, &read) == false, 48, "get на не-image виджете");

	/* clear_source: источник обнуляется, виджет жив. */
	CHECK(forma_image_clear_source(widget), 49, "clear_source");
	CHECK(forma_image_get(widget, &read) && read.source == NULL, 50, "source очищена");
	forma_window_render(window);
	FormaRect rect;
	CHECK(forma_widget_get_bounds(widget, &rect), 51, "widget жив после clear");
	CHECK(forma_image_clear_source(label) == false, 52, "clear на не-image виджете");

	/* destroy image при живом widget: source сбрасывается на всех виджетах. */
	FormaWidget *widget2 = forma_image_create(window, forma_image_config(
		.source = image, .size.width = forma_size_fixed(32.0f), .size.height = forma_size_fixed(32.0f)));
	CHECK(widget2 && forma_widget_add(root, widget2), 53, "second image widget");
	CHECK(forma_image_destroy(image), 54, "destroy source image");
	CHECK(forma_image_get(widget, &read) && read.source == NULL, 55, "source1 сброшена");
	CHECK(forma_image_get(widget2, &read) && read.source == NULL, 56, "source2 сброшена");

	forma_widget_destroy(label);
	forma_window_destroy(window);
	return 0;
}

/* --- 3. render: image widget выживает проход, bounds корректны --------------- */

static int test_render(void) {
	FormaWindow *window = test_window("image render");
	CHECK(window != NULL, 60, "window");
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	CHECK(root && forma_window_set_root(window, root), 61, "root");
	FormaImage *image = forma_image_load(window, "demos/assets/studio_image.png");
	CHECK(image != NULL, 62, "load");
	FormaWidget *widget = forma_image_create(window, forma_image_config(
		.source = image, .size.width = forma_size_fixed(128.0f), .size.height = forma_size_fixed(96.0f)));
	CHECK(widget && forma_widget_add(root, widget), 63, "widget");

	for (int i = 0; i < 2; i++) forma_window_render(window);
	FormaRect rect;
	CHECK(forma_widget_get_bounds(widget, &rect), 64, "bounds");
	CHECK(rect.width == 128.0f && rect.height == 96.0f, 65, "fixed size layout");

	CHECK(forma_image_destroy(image), 66, "destroy while widget alive");
	forma_window_render(window);
	CHECK(forma_widget_get_bounds(widget, &rect) && rect.width == 128.0f, 67, "layout стабилен");

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_image(int argc, char **argv) {
    (void)argc; (void)argv;
	static const struct {
		const char *name;
		int (*fn)(void);
	} tests[] = {
		{"load_destroy", test_load_destroy},
		{"widget_config", test_widget_config},
		{"render", test_render}
	};
	for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
		int code = tests[i].fn();
		if (code != 0) {
			fprintf(stderr, "FAIL %s -> %d\n", tests[i].name, code);
			return code;
		}
		printf("OK %s\n", tests[i].name);
	}
	printf("test_image: %zu passed\n", sizeof(tests) / sizeof(tests[0]));
	return 0;
}
