/* GFX-26: контракт share group ("после shutdown всех устройств группы")
 * enforced, а не только комментарий. Прямой platform-destroy root при живом
 * спутнике (обход core-каскада) обязан отсоединить устройство спутника от
 * группы (group pointer -> NULL) и обнулить его satellite_parent, после чего
 * рендер спутника деградированно безопасен (UAF на freed-группе/владельце
 * исключён), последующий штатный teardown спутника и core-destroy root с
 * platform = NULL завершают runtime чисто. До фикса: рендер спутника после
 * destroy root - heap-use-after-free в bind-протоколе группы. */
#include <SDL3/SDL.h>
#include <stdio.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"
#include "core/forma_internal.h"
#include "platform/platform.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_platform_gfx26_detach: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static FormaWidget *panel(FormaWindow *window, const char *text) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(text), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
	if (box && label) forma_widget_add(box, label);
	return box;
}

int forma_test_entry_test_platform_gfx26_detach(int argc, char **argv) {
    (void)argc; (void)argv;
	FormaWindow *root = forma_window_create(forma_window_config(
		.width = 320, .height = 240, .title = forma_string("gfx26-root")));
	CHECK(root != NULL);
	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("gfx26-sat")}));
	CHECK(sat != NULL);
	CHECK(panel(root, "R") != NULL);
	CHECK(panel(sat, "S") != NULL);
	forma_window_show(sat);
	forma_window_render(root);
	forma_window_render(sat);
	CHECK(forma_platform_test_group_consumer_count(root->platform) == 2);

	/* Прямой platform-destroy root при живом спутнике - нарушение контракта
	 * "root уничтожается последним". Enforcement: detach. */
	forma_platform_window_destroy(root->platform);
	root->platform = NULL;

	/* Рендер спутника: NULL group и NULL satellite_parent tolerated. */
	forma_window_render(sat);
	forma_window_render(sat);

	/* Штатный teardown спутника после отсоединения. */
	forma_window_destroy(sat);

	/* Core-destroy root без platform (отсоединён вручную выше): cleanup
	 * пропускает platform-путь, runtime останавливается. */
	forma_window_destroy(root);
	CHECK(!forma_runtime_is_active());

	printf("test_platform_gfx26_detach: PASS\n");
	return 0;
}
