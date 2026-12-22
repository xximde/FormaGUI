#include <stdio.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"

/*
 * SONUS B6/B7: декларативный слой FUI.
 *
 * B6: forma_ui_config_present для FORMA_UI_COMPONENT разыменовывает
 * node->component->component->build без проверки component->component:
 * FuiComponent(NULL) (component-функция не задана) приводит к NULL
 * dereference. Ожидание: FORMA_UI_ERR_CONFIG_MISSING без краха.
 *
 * B7: forma_ui_validate_titlebar рекурсивно спускается по children до
 * любой глубины ДО проверки FORMA_UI_MAX_DEPTH (в отличие от
 * forma_ui_child, где проверка есть). Циклический дескриптор, собранный
 * через публичный API (static-объекты с self-ссылкой), даёт бесконечную
 * рекурсию и переполнение стека. Ожидание: FORMA_UI_ERR_DEPTH без краха;
 * легальная вложенность до предела сохраняется.
 */

static FormaWindow *forma_test_window(const char *title) {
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

/* ---------- B6: FuiComponent(NULL) ---------- */

static int test_component_null(void) {
	FormaWindow *window = forma_test_window("B6 component null");
	if (!window) return 1;
	FormaUIResult result = forma_ui_build(window, FuiBox(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		FuiChildren(FuiComponent(NULL))
	));
	if (result.error != FORMA_UI_ERR_CONFIG_MISSING) {
		fprintf(stderr, "B6: error %d, expected FORMA_UI_ERR_CONFIG_MISSING\n", (int)result.error);
		forma_window_destroy(window);
		return 2;
	}
	if (result.root != NULL) {
		fprintf(stderr, "B6: root not NULL on failure\n");
		forma_window_destroy(window);
		return 3;
	}
	forma_window_destroy(window);
	return 0;
}

/* ---------- B7: циклический дескриптор ---------- */

static const FormaUINode b7_cyclic_node;
static const FormaUINode *const b7_cyclic_items[] = {&b7_cyclic_node};
static const FormaUIChildren b7_cyclic_children = {.items = b7_cyclic_items, .count = 1};
static const FormaUIBoxNode b7_cyclic_box = {
	.size.width = {.mode = FORMA_SIZE_FILL, .set = true},
	.size.height = {.mode = FORMA_SIZE_FILL, .set = true},
	.children = &b7_cyclic_children
};
static const FormaUINode b7_cyclic_node = {.kind = FORMA_UI_BOX, .box = &b7_cyclic_box};

static int test_cyclic_descriptor(void) {
	FormaWindow *window = forma_test_window("B7 cyclic descriptor");
	if (!window) return 1;
	/* Контракт отката build (test_ui CHECK 154/185/259, forma_ui.h «окно
	 * остаётся без корня»): отказ preflight с установленным корнем обязан
	 * оставить окно без корня — до фикса B7 precheck-отказ возвращался
	 * раньше rollback-ветки и прежний корень выживал. */
	FormaWidget *prior = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!prior || !forma_window_set_root(window, prior)) { forma_window_destroy(window); return 1; }
	FormaUIResult result = forma_ui_build(window, &b7_cyclic_node);
	if (result.error != FORMA_UI_ERR_DEPTH) {
		fprintf(stderr, "B7 cycle: error %d, expected FORMA_UI_ERR_DEPTH\n", (int)result.error);
		forma_window_destroy(window);
		return 2;
	}
	if (forma_window_get_root(window) != NULL) {
		fprintf(stderr, "B7 cycle: prior root survived failed preflight\n");
		forma_window_destroy(window);
		return 3;
	}
	forma_window_destroy(window);
	return 0;
}

/* ---------- B7: глубокая цепочка 70 > FORMA_UI_MAX_DEPTH ---------- */

static FormaUIBoxNode b7_deep_boxes[70];
static FormaUINode b7_deep_nodes[70];
static const FormaUINode *b7_deep_items[69];
static FormaUIChildren b7_deep_children[69];

static int test_deep_chain(void) {
	for (int i = 0; i < 70; i++) {
		b7_deep_boxes[i] = (FormaUIBoxNode){
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.children = i < 69 ? &b7_deep_children[i] : NULL
		};
		b7_deep_nodes[i] = (FormaUINode){.kind = FORMA_UI_BOX, .box = &b7_deep_boxes[i]};
	}
	for (int i = 0; i < 69; i++) {
		b7_deep_items[i] = &b7_deep_nodes[i + 1];
		b7_deep_children[i] = (FormaUIChildren){.items = &b7_deep_items[i], .count = 1};
	}

	FormaWindow *window = forma_test_window("B7 deep chain");
	if (!window) return 1;
	/* Тот же контракт отката, что и у циклического preflight: отказ с
	 * установленным корнем оставляет окно без корня. */
	FormaWidget *prior = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!prior || !forma_window_set_root(window, prior)) { forma_window_destroy(window); return 1; }
	FormaUIResult result = forma_ui_build(window, &b7_deep_nodes[0]);
	if (result.error != FORMA_UI_ERR_DEPTH) {
		fprintf(stderr, "B7 deep: error %d, expected FORMA_UI_ERR_DEPTH\n", (int)result.error);
		forma_window_destroy(window);
		return 2;
	}
	if (forma_window_get_root(window) != NULL) {
		fprintf(stderr, "B7 deep: prior root survived failed preflight\n");
		forma_window_destroy(window);
		return 3;
	}
	forma_window_destroy(window);
	return 0;
}

/* ---------- B7: легальная вложенность 40 < FORMA_UI_MAX_DEPTH ---------- */

static FormaUIBoxNode b7_legal_boxes[40];
static FormaUINode b7_legal_nodes[40];
static const FormaUINode *b7_legal_items[39];
static FormaUIChildren b7_legal_children[39];

static int test_legal_nesting(void) {
	for (int i = 0; i < 40; i++) {
		b7_legal_boxes[i] = (FormaUIBoxNode){
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.children = i < 39 ? &b7_legal_children[i] : NULL
		};
		b7_legal_nodes[i] = (FormaUINode){.kind = FORMA_UI_BOX, .box = &b7_legal_boxes[i]};
	}
	for (int i = 0; i < 39; i++) {
		b7_legal_items[i] = &b7_legal_nodes[i + 1];
		b7_legal_children[i] = (FormaUIChildren){.items = &b7_legal_items[i], .count = 1};
	}

	FormaWindow *window = forma_test_window("B7 legal nesting");
	if (!window) return 1;
	FormaUIResult result = forma_ui_build(window, &b7_legal_nodes[0]);
	if (result.error != FORMA_UI_OK || !result.root) {
		fprintf(stderr, "B7 legal: error %d, expected FORMA_UI_OK with root\n", (int)result.error);
		forma_window_destroy(window);
		return 2;
	}
	forma_window_render(window);
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_sonus_fui(int argc, char **argv) {
    (void)argc; (void)argv;
	int failures = 0;
	int result;

	if ((result = test_component_null()) != 0) { fprintf(stderr, "FAIL test_component_null (%d)\n", result); failures++; }
	if ((result = test_cyclic_descriptor()) != 0) { fprintf(stderr, "FAIL test_cyclic_descriptor (%d)\n", result); failures++; }
	if ((result = test_deep_chain()) != 0) { fprintf(stderr, "FAIL test_deep_chain (%d)\n", result); failures++; }
	if ((result = test_legal_nesting()) != 0) { fprintf(stderr, "FAIL test_legal_nesting (%d)\n", result); failures++; }

	if (failures == 0) printf("test_sonus_fui: PASS\n");
	return failures == 0 ? 0 : 1;
}
