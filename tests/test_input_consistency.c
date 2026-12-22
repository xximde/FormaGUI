#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

/*
 * 0.9.0-C: согласованность ввода.
 *
 * C1/C2: один pointer action - одна допустимая цель built-in взаимодействия.
 * Гейт (forma_widget_input_allowed / forma_widget_input_release_allowed)
 * сверяет виджет с целью DOWN-edge / владельцем UP-edge кадра, поэтому
 * перекрытый сверху виджет не активируется под нижним, disabled-верхний
 * блокирует нижних, hidden-верхний проваливается, а удалённый в callback
 * не передаёт свой пресс нижнему occupant'у слота.
 *
 * C3: spinner trigger подчиняется общему гейту (подавление окна при
 * перехвате клика scrollbar'ом, overlay, перекрытия), а не отдельному
 * workaround'у.
 *
 * C4: цель Forma dispatch и активация built-in совпадают; повторных
 * click/toggle нет.
 *
 * События инъецируются реальным input pipeline (SDL_PushEvent до
 * forma_window_render).
 */

/* ---------- recorder on_click счётчиков ---------- */

static size_t g_click_a;
static size_t g_click_b;
static size_t g_click_c;

static void forma_test_count_a(FormaWidget *widget, void *userdata) { (void)widget; (void)userdata; g_click_a++; }
static void forma_test_count_b(FormaWidget *widget, void *userdata) { (void)widget; (void)userdata; g_click_b++; }
static void forma_test_count_c(FormaWidget *widget, void *userdata) { (void)widget; (void)userdata; g_click_c++; }

/* ---------- sink: события кадра ---------- */

#define FORMA_TEST_CAPTURE_MAX 512

static FormaEvent g_capture[FORMA_TEST_CAPTURE_MAX];
static size_t g_capture_count;

static void forma_test_sink(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (g_capture_count < FORMA_TEST_CAPTURE_MAX) g_capture[g_capture_count++] = *event;
}

static void forma_test_sink_reset(void) { g_capture_count = 0; }

static bool forma_test_down_target_was(FormaEventType type, const FormaWidget *target) {
	for (size_t i = 0; i < g_capture_count; i++)
		if (g_capture[i].type == type && g_capture[i].target == target) return true;
	return false;
}

/* ---------- инъекция SDL-событий ---------- */

static void forma_test_push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void forma_test_push_button(int button, bool down, float x, float y, int clicks) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.button = (Uint8)button;
	event.button.x = x;
	event.button.y = y;
	event.button.clicks = (Uint8)clicks;
	event.button.down = down;
	SDL_PushEvent(&event);
}

/* Клик с предшествующим motion: кнопочные SDL-события не двигают
 * Nuklear mouse.pos (только clicked_pos), а built-in активация требует
 * hover; реальный ввод всегда несёт motion к точке нажатия. */
static void forma_test_push_click(int button, float x, float y) {
	forma_test_push_motion(x, y);
	forma_test_push_button(button, true, x, y, 1);
	forma_test_push_button(button, false, x, y, 1);
}

/* ---------- фикстуры ---------- */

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
	/* Sink на все сценарии: popup-пробы читают доставленные MOVE-цели. */
	forma_event_core_set_sink(window, forma_test_sink, NULL);
	return window;
}

/* FloatLayout на всё окно: дети позиционируются явно, z-order = порядок add. */
static FormaWidget *forma_test_float_root(FormaWindow *window) {
	FormaWidget *root = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	return root;
}

static FormaWidget *forma_test_button(FormaWindow *window, FormaWidget *parent, float x, float y, float w, float h, size_t *counter) {
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fixed(w), .size.height = forma_size_fixed(h)
	));
	if (!button || !forma_widget_add(parent, button)) return NULL;
	if (!forma_widget_set_position(button, forma_pos_px(x), forma_pos_px(y))) return NULL;
	if (counter && !forma_button_set_on_click(button, counter == &g_click_a ? forma_test_count_a : counter == &g_click_b ? forma_test_count_b : forma_test_count_c, NULL)) return NULL;
	return button;
}

/* Popup спиннера появляется под виджетом; открытость проверяется косвенно:
 * MOVE в зону popup даёт BLOCKED-цель, пока overlay открыт. */
static bool forma_test_spinner_popup_open(FormaWindow *window, float probe_x, float probe_y) {
	forma_test_sink_reset();
	forma_test_push_motion(probe_x, probe_y);
	forma_window_render(window);
	for (size_t i = 0; i < g_capture_count; i++)
		if (g_capture[i].type == FORMA_EVENT_MOUSE_MOVE &&
			g_capture[i].target_kind == FORMA_EVENT_TARGET_BLOCKED) return true;
	return false;
}

/* ---------- C2.1: полное перекрытие - активируется только верхний ---------- */

static int test_overlap_full_top_only(void) {
	FormaWindow *window = forma_test_window("FormaGUI overlap full");
	if (!window) return 10;
	FormaWidget *root = forma_test_float_root(window);
	if (!root) { forma_window_destroy(window); return 11; }

	g_click_a = 0;
	g_click_b = 0;
	FormaWidget *bottom = forma_test_button(window, root, 50, 50, 300, 100, &g_click_a);
	FormaWidget *top = forma_test_button(window, root, 50, 50, 300, 100, &g_click_b);
	if (!bottom || !top) { forma_window_destroy(window); return 12; }

	forma_window_render(window);

	/* Один клик в зоне полного перекрытия: активирован верхний, нижний
	 * молчит; цель Forma dispatch совпадает с активированным (C4). */
	forma_test_sink_reset();
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 200, 100);
	forma_window_render(window);
	if (g_click_b != 1 || g_click_a != 0) { forma_window_destroy(window); return 13; }
	if (!forma_test_down_target_was(FORMA_EVENT_MOUSE_DOWN, top)) { forma_window_destroy(window); return 14; }

	/* Повторный кадр без событий: повторной активации нет. */
	forma_window_render(window);
	if (g_click_b != 1 || g_click_a != 0) { forma_window_destroy(window); return 15; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- C2.2: частичное перекрытие - цель по зоне ---------- */

static int test_overlap_partial(void) {
	FormaWindow *window = forma_test_window("FormaGUI overlap partial");
	if (!window) return 20;
	FormaWidget *root = forma_test_float_root(window);
	if (!root) { forma_window_destroy(window); return 21; }

	g_click_a = 0;
	g_click_b = 0;
	/* bottom x 0..300, top x 150..450: перекрытие x 150..300. */
	FormaWidget *bottom = forma_test_button(window, root, 0, 0, 300, 100, &g_click_a);
	FormaWidget *top = forma_test_button(window, root, 150, 0, 300, 100, &g_click_b);
	if (!bottom || !top) { forma_window_destroy(window); return 22; }

	forma_window_render(window);

	/* Клик в перекрытии: верхний. */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 200, 50);
	forma_window_render(window);
	if (g_click_b != 1 || g_click_a != 0) { forma_window_destroy(window); return 23; }

	/* Клик в зоне только нижнего: нижний. */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 75, 50);
	forma_window_render(window);
	if (g_click_b != 1 || g_click_a != 1) { forma_window_destroy(window); return 24; }

	/* Клик в зоне только верхнего: верхний. */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 400, 50);
	forma_window_render(window);
	if (g_click_b != 2 || g_click_a != 1) { forma_window_destroy(window); return 25; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- C2.3: disabled-верхний блокирует нижних ---------- */

static int test_overlap_disabled_foreground(void) {
	FormaWindow *window = forma_test_window("FormaGUI overlap disabled fg");
	if (!window) return 30;
	FormaWidget *root = forma_test_float_root(window);
	if (!root) { forma_window_destroy(window); return 31; }

	g_click_a = 0;
	FormaWidget *bottom = forma_test_button(window, root, 50, 50, 300, 100, &g_click_a);
	FormaWidget *top = forma_test_button(window, root, 50, 50, 300, 100, NULL);
	if (!bottom || !top) { forma_window_destroy(window); return 32; }
	if (!forma_button_set(top, forma_button_config(.disabled = forma_bool(true)))) { forma_window_destroy(window); return 33; }

	forma_window_render(window);

	/* Клик попадает в disabled-верхний: ни он, ни нижний не активируются. */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 200, 100);
	forma_window_render(window);
	if (g_click_a != 0) { forma_window_destroy(window); return 34; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- C2.4: hidden-верхний проваливается к нижнему ---------- */

static int test_overlap_hidden_foreground(void) {
	FormaWindow *window = forma_test_window("FormaGUI overlap hidden fg");
	if (!window) return 40;
	FormaWidget *root = forma_test_float_root(window);
	if (!root) { forma_window_destroy(window); return 41; }

	g_click_a = 0;
	FormaWidget *bottom = forma_test_button(window, root, 50, 50, 300, 100, &g_click_a);
	FormaWidget *top = forma_test_button(window, root, 50, 50, 300, 100, NULL);
	if (!bottom || !top) { forma_window_destroy(window); return 42; }

	forma_window_render(window);
	if (!forma_widget_detach(top)) { forma_window_destroy(window); return 43; }
	forma_window_render(window);

	/* Detached-верхний не участвует в hit-testing: клик достаётся нижнему. */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 200, 100);
	forma_window_render(window);
	if (g_click_a != 1) { forma_window_destroy(window); return 44; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- C2.5: удаление в callback не передаёт пресс нижнему ---------- */

static void forma_test_delete_self(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (event->type == FORMA_EVENT_MOUSE_DOWN) forma_widget_delete((FormaWidget *)event->target);
}

static int test_overlap_deleted_in_callback(void) {
	FormaWindow *window = forma_test_window("FormaGUI overlap deleted");
	if (!window) return 50;
	FormaWidget *root = forma_test_float_root(window);
	if (!root) { forma_window_destroy(window); return 51; }

	g_click_a = 0;
	FormaWidget *bottom = forma_test_button(window, root, 50, 50, 300, 100, &g_click_a);
	FormaWidget *victim = forma_test_button(window, root, 50, 50, 300, 100, NULL);
	if (!bottom || !victim) { forma_window_destroy(window); return 52; }
	if (!forma_widget_on(victim, FORMA_EVENT_MOUSE_DOWN, forma_test_delete_self, NULL)) { forma_window_destroy(window); return 53; }

	forma_window_render(window);

	/* Пресс принадлежит victim (цель DOWN-edge): его built-in пропущен
	 * traversal'ом, а нижний не перехватывает чужой пресс. */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 200, 100);
	forma_window_render(window);
	if (g_click_a != 0) { forma_window_destroy(window); return 54; }

	/* После физического освобождения клик по тому же месту активирует
	 * нижний ровно один раз. */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 200, 100);
	forma_window_render(window);
	if (g_click_a != 1) { forma_window_destroy(window); return 55; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- C2.6: z-order следует порядку add ---------- */

static int test_overlap_zorder_new_top(void) {
	FormaWindow *window = forma_test_window("FormaGUI overlap zorder");
	if (!window) return 60;
	FormaWidget *root = forma_test_float_root(window);
	if (!root) { forma_window_destroy(window); return 61; }

	g_click_a = 0;
	g_click_b = 0;
	FormaWidget *bottom = forma_test_button(window, root, 50, 50, 300, 100, &g_click_a);
	FormaWidget *top = forma_test_button(window, root, 50, 50, 300, 100, &g_click_b);
	if (!bottom || !top) { forma_window_destroy(window); return 62; }

	forma_window_render(window);
	if (!forma_widget_detach(top)) { forma_window_destroy(window); return 63; }
	FormaWidget *fresh = forma_test_button(window, root, 50, 50, 300, 100, &g_click_c);
	if (!fresh) { forma_window_destroy(window); return 64; }
	g_click_c = 0;
	forma_window_render(window);

	/* Новый последний ребёнок - верхняя цель: клик у него, нижний молчит,
	 * detached прежний верхний событий не получает. */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 200, 100);
	forma_window_render(window);
	if (g_click_c != 1 || g_click_a != 0 || g_click_b != 0) { forma_window_destroy(window); return 65; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- C2.7: перекрытые toggle - ровно одна активация ---------- */

static int test_overlap_toggle_single(void) {
	FormaWindow *window = forma_test_window("FormaGUI overlap toggle");
	if (!window) return 70;
	FormaWidget *root = forma_test_float_root(window);
	if (!root) { forma_window_destroy(window); return 71; }

	FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(100.0f)
	));
	FormaWidget *sw = forma_switch_create(window, forma_switch_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(100.0f)
	));
	if (!checkbox || !sw ||
		!forma_widget_add(root, checkbox) || !forma_widget_add(root, sw)) { forma_window_destroy(window); return 72; }
	if (!forma_widget_set_position(checkbox, forma_pos_px(50.0f), forma_pos_px(50.0f)) ||
		!forma_widget_set_position(sw, forma_pos_px(50.0f), forma_pos_px(50.0f))) { forma_window_destroy(window); return 73; }

	forma_window_render(window);

	/* Клик в перекрытии: переключается только верхний (switch). */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 200, 100);
	forma_window_render(window);
	FormaCheckboxConfig checkbox_state;
	FormaSwitchConfig switch_state;
	if (!forma_checkbox_get(checkbox, &checkbox_state) || !forma_switch_get(sw, &switch_state)) { forma_window_destroy(window); return 74; }
	if (forma_bool_is_set(checkbox_state.checked) && checkbox_state.checked.value) { forma_window_destroy(window); return 75; }
	if (!forma_bool_is_set(switch_state.checked) || !switch_state.checked.value) { forma_window_destroy(window); return 76; }

	/* Повторный кадр: повторного toggle нет. */
	forma_window_render(window);
	if (!forma_checkbox_get(checkbox, &checkbox_state) || !forma_switch_get(sw, &switch_state)) { forma_window_destroy(window); return 77; }
	if ((forma_bool_is_set(checkbox_state.checked) && checkbox_state.checked.value) ||
		!forma_bool_is_set(switch_state.checked) || !switch_state.checked.value) { forma_window_destroy(window); return 78; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- C2.8: release-owner когерентность (кнопка над checkbox) ---------- */

static int test_overlap_release_coherence(void) {
	FormaWindow *window = forma_test_window("FormaGUI overlap release");
	if (!window) return 80;
	FormaWidget *root = forma_test_float_root(window);
	if (!root) { forma_window_destroy(window); return 81; }

	FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config(
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(100.0f)
	));
	if (!checkbox || !forma_widget_add(root, checkbox)) { forma_window_destroy(window); return 82; }
	if (!forma_widget_set_position(checkbox, forma_pos_px(50.0f), forma_pos_px(50.0f))) { forma_window_destroy(window); return 83; }
	g_click_b = 0;
	FormaWidget *top = forma_test_button(window, root, 50, 50, 300, 100, &g_click_b);
	if (!top) { forma_window_destroy(window); return 84; }

	forma_window_render(window);

	/* Жест на верхнем: press-кадр активирует кнопку, checkbox не arm'ится
	 * (чужой DOWN), UP-кадр не активирует checkbox (чужой release-owner). */
	forma_test_push_motion(200, 100);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 200, 100, 1);
	forma_window_render(window);
	if (g_click_b != 1) { forma_window_destroy(window); return 85; }
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 200, 100, 1);
	forma_window_render(window);
	FormaCheckboxConfig checkbox_state;
	if (g_click_b != 1) { forma_window_destroy(window); return 86; }
	if (!forma_checkbox_get(checkbox, &checkbox_state)) { forma_window_destroy(window); return 87; }
	if (forma_bool_is_set(checkbox_state.checked) && checkbox_state.checked.value) { forma_window_destroy(window); return 88; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- C2.9: чужой UP в батче не ломает свежий пресс ---------- */

static int test_release_with_foreign_press(void) {
	FormaWindow *window = forma_test_window("FormaGUI foreign press");
	if (!window) return 90;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 91; }

	FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config(
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(60.0f)
	));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(60.0f)
	));
	if (!checkbox || !button ||
		!forma_widget_add(root, checkbox) || !forma_widget_add(root, button)) { forma_window_destroy(window); return 92; }

	forma_window_render(window);
	g_click_b = 0;
	if (!forma_button_set_on_click(button, forma_test_count_b, NULL)) { forma_window_destroy(window); return 92; }

	/* Жест на checkbox: DOWN-кадр arm'ит. */
	forma_test_push_motion(200, 30);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 200, 30, 1);
	forma_window_render(window);

	/* Один батч: UP checkbox (release-owner = checkbox), затем свежий пресс
	 * на кнопке. Press-гейт кнопки не наследует чужой release-owner:
	 * кнопка активируется своим прессом. Переключения checkbox'а нет:
	 * к концу батча курсор на кнопке, отпускание вне его bounds гасит
	 * активацию (существующая hover-семантика release). */
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 200, 30, 1);
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 400, 90);
	forma_window_render(window);
	if (g_click_b != 1) { forma_window_destroy(window); return 93; }
	FormaCheckboxConfig checkbox_state;
	if (!forma_checkbox_get(checkbox, &checkbox_state)) { forma_window_destroy(window); return 94; }
	if (forma_bool_is_set(checkbox_state.checked) && checkbox_state.checked.value) { forma_window_destroy(window); return 95; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- C3.1: spinner под кнопкой не открывается из-под перекрытия ---------- */

static int test_spinner_overlap_no_open(void) {
	FormaWindow *window = forma_test_window("FormaGUI spinner overlap");
	if (!window) return 100;
	FormaWidget *root = forma_test_float_root(window);
	if (!root) { forma_window_destroy(window); return 101; }

	static const char *items[2] = {"a", "b"};
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(items, 2),
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(60.0f)
	));
	if (!spinner || !forma_widget_add(root, spinner)) { forma_window_destroy(window); return 102; }
	if (!forma_widget_set_position(spinner, forma_pos_px(0.0f), forma_pos_px(0.0f))) { forma_window_destroy(window); return 103; }
	FormaWidget *top = forma_test_button(window, root, 0, 0, 200, 60, NULL);
	if (!top) { forma_window_destroy(window); return 104; }

	forma_window_render(window);

	/* Клик в перекрытии (верхняя кнопка): popup спиннера не открывается. */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 100, 30);
	forma_window_render(window);
	if (forma_test_spinner_popup_open(window, 300, 80)) { forma_window_destroy(window); return 105; }

	/* Клик в зоне только спиннера: popup открывается. */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 300, 30);
	forma_window_render(window);
	if (!forma_test_spinner_popup_open(window, 300, 80)) { forma_window_destroy(window); return 106; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- C3.2: spinner не открывается при перехвате клика scrollbar'ом ---------- */

static int test_spinner_scrollbar_suppression(void) {
	FormaWindow *window = forma_test_window("FormaGUI spinner scrollbar");
	if (!window) return 110;
	FormaWidget *root = forma_test_float_root(window);
	if (!root) { forma_window_destroy(window); return 111; }

	/* Scroller с вертикальным переполнением: полоса в x 790..800, y 0..200.
	 * Spinner - fixed-width ребёнок scroller'а: его правый край лежит ПОД
	 * полосой (FILL-дети сужаются под thickness, fixed - нет), поэтому
	 * strip-регион (leave-фаза контейнера) верхний в зоне полосы. */
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(800.0f), .size.height = forma_size_fixed(200.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!scroller || !forma_widget_add(root, scroller)) { forma_window_destroy(window); return 112; }
	static const char *items[2] = {"a", "b"};
	for (int i = 0; i < 5; i++) {
		FormaWidget *child;
		if (i == 1) {
			child = forma_spinner_create(window, forma_spinner_config(
				.values = forma_spinner_values(items, 2),
				.size.width = forma_size_fixed(800.0f), .size.height = forma_size_fixed(60.0f)
			));
		} else {
			child = forma_button_create(window, forma_button_config(
				.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
			));
		}
		if (!child || !forma_widget_add(scroller, child)) { forma_window_destroy(window); return 113; }
	}

	forma_window_render(window);

	/* Наведение на полосу: routing запоминает scrollbar scope прошлого кадра. */
	forma_test_push_motion(795, 100);
	forma_window_render(window);

	/* Свежий пресс на полосе (DOWN-кадр без UP) перехватывается до
	 * traversal: виджеты окна подавлены на кадр (widgets_disabled), а
	 * UP-edge принадлежит контейнеру (strip-регион с id контейнера),
	 * поэтому спиннер под полосой не открывается ни в press-, ни в
	 * release-фазе (0.9.0-C3). Same-batch клик по полосе - предмет
	 * этапа D2 (first-contact), здесь не проверяется. */
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 795, 100, 1);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 795, 100, 1);
	forma_window_render(window);
	if (forma_test_spinner_popup_open(window, 400, 150)) { forma_window_destroy(window); return 116; }

	/* Контроль: клик по тому же спиннеру вне полосы открывает popup. */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 400, 100);
	forma_window_render(window);
	if (!forma_test_spinner_popup_open(window, 400, 150)) { forma_window_destroy(window); return 117; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- C3.3: popup не открывается во время drag ---------- */

static int test_spinner_drag_no_open(void) {
	FormaWindow *window = forma_test_window("FormaGUI spinner drag");
	if (!window) return 120;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 121; }

	static const char *items[2] = {"a", "b"};
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(items, 2),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	FormaWidget *row = forma_button_create(window, forma_button_config(
		.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	if (!spinner || !row ||
		!forma_widget_add(root, spinner) || !forma_widget_add(root, row)) { forma_window_destroy(window); return 122; }

	forma_window_render(window);

	/* Активный drag по кнопке (y 60..120): клик-edges отсутствуют, popup
	 * спиннера не открывается, хотя кадры идут. */
	forma_test_push_motion(400, 90);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 400, 90, 1);
	forma_window_render(window);
	forma_test_push_motion(430, 90);
	forma_window_render(window);
	forma_test_push_motion(460, 90);
	forma_window_render(window);
	if (forma_test_spinner_popup_open(window, 400, 80)) { forma_window_destroy(window); return 123; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- C3.4: dismiss кликом вне popup ---------- */

static int test_spinner_dismiss_outside(void) {
	FormaWindow *window = forma_test_window("FormaGUI spinner dismiss");
	if (!window) return 130;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 131; }

	static const char *items[2] = {"a", "b"};
	FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config(
		.values = forma_spinner_values(items, 2),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
	));
	if (!spinner || !forma_widget_add(root, spinner)) { forma_window_destroy(window); return 132; }

	forma_window_render(window);

	/* Открытие тем же-кадровым кликом. */
	forma_test_push_motion(400, 30);
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 400, 30);
	forma_window_render(window);
	if (!forma_test_spinner_popup_open(window, 400, 80)) { forma_window_destroy(window); return 133; }

	/* Клик вне popup и вне спиннера закрывает popup. */
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 50, 400);
	forma_window_render(window);
	if (forma_test_spinner_popup_open(window, 400, 80)) { forma_window_destroy(window); return 134; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_input_consistency(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_overlap_full_top_only())) { fprintf(stderr, "test_overlap_full_top_only: FAIL %d\n", code); return code; }
	printf("OK C2: fully overlapped control activates topmost only, Forma target matches (C4)\n");
	if ((code = test_overlap_partial())) { fprintf(stderr, "test_overlap_partial: FAIL %d\n", code); return code; }
	printf("OK C2: partial overlap routes clicks by zone\n");
	if ((code = test_overlap_disabled_foreground())) { fprintf(stderr, "test_overlap_disabled_foreground: FAIL %d\n", code); return code; }
	printf("OK C2: disabled foreground blocks widgets beneath\n");
	if ((code = test_overlap_hidden_foreground())) { fprintf(stderr, "test_overlap_hidden_foreground: FAIL %d\n", code); return code; }
	printf("OK C2: hidden foreground falls through to widget beneath\n");
	if ((code = test_overlap_deleted_in_callback())) { fprintf(stderr, "test_overlap_deleted_in_callback: FAIL %d\n", code); return code; }
	printf("OK C2: widget deleted in callback does not pass its press to the occupant\n");
	if ((code = test_overlap_zorder_new_top())) { fprintf(stderr, "test_overlap_zorder_new_top: FAIL %d\n", code); return code; }
	printf("OK C2: z-order follows add order\n");
	if ((code = test_overlap_toggle_single())) { fprintf(stderr, "test_overlap_toggle_single: FAIL %d\n", code); return code; }
	printf("OK C2: overlapped toggles activate exactly one control\n");
	if ((code = test_overlap_release_coherence())) { fprintf(stderr, "test_overlap_release_coherence: FAIL %d\n", code); return code; }
	printf("OK C2: release-owner coherence keeps foreign gestures off overlaid widgets\n");
	if ((code = test_release_with_foreign_press())) { fprintf(stderr, "test_release_with_foreign_press: FAIL %d\n", code); return code; }
	printf("OK C1: foreign UP in the same batch does not block a fresh press\n");
	if ((code = test_spinner_overlap_no_open())) { fprintf(stderr, "test_spinner_overlap_no_open: FAIL %d\n", code); return code; }
	printf("OK C3: spinner does not open from under an overlapping control, opens in its own zone\n");
	if ((code = test_spinner_scrollbar_suppression())) { fprintf(stderr, "test_spinner_scrollbar_suppression: FAIL %d\n", code); return code; }
	printf("OK C3: spinner honors window-wide suppression on scrollbar press interception\n");
	if ((code = test_spinner_drag_no_open())) { fprintf(stderr, "test_spinner_drag_no_open: FAIL %d\n", code); return code; }
	printf("OK C3: spinner popup stays closed during an active drag\n");
	if ((code = test_spinner_dismiss_outside())) { fprintf(stderr, "test_spinner_dismiss_outside: FAIL %d\n", code); return code; }
	printf("OK C3: outside click dismisses spinner popup\n");

	printf("input consistency: OK\n");
	return 0;
}
