#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/scroll/forma_scroll_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * 0.9.0-D: корректность прокрутки.
 *
 * D1: инвариант геометрии - на установившемся кадре полоса оси существует
 * тогда и только тогда, когда scroll_max оси положителен; последовательность
 * кадров сходится к этому состоянию за ограниченное число кадров без
 * осцилляций. Спецификационный пример: viewport 600, вертикальная полоса
 * 10, контент 595 - горизонтальная полоса обязана появиться, иначе 5px
 * контента навсегда скрыты под вертикальной полосой (вторая полоса из-за
 * первой).
 *
 * D2: первый контакт с полосой. MOVE+DOWN по видимой полосе перехватывается
 * (подавление виджетов, захват бегунка), same-batch клик (DOWN+UP в одном
 * батче, B3-семантика физического клика) по пустому track прокручивает на
 * страницу, по бегунку - захватывает и не даёт ложного page scroll.
 *
 * D3: wheel routing по ancestor chain верхней видимой цели: не-scrollable
 * foreground (поздний sibling float-корня) блокирует прокрутку scrollable
 * фона; вложенный scroller частично потребляет тик, остаток уходит родителю.
 *
 * События инъецируются реальным input pipeline (SDL_PushEvent до
 * forma_window_render).
 */

static bool forma_test_near(float a, float b) {
	float diff = a - b;
	if (diff < 0.0f) diff = -diff;
	return diff < 0.01f;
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

static void forma_test_push_wheel(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_WHEEL;
	event.wheel.x = x;
	event.wheel.y = y;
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

/* Клик с предшествующим motion: built-in активация требует hover. */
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
	return window;
}

/* ---------- recorder on_click счётчиков ---------- */

static size_t g_click_rows;

static void forma_test_count_row(FormaWidget *widget, void *userdata) { (void)widget; (void)userdata; g_click_rows++; }

/*
 * Сходимость D1: рендерит чистые кадры, пока геометрия не устоится два
 * кадра подряд (флаги полос, scroll_max и viewport неизменны) и инвариант
 * не выполнен: полоса оси существует тогда и только тогда, когда scroll_max
 * оси положителен. false - инвариант не достигнут за отведённые кадры
 * (осцилляция или расхождение флагов и scroll_max).
 */
static bool forma_test_converge(FormaWindow *window, FormaScrollState *state, int max_frames) {
	bool last_v = state->bar_v, last_h = state->bar_h;
	float last_max_x = state->scroll_max.x, last_max_y = state->scroll_max.y;
	float last_view_x = state->viewport.x, last_view_y = state->viewport.y;
	for (int i = 0; i < max_frames; i++) {
		forma_window_render(window);
		bool settled = state->bar_v == last_v && state->bar_h == last_h &&
			forma_test_near(state->scroll_max.x, last_max_x) &&
			forma_test_near(state->scroll_max.y, last_max_y) &&
			forma_test_near(state->viewport.x, last_view_x) &&
			forma_test_near(state->viewport.y, last_view_y);
		bool invariant = state->bar_v == forma_scroll_has_overflow(state, FORMA_SCROLL_Y) &&
			state->bar_h == forma_scroll_has_overflow(state, FORMA_SCROLL_X);
		if (settled && invariant) return true;
		last_v = state->bar_v;
		last_h = state->bar_h;
		last_max_x = state->scroll_max.x;
		last_max_y = state->scroll_max.y;
		last_view_x = state->viewport.x;
		last_view_y = state->viewport.y;
	}
	return false;
}

/* ---------- D1: только вертикальная полоса ---------- */

static int test_v_only_invariant(void) {
	FormaWindow *window = forma_test_window("FormaGUI D1 v-only");
	if (!window) return 10;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(200.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	/* Root Box вертикальный: cross-axis FIXED-child центрируется, поэтому
	 * scroller закреплён в x=0 - координаты pointer-сценариев считаются от
	 * (0,0). */
	if (!root || !scroller || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller) ||
		!forma_widget_set_position(scroller, forma_pos_px(0.0f), forma_pos_px(0.0f))) {
		forma_window_destroy(window); return 11; }
	for (int i = 0; i < 5; i++) {
		FormaWidget *row = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
		));
		if (!row || !forma_widget_add(scroller, row)) { forma_window_destroy(window); return 12; }
	}

	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(scroller);
	if (!state) { forma_window_destroy(window); return 13; }
	if (!forma_test_converge(window, state, 5)) { forma_window_destroy(window); return 14; }

	/* content 300 против viewport 200: полоса есть, предел 100;
	 * FILL-дети заполняют зарезервированную ширину, горизонтального
	 * overflow нет. */
	if (!state->bar_v || state->bar_h) { forma_window_destroy(window); return 15; }
	if (!forma_test_near(state->scroll_max.y, 100.0f) || !forma_test_near(state->scroll_max.x, 0.0f) ||
		!forma_test_near(state->viewport.y, 200.0f) || !forma_test_near(state->viewport.x, 390.0f)) {
		forma_window_destroy(window); return 16;
	}

	/* Clamp: прокрутка далеко за предел клампится в scroll_max. Курсор
	 * обязан быть над scroller'ом - wheel маршрутизируется по цели под
	 * указателем. */
	forma_test_push_motion(100.0f, 100.0f);
	for (int i = 0; i < 20; i++) forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (!forma_test_near(state->offset.y, state->scroll_max.y)) { forma_window_destroy(window); return 17; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- D1: спецификационный пример - вторая полоса из-за первой ---------- */

static int test_spec_example_second_bar(void) {
	/* Viewport 600, вертикальная полоса 10, контент 595: с вертикальной
	 * полосой доступно 590 < 595, горизонтальная полоса обязана появиться. */
	FormaWindow *window = forma_test_window("FormaGUI D1 spec example");
	if (!window) return 20;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(600.0f), .size.height = forma_size_fixed(200.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!root || !scroller || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller)) { forma_window_destroy(window); return 21; }
	for (int i = 0; i < 5; i++) {
		FormaWidget *row = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fixed(595.0f), .size.height = forma_size_fixed(60.0f)
		));
		if (!row || !forma_widget_add(scroller, row)) { forma_window_destroy(window); return 22; }
	}

	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(scroller);
	if (!state) { forma_window_destroy(window); return 23; }
	if (!forma_test_converge(window, state, 8)) { forma_window_destroy(window); return 24; }

	/* Обе полосы; обе оси прокручиваются ровно на скрытый остаток:
	 * scroll_max.x = 595 - (600 - 10) = 5, scroll_max.y = 300 - (200 - 10). */
	if (!state->bar_v || !state->bar_h) { forma_window_destroy(window); return 25; }
	if (!forma_test_near(state->scroll_max.x, 5.0f) || !forma_test_near(state->scroll_max.y, 110.0f) ||
		!forma_test_near(state->viewport.x, 590.0f) || !forma_test_near(state->viewport.y, 190.0f)) {
		forma_window_destroy(window); return 26;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- D1: только горизонтальная полоса ---------- */

static int test_h_only_invariant(void) {
	FormaWindow *window = forma_test_window("FormaGUI D1 h-only");
	if (!window) return 30;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(200.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!root || !scroller || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller)) { forma_window_destroy(window); return 31; }
	FormaWidget *wide = forma_button_create(window, forma_button_config(
		.text = forma_string("W"), .size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(60.0f)
	));
	if (!wide || !forma_widget_add(scroller, wide)) { forma_window_destroy(window); return 32; }

	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(scroller);
	if (!state) { forma_window_destroy(window); return 33; }
	if (!forma_test_converge(window, state, 5)) { forma_window_destroy(window); return 34; }

	if (!state->bar_h || state->bar_v) { forma_window_destroy(window); return 35; }
	if (!forma_test_near(state->scroll_max.x, 100.0f) || !forma_test_near(state->scroll_max.y, 0.0f) ||
		!forma_test_near(state->viewport.y, 190.0f)) { forma_window_destroy(window); return 36; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- D1: обе полосы ---------- */

static int test_both_bars_invariant(void) {
	FormaWindow *window = forma_test_window("FormaGUI D1 both");
	if (!window) return 40;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(200.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!root || !scroller || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller)) { forma_window_destroy(window); return 41; }
	for (int i = 0; i < 3; i++) {
		FormaWidget *row = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(120.0f)
		));
		if (!row || !forma_widget_add(scroller, row)) { forma_window_destroy(window); return 42; }
	}

	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(scroller);
	if (!state) { forma_window_destroy(window); return 43; }
	if (!forma_test_converge(window, state, 8)) { forma_window_destroy(window); return 44; }

	if (!state->bar_v || !state->bar_h) { forma_window_destroy(window); return 45; }
	if (!forma_test_near(state->scroll_max.x, 110.0f) || !forma_test_near(state->scroll_max.y, 170.0f)) {
		forma_window_destroy(window); return 46;
	}

	/* Угол при двух полосах не принадлежит ни одному track: точка в центре
	 * углового квадрата (ниже нижней границы track_v, правее правой границы
	 * track_h). */
	float corner_x = state->track_v.x + state->track_v.w * 0.5f;
	float corner_y = state->track_v.y + state->track_v.h + state->track_h.h * 0.5f;
	if (forma_scrollbar_hit(state, FORMA_SCROLL_Y, corner_x, corner_y) ||
		forma_scrollbar_hit(state, FORMA_SCROLL_X, corner_x, corner_y)) { forma_window_destroy(window); return 47; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- D1: пограничные размеры - контент точно в viewport ---------- */

static int test_boundary_exact_fit(void) {
	FormaWindow *window = forma_test_window("FormaGUI D1 boundary");
	if (!window) return 50;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(200.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!root || !scroller || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller)) { forma_window_destroy(window); return 51; }
	FormaWidget *exact = forma_button_create(window, forma_button_config(
		.text = forma_string("E"), .size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(200.0f)
	));
	if (!exact || !forma_widget_add(scroller, exact)) { forma_window_destroy(window); return 52; }

	forma_window_render(window);
	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(scroller);
	if (!state) { forma_window_destroy(window); return 53; }

	/* Контент ровно в viewport: полос нет, ложных ranges нет. */
	if (state->bar_v || state->bar_h ||
		!forma_test_near(state->scroll_max.x, 0.0f) || !forma_test_near(state->scroll_max.y, 0.0f)) {
		forma_window_destroy(window); return 54;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- D1: resize окна ---------- */

static int test_window_resize(void) {
	FormaWindow *window = forma_test_window("FormaGUI D1 resize");
	if (!window) return 60;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!root || !scroller || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller)) { forma_window_destroy(window); return 61; }
	for (int i = 0; i < 5; i++) {
		FormaWidget *row = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
		));
		if (!row || !forma_widget_add(scroller, row)) { forma_window_destroy(window); return 62; }
	}

	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(scroller);
	if (!state) { forma_window_destroy(window); return 63; }
	if (!forma_test_converge(window, state, 5)) { forma_window_destroy(window); return 64; }
	if (state->bar_v || state->bar_h) { forma_window_destroy(window); return 65; }

	/* Уменьшение окна: fill-viewport сжимается до 300 - ровно по контенту,
	 * затем до 250 - overflow 50 и полоса. */
	int window_count = 0;
	SDL_Window **windows = SDL_GetWindows(&window_count);
	/* SDL выделяет массив на каждый вызов: забираем хендл и освобождаем до
	 * ранних выходов (destroy+return 66/67/68/69). */
	SDL_Window *sdl_win = (window_count == 1) ? windows[0] : NULL;
	SDL_free(windows);
	if (!sdl_win) { forma_window_destroy(window); return 66; }
	SDL_SetWindowSize(sdl_win, 800, 300);
	forma_window_render(window);
	forma_window_render(window);
	if (state->bar_v || !forma_test_near(state->scroll_max.y, 0.0f)) { forma_window_destroy(window); return 67; }

	SDL_SetWindowSize(sdl_win, 800, 250);
	if (!forma_test_converge(window, state, 5)) { forma_window_destroy(window); return 68; }
	if (!state->bar_v || !forma_test_near(state->scroll_max.y, 50.0f)) { forma_window_destroy(window); return 69; }

	SDL_SetWindowSize(sdl_win, 800, 600);
	forma_window_render(window);
	forma_window_render(window);
	if (state->bar_v || !forma_test_near(state->scroll_max.y, 0.0f) ||
		!forma_test_near(state->offset.y, 0.0f)) { forma_window_destroy(window); return 69; }

	forma_window_destroy(window);
	return 0;
}

/* Сцена D2: scroller 400x200 с пятью rows 60 (bar_v в x 390..400),
 * счётчик кликов rows. */
typedef struct {
	FormaWindow *window;
	FormaWidget *scroller;
	FormaScrollState *state;
} BarScene;

static bool bar_scene_init(BarScene *scene) {
	*scene = (BarScene){0};
	scene->window = forma_test_window("FormaGUI D2 bar");
	if (!scene->window) return false;
	FormaWidget *root = forma_box_create(scene->window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	scene->scroller = forma_box_create(scene->window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(200.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!root || !scene->scroller ||
		!forma_window_set_root(scene->window, root) ||
		!forma_widget_add(root, scene->scroller) ||
		!forma_widget_set_position(scene->scroller, forma_pos_px(0.0f), forma_pos_px(0.0f))) return false;
	for (int i = 0; i < 5; i++) {
		FormaWidget *row = forma_button_create(scene->window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
		));
		if (!row) return false;
		if (i == 0 && !forma_button_set_on_click(row, forma_test_count_row, NULL)) return false;
		if (!forma_widget_add(scene->scroller, row)) return false;
	}
	forma_window_render(scene->window);
	scene->state = forma_box_scroll(scene->scroller);
	return scene->state != NULL;
}

static void bar_scene_destroy(BarScene *scene) {
	if (scene->window) forma_window_destroy(scene->window);
	*scene = (BarScene){0};
}

/* ---------- D2: первый контакт MOVE+DOWN, drag, sticky, release ---------- */

static int test_bar_drag_first_contact(void) {
	BarScene scene;
	if (!bar_scene_init(&scene)) { bar_scene_destroy(&scene); return 70; }
	g_click_rows = 0;

	/* Первый контакт: MOVE на бегунок (offset 0, thumb y 0..~131), затем
	 * DOWN - перехват подавляет виджеты, захват выполняется в apply-фазе. */
	forma_test_push_motion(395.0f, 100.0f);
	forma_window_render(scene.window);
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, true, 395.0f, 100.0f, 1);
	forma_window_render(scene.window);
	if (!scene.state->scrollbar_dragging) { bar_scene_destroy(&scene); return 71; }
	if (g_click_rows != 0) { bar_scene_destroy(&scene); return 72; }

	/* Drag вниз по полосе: offset следует за курсором. */
	forma_test_push_motion(395.0f, 150.0f);
	forma_window_render(scene.window);
	float dragged = scene.state->offset.y;
	if (dragged <= 0.0f) { bar_scene_destroy(&scene); return 73; }

	/* Sticky: курсор уходит с полосы (x=50), захват продолжается. */
	forma_test_push_motion(50.0f, 400.0f);
	forma_window_render(scene.window);
	if (!scene.state->scrollbar_dragging) { bar_scene_destroy(&scene); return 74; }
	if (scene.state->offset.y <= dragged) { bar_scene_destroy(&scene); return 75; }

	/* Release вне полосы: захват прекращается, offset не меняется. */
	forma_test_push_button(FORMA_EVENT_MOUSE_BUTTON_LEFT, false, 50.0f, 400.0f, 1);
	forma_window_render(scene.window);
	float released = scene.state->offset.y;
	forma_test_push_motion(200.0f, 100.0f);
	forma_window_render(scene.window);
	if (scene.state->scrollbar_dragging || !forma_test_near(scene.state->offset.y, released)) {
		bar_scene_destroy(&scene); return 76;
	}
	if (g_click_rows != 0) { bar_scene_destroy(&scene); return 77; }

	bar_scene_destroy(&scene);
	return 0;
}

/* ---------- D2: same-batch клик по пустому track прокручивает на страницу ---------- */

static int test_bar_same_batch_track_click(void) {
	BarScene scene;
	if (!bar_scene_init(&scene)) { bar_scene_destroy(&scene); return 80; }
	g_click_rows = 0;

	/* Установившаяся полоса, курсор ниже бегунка (thumb y 0..~131,
	 * клик в y=180): физический клик DOWN+UP одним батчем обязан дать
	 * page scroll (0.9.0-D2), а не потеряться. */
	forma_test_push_motion(395.0f, 180.0f);
	forma_window_render(scene.window);
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 395.0f, 180.0f);
	forma_window_render(scene.window);
	if (scene.state->offset.y <= 0.0f) { bar_scene_destroy(&scene); return 81; }

	/* Клик по бегунку same-batch: захват без page scroll (offset не
	 * меняется) и без застревания drag (dragging снят в следующем кадре). */
	forma_test_push_motion(395.0f, 100.0f);
	forma_window_render(scene.window);
	float thumb_mid = scene.state->thumb_v.offset + scene.state->thumb_v.size * 0.5f;
	float scrolled = scene.state->offset.y;
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 395.0f, thumb_mid);
	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (scene.state->scrollbar_dragging) { bar_scene_destroy(&scene); return 82; }
	if (!forma_test_near(scene.state->offset.y, scrolled)) { bar_scene_destroy(&scene); return 85; }
	forma_window_render(scene.window);
	if (scene.state->scrollbar_dragging) { bar_scene_destroy(&scene); return 83; }
	if (g_click_rows != 0) { bar_scene_destroy(&scene); return 84; }

	bar_scene_destroy(&scene);
	return 0;
}

/* ---------- D3: не-scrollable foreground блокирует wheel фона ---------- */

static int test_wheel_foreground_blocking(void) {
	FormaWindow *window = forma_test_window("FormaGUI D3 foreground");
	if (!window) return 90;
	FormaWidget *root = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 91; }

	/* Scrollable фон на (0,0) 400x400: контент 600. */
	FormaWidget *background = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(400.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!background || !forma_widget_add(root, background)) { forma_window_destroy(window); return 92; }
	if (!forma_widget_set_position(background, forma_pos_px(0.0f), forma_pos_px(0.0f))) { forma_window_destroy(window); return 92; }
	for (int i = 0; i < 10; i++) {
		FormaWidget *row = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
		));
		if (!row || !forma_widget_add(background, row)) { forma_window_destroy(window); return 92; }
	}

	/* Не-scrollable кнопка-foreground сверху (поздний sibling). */
	FormaWidget *foreground = forma_button_create(window, forma_button_config(
		.text = forma_string("F"), .size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(200.0f)
	));
	if (!foreground || !forma_widget_add(root, foreground)) { forma_window_destroy(window); return 93; }
	if (!forma_widget_set_position(foreground, forma_pos_px(100.0f), forma_pos_px(100.0f))) { forma_window_destroy(window); return 93; }

	forma_window_render(window);
	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(background);
	if (!state) { forma_window_destroy(window); return 94; }

	/* Wheel над foreground (верхняя цель - кнопка, не потомок scroller'а):
	 * фон не прокручивается. */
	forma_test_push_motion(200.0f, 200.0f);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (state->offset.y != 0.0f) { forma_window_destroy(window); return 95; }

	/* Контроль: wheel над зоной только фона прокручивает его. */
	forma_test_push_motion(50.0f, 50.0f);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (state->offset.y <= 0.0f) { forma_window_destroy(window); return 96; }

	/* Повторный wheel над foreground после прокрутки: фон не двигается. */
	float before_fg = state->offset.y;
	forma_test_push_motion(200.0f, 200.0f);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (!forma_test_near(state->offset.y, before_fg)) { forma_window_destroy(window); return 97; }
	float stopped = state->offset.y;
	forma_window_render(window);
	if (!forma_test_near(state->offset.y, stopped)) { forma_window_destroy(window); return 98; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- D3: вложенный scroller, частичное потребление тика ---------- */

static int test_wheel_nested_partial(void) {
	FormaWindow *window = forma_test_window("FormaGUI D3 nested");
	if (!window) return 100;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *outer = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(400.0f), .size.height = forma_size_fixed(400.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *inner = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(200.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	/* Root Box вертикальный центрирует FIXED-children по cross-axis;
	 * outer/inner закреплены в x=0 для детерминированных координат. */
	if (!root || !outer || !inner ||
		!forma_window_set_root(window, root) ||
		!forma_widget_add(root, outer) ||
		!forma_widget_set_position(outer, forma_pos_px(0.0f), forma_pos_px(0.0f)) ||
		!forma_widget_add(outer, inner) ||
		!forma_widget_set_position(inner, forma_pos_px(0.0f), forma_pos_px(0.0f))) { forma_window_destroy(window); return 101; }
	for (int i = 0; i < 3; i++) {
		FormaWidget *row = forma_button_create(window, forma_button_config(
			.text = forma_string("I"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(85.0f)
		));
		if (!row || !forma_widget_add(inner, row)) { forma_window_destroy(window); return 102; }
	}
	for (int i = 0; i < 3; i++) {
		FormaWidget *row = forma_button_create(window, forma_button_config(
			.text = forma_string("O"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(100.0f)
		));
		if (!row || !forma_widget_add(outer, row)) { forma_window_destroy(window); return 102; }
	}

	forma_window_render(window);
	forma_window_render(window);
	FormaScrollState *outer_state = forma_box_scroll(outer);
	FormaScrollState *inner_state = forma_box_scroll(inner);
	if (!outer_state || !inner_state) { forma_window_destroy(window); return 103; }

	/* inner: content 255, viewport 200 -> max 55, step 20. Три тика:
	 * 20, 40, затем частичное потребление 15 с остатком 5 родителю. */
	forma_test_push_motion(100.0f, 100.0f);
	for (int i = 0; i < 3; i++) {
		forma_test_push_wheel(0.0f, -1.0f);
		forma_window_render(window);
	}
	if (!forma_test_near(inner_state->offset.y, 55.0f)) { forma_window_destroy(window); return 104; }
	if (!forma_test_near(outer_state->offset.y, 5.0f)) { forma_window_destroy(window); return 105; }

	/* Дальнейшие тики идут родителю (inner исчерпан). */
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (!forma_test_near(inner_state->offset.y, 55.0f) || !forma_test_near(outer_state->offset.y, 25.0f)) {
		forma_window_destroy(window); return 106;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- D4: FloatLayout с отрицательными координатами ---------- */

static int test_float_negative_coords(void) {
	FormaWindow *window = forma_test_window("FormaGUI D4 negative");
	if (!window) return 110;
	FormaWidget *root = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(window, root)) { forma_window_destroy(window); return 111; }

	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(300.0f), .size.height = forma_size_fixed(300.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	if (!scroller || !forma_widget_add(root, scroller)) { forma_window_destroy(window); return 112; }
	if (!forma_widget_set_position(scroller, forma_pos_px(-100.0f), forma_pos_px(-100.0f))) { forma_window_destroy(window); return 112; }
	for (int i = 0; i < 5; i++) {
		FormaWidget *row = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(80.0f)
		));
		if (!row || !forma_widget_add(scroller, row)) { forma_window_destroy(window); return 113; }
	}

	forma_window_render(window);
	forma_window_render(window);
	FormaScrollState *state = forma_box_scroll(scroller);
	if (!state) { forma_window_destroy(window); return 114; }
	/* Первый кадр меряет FILL-children под нерезервированный viewport:
	 * свежий bar_v сдвигает порог bar_h на один переходный кадр - ждем
	 * установившееся состояние. */
	if (!forma_test_converge(window, state, 5)) { forma_window_destroy(window); return 114; }
	if (!state->bar_v || !forma_test_near(state->scroll_max.y, 100.0f)) { forma_window_destroy(window); return 115; }

	/* Wheel в зоне scroller'а (0,0 внутри (-100..200)^2) прокручивает. */
	forma_test_push_motion(0.0f, 0.0f);
	forma_test_push_wheel(0.0f, -1.0f);
	forma_window_render(window);
	if (state->offset.y <= 0.0f) { forma_window_destroy(window); return 116; }

	/* Полоса в отрицательных координатах: track x 190..200, y -100..200;
	 * клик по пустому track ниже бегунка (экранные координаты: начало
	 * track + локальная позиция за thumb) прокручивает на страницу. */
	if (!forma_test_near(state->track_v.x, 190.0f)) { forma_window_destroy(window); return 117; }
	float target = state->track_v.y + state->thumb_v.offset + state->thumb_v.size + 10.0f;
	forma_test_push_motion(195.0f, target);
	forma_window_render(window);
	forma_test_push_click(FORMA_EVENT_MOUSE_BUTTON_LEFT, 195.0f, target);
	forma_window_render(window);
	if (state->offset.y <= 0.0f) { forma_window_destroy(window); return 118; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_scroll_geometry(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_v_only_invariant())) { fprintf(stderr, "test_v_only_invariant: FAIL %d\n", code); return code; }
	printf("OK D1: vertical-only bar, bar/scroll_max invariant, offset clamp\n");
	if ((code = test_spec_example_second_bar())) { fprintf(stderr, "test_spec_example_second_bar: FAIL %d\n", code); return code; }
	printf("OK D1: spec example - horizontal bar appears because of the vertical one\n");
	if ((code = test_h_only_invariant())) { fprintf(stderr, "test_h_only_invariant: FAIL %d\n", code); return code; }
	printf("OK D1: horizontal-only bar\n");
	if ((code = test_both_bars_invariant())) { fprintf(stderr, "test_both_bars_invariant: FAIL %d\n", code); return code; }
	printf("OK D1: both bars, corner excluded from tracks\n");
	if ((code = test_boundary_exact_fit())) { fprintf(stderr, "test_boundary_exact_fit: FAIL %d\n", code); return code; }
	printf("OK D1: content exactly fitting viewport produces no bars or false ranges\n");
	if ((code = test_window_resize())) { fprintf(stderr, "test_window_resize: FAIL %d\n", code); return code; }
	printf("OK D1: window resize converges to valid bar states\n");
	if ((code = test_bar_drag_first_contact())) { fprintf(stderr, "test_bar_drag_first_contact: FAIL %d\n", code); return code; }
	printf("OK D2: first MOVE+DOWN captures thumb, drag is sticky, release stops it\n");
	if ((code = test_bar_same_batch_track_click())) { fprintf(stderr, "test_bar_same_batch_track_click: FAIL %d\n", code); return code; }
	printf("OK D2: same-batch click pages the empty track, thumb click neither pages nor sticks\n");
	if ((code = test_wheel_foreground_blocking())) { fprintf(stderr, "test_wheel_foreground_blocking: FAIL %d\n", code); return code; }
	printf("OK D3: wheel over non-scrollable foreground does not scroll the background\n");
	if ((code = test_wheel_nested_partial())) { fprintf(stderr, "test_wheel_nested_partial: FAIL %d\n", code); return code; }
	printf("OK D3: nested scroller partially consumes a tick, leftover chains to parent\n");
	if ((code = test_float_negative_coords())) { fprintf(stderr, "test_float_negative_coords: FAIL %d\n", code); return code; }
	printf("OK D4: FloatLayout scroller at negative coordinates scrolls and hits its bar\n");

	printf("scroll geometry: OK\n");
	return 0;
}
