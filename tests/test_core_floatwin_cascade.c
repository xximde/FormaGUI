/* REG forma_window.c:241 (Этап 2, forma_window_floatwins_cascade).
 *
 * Контракт фикса: спутник каскадится ДО собственного teardown владельца,
 * и floatwin_owner НЕ снимается до cleanup - forma_window_cleanup различает
 * спутника по is_floatwin (owner != NULL), и сброс до cleanup уводил teardown
 * спутника в root-путь. В root-пути cleanup спутника завершался
 * forma_runtime_stop() (forma_window.c:343) при ещё живом cleanup корня:
 * thread-guard отключался, и следующий forma_popup_destroy в popup-цикле
 * РЕАЛЬНОГО корня (forma_window.c:305) отклонялся FORMA_THREAD_REJECT, не
 * снимая панель с popups_head - вечный спин teardown (forma_window_destroy
 * никогда не возвращался).
 *
 * Красный сценарий (до фикса - бесконечный цикл, детектор = ctest TIMEOUT):
 * destroy корня, у которого НЕПУСТ popups_head и есть спутник. Зеленые
 * сценарии: панели на корне, на спутнике, на обоих; спутник уничтожен
 * первым. Во всех случаях teardown обязан завершиться, нативные окна -
 * обнулиться, runtime - остановиться один раз.
 */
#include <SDL3/SDL.h>
#include <stdio.h>

#include <forma/forma.h>

#include "core/forma_internal.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_core_floatwin_cascade: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static int native_windows(void) {
	int count = 0;
	SDL_Window **wins = SDL_GetWindows(&count);
	SDL_free(wins);
	return count;
}

static FormaWidget *panel(FormaWindow *window, const char *text) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!box || !forma_window_set_root(window, box)) return NULL;
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(text), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
	if (!label || !forma_widget_add(box, label)) return NULL;
	return box;
}

static FormaPopup *open_popup(FormaWindow *window, float x, float y) {
	FormaPopup *popup = forma_popup_create(window, forma_popup_config());
	if (!popup) return NULL;
	if (!forma_popup_set_bounds(popup, x, y, 80.0f, 40.0f)) return NULL;
	if (!forma_popup_open(popup)) return NULL;
	return popup;
}

/* Группа (root + спутник + панели) с открытыми панелями; возврат - оба окна. */
static void make_group(FormaWindow **root, FormaWindow **sat) {
	*root = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("cascade-root")));
	*sat = forma_floatwin_create(*root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("cascade-sat")}));
	panel(*root, "R");
	panel(*sat, "S");
	forma_window_show(*root);
	forma_window_show(*sat);
	forma_window_render(*root);
}

int forma_test_entry_test_core_floatwin_cascade(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);

	/* --- 1: открытая панель на КОРНЕ + спутник (красный сценарий) ------------ */
	{
		FormaWindow *root, *sat;
		make_group(&root, &sat);
		CHECK(root != NULL && sat != NULL);
		FormaPopup *popup = open_popup(root, 10.0f, 10.0f);
		CHECK(popup != NULL);
		forma_window_render(root);
		/* До фикса - спин в popup-цикле корня: никогда не возвращается. */
		forma_window_destroy(root);
		CHECK(native_windows() == 0);
		CHECK(!forma_runtime_is_active());
	}

	/* --- 2: открытая панель на СПУТНИКЕ -------------------------------------- */
	{
		FormaWindow *root, *sat;
		make_group(&root, &sat);
		CHECK(root != NULL && sat != NULL);
		FormaPopup *popup = open_popup(sat, 6.0f, 6.0f);
		CHECK(popup != NULL);
		forma_window_render(root);
		forma_window_destroy(root);
		CHECK(native_windows() == 0);
		CHECK(!forma_runtime_is_active());
	}

	/* --- 3: открытые панели на обоих ----------------------------------------- */
	{
		FormaWindow *root, *sat;
		make_group(&root, &sat);
		CHECK(root != NULL && sat != NULL);
		CHECK(open_popup(root, 10.0f, 10.0f) != NULL);
		CHECK(open_popup(sat, 6.0f, 6.0f) != NULL);
		forma_window_render(root);
		forma_window_destroy(root);
		CHECK(native_windows() == 0);
		CHECK(!forma_runtime_is_active());
	}

	/* --- 4: спутник уничтожен первым, панель корня открыта -------------------- */
	{
		FormaWindow *root, *sat;
		make_group(&root, &sat);
		CHECK(root != NULL && sat != NULL);
		CHECK(open_popup(root, 10.0f, 10.0f) != NULL);
		forma_window_render(root);
		forma_window_destroy(sat);
		CHECK(native_windows() == 1);
		forma_window_destroy(root);
		CHECK(native_windows() == 0);
		CHECK(!forma_runtime_is_active());
	}

	/* --- 5: два спутника, панели на корне и каждом спутнике ------------------- */
	{
		FormaWindow *root = forma_window_create(
			forma_window_config(.width = 320, .height = 240, .title = forma_string("cascade-root5")));
		CHECK(root != NULL);
		FormaWindow *s1 = forma_floatwin_create(root,
			forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("cascade-s1")}));
		FormaWindow *s2 = forma_floatwin_create(root,
			forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("cascade-s2")}));
		CHECK(s1 != NULL && s2 != NULL);
		CHECK(panel(root, "R") != NULL && panel(s1, "S1") != NULL && panel(s2, "S2") != NULL);
		forma_window_show(root);
		forma_window_show(s1);
		forma_window_show(s2);
		forma_window_render(root);
		CHECK(open_popup(root, 10.0f, 10.0f) != NULL);
		CHECK(open_popup(s1, 6.0f, 6.0f) != NULL);
		CHECK(open_popup(s2, 12.0f, 12.0f) != NULL);
		forma_window_render(root);
		forma_window_destroy(root);
		CHECK(native_windows() == 0);
		CHECK(!forma_runtime_is_active());
	}

	printf("test_core_floatwin_cascade: PASS\n");
	return 0;
}
