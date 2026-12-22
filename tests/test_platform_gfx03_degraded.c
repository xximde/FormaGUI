/* GFX-03: отказный teardown (make-current недоступен) не оставляет heap и
 * не теряет shared-объекты. Проверяется: destroy спутника под отказом
 * освобождает устройство heap-side (release_heap) и чистит реестр группы;
 * image destroy под отказом откладывает texture/fence в share group
 * (deferred seam == 1); drain при первом успешном make-current исполняет
 * отложенные удаления (seam == 0); успешный image destroy удаляет немедленно
 * (seam == 0); каскад root под отказом освобождает группу heap-side
 * (ASan-чистый teardown, runtime останавливается); отказной cold-create не
 * оставляет runtime и не мешает последующему запуску. */
#include <SDL3/SDL.h>
#include <stdio.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"
#include "core/forma_internal.h"
#include "platform/platform.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_platform_gfx03_degraded: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static bool fail_make_current(void) { return true; }

static FormaWidget *panel(FormaWindow *window, const char *text) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(text), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
	if (box && label) forma_widget_add(box, label);
	return box;
}

int forma_test_entry_test_platform_gfx03_degraded(int argc, char **argv) {
    (void)argc; (void)argv;
	/* --- 1: root + 2 спутника; 3 устройства в группе ------------------------ */
	FormaWindow *root = forma_window_create(forma_window_config(
		.width = 320, .height = 240, .title = forma_string("gfx03-root")));
	CHECK(root != NULL);
	FormaWindow *sat1 = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("gfx03-a")}));
	CHECK(sat1 != NULL);
	FormaWindow *sat2 = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("gfx03-b")}));
	CHECK(sat2 != NULL);
	FormaWidget *root_box = panel(root, "R");
	FormaWidget *sat1_box = panel(sat1, "A");
	FormaWidget *sat2_box = panel(sat2, "B");
	CHECK(root_box != NULL && sat1_box != NULL && sat2_box != NULL);
	forma_window_show(sat1);
	forma_window_show(sat2);
	forma_window_render(root);
	forma_window_render(sat1);
	forma_window_render(sat2);
	CHECK(forma_platform_test_group_consumer_count(root->platform) == 3);
	CHECK(forma_platform_test_group_deferred_count(root->platform) == 0);

	/* --- 2: отказный destroy спутника: heap чист, реестр 2 ------------------ */
	forma_platform_make_context_fail_hook = fail_make_current;
	forma_window_destroy(sat1);
	forma_platform_make_context_fail_hook = NULL;
	CHECK(forma_platform_test_group_consumer_count(root->platform) == 2);
	CHECK(forma_platform_test_group_deferred_count(root->platform) == 0);
	forma_window_render(root);
	forma_window_render(sat2);

	/* --- 3: image destroy под отказом: отложенное удаление ------------------ */
	FormaImage *img = forma_image_load(sat2, "demos/assets/studio_image.png");
	CHECK(img != NULL);
	FormaWidget *imgw = forma_image_create(root, forma_image_config(
		.source = img, .size.width = forma_size_fixed(64.0f), .size.height = forma_size_fixed(64.0f)));
	CHECK(imgw != NULL);
	CHECK(forma_widget_add(root_box, imgw));
	forma_window_render(root);
	forma_window_render(sat2);
	CHECK(forma_platform_test_group_deferred_count(root->platform) == 0);

	forma_platform_make_context_fail_hook = fail_make_current;
	CHECK(forma_image_destroy(img));
	forma_platform_make_context_fail_hook = NULL;
	CHECK(forma_platform_test_group_deferred_count(root->platform) == 1);

	/* --- 4: drain при первом успешном make-current --------------------------- */
	FormaImage *img2 = forma_image_load(sat2, "demos/assets/studio_image.png");
	CHECK(img2 != NULL);
	CHECK(forma_image_get_width(img2) > 0);
	CHECK(forma_platform_test_group_deferred_count(root->platform) == 0);
	forma_window_render(root);
	forma_window_render(sat2);
	CHECK(forma_image_destroy(img2));
	CHECK(forma_platform_test_group_deferred_count(root->platform) == 0);

	/* --- 5: каскад root под отказом: группа освобождается heap-side --------- */
	forma_platform_make_context_fail_hook = fail_make_current;
	forma_window_destroy(root);
	forma_platform_make_context_fail_hook = NULL;
	CHECK(!forma_runtime_is_active());

	/* --- 6: отказной cold-create + восстановление ---------------------------- */
	forma_platform_make_context_fail_hook = fail_make_current;
	CHECK(forma_window_create(forma_window_config(
		.width = 320, .height = 240, .title = forma_string("gfx03-cold"))) == NULL);
	forma_platform_make_context_fail_hook = NULL;
	CHECK(!forma_runtime_is_active());
	FormaWindow *root2 = forma_window_create(forma_window_config(
		.width = 320, .height = 240, .title = forma_string("gfx03-reborn")));
	CHECK(root2 != NULL);
	CHECK(panel(root2, "R2") != NULL);
	forma_window_render(root2);
	forma_window_destroy(root2);
	CHECK(!forma_runtime_is_active());

	printf("test_platform_gfx03_degraded: PASS\n");
	return 0;
}
