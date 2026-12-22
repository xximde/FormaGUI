/*
 * GFX-01: первое adoption shared image чужим окном обязано ставить
 * GPU-side wait publish-fence производителя в текущем контексте
 * потребителя — иначе кадр потребителя может засемплить texture до конца
 * glTexImage2D производителя (share group: имена общие, команды — нет).
 *
 * Наблюдение — подмена function-pointer glad_glWaitSync (glad глобален по
 * процессу, тесты линкуются с той же библиотекой): считаем вызовы,
 * делегируем реальной процедуре.
 *
 * Проверяется: adoption первого image в контексте спутника = ровно один
 * glWaitSync с fence image; повторное adoption того же окна — no-op (без
 * второго wait); adoption тем же image другого спутника — свой wait (каждый
 * потребитель ждёт один раз); после pass'ов GL-ошибок нет; порядок teardown
 * (image destroy до окон) не оставляет deferred-удалений.
 */
#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include <forma/forma.h>
#include <forma/forma_floatwin.h>

#include "core/window/forma_window_internal.h"
#include "core/widgets/image/forma_image_internal.h"
#include "platform/platform.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_platform_gfx01_fence_wait: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static int g_wait_calls;
static GLsync g_last_sync;
static PFNGLWAITSYNCPROC g_real_wait;

static void GLAD_API_PTR wait_spy(GLsync sync, GLbitfield flags, GLuint64 timeout) {
	g_wait_calls++;
	g_last_sync = sync;
	(void)flags;
	(void)timeout;
	if (g_real_wait) g_real_wait(sync, flags, timeout);
}

static FormaWidget *panel(FormaWindow *window, const char *text) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!box) return NULL;
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(text), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
	if (label) forma_widget_add(box, label);
	return box;
}

int forma_test_entry_test_platform_gfx01_fence_wait(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);
	FormaWindow *root = forma_window_create(forma_window_config(
		.width = 320, .height = 240, .title = forma_string("gfx01-root")));
	CHECK(root != NULL);
	CHECK(panel(root, "R") != NULL);
	FormaWindow *sat1 = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("gfx01-a")}));
	FormaWindow *sat2 = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("gfx01-b")}));
	CHECK(sat1 != NULL && sat2 != NULL);
	CHECK(panel(sat1, "A") != NULL);
	CHECK(panel(sat2, "B") != NULL);
	forma_window_show(sat1);
	forma_window_show(sat2);
	forma_window_render(root);
	forma_window_render(sat1);
	forma_window_render(sat2);

	/* Producer context current после render'а владельца ресурса. */
	FormaImage *img = forma_image_load(root, "demos/assets/studio_image.png");
	CHECK(img != NULL);
	FormaPlatformImage *pimg = img->platform;
	CHECK(pimg != NULL);

	/* Потребитель: sat2 контекст current после его рендера. */
	forma_window_render(sat2);
	CHECK(forma_platform_same_share_group(root->platform, sat2->platform));

	g_real_wait = glad_glWaitSync;
	CHECK(g_real_wait != NULL);
	glad_glWaitSync = wait_spy;
	g_wait_calls = 0;
	g_last_sync = NULL;

	CHECK(forma_platform_image_adopt(sat2->platform, pimg));
	CHECK(g_wait_calls == 1);
	CHECK(g_last_sync != NULL);

	/* Повторное adoption тем же окном — идемпотентно, без wait. */
	CHECK(forma_platform_image_adopt(sat2->platform, pimg));
	CHECK(g_wait_calls == 1);

	/* Второй потребитель ждёт этот же fence один раз в своём контексте. */
	forma_window_render(sat1);
	CHECK(forma_platform_image_adopt(sat1->platform, pimg));
	CHECK(g_wait_calls == 2);

	glad_glWaitSync = g_real_wait;
	g_real_wait = NULL;

	CHECK(forma_platform_gl_error_check(sat1->platform));
	CHECK(forma_platform_gl_error_check(sat2->platform));
	CHECK(forma_platform_gl_error_check(root->platform));

	CHECK(forma_image_destroy(img));
	CHECK(forma_platform_test_group_deferred_count(root->platform) == 0);
	forma_window_destroy(sat1);
	forma_window_destroy(sat2);
	forma_window_destroy(root);

	printf("test_platform_gfx01_fence_wait: PASS\n");
	return 0;
}
