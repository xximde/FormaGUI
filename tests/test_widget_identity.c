#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include <forma/forma_ui.h>

#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

/*
 * Публичная идентичность виджета (FormaObjectId, forma_widget_get_id,
 * forma_widget_resolve).
 *
 * Контракт зафиксирован в forma_types.h и forma_widget.h:
 *  - идентификатор назначается ядром при создании, монотонен и не
 *    переиспользуется; 0 означает «идентификатор отсутствует»;
 *  - идентификатор не меняется при rename, reparent, detach/attach и
 *    перестройке;
 *  - resolve возвращает объект только живого дерева этого Window: узел в
 *    состоянии отложенного удаления не возвращается (тот же лимб, что у
 *    forma_window_find_widget), а скрытый (detached) виджет возвращается —
 *    скрытие меняет отрисовку, а не время жизни;
 *  - идентификаторы изолированы между окнами: id спутника в основном окне
 *    не разрешается;
 *  - после уничтожения объекта его id перестаёт разрешаться, а новый объект,
 *    получивший освобождённое имя, имеет собственный id — старый дескриптор
 *    в него не резолвится (KD-01, уточнение владельца к §4 брифа этапа IV).
 *
 * Сценарий suite_widget (окна тестов скрыты: FORMA_TEST_WINDOWS_HIDDEN).
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static FormaWindow *identity_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 640, .height = 480));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static FormaWidget *identity_root(FormaWindow *window) {
	return forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
}

static FormaWidget *identity_label(FormaWindow *window, FormaWidget *parent, const char *name) {
	FormaWidget *label = forma_label_create(window,
		forma_label_config(.text = forma_string("identity")));
	if (!label) return NULL;
	if (name && !forma_widget_set_name(label, name)) {
		forma_widget_destroy(label);
		return NULL;
	}
	if (parent && !forma_widget_add(parent, label)) {
		forma_widget_destroy(label);
		return NULL;
	}
	return label;
}

/* --- наблюдение изнутри активной mutation scope --------------------------- */

static FormaWindow *s_window;
static FormaWidget *s_victim;
static FormaObjectId s_victim_id;
static long long s_delete_accepted, s_resolves_while_pending, s_finds_while_pending;

static FormaUIResult probe_pending_identity(FormaWidget *parent, void *userdata) {
	(void)parent;
	(void)userdata;
	s_delete_accepted = forma_widget_delete(s_victim) ? 1 : 0;
	/* id снимается здесь, пока объект жив: коммит Removal освобождает его до
	 * выхода из сессии, и читать поля мёртвого виджета позже нельзя. */
	s_victim_id = forma_widget_get_id(s_victim);
	s_resolves_while_pending = forma_widget_resolve(s_window, s_victim_id) == s_victim;
	s_finds_while_pending = forma_window_find_widget(s_window, "id_pend") == s_victim;
	return forma_ui_success();
}

static int test_identity_assigned_and_stable(void) {
	FormaWindow *window = identity_window("identity stable");
	CHECK(window != NULL, 1, "create window");
	FormaWidget *root = identity_root(window);
	CHECK(root != NULL && forma_window_set_root(window, root), 2, "root box");

	FormaWidget *label = identity_label(window, root, "id_a");
	CHECK(label != NULL, 3, "label");
	FormaObjectId id = forma_widget_get_id(label);
	CHECK(id != 0, 4, "id назначен");
	CHECK(forma_widget_get_id(NULL) == 0, 5, "NULL widget -> 0");
	CHECK(forma_widget_get_id(label) == id, 6, "id устойчив между чтениями");

	FormaWidget *other = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(60.0f)));
	CHECK(other != NULL, 7, "second box");
	CHECK(forma_widget_add(root, other), 8, "add second box");
	CHECK(forma_widget_get_id(other) != id, 9, "разные объекты -> разные id");

	/* rename, reparent, detach/attach и кадр пересборки идентичность не двигают. */
	CHECK(forma_widget_set_name(label, "id_b"), 10, "rename");
	CHECK(forma_widget_get_id(label) == id, 11, "id после rename");
	CHECK(forma_widget_reparent(label, other), 12, "reparent");
	CHECK(forma_widget_get_id(label) == id, 13, "id после reparent");
	CHECK(forma_widget_detach(label), 14, "detach");
	CHECK(forma_widget_get_id(label) == id, 15, "id после detach");
	CHECK(forma_widget_attach(label), 16, "attach");
	CHECK(forma_widget_get_id(label) == id, 17, "id после attach");

	forma_window_render(window);
	CHECK(forma_widget_get_id(label) == id, 18, "id после кадра");
	CHECK(forma_widget_resolve(window, id) == label, 19, "resolve после кадра");

	forma_window_destroy(window);
	return 0;
}

static int test_resolve_argument_contract(void) {
	FormaWindow *window = identity_window("resolve args");
	CHECK(window != NULL, 1, "create window");
	FormaWidget *root = identity_root(window);
	CHECK(root != NULL && forma_window_set_root(window, root), 2, "root box");
	FormaWidget *label = identity_label(window, root, "id_r");
	CHECK(label != NULL, 3, "label");
	FormaObjectId id = forma_widget_get_id(label);

	CHECK(forma_widget_resolve(window, id) == label, 4, "resolve живого");
	CHECK(forma_widget_resolve(NULL, id) == NULL, 5, "NULL window");
	CHECK(forma_widget_resolve(window, 0) == NULL, 6, "нулевой id");
	CHECK(forma_widget_resolve(window, id + 1) == NULL, 7, "чужой id");

	/* Скрытый (detached) виджет разрешается: скрытие — не уничтожение. */
	CHECK(forma_widget_detach(label), 8, "detach");
	CHECK(forma_widget_resolve(window, id) == label, 9, "resolve скрытого виджета");
	CHECK(forma_widget_attach(label), 10, "attach");

	forma_window_destroy(window);
	return 0;
}

static int test_resolve_window_scope_isolation(void) {
	FormaWindow *window = identity_window("resolve scope");
	CHECK(window != NULL, 1, "create window");
	FormaWidget *root = identity_root(window);
	CHECK(root != NULL && forma_window_set_root(window, root), 2, "root box");
	FormaWidget *label = identity_label(window, root, "id_scope");
	CHECK(label != NULL, 3, "label");

	FormaFloatWinConfig fcfg = {0};
	fcfg.window.title = forma_string("resolve scope satellite");
	fcfg.window.width = 320;
	fcfg.window.height = 240;
	fcfg.focusable = forma_bool(false);
	FormaWindow *sat = forma_floatwin_create(window, &fcfg);
	CHECK(sat != NULL, 4, "спутник создан");
	FormaWidget *sat_root = forma_box_create(sat, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	CHECK(sat_root != NULL, 5, "root спутника");

	FormaObjectId local = forma_widget_get_id(label);
	FormaObjectId remote = forma_widget_get_id(sat_root);
	CHECK(local != 0 && remote != 0 && local != remote, 6, "id различаются");
	/* Каждое окно разрешает только свои идентификаторы. */
	CHECK(forma_widget_resolve(window, remote) == NULL, 7, "id спутника в основном окне");
	CHECK(forma_widget_resolve(sat, local) == NULL, 8, "id основного окна в спутнике");
	CHECK(forma_widget_resolve(sat, remote) == sat_root, 9, "свой id спутника");

	/* Одно и то же имя в двух окнах — два разных объекта с разными id. */
	FormaWidget *sat_label = identity_label(sat, sat_root, "id_scope");
	CHECK(sat_label != NULL, 10, "label в спутнике с тем же именем");
	CHECK(forma_widget_get_id(sat_label) != local, 11, "переиспользование имени -> новый id");
	CHECK(forma_window_find_widget(window, "id_scope") == label, 12, "владелец имени в основном окне");
	CHECK(forma_window_find_widget(sat, "id_scope") == sat_label, 13, "владелец имени в спутнике");

	forma_window_destroy(sat);
	forma_window_destroy(window);
	return 0;
}

static int test_pending_delete_does_not_resolve(void) {
	FormaWindow *window = identity_window("pending delete");
	CHECK(window != NULL, 1, "create window");
	FormaWidget *root = identity_root(window);
	CHECK(root != NULL && forma_window_set_root(window, root), 2, "root box");
	FormaWidget *victim = identity_label(window, root, "id_pend");
	CHECK(victim != NULL, 3, "victim");

	s_window = window;
	s_victim = victim;
	s_delete_accepted = s_resolves_while_pending = s_finds_while_pending = -1;
	FormaUIComponent comp = { .build = probe_pending_identity, .userdata = NULL };
	FormaUIResult r = forma_ui_add(root, FuiBox(
		.size.height = forma_size_fixed(10.0f), FuiChildren(FuiComponent(&comp))));
	CHECK(forma_ui_ok(r), 4, "component-сессия build");
	CHECK(s_delete_accepted == 1, 5, "delete в scope принят");
	/* Лимб pending-delete: объект ещё жив, но коммит не выполнен — ни resolve,
	 * ни find_widget его не возвращают (forma_window_find_widget, то же
	 * правило). */
	CHECK(s_resolves_while_pending == 0, 6, "pending-delete не разрешается");
	CHECK(s_finds_while_pending == 0, 7, "pending-delete не находится по имени");
	CHECK(forma_widget_resolve(window, s_victim_id) == NULL, 8, "после коммита id устарел");
	CHECK(s_victim_id != 0, 9, "id был назначен (иначе проверка 8 тривиальна)");

	forma_window_destroy(window);
	return 0;
}

static int test_destroyed_id_goes_stale_and_name_reuses(void) {
	FormaWindow *window = identity_window("stale id");
	CHECK(window != NULL, 1, "create window");
	FormaWidget *root = identity_root(window);
	CHECK(root != NULL && forma_window_set_root(window, root), 2, "root box");

	FormaWidget *first = identity_label(window, root, "id_reuse");
	CHECK(first != NULL, 3, "первый владелец имени");
	FormaObjectId first_id = forma_widget_get_id(first);
	CHECK(forma_widget_delete(first), 4, "delete attached (немедленное освобождение)");
	CHECK(forma_widget_resolve(window, first_id) == NULL, 5, "уничтоженный id не разрешается");
	CHECK(forma_window_find_widget(window, "id_reuse") == NULL, 6, "имя освобождено");

	/* Переиспользование имени разрешено, но новый объект обязан иметь
	 * собственный идентификатор, и старый дескриптор в него резолвиться не
	 * должен. */
	FormaWidget *second = identity_label(window, root, "id_reuse");
	CHECK(second != NULL, 7, "имя переиспользовано");
	FormaObjectId second_id = forma_widget_get_id(second);
	CHECK(second_id != 0 && second_id != first_id, 8, "новый объект имеет собственный id");
	CHECK(forma_widget_resolve(window, second_id) == second, 9, "новый id разрешается");
	CHECK(forma_widget_resolve(window, first_id) != second, 10, "старый id не указывает на новый объект");

	/* То же для пути destroy после detach (linked-узел destroy отвергает). */
	FormaWidget *third = identity_label(window, root, "id_destroy");
	CHECK(third != NULL, 11, "third");
	FormaObjectId third_id = forma_widget_get_id(third);
	CHECK(forma_widget_detach(third), 12, "detach");
	CHECK(!forma_widget_destroy(third), 13, "destroy linked-узла отвергается");
	CHECK(forma_widget_delete(third), 14, "delete освобождает имя");
	CHECK(forma_widget_resolve(window, third_id) == NULL, 15, "id после delete устарел");
	CHECK(forma_window_find_widget(window, "id_destroy") == NULL, 16, "имя после delete свободно");

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_widget_identity(int argc, char **argv) {
	(void)argc; (void)argv;
	int codes[] = {
		test_identity_assigned_and_stable(),
		test_resolve_argument_contract(),
		test_resolve_window_scope_isolation(),
		test_pending_delete_does_not_resolve(),
		test_destroyed_id_goes_stale_and_name_reuses()
	};
	for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); ++i) {
		if (codes[i] != 0) return codes[i];
	}
	printf("[OK] widget identity tests passed\n");
	return 0;
}
