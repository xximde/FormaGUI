#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "core/components/tooltip/forma_tooltip_internal.h"
#include "core/object/forma_object_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Декларативные метаполя .draggable и .meta_titlebar_self: применение через
 * существующие императивные API (forma_widget_set_draggable /
 * forma_window_set_custom_titlebar), дефолт false не трогает состояние,
 * конфликт двух titlebar-назначений в одном описании — FORMA_UI_ERR_META
 * до создания виджетов, откат неудачной сборки безопасен (уничтожение
 * виджета-titlebar само возвращает native decorations), императивный путь
 * и маршрутизация событий внутри titlebar не регрессируют.
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

/* Вариант с уничтожением окна: ранний выход без destroy ломает последующие
 * forma_window_create в остальных сценариях. */
#define CHECK_D(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); forma_window_destroy(window); return (code); } } while (0)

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

static void forma_test_push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void forma_test_push_button(int button, bool down, float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.button = (Uint8)button;
	event.button.x = x;
	event.button.y = y;
	event.button.clicks = 1;
	event.button.down = down;
	SDL_PushEvent(&event);
}

static const FormaPlatformHitRegion *forma_test_region(const FormaWindow *window, const FormaWidget *widget) {
	FormaObjectId id = forma_object_id(&widget->object);
	for (size_t i = 0; i < window->hit_region_count; i++)
		if (window->hit_regions[i].id == id) return &window->hit_regions[i];
	return NULL;
}

static bool forma_test_center(const FormaWidget *widget, float *x, float *y) {
	FormaRect bounds;
	if (!forma_widget_get_bounds(widget, &bounds)) return false;
	*x = bounds.x + bounds.width * 0.5f;
	*y = bounds.y + bounds.height * 0.5f;
	return true;
}

static void forma_test_click_cb(FormaWidget *widget, void *userdata) {
	(void)widget;
	(*(int *)userdata)++;
}

/* Появление tooltip при задержке 0: кадр с входом ставит pending, следующий
 * кадр показывает. */
static int forma_test_show_tooltip(FormaWindow *window) {
	if (window->tooltip->visible) return 0;
	for (int i = 0; i < 8; i++) {
		forma_window_render(window);
		if (window->tooltip->visible) return 0;
	}
	return 1;
}

/* --- 1. .draggable=true применяется; без поля — false ---------------------- */

static int test_draggable_applies(void) {
	FormaWindow *window = forma_test_window("ui meta draggable");
	CHECK_D(window != NULL, 10, "create window");

	FormaWidget *marked = NULL, *plain = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiLabel(.text = forma_string("Drag"), .draggable = forma_bool(true), .out = &marked),
			FuiLabel(.text = forma_string("Plain"), .out = &plain))));
	CHECK_D(forma_ui_ok(result), 11, "forma_ui_build");
	CHECK_D(marked != NULL && plain != NULL, 12, ".out заполнен");
	CHECK_D(forma_widget_is_draggable(marked), 13, ".draggable=true применён");
	CHECK_D(!forma_widget_is_draggable(plain), 14, "без поля состояние по умолчанию");

	forma_window_destroy(window);
	return 0;
}

/* --- 2. .meta_titlebar_self=true назначает узел; регион draggable ---------- */

static int test_titlebar_assigns(void) {
	FormaWindow *window = forma_test_window("ui meta titlebar");
	CHECK_D(window != NULL, 20, "create window");
	CHECK_D(forma_window_get_custom_titlebar(window) == NULL, 21, "изначально native decorations");

	/* Метаполе на корне: назначается корень. Корневой Box занимает всю
	 * клиентскую область (height-hint root'а не ограничивает layout) —
	 * проверяется только факт назначения и draggable региона. */
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.meta_titlebar_self = forma_bool(true),
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	CHECK_D(forma_ui_ok(result), 22, "forma_ui_build");
	CHECK_D(forma_window_get_custom_titlebar(window) == result.root, 23, "root назначен titlebar");

	forma_window_render(window);
	const FormaPlatformHitRegion *root_region = forma_test_region(window, result.root);
	CHECK_D(root_region != NULL && root_region->draggable, 24, "titlebar — draggable region");
	forma_window_destroy(window);

	/* Метаполе на ребёнке fill/fill корня: полоса 30px, child не наследует
	 * draggable — как в императивном примере test_hit_testing. */
	window = forma_test_window("ui meta titlebar child");
	CHECK_D(window != NULL, 25, "create window (child)");

	FormaWidget *label = NULL;
	result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiBox(.meta_titlebar_self = forma_bool(true),
				.direction = FORMA_DIRECTION_HORIZONTAL,
				.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
				.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			FuiChildren(
				FuiLabel(.text = forma_string("Title"), .out = &label))))));
	CHECK_D(forma_ui_ok(result), 26, "forma_ui_build");
	FormaWidget *bar = forma_window_get_custom_titlebar(window);
	CHECK_D(bar != NULL && bar != result.root, 27, "назначен узел с метаполем");

	forma_window_render(window);
	const FormaPlatformHitRegion *region = forma_test_region(window, bar);
	CHECK_D(region != NULL && region->draggable, 28, "titlebar — draggable region");
	CHECK_D(fabsf(region->width - 800.0f) < 0.6f && fabsf(region->height - 30.0f) < 0.6f,
		29, "геометрия titlebar 800x30");
	const FormaPlatformHitRegion *label_region = forma_test_region(window, label);
	CHECK_D(label_region != NULL && !label_region->draggable, 210, "child не наследует draggable");

	forma_window_destroy(window);
	return 0;
}

/* --- 3. Обычная сборка без meta-поля не меняет titlebar -------------------- */

static int test_build_without_meta(void) {
	FormaWindow *window = forma_test_window("ui meta none");
	CHECK_D(window != NULL, 30, "create window");

	for (int i = 0; i < 2; i++) {
		FormaUIResult result = forma_ui_build(window, FuiBox(
				.size.width = forma_size_fill(), .size.height = forma_size_fill(),
				.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
			FuiChildren(
				FuiLabel(.text = forma_string("Body")))));
		CHECK_D(forma_ui_ok(result), 31, "forma_ui_build");
		CHECK_D(forma_window_get_custom_titlebar(window) == NULL, 32, "titlebar не назначен");
	}

	forma_window_destroy(window);
	return 0;
}

/* --- 4. Два meta_titlebar_self в одном описании — ERR_META ----------------- */

static int test_titlebar_conflict(void) {
	FormaWindow *window = forma_test_window("ui meta conflict");
	CHECK_D(window != NULL, 40, "create window");

	FormaWidget *out_probe = (FormaWidget *)&window->tree;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.meta_titlebar_self = forma_bool(true),
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiBox(.meta_titlebar_self = forma_bool(true),
				.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
				.out = &out_probe))));
	CHECK_D(result.error == FORMA_UI_ERR_META, 41, "конфликт диагностирован");
	CHECK_D(strcmp(forma_ui_error_name(result.error), "FORMA_UI_ERR_META") == 0, 42, "имя ошибки");
	CHECK_D(result.kind == FORMA_UI_BOX && result.depth == 1 && result.child_index == 0,
		43, "диагностика указывает на второй узел");
	CHECK_D(result.root == NULL, 44, "корня нет");
	CHECK_D(forma_window_get_custom_titlebar(window) == NULL, 45, "окно не тронуто");
	CHECK_D(out_probe == NULL, 46, ".out очищен");
	CHECK_D(window->tree.count == 0, 47, "ни одного виджета не создано (precheck до create)");

	forma_window_destroy(window);
	return 0;
}

/* --- 5. Отказ сборки после назначения titlebar оставляет окно чистым ------- */

static int test_failure_after_titlebar(void) {
	FormaWindow *window = forma_test_window("ui meta rollback");
	CHECK_D(window != NULL, 50, "create window");

	FormaWidget *out_probe = (FormaWidget *)&window->tree;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.meta_titlebar_self = forma_bool(true),
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiLabel(.text = forma_string("ok")),
			FuiLabel(.text = forma_string("bad"), .weight = forma_float(-1.0f), .out = &out_probe))));
	CHECK_D(result.error == FORMA_UI_ERR_PROPERTY, 51, "отказ на weight<0");
	CHECK_D(result.depth == 1 && result.child_index == 1, 52, "диагностика плохого узла");
	CHECK_D(forma_window_get_custom_titlebar(window) == NULL, 53, "native decorations возвращены");
	CHECK_D(out_probe == NULL, 54, ".out очищен");
	CHECK_D(window->tree.count == 0, 55, "поддерево удалено целиком");

	forma_window_destroy(window);
	return 0;
}

/* --- 6. Удаление назначенного titlebar безопасно --------------------------- */

static int test_delete_titlebar(void) {
	FormaWindow *window = forma_test_window("ui meta delete");
	CHECK_D(window != NULL, 60, "create window");

	FormaUIResult result = forma_ui_build(window, FuiBox(
			.meta_titlebar_self = forma_bool(true),
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	CHECK_D(forma_ui_ok(result), 61, "forma_ui_build");
	FormaWidget *bar = result.root;
	FormaObjectId bar_id = forma_object_id(&bar->object);
	CHECK_D(forma_window_get_custom_titlebar(window) == bar, 62, "titlebar назначен");

	CHECK_D(forma_widget_delete(bar), 63, "delete titlebar");
	CHECK_D(forma_window_get_custom_titlebar(window) == NULL, 64, "висячего указателя нет");
	CHECK_D(!forma_window_widget_valid(window, bar_id), 65, "виджет уничтожен");
	forma_window_render(window);

	forma_window_destroy(window);
	return 0;
}

/* --- 7. Императивное назначение продолжает работать ------------------------ */

static int test_imperative_api(void) {
	FormaWindow *window = forma_test_window("ui meta imperative");
	CHECK_D(window != NULL, 70, "create window");

	FormaWidget *label = NULL, *button = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiLabel(.text = forma_string("L"), .out = &label),
			FuiButton(.text = forma_string("B"), .out = &button))));
	CHECK_D(forma_ui_ok(result), 71, "forma_ui_build");
	CHECK_D(button != NULL, 710, ".out кнопки");
	CHECK_D(forma_window_set_custom_titlebar(window, label), 72, "императивное назначение");
	CHECK_D(forma_window_get_custom_titlebar(window) == label, 73, "императивный titlebar жив");

	/* Повторная декларативная сборка с метаполем заменяет императивное
	 * назначение (replace-семантика повторного императивного вызова).
	 * Прежнее дерево уничтожено — императивный replace делается на новом
	 * дереве, stale-указатели не разыменовываются. */
	FormaUIResult second = forma_ui_build(window, FuiBox(
			.meta_titlebar_self = forma_bool(true),
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	CHECK_D(forma_ui_ok(second), 74, "повторная сборка");
	CHECK_D(forma_window_get_custom_titlebar(window) == second.root, 75, "декларативный replace");

	FormaWidget *replacement = NULL;
	FormaUIResult added = forma_ui_add(second.root, FuiLabel(.text = forma_string("New"), .out = &replacement));
	CHECK_D(forma_ui_ok(added), 76, "forma_ui_add в новое дерево");
	CHECK_D(forma_window_set_custom_titlebar(window, replacement), 77, "императивный replace");
	CHECK_D(forma_window_get_custom_titlebar(window) == replacement, 78, "замена видна");

	forma_window_destroy(window);
	return 0;
}

/* --- 8. Сочетание полей: draggable label внутри titlebar, клики живы ------- */

static int test_combined_fields(void) {
	FormaWindow *window = forma_test_window("ui meta combined");
	CHECK_D(window != NULL, 80, "create window");

	int clicks = 0;
	FormaWidget *label = NULL, *button = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.meta_titlebar_self = forma_bool(true),
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiLabel(.text = forma_string("ShadowsocksWrapper"), .draggable = forma_bool(true),
				.size.width = forma_size_fill(), .out = &label),
			FuiButton(.text = forma_string("X"), .size.width = forma_size_fixed(60.0f),
				.size.height = forma_size_fixed(20.0f), .on_click = forma_test_click_cb,
				.userdata = &clicks, .out = &button))));
	CHECK_D(forma_ui_ok(result), 81, "forma_ui_build");
	CHECK_D(forma_window_get_custom_titlebar(window) == result.root, 82, "titlebar назначен");
	CHECK_D(forma_widget_is_draggable(label), 83, "label draggable");

	forma_window_render(window);
	const FormaPlatformHitRegion *bar_region = forma_test_region(window, result.root);
	const FormaPlatformHitRegion *label_region = forma_test_region(window, label);
	const FormaPlatformHitRegion *button_region = forma_test_region(window, button);
	CHECK_D(bar_region != NULL && bar_region->draggable, 84, "titlebar draggable");
	CHECK_D(label_region != NULL && label_region->draggable, 85, "draggable label — draggable region");
	CHECK_D(button_region != NULL && !button_region->draggable, 86, "interactive child не перетаскивает");

	float x, y;
	CHECK_D(forma_test_center(button, &x, &y), 87, "bounds кнопки");
	forma_test_push_motion(x, y);
	forma_test_push_button(SDL_BUTTON_LEFT, true, x, y);
	forma_window_render(window);
	forma_test_push_button(SDL_BUTTON_LEFT, false, x, y);
	forma_window_render(window);
	CHECK_D(clicks == 1, 88, "клик внутри titlebar маршрутизируется в кнопку");

	forma_window_destroy(window);
	return 0;
}

/* --- 9. Tooltip на draggable виджете не регрессирует ----------------------- */

static int test_tooltip_on_draggable(void) {
	FormaWindow *window = forma_test_window("ui meta tooltip");
	CHECK_D(window != NULL, 90, "create window");

	FormaTooltipStyle style = {0};
	style.delay = forma_duration_ms(0.0f);
	CHECK_D(forma_window_set_tooltip_style(window, &style), 91, "delay 0");

	FormaWidget *label = NULL;
	FormaUIResult result = forma_ui_build(window, FuiBox(
			.meta_titlebar_self = forma_bool(true),
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		FuiChildren(
			FuiLabel(.text = forma_string("Hover me"), .draggable = forma_bool(true), .tooltip = forma_string("Hint"),
				.out = &label))));
	CHECK_D(forma_ui_ok(result), 92, "forma_ui_build");
	forma_window_render(window);

	float x, y;
	CHECK_D(forma_test_center(label, &x, &y), 93, "bounds label");
	forma_test_push_motion(x, y);
	forma_window_render(window);
	CHECK_D(window->tooltip->owner_id == forma_object_id(&label->object), 94, "hover на draggable label");
	CHECK_D(forma_test_show_tooltip(window) == 0, 95, "tooltip показан");
	CHECK_D(window->tooltip->visible, 96, "состояние visible");

	forma_test_push_motion(400.0f, 300.0f);
	forma_window_render(window);
	CHECK_D(!window->tooltip->visible, 97, "tooltip закрылся после ухода");

	forma_window_destroy(window);
	return 0;
}

/* --- 10. Повторная сборка корректно перепривязывает titlebar --------------- */

static int test_rebuild_titlebar(void) {
	FormaWindow *window = forma_test_window("ui meta rebuild");
	CHECK_D(window != NULL, 100, "create window");

	FormaUIResult first = forma_ui_build(window, FuiBox(
			.meta_titlebar_self = forma_bool(true),
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	CHECK_D(forma_ui_ok(first), 101, "первая сборка");
	FormaObjectId first_id = forma_object_id(&first.root->object);

	FormaUIResult second = forma_ui_build(window, FuiBox(
			.meta_titlebar_self = forma_bool(true),
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	CHECK_D(forma_ui_ok(second), 102, "вторая сборка");
	CHECK_D(forma_window_get_custom_titlebar(window) == second.root, 103, "titlebar перепривязан");
	CHECK_D(!forma_window_widget_valid(window, first_id), 104, "первый titlebar уничтожен");

	forma_window_render(window);
	const FormaPlatformHitRegion *region = forma_test_region(window, second.root);
	CHECK_D(region != NULL && region->draggable, 105, "регион нового titlebar draggable");

	forma_window_destroy(window);
	return 0;
}

/* --- 11. Метаполя в forma_ui_add и forma_ui_popup -------------------------- */

static int test_add_and_popup_meta(void) {
	FormaWindow *window = forma_test_window("ui meta add popup");
	CHECK_D(window != NULL, 110, "create window");

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	CHECK_D(root != NULL && forma_window_set_root(window, root), 111, "императивный root");

	FormaWidget *bar = NULL;
	FormaUIResult result = forma_ui_add(root, FuiBox(
		.meta_titlebar_self = forma_bool(true),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.out = &bar));
	CHECK_D(forma_ui_ok(result), 112, "forma_ui_add с метаполем");
	CHECK_D(forma_window_get_custom_titlebar(window) == bar, 113, "add назначил titlebar");

	FormaWidget *popup_bar = NULL;
	FormaUIResult err;
	FormaPopup *popup = forma_ui_popup(window, forma_popup_config(.close_on_escape = forma_bool(true)),
		FuiBox(.meta_titlebar_self = forma_bool(true),
			.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(50.0f),
			.out = &popup_bar),
		&err);
	CHECK_D(popup != NULL && forma_ui_ok(err), 114, "forma_ui_popup с метаполем");
	CHECK_D(forma_window_get_custom_titlebar(window) == popup_bar, 115, "popup заменил titlebar");

	CHECK_D(forma_popup_destroy(popup), 116, "popup_destroy");
	CHECK_D(forma_window_get_custom_titlebar(window) == NULL, 117, "уничтожение контента само сняло titlebar");

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_ui_meta(int argc, char **argv) {
    (void)argc; (void)argv;
	const struct {
		const char *name;
		int (*fn)(void);
	} tests[] = {
		{"draggable_applies", test_draggable_applies},
		{"titlebar_assigns", test_titlebar_assigns},
		{"build_without_meta", test_build_without_meta},
		{"titlebar_conflict", test_titlebar_conflict},
		{"failure_after_titlebar", test_failure_after_titlebar},
		{"delete_titlebar", test_delete_titlebar},
		{"imperative_api", test_imperative_api},
		{"combined_fields", test_combined_fields},
		{"tooltip_on_draggable", test_tooltip_on_draggable},
		{"rebuild_titlebar", test_rebuild_titlebar},
		{"add_and_popup_meta", test_add_and_popup_meta}
	};

	int failed = 0;
	for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
		int code = tests[i].fn();
		if (code != 0) {
			fprintf(stderr, "FAIL %s: %d\n", tests[i].name, code);
			failed++;
		}
	}
	if (failed) {
		fprintf(stderr, "test_ui_meta: %d failed\n", failed);
		return 1;
	}
	printf("test_ui_meta: %zu passed\n", sizeof(tests) / sizeof(tests[0]));
	return 0;
}
