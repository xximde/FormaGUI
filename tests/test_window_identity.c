#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include <forma/forma_popup.h>

#include "core/window/forma_window_internal.h"

/*
 * Публичная идентичность окна и панели (Р-4: forma_window_get_id,
 * forma_window_resolve, forma_popup_get_id, forma_popup_resolve).
 *
 * Контракт зафиксирован в forma_types.h, forma_window.h и forma_popup.h:
 *  - идентичность (FormaObjectId) назначается при создании, монотонна и не
 *    переиспользуется; 0 означает «идентификатор отсутствует»;
 *  - идентичность не меняется при show/hide и работе UI;
 *  - forma_window_resolve разрешает id только живого окна процесса; после
 *    уничтожения id перестаёт разрешаться, новое окно (даже по тому же
 *    адресу памяти) получает собственный id;
 *  - forma_popup_resolve разрешает id в области конкретного окна (реестр
 *    панелей per-window); закрытая панель разрешается, уничтоженная — нет;
 *    панель другого окна не разрешается;
 *  - уничтожение владельца каскадом снимает спутник: его id перестаёт
 *    разрешаться.
 *
 * Сценарий suite_window (окна тестов скрыты: FORMA_TEST_WINDOWS_HIDDEN).
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static FormaWindow *identity_window(const char *title) {
	return forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 640, .height = 480));
}

static FormaWidget *identity_root(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	if (root) (void)forma_window_set_root(window, root);
	return root;
}

static int test_window_identity_assigned_and_stable(void) {
	CHECK(forma_window_get_id(NULL) == 0, 1, "NULL window -> 0");
	CHECK(forma_window_resolve(0) == NULL, 2, "нулевой id не разрешается");

	FormaWindow *window = identity_window("win identity stable");
	CHECK(window != NULL, 3, "create window");
	CHECK(identity_root(window) != NULL, 4, "root box");
	FormaObjectId id = forma_window_get_id(window);
	CHECK(id != 0, 5, "id назначен");
	CHECK(forma_window_get_id(window) == id, 6, "id устойчив между чтениями");

	CHECK(forma_window_resolve(id) == window, 7, "resolve живого окна");
	CHECK(forma_window_resolve(id + 1) == NULL, 8, "чужой id не разрешается");

	/* show/hide и кадр идентичность не двигают. */
	forma_window_hide(window);
	CHECK(forma_window_get_id(window) == id, 9, "id после hide");
	forma_window_show(window);
	CHECK(forma_window_get_id(window) == id, 10, "id после show");
	forma_window_render(window);
	CHECK(forma_window_get_id(window) == id, 11, "id после кадра");
	CHECK(forma_window_resolve(id) == window, 12, "resolve после кадра");

	forma_window_destroy(window);
	CHECK(forma_window_resolve(id) == NULL, 13, "id уничтоженного окна не разрешается");
	return 0;
}

static int test_window_address_reuse_keeps_new_identity(void) {
	FormaWindow *first = identity_window("win identity first");
	CHECK(first != NULL, 1, "create first");
	CHECK(identity_root(first) != NULL, 2, "root first");
	FormaObjectId first_id = forma_window_get_id(first);
	CHECK(first_id != 0, 3, "id first");
	forma_window_destroy(first);

	/* Новое окно — даже по переиспользованному адресу памяти — обязано иметь
	 * собственную идентичность; старый id не разрешается. */
	FormaWindow *second = identity_window("win identity second");
	CHECK(second != NULL, 4, "create second");
	CHECK(identity_root(second) != NULL, 5, "root second");
	FormaObjectId second_id = forma_window_get_id(second);
	CHECK(second_id != 0 && second_id != first_id, 6, "новое окно имеет собственный id");
	CHECK(forma_window_resolve(second_id) == second, 7, "новый id разрешается");
	CHECK(forma_window_resolve(first_id) != second, 8, "старый id не указывает на новое окно");
	CHECK(forma_window_resolve(first_id) == NULL, 9, "старый id не разрешается вовсе");

	forma_window_destroy(second);
	return 0;
}

static int test_window_cascade_invalidates_satellite_id(void) {
	FormaWindow *window = identity_window("win cascade owner");
	CHECK(window != NULL, 1, "create owner");
	CHECK(identity_root(window) != NULL, 2, "root owner");

	FormaFloatWinConfig fcfg = {0};
	fcfg.window.title = forma_string("win cascade satellite");
	fcfg.window.width = 320;
	fcfg.window.height = 240;
	fcfg.focusable = forma_bool(false);
	FormaWindow *sat = forma_floatwin_create(window, &fcfg);
	CHECK(sat != NULL, 3, "спутник создан");
	FormaObjectId sat_id = forma_window_get_id(sat);
	CHECK(sat_id != 0 && sat_id != forma_window_get_id(window), 4, "id спутника собственный");
	CHECK(forma_window_resolve(sat_id) == sat, 5, "спутник разрешается по id");

	forma_window_destroy(window);
	/* Каскад владельца снимает спутник: оба id перестают разрешаться. */
	CHECK(forma_window_resolve(sat_id) == NULL, 6, "id спутника после смерти владельца");
	return 0;
}

static int test_popup_identity_window_scope(void) {
	CHECK(forma_popup_get_id(NULL) == 0, 1, "NULL popup -> 0");

	FormaWindow *window = identity_window("popup identity");
	CHECK(window != NULL, 2, "create window");
	CHECK(identity_root(window) != NULL, 3, "root box");

	FormaPopup *popup = forma_popup_create(window, NULL);
	CHECK(popup != NULL, 4, "panel created");
	FormaObjectId id = forma_popup_get_id(popup);
	CHECK(id != 0, 5, "id назначен");
	CHECK(forma_popup_get_id(popup) == id, 6, "id устойчив между чтениями");

	/* Закрытая панель разрешается: закрытие — не уничтожение. */
	CHECK(forma_popup_resolve(window, id) == popup, 7, "resolve закрытой панели");
	CHECK(forma_popup_resolve(window, 0) == NULL, 8, "нулевой id");
	CHECK(forma_popup_resolve(NULL, id) == NULL, 9, "NULL window");
	CHECK(forma_popup_resolve(window, id + 1) == NULL, 10, "чужой id");

	CHECK(forma_popup_set_bounds(popup, 20.0f, 20.0f, 120.0f, 80.0f), 11, "bounds");
	CHECK(forma_popup_open(popup), 12, "open");
	CHECK(forma_popup_resolve(window, id) == popup, 13, "resolve открытой панели");
	CHECK(forma_popup_close(popup), 14, "close");
	CHECK(forma_popup_resolve(window, id) == popup, 15, "resolve после close");

	/* Панель другого окна не разрешается: реестр панелей per-window. */
	FormaFloatWinConfig fcfg = {0};
	fcfg.window.title = forma_string("popup identity satellite");
	fcfg.window.width = 320;
	fcfg.window.height = 240;
	fcfg.focusable = forma_bool(false);
	FormaWindow *sat = forma_floatwin_create(window, &fcfg);
	CHECK(sat != NULL, 16, "спутник создан");
	FormaPopup *sat_popup = forma_popup_create(sat, NULL);
	CHECK(sat_popup != NULL, 17, "panel в спутнике");
	FormaObjectId sat_id = forma_popup_get_id(sat_popup);
	CHECK(sat_id != 0 && sat_id != id, 18, "id панелей различаются");
	CHECK(forma_popup_resolve(window, sat_id) == NULL, 19, "чужая панель не разрешается");
	CHECK(forma_popup_resolve(sat, id) == NULL, 20, "id основной панели не резолвится в спутнике");
	CHECK(forma_popup_resolve(sat, sat_id) == sat_popup, 21, "своя панель спутника");

	/* Уничтожение панели снимает id; адрес может быть переиспользован —
	 * новая панель обязана иметь собственный. */
	CHECK(forma_popup_destroy(sat_popup), 22, "destroy panel спутника");
	CHECK(forma_popup_resolve(sat, sat_id) == NULL, 23, "id уничтоженной панели");
	FormaPopup *reborn = forma_popup_create(sat, NULL);
	CHECK(reborn != NULL, 24, "новая panel по тому же адресу");
	CHECK(forma_popup_get_id(reborn) != sat_id, 25, "новая панель имеет собственный id");
	CHECK(forma_popup_resolve(sat, sat_id) == NULL, 26, "старый id не указывает на новую панель");
	CHECK(forma_popup_destroy(reborn), 27, "destroy reborn");

	forma_window_destroy(sat);
	forma_window_destroy(window);
	/* Опрос по висячему указателю окна недопустим: реестр панелей
	 * window-scoped, после смерти окна панельная идентичность не
	 * запрашивается (см. слояный тест: обёртки инертны). */
	return 0;
}

static int test_popup_owner_death_leaves_no_registry_entry(void) {
	/* Панель, уничтоженная смертью окна, не оставляет записи, которую
	 * разрешал бы позднее созданный реестр: при повторном использовании
	 * адреса id новой панели обязан отличаться (гейт на повторное
	 * использование идентичности). */
	FormaWindow *window = identity_window("popup owner death");
	CHECK(window != NULL, 1, "create window");
	CHECK(identity_root(window) != NULL, 2, "root box");
	FormaPopup *popup = forma_popup_create(window, NULL);
	CHECK(popup != NULL, 3, "panel created");
	FormaObjectId first_id = forma_popup_get_id(popup);
	CHECK(first_id != 0, 4, "id назначен");
	forma_window_destroy(window);

	FormaWindow *again = identity_window("popup owner death again");
	CHECK(again != NULL, 5, "второе окно");
	CHECK(identity_root(again) != NULL, 6, "root second");
	FormaPopup *again_popup = forma_popup_create(again, NULL);
	CHECK(again_popup != NULL, 7, "panel во втором окне");
	CHECK(forma_popup_get_id(again_popup) != first_id, 8, "идентичность не переиспользуется");
	CHECK(forma_popup_resolve(again, first_id) == NULL, 9, "старый id не разрешается");
	CHECK(forma_popup_resolve(again, forma_popup_get_id(again_popup)) == again_popup, 10, "новая панель разрешается");
	CHECK(forma_popup_destroy(again_popup), 11, "destroy second panel");
	forma_window_destroy(again);
	return 0;
}

int forma_test_entry_test_window_identity(int argc, char **argv) {
	(void)argc; (void)argv;
	int codes[] = {
		test_window_identity_assigned_and_stable(),
		test_window_address_reuse_keeps_new_identity(),
		test_window_cascade_invalidates_satellite_id(),
		test_popup_identity_window_scope(),
		test_popup_owner_death_leaves_no_registry_entry()
	};
	for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); ++i) {
		if (codes[i] != 0) return codes[i];
	}
	printf("[OK] window identity tests passed\n");
	return 0;
}
