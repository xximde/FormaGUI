/*
 * TEST-03: 21 публичная функция без единого вызова во всём tests/ (реестр
 * 2026-12-04). Файл закрепляет контракты:
 *  - set/clear-симметрия стилевых override'ов (label ×1, button ×5,
 *    spinner ×10): clear снимает mark (forma_color_is_set ложно), повторный
 *    clear идемпотентен, set после clear возвращает override;
 *  - forma_widget_get_rounding: fallback 0 до set, точное значение после;
 *  - forma_progress_get: round-trip значения/конфига;
 *  - forma_input_set_on_change: смена колбэка после создания работает;
 *  - forma_popup_set_close_on_escape / set_close_on_outside_click: политика
 *    меняется ПОСЛЕ создания (forma_popup.h:132-133), в обе стороны.
 */
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <forma/forma.h>

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_api_style_coverage: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static int g_changes;
static void on_change_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_changes++;
}

static int g_clicks;
static void click_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	(*(int *)userdata)++;
}

static void push_motion(float x, float y) {
	SDL_Event e;
	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION;
	e.motion.x = x; e.motion.y = y;
	SDL_PushEvent(&e);
}

static void push_button(bool down, float x, float y) {
	SDL_Event e;
	SDL_zero(e);
	e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	e.button.button = SDL_BUTTON_LEFT;
	e.button.x = x; e.button.y = y;
	e.button.down = down; e.button.clicks = 1;
	SDL_PushEvent(&e);
}

static void push_key(SDL_Keycode code, bool down) {
	SDL_Event e;
	SDL_zero(e);
	e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	e.key.key = code;
	e.key.scancode = SDL_GetScancodeFromKey(code, NULL);
	e.key.down = down;
	SDL_PushEvent(&e);
}

static void push_text(const char *utf8) {
	SDL_Event e;
	SDL_zero(e);
	e.type = SDL_EVENT_TEXT_INPUT;
	e.text.text = utf8;
	SDL_PushEvent(&e);
}

static FormaWindow *test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

/* Корень-бокс с одной кнопкой 800x60 сверху (якорь попапа). */
static FormaWidget *test_root(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("anchor"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)));
	if (!button || !forma_widget_add(root, button)) return NULL;
	return root;
}

static FormaColor rgb(uint8_t r, uint8_t g, uint8_t b) {
	return forma_color_rgb(r, g, b);
}

/* ---------- 1. label text_color: set → clear → set ---------- */

static int test_label_color_clear(void) {
	FormaWindow *w = test_window("style label");
	CHECK(w != NULL);
	CHECK(test_root(w) != NULL);
	FormaWidget *label = forma_label_create(w, forma_label_config(
		.text = forma_string("L"), .size.width = forma_size_auto(), .size.height = forma_size_auto(),
		.text_color = rgb(10, 20, 30)));
	CHECK(label != NULL && forma_widget_add(forma_window_get_root(w), label));
	forma_window_render(w);

	FormaLabelConfig cfg;
	CHECK(forma_label_get(label, &cfg));
	/* Канон R03 хранит linear-каналы: set/get roundtrip сверяется с
	 * ожидаемым значением типа, а не с u8-литералом входа. */
	CHECK(cfg.text_color.set && forma_color_eq(cfg.text_color, rgb(10, 20, 30)));
	CHECK(forma_label_clear_text_color(label));
	CHECK(forma_label_get(label, &cfg));
	CHECK(!cfg.text_color.set);
	/* Идемпотентность: повторный clear не отказ. */
	CHECK(forma_label_clear_text_color(label));
	/* Возврат override после clear. */
	CHECK(forma_label_set(label, forma_label_config(.text_color = rgb(40, 50, 60))));
	CHECK(forma_label_get(label, &cfg));
	CHECK(cfg.text_color.set && forma_color_eq(cfg.text_color, rgb(40, 50, 60)));
	forma_window_destroy(w);
	return 0;
}

/* ---------- 2. button: пять override'ов, set/clear-симметрия ---------- */

static int test_button_color_clear(void) {
	FormaWindow *w = test_window("style button");
	CHECK(w != NULL);
	CHECK(test_root(w) != NULL);
	FormaWidget *b = forma_button_create(w, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(32.0f),
		.text_color = rgb(1, 1, 1), .hover_background = rgb(2, 2, 2),
		.active_background = rgb(3, 3, 3), .hover_text_color = rgb(4, 4, 4),
		.active_text_color = rgb(5, 5, 5)));
	CHECK(b != NULL && forma_widget_add(forma_window_get_root(w), b));
	forma_window_render(w);

	FormaButtonConfig cfg;
	CHECK(forma_button_get(b, &cfg));
	CHECK(cfg.text_color.set && cfg.hover_background.set && cfg.active_background.set &&
		cfg.hover_text_color.set && cfg.active_text_color.set);
	CHECK(forma_button_clear_text_color(b));
	CHECK(forma_button_get(b, &cfg) && !cfg.text_color.set);
	CHECK(forma_button_clear_hover_background(b));
	CHECK(forma_button_get(b, &cfg) && !cfg.hover_background.set);
	CHECK(forma_button_clear_active_background(b));
	CHECK(forma_button_get(b, &cfg) && !cfg.active_background.set);
	CHECK(forma_button_clear_hover_text_color(b));
	CHECK(forma_button_get(b, &cfg) && !cfg.hover_text_color.set);
	CHECK(forma_button_clear_active_text_color(b));
	CHECK(forma_button_get(b, &cfg) && !cfg.active_text_color.set);
	/* Все сняты — повторные clear идемпотентны, кадр штатен. */
	CHECK(forma_button_clear_text_color(b));
	forma_window_render(w);
	forma_window_destroy(w);
	return 0;
}

/* ---------- 3. spinner: десять override'ов, set/clear-симметрия.
 * Контракт clear у spinner — возврат к computed-значению темы (не unset
 * флаг), поэтому сверяем RGBA с baseline-снимком до override'ов. ---------- */

static bool color_eq(FormaColor a, FormaColor b) {
	return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

static int test_spinner_color_clear(void) {
	FormaWindow *w = test_window("style spinner");
	CHECK(w != NULL);
	CHECK(test_root(w) != NULL);
	static const char *const items[] = {"one", "two"};
	FormaWidget *sp = forma_spinner_create(w, forma_spinner_config(
		.values = forma_spinner_values(items, 2),
		.size.width = forma_size_fixed(160.0f), .size.height = forma_size_fixed(32.0f)));
	CHECK(sp != NULL && forma_widget_add(forma_window_get_root(w), sp));
	forma_window_render(w);

	FormaSpinnerConfig base;
	CHECK(forma_spinner_get(sp, &base));

	CHECK(forma_spinner_set(sp, forma_spinner_config(
		.popup_background = rgb(100, 0, 0), .item_hover_background = rgb(101, 0, 0),
		.item_active_background = rgb(102, 0, 0), .selected_item_background = rgb(103, 0, 0),
		.item_hover_text_color = rgb(104, 0, 0), .selected_item_text_color = rgb(105, 0, 0),
		.hover_background = rgb(106, 0, 0), .active_background = rgb(107, 0, 0),
		.open_background = rgb(108, 0, 0), .placeholder_color = rgb(109, 0, 0))));
	FormaSpinnerConfig cfg;
	CHECK(forma_spinner_get(sp, &cfg));
	CHECK(color_eq(cfg.popup_background, rgb(100, 0, 0)) &&
		color_eq(cfg.item_hover_background, rgb(101, 0, 0)) &&
		color_eq(cfg.item_active_background, rgb(102, 0, 0)) &&
		color_eq(cfg.selected_item_background, rgb(103, 0, 0)) &&
		color_eq(cfg.item_hover_text_color, rgb(104, 0, 0)) &&
		color_eq(cfg.selected_item_text_color, rgb(105, 0, 0)) &&
		color_eq(cfg.hover_background, rgb(106, 0, 0)) &&
		color_eq(cfg.active_background, rgb(107, 0, 0)) &&
		color_eq(cfg.open_background, rgb(108, 0, 0)) &&
		color_eq(cfg.placeholder_color, rgb(109, 0, 0)));

	CHECK(forma_spinner_clear_popup_background(sp));
	CHECK(forma_spinner_get(sp, &cfg) && color_eq(cfg.popup_background, base.popup_background));
	CHECK(forma_spinner_clear_item_hover_background(sp));
	CHECK(forma_spinner_get(sp, &cfg) && color_eq(cfg.item_hover_background, base.item_hover_background));
	CHECK(forma_spinner_clear_item_active_background(sp));
	CHECK(forma_spinner_get(sp, &cfg) && color_eq(cfg.item_active_background, base.item_active_background));
	CHECK(forma_spinner_clear_selected_item_background(sp));
	CHECK(forma_spinner_get(sp, &cfg) && color_eq(cfg.selected_item_background, base.selected_item_background));
	CHECK(forma_spinner_clear_item_hover_text_color(sp));
	CHECK(forma_spinner_get(sp, &cfg) && color_eq(cfg.item_hover_text_color, base.item_hover_text_color));
	CHECK(forma_spinner_clear_selected_item_text_color(sp));
	CHECK(forma_spinner_get(sp, &cfg) && color_eq(cfg.selected_item_text_color, base.selected_item_text_color));
	CHECK(forma_spinner_clear_hover_background(sp));
	CHECK(forma_spinner_get(sp, &cfg) && color_eq(cfg.hover_background, base.hover_background));
	CHECK(forma_spinner_clear_active_background(sp));
	CHECK(forma_spinner_get(sp, &cfg) && color_eq(cfg.active_background, base.active_background));
	CHECK(forma_spinner_clear_open_background(sp));
	CHECK(forma_spinner_get(sp, &cfg) && color_eq(cfg.open_background, base.open_background));
	CHECK(forma_spinner_clear_placeholder_color(sp));
	CHECK(forma_spinner_get(sp, &cfg) && color_eq(cfg.placeholder_color, base.placeholder_color));
	/* Идемпотентность повторного clear. */
	CHECK(forma_spinner_clear_placeholder_color(sp));
	forma_window_render(w);
	forma_window_destroy(w);
	return 0;
}

/* ---------- 4. forma_widget_get_rounding: fallback + точность ---------- */

static int test_widget_get_radius(void) {
	FormaWindow *w = test_window("style radius");
	CHECK(w != NULL);
	FormaWidget *root = test_root(w);
	CHECK(root != NULL);
	FormaWidget *label = forma_label_create(w, forma_label_config(
		.text = forma_string("R"), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
	CHECK(label != NULL && forma_widget_add(root, label));
	forma_window_render(w);
	/* Без set — конечный fallback (0), не мусор. */
	float r0 = forma_widget_get_rounding(label);
	CHECK(r0 >= 0.0f && r0 == r0);
	CHECK(forma_widget_set_rounding(label, 8.0f));
	CHECK(forma_widget_get_rounding(label) == 8.0f);
	CHECK(forma_widget_set_rounding(label, 0.0f));
	CHECK(forma_widget_get_rounding(label) == 0.0f);
	CHECK(!forma_widget_set_rounding(label, -1.0f));   /* отрицательный недопустим */
	CHECK(forma_widget_get_rounding(label) == 0.0f);   /* отказ не мутирует значение */
	forma_window_destroy(w);
	return 0;
}

/* ---------- 5. forma_progress_get: round-trip ---------- */

static int test_progress_get(void) {
	FormaWindow *w = test_window("style progress");
	CHECK(w != NULL);
	CHECK(test_root(w) != NULL);
	FormaWidget *p = forma_progress_create(w, forma_progress_config(
		.min = forma_float(0.0f), .max = forma_float(1.0f), .value = forma_float(0.25f),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(8.0f)));
	CHECK(p != NULL && forma_widget_add(forma_window_get_root(w), p));
	forma_window_render(w);
	FormaProgressConfig cfg;
	CHECK(forma_progress_get(p, &cfg));
	CHECK(cfg.value.set && cfg.value.value == 0.25f);
	CHECK(forma_progress_set(p, forma_progress_config(.value = forma_float(0.75f))));
	CHECK(forma_progress_get(p, &cfg));
	CHECK(cfg.value.set && cfg.value.value == 0.75f);
	/* NULL-safe контракт геттера. */
	CHECK(!forma_progress_get(NULL, &cfg));
	CHECK(!forma_progress_get(p, NULL));
	forma_window_destroy(w);
	return 0;
}

/* ---------- 6. forma_input_set_on_change: колбэк после создания ---------- */

static int test_input_set_on_change(void) {
	g_changes = 0;
	FormaWindow *w = test_window("style input");
	CHECK(w != NULL);
	CHECK(test_root(w) != NULL);
	FormaWidget *input = forma_input_create(w, forma_input_config(
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(24.0f)));
	CHECK(input != NULL && forma_widget_add(forma_window_get_root(w), input));
	forma_window_render(w);
	CHECK(forma_input_set_on_change(input, on_change_cb, NULL));
	/* Фокус кликом по реальному bounds input (под якорной кнопкой), ввод текстом. */
	forma_window_render(w);
	FormaRect ib;
	CHECK(forma_widget_get_bounds(input, &ib));
	float ix = ib.x + ib.width / 2.0f, iy = ib.y + ib.height / 2.0f;
	push_motion(ix, iy);
	push_button(true, ix, iy);
	forma_window_render(w);
	push_button(false, ix, iy);
	forma_window_render(w);
	push_text("x");
	forma_window_render(w);
	CHECK(g_changes >= 1);
	/* Повторная установка того же колбэка — true; текст изменения виден в get
	 * (on_change в конфиг-снапшот не входит, сверяется эффект). */
	CHECK(forma_input_set_on_change(input, on_change_cb, NULL));
	FormaInputConfig cfg;
	CHECK(forma_input_get(input, &cfg));
	CHECK(cfg.text.value && strstr(cfg.text.value, "x") != NULL); /* колбэк стрелял по реальному изменению */
	forma_window_destroy(w);
	return 0;
}

/* ---------- 7. popup close-политика после создания ---------- */

static int test_popup_close_policy_setters(void) {
	FormaWindow *w = test_window("style popup");
	CHECK(w != NULL);
	CHECK(test_root(w) != NULL);
	forma_window_render(w);

	FormaPopup *popup = forma_popup_create(w, forma_popup_config());
	CHECK(popup != NULL);
	FormaWidget *host = forma_popup_get_content(popup);
	CHECK(host != NULL);
	FormaWidget *item = forma_button_create(w, forma_button_config(
		.text = forma_string("item"), .size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(40.0f),
		.on_click = click_cb, .userdata = &g_clicks));
	CHECK(item != NULL && forma_widget_add(host, item));
	CHECK(forma_popup_set_bounds(popup, 100.0f, 100.0f, 220.0f, 60.0f));
	CHECK(forma_popup_open(popup));
	forma_window_render(w);

	/* Escape по умолчанию закрыт? Политика post-create: сначала запрет. */
	CHECK(forma_popup_set_close_on_escape(popup, false));
	push_key(SDLK_ESCAPE, true);
	push_key(SDLK_ESCAPE, false);
	forma_window_render(w);
	CHECK(forma_popup_is_open(popup));
	/* Включение — следующий Escape закрывает. */
	CHECK(forma_popup_set_close_on_escape(popup, true));
	push_key(SDLK_ESCAPE, true);
	push_key(SDLK_ESCAPE, false);
	forma_window_render(w);
	CHECK(!forma_popup_is_open(popup));

	/* Outside-click: те же две стороны. */
	CHECK(forma_popup_open(popup));
	forma_window_render(w);
	CHECK(forma_popup_set_close_on_outside_click(popup, false));
	push_button(true, 500.0f, 400.0f);
	forma_window_render(w);
	push_button(false, 500.0f, 400.0f);
	forma_window_render(w);
	CHECK(forma_popup_is_open(popup));
	CHECK(forma_popup_set_close_on_outside_click(popup, true));
	push_button(true, 600.0f, 450.0f);
	forma_window_render(w);
	push_button(false, 600.0f, 450.0f);
	forma_window_render(w);
	CHECK(!forma_popup_is_open(popup));

	forma_popup_destroy(popup);
	forma_window_destroy(w);
	return 0;
}

int forma_test_entry_test_api_style_coverage(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);
	int failures = 0;
	int r;
	if ((r = test_label_color_clear()) != 0) { fprintf(stderr, "FAIL label_clear (%d)\n", r); failures++; }
	if ((r = test_button_color_clear()) != 0) { fprintf(stderr, "FAIL button_clear (%d)\n", r); failures++; }
	if ((r = test_spinner_color_clear()) != 0) { fprintf(stderr, "FAIL spinner_clear (%d)\n", r); failures++; }
	if ((r = test_widget_get_radius()) != 0) { fprintf(stderr, "FAIL get_radius (%d)\n", r); failures++; }
	if ((r = test_progress_get()) != 0) { fprintf(stderr, "FAIL progress_get (%d)\n", r); failures++; }
	if ((r = test_input_set_on_change()) != 0) { fprintf(stderr, "FAIL input_set_on_change (%d)\n", r); failures++; }
	if ((r = test_popup_close_policy_setters()) != 0) { fprintf(stderr, "FAIL popup_close_policy (%d)\n", r); failures++; }
	if (failures == 0) printf("test_api_style_coverage: PASS\n");
	return failures == 0 ? 0 : 1;
}
