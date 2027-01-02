#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/components/popup/forma_popup_internal.h"
#include "core/object/forma_object_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "platform/platform.h"
#include "forma_test_scope_pin.h"

/*
 * Этап 1 (hardening): Input против overlay-блокировки.
 *
 * Нативный редактор форка активирует edit по NK_INBOX клика и двигает
 * caret/selection сквозь перекрывающие панели; forma_input_enter скрывает
 * от редактора точки, заблокированные для него overlay/щитами кадра.
 *
 * Покрываются требования этапа:
 *  1. Covered Input не получает mouse focus (клик сквозь popup).
 *  2. Selection/caret не двигаются сквозь modal/панель (клик и drag).
 *  3. Активный Input за modal не принимает keyboard input.
 *  4. Input внутри активного modal работает (клик + ввод).
 *  5. Закрытие modal восстанавливает фокус владельца (Input).
 *  6. Popup не блокирует посторонний Input вне своей области.
 *  7. Обычное редактирование (клик-фокус, ввод, caret) не сломано.
 *  8. Нет рассогласования focus: заблокированный клик не даёт ни edit
 *     claim, ни adoption; активный claim не сбрасывается без причины.
 *
 * Инъекция событий: SDL_PushEvent до forma_window_render. Координаты:
 * root fill без padding, spacing 10, три Input высотой 40 →
 * input0 y0..40, input1 y50..90, input2 y100..140.
 */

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

static void forma_test_push_text(const char *text) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = text;
	SDL_PushEvent(&event);
}

static void forma_test_push_key(SDL_Keycode code, SDL_Keymod mod, bool down) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.key = code;
	event.key.scancode = SDL_GetScancodeFromKey(code, NULL);
	event.key.mod = mod;
	event.key.down = down;
	event.key.repeat = false;
	SDL_PushEvent(&event);
}

static void forma_test_push_escape(void) {
	forma_test_push_key(SDLK_ESCAPE, SDL_KMOD_NONE, true);
	forma_test_push_key(SDLK_ESCAPE, SDL_KMOD_NONE, false);
}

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

/* Три full-width Input по 40 в высоту: y0..40, y50..90, y100..140. */
static bool forma_test_setup(FormaWindow *window, FormaWidget **inputs) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(10.0f)
	));
	if (!root) return false;
	if (!forma_window_set_root(window, root)) return false;
	for (int i = 0; i < 3; i++) {
		inputs[i] = forma_input_create(window, forma_input_config(
			.text = forma_string(""), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
		));
		if (!inputs[i]) return false;
		if (!forma_widget_add(root, inputs[i])) return false;
	}
	return true;
}

/* Клик по виджету: точка — центр его фактического rect. DOWN и UP в
 * разных кадрах (активация edit — по down-edge кадру). */
static bool forma_test_click_widget(FormaWindow *window, FormaWidget *widget) {
	FormaRect rect;
	if (!forma_widget_get_bounds(widget, &rect)) return false;
	float cx = rect.x + rect.width * 0.5f;
	float cy = rect.y + rect.height * 0.5f;
	forma_test_push_motion(cx, cy);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, cx, cy);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, cx, cy);
	forma_window_render(window);
	return true;
}

static bool forma_test_text_is(const FormaWidget *widget, const char *expected) {
	FormaInputConfig config;
	if (!forma_input_get(widget, &config) || !config.text.value) return false;
	return strcmp(config.text.value, expected) == 0;
}

/* ---------- 1. обычное редактирование: гейт не ломает happy path ---------- */

static int test_normal_editing(void) {
	FormaWindow *window = forma_test_window("input overlay normal");
	if (!window) return 1;
	FormaWidget *inputs[3] = {0};
	if (!forma_test_setup(window, inputs)) { forma_window_destroy(window); return 2; }
	forma_window_render(window);

	/* Клик-фокус по видимому Input. */
	if (!forma_test_click_widget(window, inputs[0])) { forma_window_destroy(window); return 3; }
	if (forma_window_get_focused(window) != inputs[0]) { forma_window_destroy(window); return 4; }

	/* Ввод текста. */
	forma_test_push_text("ab");
	forma_window_render(window);
	if (!forma_test_text_is(inputs[0], "ab")) { forma_window_destroy(window); return 5; }

	/* Caret-клик внутри активного Input у начала текста двигает caret в
	 * позицию 0; ввод дописывает слева. */
	forma_test_push_motion(15.0f, 20.0f);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 15.0f, 20.0f);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 15.0f, 20.0f);
	forma_window_render(window);
	forma_test_push_text("c");
	forma_window_render(window);
	if (!forma_test_text_is(inputs[0], "cab")) { forma_window_destroy(window); return 6; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. popup вне области: посторонний Input работает ---------- */

static int test_foreign_input_unblocked(void) {
	FormaWindow *window = forma_test_window("input overlay foreign");
	if (!window) return 10;
	FormaWidget *inputs[3] = {0};
	if (!forma_test_setup(window, inputs)) { forma_window_destroy(window); return 11; }

	FormaPopup *popup = forma_popup_create(window, forma_popup_config());
	if (!popup) { forma_window_destroy(window); return 12; }
	FormaWidget *item = forma_button_create(window, forma_button_config(
		.text = forma_string("item"), .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!item || !forma_widget_add(forma_popup_get_content(popup), item)) { forma_window_destroy(window); return 13; }
	if (!forma_popup_set_bounds(popup, 100.0f, 100.0f, 300.0f, 200.0f)) { forma_window_destroy(window); return 14; }
	forma_window_render(window);
	if (!forma_popup_open(popup)) { forma_window_destroy(window); return 15; }
	forma_window_render(window);

	/* Точки: (200,20) вне popup; (200,120) внутри popup и внутри input2. */
	FormaObjectId id0 = forma_object_id(&inputs[0]->object);
	FormaObjectId id2 = forma_object_id(&inputs[2]->object);
	if (forma_overlay_input_blocked_for(window, id0, 200.0f, 20.0f)) { forma_window_destroy(window); return 16; }
	if (!forma_overlay_input_blocked_for(window, id2, 200.0f, 120.0f)) { forma_window_destroy(window); return 17; }

	/* Посторонний Input получает клик-фокус и ввод. */
	if (!forma_test_click_widget(window, inputs[0])) { forma_window_destroy(window); return 18; }
	if (forma_window_get_focused(window) != inputs[0]) { forma_window_destroy(window); return 19; }
	forma_test_push_text("ok");
	forma_window_render(window);
	if (!forma_test_text_is(inputs[0], "ok")) { forma_window_destroy(window); return 20; }

	/* Popup user-owned: окно его не уничтожает (контракт forma_popup.h). */
	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. covered Input: клик сквозь popup не даёт фокус/claim ---------- */

static int test_covered_input_no_focus(void) {
	FormaWindow *window = forma_test_window("input overlay covered");
	if (!window) return 30;
	FormaWidget *inputs[3] = {0};
	if (!forma_test_setup(window, inputs)) { forma_window_destroy(window); return 31; }

	FormaPopup *popup = forma_popup_create(window, forma_popup_config());
	if (!popup) { forma_window_destroy(window); return 32; }
	FormaWidget *item = forma_button_create(window, forma_button_config(
		.text = forma_string("item"), .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!item || !forma_widget_add(forma_popup_get_content(popup), item)) { forma_window_destroy(window); return 33; }
	if (!forma_popup_set_bounds(popup, 100.0f, 100.0f, 300.0f, 200.0f)) { forma_window_destroy(window); return 34; }
	forma_window_render(window);
	if (!forma_popup_open(popup)) { forma_window_destroy(window); return 35; }
	forma_window_render(window);

	/* Клик по input2 сквозь popup: фокуса нет, claim нет, ввод не доходит.
	 * Точка (250,120) — внутри popup-панели (x100..400) и внутри input2,
	 * вдали от краёв панели и от кнопки item. */
	FormaObjectId id2 = forma_object_id(&inputs[2]->object);
	if (!forma_overlay_input_blocked_for(window, id2, 250.0f, 120.0f)) { forma_window_destroy(window); return 36; }
	forma_test_push_motion(250.0f, 120.0f);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 250.0f, 120.0f);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 250.0f, 120.0f);
	forma_window_render(window);
	/* Второй кадр: adoption edit_focus_id, если бы claim появился. */
	forma_window_render(window);
	if (forma_window_get_focused(window) != NULL) { forma_window_destroy(window); return 37; }

	forma_test_push_text("leak");
	forma_window_render(window);
	if (!forma_test_text_is(inputs[2], "")) { forma_window_destroy(window); return 39; }

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. активный Input под панелью: caret/selection сквозь неё не идут ---------- */

static int test_active_input_no_caret_through_panel(void) {
	FormaWindow *window = forma_test_window("input overlay caret");
	if (!window) return 40;
	FormaWidget *inputs[3] = {0};
	if (!forma_test_setup(window, inputs)) { forma_window_destroy(window); return 41; }
	forma_window_render(window);

	/* Активируем input1, вводим текст; caret в конце. */
	if (!forma_test_click_widget(window, inputs[1])) { forma_window_destroy(window); return 42; }
	forma_test_push_text("hello");
	forma_window_render(window);
	if (!forma_test_text_is(inputs[1], "hello")) { forma_window_destroy(window); return 43; }

	/* Non-modal popup закрывает input1 целиком (y50..250). */
	FormaPopup *popup = forma_popup_create(window, forma_popup_config());
	if (!popup) { forma_window_destroy(window); return 45; }
	FormaWidget *item = forma_button_create(window, forma_button_config(
		.text = forma_string("panel"), .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!item || !forma_widget_add(forma_popup_get_content(popup), item)) { forma_window_destroy(window); return 46; }
	if (!forma_popup_set_bounds(popup, 0.0f, 50.0f, 800.0f, 200.0f)) { forma_window_destroy(window); return 47; }
	forma_window_render(window);
	if (!forma_popup_open(popup)) { forma_window_destroy(window); return 48; }
	forma_window_render(window);

	/* Клик внутрь covered Input у начала текста: caret не двигается —
	 * последующий ввод дописывает в конец ("helloq"); при прохождении
	 * сквозь панель caret ушёл бы в 0 и ввод дал бы "qhello". */
	forma_test_push_motion(15.0f, 70.0f);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 15.0f, 70.0f);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 15.0f, 70.0f);
	forma_window_render(window);
	forma_test_push_text("q");
	forma_window_render(window);
	if (!forma_test_text_is(inputs[1], "helloq")) { forma_window_destroy(window); return 49; }

	/* Drag-selection сквозь панель (от начала до конца строки): выделение
	 * не возникает — ввод дописывает ("helloqz"); при прохождении всё
	 * выделение заменилось бы ("z"). */
	forma_test_push_motion(15.0f, 70.0f);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 15.0f, 70.0f);
	forma_window_render(window);
	forma_test_push_motion(700.0f, 70.0f);
	forma_window_render(window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 700.0f, 70.0f);
	forma_window_render(window);
	forma_test_push_text("z");
	forma_window_render(window);
	if (!forma_test_text_is(inputs[1], "helloqz")) { forma_window_destroy(window); return 51; }

	/* Фокус и claim согласованы: редактирование на месте фокуса продолжается. */
	if (forma_window_get_focused(window) != inputs[1]) { forma_window_destroy(window); return 52; }
	forma_test_push_text("y");
	forma_window_render(window);
	if (!forma_test_text_is(inputs[1], "helloqzy")) { forma_window_destroy(window); return 53; }

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. активный Input за modal: клавиатура не доходит ---------- */

static int test_input_behind_modal_no_keyboard(void) {
	FormaWindow *window = forma_test_window("input overlay modal key");
	if (!window) return 60;
	FormaWidget *inputs[3] = {0};
	if (!forma_test_setup(window, inputs)) { forma_window_destroy(window); return 61; }
	forma_window_render(window);

	if (!forma_test_click_widget(window, inputs[1])) { forma_window_destroy(window); return 62; }
	forma_test_push_text("y");
	forma_window_render(window);
	if (!forma_test_text_is(inputs[1], "y")) { forma_window_destroy(window); return 63; }

	FormaPopup *modal = forma_popup_create(window, forma_popup_config(
		.modal = forma_bool(true), .close_on_escape = forma_bool(true)
	));
	if (!modal) { forma_window_destroy(window); return 64; }
	FormaWidget *item = forma_button_create(window, forma_button_config(
		.text = forma_string("modal"), .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!item || !forma_widget_add(forma_popup_get_content(modal), item)) { forma_window_destroy(window); return 65; }
	if (!forma_popup_set_bounds(modal, 0.0f, 50.0f, 800.0f, 200.0f)) { forma_window_destroy(window); return 66; }
	forma_window_render(window);
	if (!forma_popup_open(modal)) { forma_window_destroy(window); return 67; }
	forma_window_render(window);

	/* Modal scope снимает фокус с Input за modal; ввод не доходит. */
	if (forma_window_get_focused(window) == inputs[1]) { forma_window_destroy(window); return 68; }
	forma_test_push_text("z");
	forma_window_render(window);
	if (!forma_test_text_is(inputs[1], "y")) { forma_window_destroy(window); return 69; }

	forma_popup_destroy(modal);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. Input внутри modal работает; закрытие возвращает фокус ---------- */

static int test_input_inside_modal_and_restore(void) {
	FormaWindow *window = forma_test_window("input overlay modal inside");
	if (!window) return 70;
	FormaWidget *inputs[3] = {0};
	if (!forma_test_setup(window, inputs)) { forma_window_destroy(window); return 71; }
	forma_window_render(window);

	/* Фокус-владелец для восстановления — input1. */
	if (!forma_test_click_widget(window, inputs[1])) { forma_window_destroy(window); return 72; }
	forma_test_push_text("y");
	forma_window_render(window);

	FormaPopup *modal = forma_popup_create(window, forma_popup_config(
		.modal = forma_bool(true), .close_on_escape = forma_bool(true)
	));
	if (!modal) { forma_window_destroy(window); return 73; }
	FormaWidget *host = forma_popup_get_content(modal);
	if (!host) { forma_window_destroy(window); return 74; }
	FormaWidget *popup_input = forma_input_create(window, forma_input_config(
		.text = forma_string(""), .size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!popup_input || !forma_widget_add(host, popup_input)) { forma_window_destroy(window); return 75; }
	if (!forma_popup_set_bounds(modal, 100.0f, 100.0f, 400.0f, 300.0f)) { forma_window_destroy(window); return 76; }
	forma_window_render(window);
	if (!forma_popup_open(modal)) { forma_window_destroy(window); return 77; }
	forma_window_render(window);

	/* Input внутри modal получает клик-фокус и ввод. */
	if (!forma_test_click_widget(window, popup_input)) { forma_window_destroy(window); return 78; }
	if (forma_window_get_focused(window) != popup_input) { forma_window_destroy(window); return 79; }
	forma_test_push_text("q");
	forma_window_render(window);
	if (!forma_test_text_is(popup_input, "q")) { forma_window_destroy(window); return 80; }

	/* Escape закрывает modal: фокус возвращается на input1, ввод продолжается. */
	forma_test_push_escape();
	forma_window_render(window);
	forma_window_render(window);
	if (forma_popup_is_open(modal)) { forma_window_destroy(window); return 81; }
	if (forma_window_get_focused(window) != inputs[1]) { forma_window_destroy(window); return 82; }
	forma_test_push_text("w");
	forma_window_render(window);
	if (!forma_test_text_is(inputs[1], "yw")) { forma_window_destroy(window); return 83; }

	forma_popup_destroy(modal);
	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. K1 (Stage 3): caret/selection через закрытие/повторное
 *              открытие панели и ROM-взаимодействие ----------
 *
 * (б) Состояние caret живёт на overlay-носителе (win->edit, nuklear.h
 * 23339-23341). Закрытие панели снимает носитель с кадрового обхода,
 * повторное открытие создаёт его заново - пином фиксируется, что сегодня
 * caret/selection НЕ переживают close/reopen (в отличие от текста виджета).
 * (в) ROM-взаимодействие forma_input.c:252-269: открытый popup держит
 * NK_WINDOW_ROM на главном окне, а Forma временно снимает ROM вокруг
 * nk_edit_string_keyed_hint, поэтому клавиатура доходит до Input root-дерева.
 * Строки [K1PIN] - сырое наблюдение для diff после K1.
 */

/* K1: метка носителя получается из владения записью (имя больше не
 * идентичность), поэтому сценарий объявляет своё окно один раз. */
static const FormaWindow *g_k1o_owner;

static const struct nk_window *k1o_carrier(struct nk_context *nk, const char *name) {
	return forma_test_scope_carrier(g_k1o_owner, nk, name);
}

static int k1o_overlay_carriers(struct nk_context *nk) {
	return forma_test_scope_count_overlays(g_k1o_owner, nk);
}

static void k1o_log(const char *kase, const char *phase, int frame, struct nk_context *nk,
	const char *carrier_name, const char *text) {
	const struct nk_window *c = k1o_carrier(nk, carrier_name);
	const struct nk_window *root = k1o_carrier(nk, "FormaGUI");
	char first[FORMA_TEST_SCOPE_BUFSIZE];
	if (c) {
		fprintf(stderr, "[K1PIN] case=%s phase=%s frame=%d carrier=%s cursor=%d sel=%d..%d active=%d "
			"goto_end=%d seq=%u flags_rom=%d root_rom=%d order_first=%s text='%s'\n",
			kase, phase, frame, carrier_name, (int)c->edit.cursor, (int)c->edit.sel_start,
			(int)c->edit.sel_end, (int)c->edit.active, (int)c->edit.goto_end, c->seq,
			(c->flags & NK_WINDOW_ROM) ? 1 : 0,
			(root && (root->flags & NK_WINDOW_ROM)) ? 1 : 0,
			forma_test_scope_first(first, sizeof(first), g_k1o_owner, nk),
			text ? text : "");
	} else {
		fprintf(stderr, "[K1PIN] case=%s phase=%s frame=%d carrier=%s ABSENT root_rom=%d text='%s'\n",
			kase, phase, frame, carrier_name,
			(root && (root->flags & NK_WINDOW_ROM)) ? 1 : 0, text ? text : "");
	}
}

/* Input внутри popup + его caret через close/reopen. */
static int test_popup_input_caret_reopen_pin(void) {
	FormaWindow *window = forma_test_window("K1 pin popup caret");
	g_k1o_owner = window;
	if (!window) return 300;
	FormaWidget *inputs[3] = {0};
	if (!forma_test_setup(window, inputs)) { forma_window_destroy(window); return 301; }
	struct nk_context *nk = forma_platform_nuklear(window->platform);
	if (!nk) { forma_window_destroy(window); return 302; }
	forma_window_render(window);

	FormaPopup *popup = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(false)));
	if (!popup) { forma_window_destroy(window); return 303; }
	FormaWidget *host = forma_popup_get_content(popup);
	FormaWidget *pinput = forma_input_create(window, forma_input_config(
		.text = forma_string(""), .size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!host || !pinput || !forma_widget_add(host, pinput)) { forma_window_destroy(window); return 304; }
	if (!forma_popup_set_bounds(popup, 100.0f, 100.0f, 400.0f, 300.0f)) { forma_window_destroy(window); return 305; }
	forma_window_render(window);
	if (!forma_popup_open(popup)) { forma_window_destroy(window); return 306; }
	forma_window_render(window);

	char carrier[64];
	snprintf(carrier, sizeof(carrier), "FormaOverlay:%llu", (unsigned long long)popup->overlay_id);
	if (!k1o_carrier(nk, carrier)) { forma_window_destroy(window); return 307; }

	/* Клик + ввод: caret живёт на overlay-носителе, а не на корне. */
	if (!forma_test_click_widget(window, pinput)) { forma_window_destroy(window); return 308; }
	static const char abc[] = "abc";
	forma_test_push_text(abc);
	forma_window_render(window);
	const struct nk_window *c = k1o_carrier(nk, carrier);
	if (!forma_test_text_is(pinput, "abc")) { forma_window_destroy(window); return 330; }
	k1o_log("popupcaret", "type", 1, nk, carrier, "abc");
	if (!c || !c->edit.active) { forma_window_destroy(window); return 309; }
	if (c->edit.cursor != 3) { forma_window_destroy(window); return 310; }
	/* Зеркало selection на оверлей-носителе: клик по пустому полю даёт
	 * sel 0..0, ввод caret двигает, selection остаётся схлопнутым. */
	if (c->edit.sel_start != c->edit.sel_end) { forma_window_destroy(window); return 311; }
	if (c->edit.sel_start != 0) { forma_window_destroy(window); return 340; }
	/* Ром корня при открытом popup - предусловие снимающего ROM кода
	 * forma_input.c:252-269. */
	if (!(k1o_carrier(nk, "FormaGUI")->flags & NK_WINDOW_ROM)) { forma_window_destroy(window); return 341; }

	/* Стрелка: caret 2, selection схлопнут. */
	forma_test_push_key(SDLK_LEFT, SDL_KMOD_NONE, true);
	forma_window_render(window);
	forma_test_push_key(SDLK_LEFT, SDL_KMOD_NONE, false);
	forma_window_render(window);
	c = k1o_carrier(nk, carrier);
	k1o_log("popupcaret", "left", 2, nk, carrier, "abc");
	if (!c || c->edit.cursor != 2) { forma_window_destroy(window); return 312; }

	/* Закрытие панели: носитель снимается, его edit-состояние уходит вместе
	 * с ним; текст виджета остаётся. */
	if (!forma_popup_close(popup)) { forma_window_destroy(window); return 313; }
	forma_window_render(window);
	forma_window_render(window);
	k1o_log("popupcaret", "closed", 3, nk, carrier, "");
	if (k1o_carrier(nk, carrier) != NULL) { forma_window_destroy(window); return 314; }
	if (k1o_overlay_carriers(nk) != 0) { forma_window_destroy(window); return 315; }
	if (!forma_test_text_is(pinput, "abc")) { forma_window_destroy(window); return 316; }

	/* Повторное открытие: носитель создан заново. Клик по центру Input
	 * активирует редактор; caret НЕ восстанавливается до 2 - пре-K1 он
	 * сбрасывается в позицию клика (для "abc" это конец буфера). */
	if (!forma_popup_open(popup)) { forma_window_destroy(window); return 317; }
	forma_window_render(window);
	k1o_log("popupcaret", "reopened", 4, nk, carrier, "abc");
	if (!k1o_carrier(nk, carrier)) { forma_window_destroy(window); return 318; }
	if (k1o_overlay_carriers(nk) != 1) { forma_window_destroy(window); return 319; }
	if (!forma_test_click_widget(window, pinput)) { forma_window_destroy(window); return 320; }
	c = k1o_carrier(nk, carrier);
	k1o_log("popupcaret", "reclick", 5, nk, carrier, "abc");
	if (!c || !c->edit.active) { forma_window_destroy(window); return 321; }
	if (c->edit.cursor != 3) { forma_window_destroy(window); return 322; }
	if (c->edit.sel_start != c->edit.sel_end) { forma_window_destroy(window); return 323; }

	/* Ввод после reopen идёт в сохранённый буфер ("abc" + "Z"). */
	static const char z[] = "Z";
	forma_test_push_text(z);
	forma_window_render(window);
	c = k1o_carrier(nk, carrier);
	k1o_log("popupcaret", "after", 6, nk, carrier, "abcZ");
	if (!forma_test_text_is(pinput, "abcZ")) { forma_window_destroy(window); return 324; }
	if (c->edit.cursor != 4) { forma_window_destroy(window); return 325; }

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

/* Клавиатура доходит до Input root-дерева при открытом popup (ROM). */
static int test_root_input_keyboard_with_popup_pin(void) {
	FormaWindow *window = forma_test_window("K1 pin root kb under ROM");
	g_k1o_owner = window;
	if (!window) return 340;
	FormaWidget *inputs[3] = {0};
	if (!forma_test_setup(window, inputs)) { forma_window_destroy(window); return 341; }
	struct nk_context *nk = forma_platform_nuklear(window->platform);
	if (!nk) { forma_window_destroy(window); return 342; }
	forma_window_render(window);

	if (!forma_test_click_widget(window, inputs[0])) { forma_window_destroy(window); return 343; }
	static const char a[] = "a";
	forma_test_push_text(a);
	forma_window_render(window);
	if (!forma_test_text_is(inputs[0], "a")) { forma_window_destroy(window); return 344; }

	/* Панель вне input0 (y0..40): закрывает input2 (y100..140). */
	FormaPopup *popup = forma_popup_create(window, forma_popup_config(
		.close_on_outside_click = forma_bool(false)));
	if (!popup) { forma_window_destroy(window); return 345; }
	FormaWidget *item = forma_button_create(window, forma_button_config(
		.text = forma_string("panel"), .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(40.0f)
	));
	if (!item || !forma_widget_add(forma_popup_get_content(popup), item)) { forma_window_destroy(window); return 346; }
	if (!forma_popup_set_bounds(popup, 100.0f, 100.0f, 300.0f, 200.0f)) { forma_window_destroy(window); return 347; }
	forma_window_render(window);
	if (!forma_popup_open(popup)) { forma_window_destroy(window); return 348; }
	forma_window_render(window);

	char carrier[64];
	snprintf(carrier, sizeof(carrier), "FormaOverlay:%llu", (unsigned long long)popup->overlay_id);
	/* Пре-K1: главный держит ROM, пока открыт оверлей (nk_insert_window BACK
	 * отдаёт ROM при вставке первого носителя в хвост). */
	const struct nk_window *root = k1o_carrier(nk, "FormaGUI");
	if (!root) { forma_window_destroy(window); return 349; }
	k1o_log("rootkb", "open", 1, nk, carrier, "a");
	if (!(root->flags & NK_WINDOW_ROM)) { forma_window_destroy(window); return 350; }
	/* ROM не распространяется на саму панель-носититель (последняя панель
	 * интерактивна). */
	const struct nk_window *panel = k1o_carrier(nk, carrier);
	if (!panel) { forma_window_destroy(window); return 351; }
	if (panel->flags & NK_WINDOW_ROM) { forma_window_destroy(window); return 352; }

	/* Клавиатура: текст дописывается в input0, несмотря на ROM главного
	 * окна (forma_input_enter снимает ROM вокруг nk_edit_*_keyed). */
	static const char b[] = "b";
	forma_test_push_text(b);
	forma_window_render(window);
	k1o_log("rootkb", "typed", 2, nk, carrier, "ab");
	if (!forma_test_text_is(inputs[0], "ab")) { forma_window_destroy(window); return 353; }
	/* ROM возвращён после вызова редактора. */
	root = k1o_carrier(nk, "FormaGUI");
	if (!(root->flags & NK_WINDOW_ROM)) { forma_window_destroy(window); return 354; }

	/* Стрелка тоже доходит: caret 2 -> 1. */
	forma_test_push_key(SDLK_LEFT, SDL_KMOD_NONE, true);
	forma_window_render(window);
	forma_test_push_key(SDLK_LEFT, SDL_KMOD_NONE, false);
	forma_window_render(window);
	root = k1o_carrier(nk, "FormaGUI");
	k1o_log("rootkb", "left", 3, nk, carrier, "ab");
	if (!root || root->edit.cursor != 1) { forma_window_destroy(window); return 355; }

	/* Ввод под выделением? Нет: проверяем, что caret-состояние input0 живёт
	 * именно на корне, а не на панели. */
	if (panel->edit.active) { forma_window_destroy(window); return 356; }
	static const char c_ins[] = "X";
	forma_test_push_text(c_ins);
	forma_window_render(window);
	k1o_log("rootkb", "insert", 4, nk, carrier, "aXb");
	if (!forma_test_text_is(inputs[0], "aXb")) { forma_window_destroy(window); return 357; }

	forma_popup_destroy(popup);
	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_input_overlay(int argc, char **argv) {
    (void)argc; (void)argv;
	int rc;
	if ((rc = test_normal_editing()) != 0) { printf("FAIL test_normal_editing rc=%d\n", rc); return 1; }
	if ((rc = test_foreign_input_unblocked()) != 0) { printf("FAIL test_foreign_input_unblocked rc=%d\n", rc); return 2; }
	if ((rc = test_covered_input_no_focus()) != 0) { printf("FAIL test_covered_input_no_focus rc=%d\n", rc); return 3; }
	if ((rc = test_active_input_no_caret_through_panel()) != 0) { printf("FAIL test_active_input_no_caret_through_panel rc=%d\n", rc); return 4; }
	if ((rc = test_input_behind_modal_no_keyboard()) != 0) { printf("FAIL test_input_behind_modal_no_keyboard rc=%d\n", rc); return 5; }
	if ((rc = test_input_inside_modal_and_restore()) != 0) { printf("FAIL test_input_inside_modal_and_restore rc=%d\n", rc); return 6; }
	printf("test_input_overlay: all 6 tests passed\n");
	/* K1 (Stage 3) пины caret/ROM - см. комментарии [K1PIN] выше. */
	if ((rc = test_popup_input_caret_reopen_pin()) != 0) { printf("FAIL test_popup_input_caret_reopen_pin rc=%d\n", rc); return 7; }
	if ((rc = test_root_input_keyboard_with_popup_pin()) != 0) { printf("FAIL test_root_input_keyboard_with_popup_pin rc=%d\n", rc); return 8; }
	printf("OK K1 pin: popup caret state lives on the overlay carrier; root Input keeps keyboard under ROM\n");
	return 0;
}
