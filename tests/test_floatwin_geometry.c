/*
 * Этап 7 (FloatWin): геометрия спутника — forma_floatwin_set_position/
 * set_size/set_anchor. Проверяется: строго-для-спутников гард (root → false);
 * позиция PX/OUTSET (positive outset за концевым краем клиентской области
 * без клампы — Win32 GetWindowRect проба на видимых окнах); unset-ось
 * сохраняет значение (до первого позиционирования обеими осями — нет
 * действия); пересчёт каждый кадр — спутник следует за resize root
 * (PERCENT пере-разрешается) без действий приложения; set_size в логических
 * px поверхности спутника с нативной клампой min (config.window) и
 * доставкой FORMA_EVENT_WINDOW_RESIZED; anchor — разрешение относительно
 * bounds виджета, следование за перемещением anchor, detach/attach anchor
 * временно скрывает спутник при неизменной запрошенной видимости,
 * уничтожение anchor открепляет с сохранением последней позиции;
 * вытеснение hints (set_position снимает anchor, set_anchor снимает
 * позиционные hints).
 *
 * OS-truth пробы (GetWindowRect, клиентский origin root) — _WIN32; на
 * прочих платформах проверяется intent-уровень (последняя применённая
 * rel-позиция платформенного слоя и логические размеры).
 */
#include <math.h>
#include <stdio.h>
#include <stdint.h>

#include <SDL3/SDL.h>
#ifdef _WIN32
#include <windows.h>
#endif

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_floatwin_geometry: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

#if defined(__linux__)
/* PLAT-24 (аудит 2026-12-03): OS-truth на Linux через сами SDL-геттеры.
 * SDL_GetWindowPosition на X11 возвращает origin фрейма; клиентский origin
 * root = position + borders (Xvfb/без WM: borders нулевые, reparenting нет —
 * формула вырождается в тождество). Спутник — borderless popup, его
 * frame==content, поэтому экранная позиция сравнима напрямую. Допуск ±1:
 * округление масштаба на WM-стеках Linux не обязано совпадать с
 * lround() forma-книги. */
static bool test_sdl_content_origin(SDL_Window *win, int *x, int *y) {
	if (!win || !SDL_GetWindowPosition(win, x, y)) return false;
	int left = 0, top = 0, right = 0, bottom = 0;
	if (SDL_GetWindowBordersSize(win, &top, &left, &bottom, &right)) {
		*x += left;
		*y += top;
	}
	return true;
}
static bool test_sdl_screen_pos(FormaWindow *window, int *x, int *y) {
	void *sdl = forma_platform_test_window_handle(window->platform);
	return sdl && SDL_GetWindowPosition((SDL_Window *)sdl, x, y);
}
static bool test_abs_within(int a, int b, int tol) {
	int d = a - b;
	return d <= tol && d >= -tol;
}
#endif

#ifdef _WIN32
static HWND test_hwnd(const FormaWindow *window) {
	void *sdl = forma_platform_test_window_handle(window->platform);
	if (!sdl) return NULL;
	return (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties((SDL_Window *)sdl),
		SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
}

/* Клиентский origin root в экранных координатах (Win32) — база rel-проб. */
static bool test_client_origin(HWND hwnd, POINT *out) {
	RECT rect;
	if (!hwnd || !GetClientRect(hwnd, &rect)) return false;
	out->x = rect.left;
	out->y = rect.top;
	return ClientToScreen(hwnd, out) != 0;
}
#endif

static FormaWidget *panel(FormaWindow *window, const char *text) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill()));
	if (!box || !forma_window_set_root(window, box)) return NULL;
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = text, .width = forma_size_auto(), .height = forma_size_auto()));
	if (!label || !forma_widget_add(box, label)) return NULL;
	return box;
}

static FormaWindow *test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = title, .width = 800, .height = 600));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	/* Инструментированная сборка создаёт окна SDL-скрытыми при core
	 * hidden=false: show() был бы no-op. hide() синхронизирует core с
	 * нативной (SDL_HideWindow на скрытом - no-op), последующий show()
	 * выполняет реальный переход видимости спутников не хуже root. */
	forma_window_hide(window);
	return window;
}

static int test_lround_int(double value) {
	return (int)lround(value);
}

/* --- 1. Гард: функции строго для спутников --------------------------------- */

static int test_geometry_root_guard(void) {
	FormaWindow *root = test_window("geom guard");
	CHECK(root != NULL);
	CHECK(panel(root, "R") != NULL);
	FormaWidget *widget = forma_button_create(root, forma_button_config(.text = "W"));
	CHECK(widget != NULL);

	CHECK(!forma_floatwin_set_position(root, forma_pos_px(10.0f), forma_pos_px(10.0f)));
	CHECK(!forma_floatwin_set_size(root, 100, 100));
	CHECK(!forma_floatwin_set_anchor(root, widget, forma_pos_px(0.0f), forma_pos_px(0.0f)));
	CHECK(!forma_floatwin_set_position(NULL, forma_pos_px(10.0f), forma_pos_px(10.0f)));

	forma_window_destroy(root);
	return 0;
}

/* --- 2. Позиция PX + OUTSET, on-screen проба Win32 -------------------------- */

static int test_geometry_position_outset(void) {
	FormaWindow *root = test_window("geom position");
	CHECK(root != NULL);
	CHECK(panel(root, "R") != NULL);

	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 240, .height = 120}));
	CHECK(sat != NULL);
	CHECK(panel(sat, "S") != NULL);
	CHECK(forma_floatwin_set_position(sat, forma_pos_px(100.0f), forma_pos_px(50.0f)));

	forma_window_show(root);
	forma_window_show(sat);
	forma_window_render(root);

	float scale = forma_platform_window_scale(root->platform);
	CHECK(scale > 0.0f);
	int rel_x = 0, rel_y = 0;
	CHECK(forma_platform_window_position(sat->platform, &rel_x, &rel_y));
	CHECK(rel_x == test_lround_int(100.0 * scale) && rel_y == test_lround_int(50.0 * scale));

#ifdef _WIN32
	HWND root_hwnd = test_hwnd(root);
	HWND sat_hwnd = test_hwnd(sat);
	POINT origin;
	RECT rect;
	CHECK(test_client_origin(root_hwnd, &origin));
	CHECK(GetWindowRect(sat_hwnd, &rect));
	/* Рамочное окно root: SDL popup rel отсчитывается от клиентского origin. */
	CHECK((int)rect.left == origin.x + test_lround_int(100.0 * scale));
	CHECK((int)rect.top == origin.y + test_lround_int(50.0 * scale));
#elif defined(__linux__)
	int ox = 0, oy = 0, sx = 0, sy = 0;
	CHECK(test_sdl_content_origin((SDL_Window *)forma_platform_test_window_handle(root->platform), &ox, &oy));
	CHECK(test_sdl_screen_pos(sat, &sx, &sy));
	CHECK(test_abs_within(sx, ox + test_lround_int(100.0 * scale), 1));
	CHECK(test_abs_within(sy, oy + test_lround_int(50.0 * scale), 1));
#endif

	/* OUTSET: начало спутника на value за концевым краем клиентской области;
	 * x = 800 + 12 (вне окна), y = 48. Win32 без клампы (CONSTRAIN_POPUP=false). */
	CHECK(forma_floatwin_set_position(sat, forma_pos_outset(12.0f), forma_pos_px(48.0f)));
	forma_window_render(root);
	float logical_w = 0.0f, logical_h = 0.0f;
	CHECK(forma_platform_window_logical_size(root->platform, &logical_w, &logical_h));
	CHECK(forma_platform_window_position(sat->platform, &rel_x, &rel_y));
	CHECK(rel_x == test_lround_int(logical_w * scale + 12.0 * scale));
	CHECK(rel_y == test_lround_int(48.0 * scale));

#ifdef _WIN32
	POINT origin2;
	RECT rect2;
	CHECK(test_client_origin(root_hwnd, &origin2));
	CHECK(GetWindowRect(sat_hwnd, &rect2));
	CHECK((int)rect2.left == origin2.x + test_lround_int((logical_w + 12.0) * scale));
	CHECK((int)rect2.top == origin2.y + test_lround_int(48.0 * scale));
#elif defined(__linux__)
	int ox2 = 0, oy2 = 0, sx2 = 0, sy2 = 0;
	CHECK(test_sdl_content_origin((SDL_Window *)forma_platform_test_window_handle(root->platform), &ox2, &oy2));
	CHECK(test_sdl_screen_pos(sat, &sx2, &sy2));
	CHECK(test_abs_within(sx2, ox2 + test_lround_int((logical_w + 12.0) * scale), 1));
	CHECK(test_abs_within(sy2, oy2 + test_lround_int(48.0 * scale), 1));
#endif

	forma_window_destroy(sat);
	forma_window_destroy(root);
	return 0;
}

/* --- 3. Unset-ось: сохранение значения, до первого позиционирования — нет --- */

static int test_geometry_unset_axis(void) {
	FormaWindow *root = test_window("geom unset");
	CHECK(root != NULL);
	CHECK(panel(root, "R") != NULL);
	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 120, .height = 80}));
	CHECK(sat != NULL);
	CHECK(panel(sat, "S") != NULL);
	forma_window_show(root);
	forma_window_show(sat);
	forma_window_render(root);

	float scale = forma_platform_window_scale(root->platform);
	CHECK(scale > 0.0f);
	FormaPos unset = {0};
	int rel_x = 0, rel_y = 0;

	/* Частичное позиционирование без применённой позиции — нет действия. */
	CHECK(forma_floatwin_set_position(sat, forma_pos_px(100.0f), unset));
	CHECK(!forma_platform_window_position(sat->platform, &rel_x, &rel_y));
	CHECK(forma_floatwin_set_position(sat, unset, forma_pos_px(50.0f)));
	CHECK(!forma_platform_window_position(sat->platform, &rel_x, &rel_y));

	/* Полное позиционирование; затем unset-ось сохраняет значение. */
	CHECK(forma_floatwin_set_position(sat, forma_pos_px(100.0f), forma_pos_px(50.0f)));
	forma_window_render(root);
	CHECK(forma_platform_window_position(sat->platform, &rel_x, &rel_y));
	CHECK(rel_x == test_lround_int(100.0 * scale) && rel_y == test_lround_int(50.0 * scale));

	CHECK(forma_floatwin_set_position(sat, unset, forma_pos_px(80.0f)));
	forma_window_render(root);
	CHECK(forma_platform_window_position(sat->platform, &rel_x, &rel_y));
	CHECK(rel_x == test_lround_int(100.0 * scale) && rel_y == test_lround_int(80.0 * scale));

	forma_window_destroy(sat);
	forma_window_destroy(root);
	return 0;
}

/* --- 4. Следование за resize root: PERCENT пере-разрешается каждый кадр ----- */

static int test_geometry_follow_root_resize(void) {
	FormaWindow *root = test_window("geom follow");
	CHECK(root != NULL);
	CHECK(panel(root, "R") != NULL);
	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 120, .height = 80}));
	CHECK(sat != NULL);
	CHECK(panel(sat, "S") != NULL);
	CHECK(forma_floatwin_set_position(sat, forma_pos_percent(0.5f), forma_pos_px(20.0f)));
	forma_window_show(root);
	forma_window_show(sat);
	forma_window_render(root);

	float scale = forma_platform_window_scale(root->platform);
	float logical_w = 0.0f, logical_h = 0.0f;
	CHECK(forma_platform_window_logical_size(root->platform, &logical_w, &logical_h));
	int rel_x = 0, rel_y = 0;
	CHECK(forma_platform_window_position(sat->platform, &rel_x, &rel_y));
	CHECK(rel_x == test_lround_int(logical_w * 0.5 * scale));
	CHECK(rel_y == test_lround_int(20.0 * scale));

	/* Root resize без действий приложения: следующий кадр каскада
	 * пере-разрешает PERCENT от нового размера клиентской области. */
	void *root_sdl = forma_platform_test_window_handle(root->platform);
	CHECK(root_sdl != NULL);
	CHECK(SDL_SetWindowSize((SDL_Window *)root_sdl, 1200, 700));
	for (int i = 0; i < 8; i++) {
		forma_window_wait_event(root, 50);
		forma_window_render(root);
		float new_w = 0.0f, new_h = 0.0f;
		if (!forma_platform_window_logical_size(root->platform, &new_w, &new_h)) continue;
		if (new_w == logical_w) continue;
		logical_w = new_w;
		logical_h = new_h;
		break;
	}
	CHECK(logical_w != 800.0f);
	CHECK(forma_platform_window_position(sat->platform, &rel_x, &rel_y));
	CHECK(rel_x == test_lround_int(logical_w * 0.5 * scale));
	CHECK(rel_y == test_lround_int(20.0 * scale));

#ifdef _WIN32
	HWND root_hwnd = test_hwnd(root);
	HWND sat_hwnd = test_hwnd(sat);
	POINT origin;
	RECT rect;
	CHECK(test_client_origin(root_hwnd, &origin));
	CHECK(GetWindowRect(sat_hwnd, &rect));
	CHECK((int)rect.left == origin.x + test_lround_int(logical_w * 0.5 * scale));
	CHECK((int)rect.top == origin.y + test_lround_int(20.0 * scale));
#elif defined(__linux__)
	int ox = 0, oy = 0, sx = 0, sy = 0;
	CHECK(test_sdl_content_origin((SDL_Window *)forma_platform_test_window_handle(root->platform), &ox, &oy));
	CHECK(test_sdl_screen_pos(sat, &sx, &sy));
	CHECK(test_abs_within(sx, ox + test_lround_int(logical_w * 0.5 * scale), 1));
	CHECK(test_abs_within(sy, oy + test_lround_int(20.0 * scale), 1));
#endif

	forma_window_destroy(sat);
	forma_window_destroy(root);
	return 0;
}

/* --- 5. set_size: логические px, нативная клампа min, RESIZED --------------- */

static int resized_flag = 0;
static void test_on_resized(FormaEvent *event, void *userdata) {
	(void)event;
	(void)userdata;
	resized_flag++;
}

static int test_geometry_set_size(void) {
	FormaWindow *root = test_window("geom size");
	CHECK(root != NULL);
	CHECK(panel(root, "R") != NULL);
	/* min_width = width: клампа set_size ниже минимума уходит в нативную
	 * WM-клампу (SDL_SetWindowMinimumSize). */
	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 300, .height = 120, .min_width = 300}));
	CHECK(sat != NULL);
	CHECK(panel(sat, "S") != NULL);
	CHECK(forma_window_on(sat, FORMA_EVENT_WINDOW_RESIZED, test_on_resized, NULL) != 0);
	forma_window_show(root);
	forma_window_show(sat);
	forma_window_render(root);
	resized_flag = 0;

	float sat_scale = forma_platform_window_scale(sat->platform);
	CHECK(sat_scale > 0.0f);

	CHECK(forma_floatwin_set_size(sat, 200, 80));
	/* Логический размер после нативной клампы: ширина поднята до min. */
	for (int i = 0; i < 8; i++) {
		forma_window_wait_event(root, 50);
		forma_window_render(root);
		float w = 0.0f, h = 0.0f;
		if (forma_platform_window_logical_size(sat->platform, &w, &h) && w >= 300.0f) break;
	}
	float w = 0.0f, h = 0.0f;
	CHECK(forma_platform_window_logical_size(sat->platform, &w, &h));
	CHECK(w >= 300.0f);
	CHECK(h == test_lround_int(80.0 * sat_scale) / sat_scale);
	int nw = 0, nh = 0;
	CHECK(forma_platform_window_size(sat->platform, &nw, &nh));
	CHECK(nw == test_lround_int(w * sat_scale) && nh == test_lround_int(80.0 * sat_scale));

	/* RESIZED доставлен после фактического применения. */
	CHECK(resized_flag >= 1);

	/* Невалидные размеры. */
	CHECK(!forma_floatwin_set_size(sat, 0, 80));
	CHECK(!forma_floatwin_set_size(sat, 200, -1));

	forma_window_destroy(sat);
	forma_window_destroy(root);
	return 0;
}

/* --- 6. Anchor: разрешение от bounds, следование, detach/destroy ------------ */

static int test_geometry_anchor(void) {
	FormaWindow *root = test_window("geom anchor");
	CHECK(root != NULL);
	FormaWidget *root_box = forma_box_create(root, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill()));
	CHECK(root_box != NULL && forma_window_set_root(root, root_box));
	FormaWidget *frame = forma_float_create(root, forma_float_config(
		.width = forma_size_fill(), .height = forma_size_fill()));
	CHECK(frame != NULL && forma_widget_add(root_box, frame));
	FormaWidget *anchor = forma_button_create(root, forma_button_config(
		.text = "A", .width = forma_size_fixed(100.0f), .height = forma_size_fixed(40.0f)));
	CHECK(anchor != NULL && forma_widget_add(frame, anchor));
	CHECK(forma_widget_set_position(anchor, forma_pos_px(120.0f), forma_pos_px(40.0f)));
	CHECK(forma_font_load(root, "fonts/sharetech.otf", 18.0f) != NULL);

	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 120, .height = 80}));
	CHECK(sat != NULL);
	CHECK(panel(sat, "S") != NULL);
	CHECK(forma_floatwin_set_anchor(sat, anchor, forma_pos_outset(12.0f), forma_pos_px(0.0f)));
	forma_window_show(root);
	forma_window_show(sat);
	forma_window_render(root);

	float scale = forma_platform_window_scale(root->platform);
	CHECK(scale > 0.0f);
	/* anchor bounds (120,40,100,40); outset 12 → x = 120+100+12 = 232. */
	FormaRect bounds = {0};
	CHECK(forma_widget_get_bounds(anchor, &bounds));
	CHECK(bounds.x == 120.0f && bounds.y == 40.0f && bounds.width == 100.0f);
	int rel_x = 0, rel_y = 0;
	CHECK(forma_platform_window_position(sat->platform, &rel_x, &rel_y));
	CHECK(rel_x == test_lround_int((bounds.x + bounds.width + 12.0) * scale));
	CHECK(rel_y == test_lround_int(bounds.y * scale));

	/* Перемещение anchor: следующий кадр каскада — спутник следует. */
	CHECK(forma_widget_set_position(anchor, forma_pos_px(300.0f), forma_pos_px(80.0f)));
	forma_window_render(root);
	CHECK(forma_widget_get_bounds(anchor, &bounds));
	CHECK(bounds.x == 300.0f && bounds.y == 80.0f);
	CHECK(forma_platform_window_position(sat->platform, &rel_x, &rel_y));
	CHECK(rel_x == test_lround_int((bounds.x + bounds.width + 12.0) * scale));
	CHECK(rel_y == test_lround_int(bounds.y * scale));

	/* Detach anchor: спутник временно скрыт нативно, запрошенная видимость
	 * и forma_window_is_hidden неизменны. */
	CHECK(forma_widget_detach(anchor));
	forma_window_render(root);
	CHECK(!sat->floatwin_effective_visible);
	CHECK(forma_window_is_hidden(sat) == false);
	CHECK(!forma_platform_window_get_visible(sat->platform));
	int keep_x = rel_x, keep_y = rel_y;
	CHECK(forma_platform_window_position(sat->platform, &rel_x, &rel_y));
	CHECK(rel_x == keep_x && rel_y == keep_y);

	/* Attach: запрошенная видимость восстанавливается. */
	CHECK(forma_widget_attach(anchor));
	forma_window_render(root);
	CHECK(sat->floatwin_effective_visible);
	CHECK(forma_platform_window_get_visible(sat->platform));

	/* Уничтожение anchor: ссылка снята, спутник на последней позиции. */
	CHECK(forma_widget_delete(anchor));
	forma_window_render(root);
	CHECK(sat->floatwin_anchor == NULL);
	CHECK(sat->floatwin_effective_visible);
	CHECK(forma_platform_window_position(sat->platform, &rel_x, &rel_y));
	CHECK(rel_x == keep_x && rel_y == keep_y);
	CHECK(forma_platform_window_get_visible(sat->platform));

	forma_window_destroy(sat);
	forma_window_destroy(root);
	return 0;
}

/* --- 7. Вытеснение hints: set_position ↔ set_anchor ------------------------- */

static int test_geometry_hint_displacement(void) {
	FormaWindow *root = test_window("geom displace");
	CHECK(root != NULL);
	FormaWidget *root_box = forma_box_create(root, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill()));
	CHECK(root_box != NULL && forma_window_set_root(root, root_box));
	FormaWidget *anchor = forma_button_create(root, forma_button_config(.text = "A"));
	CHECK(anchor != NULL && forma_widget_add(root_box, anchor));
	CHECK(forma_font_load(root, "fonts/sharetech.otf", 18.0f) != NULL);

	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 120, .height = 80}));
	CHECK(sat != NULL);
	CHECK(panel(sat, "S") != NULL);

	CHECK(forma_floatwin_set_anchor(sat, anchor, forma_pos_px(10.0f), forma_pos_px(20.0f)));
	CHECK(sat->floatwin_anchor == anchor);
	CHECK(forma_pos_is_set(sat->floatwin_anchor_x));

	/* set_position снимает anchor. */
	CHECK(forma_floatwin_set_position(sat, forma_pos_px(1.0f), forma_pos_px(2.0f)));
	CHECK(sat->floatwin_anchor == NULL);
	CHECK(!forma_pos_is_set(sat->floatwin_anchor_x));
	CHECK(forma_pos_is_set(sat->floatwin_pos_x));

	/* set_anchor снимает позиционные hints. */
	CHECK(forma_floatwin_set_anchor(sat, anchor, forma_pos_px(10.0f), forma_pos_px(20.0f)));
	CHECK(sat->floatwin_anchor == anchor);
	CHECK(!forma_pos_is_set(sat->floatwin_pos_x));
	CHECK(!forma_pos_is_set(sat->floatwin_pos_y));

	/* Явная отвязка: hints anchor очищены, позиционных hints нет —
	 * спутник остаётся на последней эффективной позиции. */
	CHECK(forma_floatwin_set_anchor(sat, NULL, forma_pos_px(99.0f), forma_pos_px(99.0f)));
	CHECK(sat->floatwin_anchor == NULL);
	CHECK(!forma_pos_is_set(sat->floatwin_anchor_x));
	CHECK(!forma_pos_is_set(sat->floatwin_pos_x));

	/* anchor чужого окна — отказ: runtime один, второе root-окно создать
	 * нельзя; виджет дерева самого спутника принадлежит не owner-окну и
	 * отклоняется тем же guard'ом (CAUSE_LIFECYCLE). */
	FormaWidget *foreign_root_box = forma_box_create(sat, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill()));
	CHECK(foreign_root_box != NULL && forma_window_set_root(sat, foreign_root_box));
	FormaWidget *foreign = forma_button_create(sat, forma_button_config(.text = "F"));
	CHECK(foreign != NULL);
	CHECK(!forma_floatwin_set_anchor(sat, foreign, forma_pos_px(0.0f), forma_pos_px(0.0f)));
	CHECK(sat->floatwin_anchor == NULL);
	CHECK(!forma_pos_is_set(sat->floatwin_anchor_x));

	forma_window_destroy(sat);
	forma_window_destroy(root);
	return 0;
}

int main(void) {
	setvbuf(stdout, NULL, _IONBF, 0);
	/* Проверка реальной on-screen геометрии: окна показываются по-настоящему,
	 * но без активации (фокус не крадётся у пользователя). */
	SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
	int rc;
	if ((rc = test_geometry_root_guard()) != 0) return rc;
	if ((rc = test_geometry_position_outset()) != 0) return rc;
	if ((rc = test_geometry_unset_axis()) != 0) return rc;
	if ((rc = test_geometry_follow_root_resize()) != 0) return rc;
	if ((rc = test_geometry_set_size()) != 0) return rc;
	if ((rc = test_geometry_anchor()) != 0) return rc;
	if ((rc = test_geometry_hint_displacement()) != 0) return rc;
	printf("test_floatwin_geometry: OK\n");
	return 0;
}
