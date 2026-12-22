/* Фаза 2 remediation: WIN-02/05/08/13/15/16 — взаимодействие окон группы.
 *
 * Проверяется:
 *  - WIN-13: forma_floatwin_create на закрытом root (close-request
 *    потреблён, open=false) — отказ с диагностикой LIFECYCLE;
 *  - WIN-15: forma_tooltip_next_wake_ms невидимого окна группы (hidden
 *    window, скрытый root у показанного спутника) — 0; разморозка при
 *    восстановлении эффективной видимости (каскадный render обновляет
 *    ledger);
 *  - WIN-16: WINDOW_MOUSE_LEAVE инвалидирует hover (LEAVE доставляется
 *    подписчикам) и закрывает tooltip-кандидат, захваты кнопок сознательно
 *    сохраняются (drag за пределами поверхности); последующий UP снимает
 *    захват;
 *  - WIN-02: перекрёстный forma_window_render спутника из колбэка root
 *    во время его кадра — тихий отказ с диагностикой RENDER/LIFECYCLE
 *    (раньше — полный кадр с переключением GL-контекста посреди чужого
 *    Nuklear-прохода);
 *  - WIN-05: каскад root пропускает закрытый (close-request потреблён) и
 *    отложенно уничтожаемый спутник; повторные renders без побочных кадров;
 *  - WIN-08: hide/show спутника — переход к видимости наносит геометрию до
 *    нативного показа (smoke: ledger и open-состояние согласованы).
 */
#include <SDL3/SDL.h>
#include <stdio.h>

#include <forma/forma.h>
#include "core/components/tooltip/forma_tooltip_internal.h"
#include "core/object/forma_object_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_window_phase2: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static int g_enter, g_leave, g_downs;

static void cb_enter(FormaEvent *event, void *ud) { (void)event; (void)ud; g_enter++; }
static void cb_leave(FormaEvent *event, void *ud) { (void)event; (void)ud; g_leave++; }

/* WIN-02: колбэк root'а рендерит спутник посреди чужого кадра. */
static FormaWindow *g_sat_to_render;
static void cb_down_render_sat(FormaEvent *event, void *ud) {
	(void)event; (void)ud;
	g_downs++;
	if (g_sat_to_render) forma_window_render(g_sat_to_render);
}

/* WIN-05: колбэк root'а уничтожает спутник — отложенный контракт. */
static FormaWindow *g_destroy_sat;
static void cb_down_destroy_sat(FormaEvent *event, void *ud) {
	(void)event; (void)ud;
	if (g_destroy_sat) forma_window_destroy(g_destroy_sat);
}

static FormaWidget *button_panel(FormaWindow *window, FormaWidget **out_btn) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!box || !forma_window_set_root(window, box)) return NULL;
	FormaWidget *btn = forma_button_create(window, forma_button_config(
		.text = forma_string("B"), .size.width = forma_size_fixed(80.0f), .size.height = forma_size_fixed(24.0f)));
	if (!btn || !forma_widget_add(box, btn)) return NULL;
	if (out_btn) *out_btn = btn;
	return box;
}

static void push_motion(Uint32 window_id, float x, float y) {
	SDL_Event e;
	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION;
	e.motion.windowID = window_id;
	e.motion.x = x;
	e.motion.y = y;
	SDL_PushEvent(&e);
}

static void push_button(Uint32 window_id, bool down, float x, float y) {
	SDL_Event e;
	SDL_zero(e);
	e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	e.button.windowID = window_id;
	e.button.button = SDL_BUTTON_LEFT;
	e.button.down = down;
	e.button.x = x;
	e.button.y = y;
	e.button.clicks = 1;
	SDL_PushEvent(&e);
}

static void push_leave(Uint32 window_id) {
	SDL_Event e;
	SDL_zero(e);
	e.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
	e.window.windowID = window_id;
	SDL_PushEvent(&e);
}

static SDL_WindowID native_id(FormaWindow *window) {
	return SDL_GetWindowID((SDL_Window *)forma_platform_test_window_handle(window->platform));
}

int forma_test_entry_test_window_phase2(int argc, char **argv) {
    (void)argc; (void)argv;
	/* --- 1: WIN-13 — создание спутника на закрытом root -------------------- */
	FormaWindow *root = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("p2-root")));
	CHECK(root != NULL);
	forma_window_request_close(root);
	forma_window_render(root);
	CHECK(!forma_window_is_open(root));
	FormaWindow *ghost = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 100, .height = 80, .title = forma_string("p2-ghost")}));
	CHECK(ghost == NULL);
	FormaDiagError diag;
	CHECK(forma_diag_error_last(&diag));
	CHECK(diag.record.reason == FORMA_DIAG_REASON_INVALID_ARG &&
	      diag.record.category == FORMA_DIAG_CAT_LIFECYCLE &&
	      diag.record.value == FORMA_DIAG_CAUSE_LIFECYCLE);
	forma_diag_error_clear();
	forma_window_destroy(root);

	/* --- 2: WIN-15 — tooltip wake невидимых окон группы --------------------- */
	FormaWindow *w2 = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("p2-tt")));
	CHECK(w2 != NULL);
	FormaWidget *w2_btn = NULL;
	CHECK(button_panel(w2, &w2_btn) != NULL);
	CHECK(forma_widget_set_tooltip(w2_btn, "hint"));
	CHECK(w2->tooltip != NULL);
	w2->tooltip->pending = true;
	w2->tooltip->owner_id = forma_object_id(&w2_btn->object);
	uint64_t deadline = forma_platform_now_ms() + 60000;
	w2->tooltip->deadline_ms = deadline;
	/* Скрытое окно: дежурство не пробуждается; show размораживает. */
	forma_window_hide(w2);
	CHECK(forma_tooltip_next_wake_ms(w2) == 0);
	forma_window_show(w2);
	CHECK(forma_tooltip_next_wake_ms(w2) == deadline);
	forma_window_hide(w2);
	CHECK(forma_tooltip_next_wake_ms(w2) == 0);
	forma_window_destroy(w2);

	/* Спутник: wake подчиняется эффективной видимости группы. */
	FormaWindow *r3 = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("p2-grp")));
	CHECK(r3 != NULL);
	FormaWindow *s3 = forma_floatwin_create(r3,
		forma_floatwin_config(.window = {.width = 120, .height = 90, .title = forma_string("p2-sat")}));
	CHECK(s3 != NULL);
	FormaWidget *s3_btn = NULL;
	CHECK(button_panel(s3, &s3_btn) != NULL);
	CHECK(forma_widget_set_tooltip(s3_btn, "sat hint"));
	CHECK(s3->tooltip != NULL);
	/* Показанный спутник при скрытом root: дежурство молчит. pending
	 * ставится после рендеров каскада — tick живого кадра сбрасывает
	 * pending без hover-кандидата (машина состояний), gate читается
	 * whitebox'ом между кадрами. */
	forma_window_hide(r3);
	forma_window_show(s3);
	forma_window_render(r3);
	CHECK(forma_tooltip_next_wake_ms(s3) == 0);
	forma_window_show(r3);
	forma_window_render(r3);
	s3->tooltip->pending = true;
	s3->tooltip->owner_id = forma_object_id(&s3_btn->object);
	s3->tooltip->deadline_ms = deadline;
	CHECK(forma_tooltip_next_wake_ms(s3) == deadline);
	forma_window_hide(r3);
	forma_window_render(r3);
	CHECK(forma_tooltip_next_wake_ms(s3) == 0);
	forma_window_destroy(r3);

	/* --- 3: WIN-16 + WIN-02 — hover/leave/захваты и перекрёстный render ---- */
	FormaWindow *r5 = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("p2-io")));
	CHECK(r5 != NULL);
	FormaWindow *sat5 = forma_floatwin_create(r5,
		forma_floatwin_config(.window = {.width = 120, .height = 90, .title = forma_string("p2-io-sat")}));
	CHECK(sat5 != NULL);
	forma_window_show(r5);
	FormaWidget *r5_btn = NULL;
	CHECK(button_panel(r5, &r5_btn) != NULL);
	CHECK(forma_widget_on(r5_btn, FORMA_EVENT_MOUSE_ENTER, cb_enter, NULL));
	CHECK(forma_widget_on(r5_btn, FORMA_EVENT_MOUSE_LEAVE, cb_leave, NULL));
	CHECK(forma_widget_on(r5_btn, FORMA_EVENT_MOUSE_DOWN, cb_down_render_sat, NULL));
	g_sat_to_render = sat5;
	g_enter = g_leave = g_downs = 0;
	forma_window_render(r5);
	SDL_WindowID rid = native_id(r5);
	CHECK(rid != 0);
	/* Точка ввода — центр фактических bounds кнопки (titlebar/layout
	 * смещают (0,0)-origin; геометрия кадра 0 уже нанесена). */
	FormaRect btn_rect = {0};
	CHECK(forma_widget_get_bounds(r5_btn, &btn_rect));
	float mx = btn_rect.x + btn_rect.width * 0.5f;
	float my = btn_rect.y + btn_rect.height * 0.5f;

	push_motion(rid, mx, my);
	forma_window_render(r5);
	CHECK(r5->event_core.hover == forma_object_id(&r5_btn->object));
	CHECK(g_enter == 1);

	/* DOWN: захват ставится; колбэк рендерит спутник — WIN-02 тихий отказ. */
	push_button(rid, true, mx, my);
	forma_window_render(r5);
	CHECK(g_downs == 1);
	CHECK(forma_diag_error_last(&diag));
	CHECK(diag.record.category == FORMA_DIAG_CAT_RENDER &&
	      diag.record.reason == FORMA_DIAG_REASON_GENERIC_FAILED &&
	      diag.record.value == FORMA_DIAG_CAUSE_LIFECYCLE);
	forma_diag_error_clear();
	CHECK(r5->event_core.press_capture[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1] ==
	      forma_object_id(&r5_btn->object));

	/* LEAVE: hover сбрасывается (LEAVE доставлен), захват жив. */
	push_leave(rid);
	forma_window_render(r5);
	CHECK(r5->event_core.hover == 0);
	CHECK(g_leave == 1);
	CHECK(r5->event_core.press_capture[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1] ==
	      forma_object_id(&r5_btn->object));

	/* UP: захват снят штатно (drag за пределами поверхности завершён). */
	push_button(rid, false, mx, my);
	forma_window_render(r5);
	CHECK(r5->event_core.press_capture[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1] == 0);
	forma_window_destroy(r5);

	/* --- 4: WIN-05 + WIN-08 — каскад пропускает неживые спутники ----------- */
	FormaWindow *r6 = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("p2-casc")));
	CHECK(r6 != NULL);
	FormaWindow *s6 = forma_floatwin_create(r6,
		forma_floatwin_config(.window = {.width = 120, .height = 90, .title = forma_string("p2-casc-a")}));
	CHECK(s6 != NULL);
	forma_window_show(r6);
	forma_window_show(s6);
	forma_window_render(r6);
	CHECK(forma_window_is_open(s6));
	CHECK(forma_window_effectively_visible(s6));
	/* WIN-08 smoke: hide/show — ledger согласован с нативным состоянием. */
	forma_window_hide(s6);
	forma_window_render(r6);
	CHECK(!forma_window_effectively_visible(s6));
	forma_window_show(s6);
	forma_window_render(r6);
	CHECK(forma_window_effectively_visible(s6));

	/* Закрытый спутник пропускается каскадом. */
	forma_window_request_close(s6);
	forma_window_render(r6);
	CHECK(!forma_window_is_open(s6));
	CHECK(!forma_window_effectively_visible(s6));
	forma_window_render(r6);
	forma_window_render(r6);

	/* Отложенно уничтожаемый спутник: destroy из собственного колбэка
	 * (кадр спутника в полёте) уходит в destroy_pending; каскад root
	 * синхронизирует видимость (WIN-05) и пропускает кадр; повторный
	 * destroy освобождает. */
	FormaWindow *s7 = forma_floatwin_create(r6,
		forma_floatwin_config(.window = {.width = 120, .height = 90, .title = forma_string("p2-casc-b")}));
	CHECK(s7 != NULL);
	forma_window_show(s7);
	FormaWidget *s7_btn = NULL;
	CHECK(button_panel(s7, &s7_btn) != NULL);
	CHECK(forma_widget_on(s7_btn, FORMA_EVENT_MOUSE_DOWN, cb_down_destroy_sat, NULL));
	g_destroy_sat = s7;
	forma_window_render(r6);
	FormaRect s7_rect = {0};
	CHECK(forma_widget_get_bounds(s7_btn, &s7_rect));
	push_button(native_id(s7), true,
		s7_rect.x + s7_rect.width * 0.5f, s7_rect.y + s7_rect.height * 0.5f);
	forma_window_render(r6);
	CHECK(s7->destroy_pending);
	forma_window_render(r6);
	CHECK(!forma_window_effectively_visible(s7));
	forma_window_render(r6);
	CHECK(forma_window_is_open(r6));
	forma_window_destroy(s7);
	forma_window_destroy(r6);

	printf("test_window_phase2: PASS\n");
	return 0;
}
