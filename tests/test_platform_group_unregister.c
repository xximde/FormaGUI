/*
 * GFX-02: отказный teardown окна обязан снимать heap-регистрацию устройства
 * backend'а в share group независимо от состояния GL-контекста. Шов отказа
 * make-current выключает GL-часть nk_sdl3_shutdown; до фикса freed-устройство
 * оставалось в consumers[] владельца, и ближайший wait-all протокол
 * (stash_begin/commit root) читал висячий указатель и его frame-fence.
 *
 * Проверяется: группа root изначально держит оба устройства (producer +
 * потребитель); destroy спутника под отказом make-current уменьшает счётчик
 * до producer; обычный teardown root завершает runtime. Счётчик читается
 * тестовым швом forma_platform_test_group_consumer_count (только тестовые
 * сборки, platform.h).
 */
#include <SDL3/SDL.h>
#include <stdio.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"
#include "core/forma_internal.h"
#include "platform/platform.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_platform_group_unregister: FAIL %s (line %d)\n", #cond, __LINE__); \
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

int forma_test_entry_test_platform_group_unregister(int argc, char **argv) {
    (void)argc; (void)argv;
	FormaWindow *root = forma_window_create(forma_window_config(
		.width = 320, .height = 240, .title = forma_string("gfx02-root")));
	CHECK(root != NULL);
	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("gfx02-sat")}));
	CHECK(sat != NULL);
	CHECK(panel(root, "R") != NULL);
	CHECK(panel(sat, "S") != NULL);
	forma_window_show(sat);
	forma_window_render(root);
	CHECK(forma_window_is_open(root) && forma_window_is_open(sat));
	/* Producer root + потребитель-спутник в реестре группы. */
	CHECK(forma_platform_test_group_consumer_count(root->platform) == 2);

	/* Отказный teardown спутника: контекст недоступен, GL-часть устройства
	 * не снимается, heap-регистрация обязана уйти до free. Спутник
	 * освобождается немедленно (кадров нет) - после этого указатель мёртв. */
	forma_platform_make_context_fail_hook = fail_make_current;
	forma_window_destroy(sat);
	forma_platform_make_context_fail_hook = NULL;
	CHECK(forma_platform_test_group_consumer_count(root->platform) == 1);

	forma_window_destroy(root);
	CHECK(!forma_runtime_is_active());
	printf("test_platform_group_unregister: PASS\n");
	return 0;
}
