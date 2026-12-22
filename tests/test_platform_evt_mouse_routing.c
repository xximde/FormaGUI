/* EVT-01/EVT-02: маршрутизация zero-id mouse-событий и чужих BUTTON_UP.
 *
 * SDL3 посылает zero-id mouse-события с глобальными экранными координатами
 * (курсор вне всех поверхностей) и BUTTON_UP с windowID окна, поверх
 * которого произошло отпускание. В группе из нескольких окон:
 *  - zero-id mouse-события доставляются только окнам-держателям захвата
 *    (запрос forma_platform_set_capture_query) с переэкранированием
 *    global − position; без держателей — отбрасываются (раньше broadcast
 *    портил hover/cursor-состояние каждого окна);
 *  - BUTTON_UP с чужим windowID доходит до владельца события и
 *    дополнительно к каждому прочему держателю захвата, координаты копии
 *    = foreign_local + foreign_pos − holder_pos (завершение drag-захвата
 *    корня при отпускании над спутником);
 *  - одноконный fallback: прежняя доставка в единственное окно без
 *    переэкранирования (контракт синтетической инъекции тестов/бенчей);
 *    чужой BUTTON_UP отбрасывается фильтром кадра.
 */
#include <SDL3/SDL.h>
#include <stdio.h>

#include "nuklear/nuklear.h"
#include "platform/platform.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_platform_evt_mouse_routing: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

#define EPS 0.02f

static bool g_hold_a, g_hold_b;
static bool query_a(void *ud) { (void)ud; return g_hold_a; }
static bool query_b(void *ud) { (void)ud; return g_hold_b; }

static void push_motion_id(Uint32 id, float x, float y) {
	SDL_Event e;
	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION;
	e.motion.windowID = id;
	e.motion.x = x;
	e.motion.y = y;
	SDL_PushEvent(&e);
}

static void push_zero_button(int button, bool down, float gx, float gy) {
	SDL_Event e;
	SDL_zero(e);
	e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	e.button.windowID = 0;
	e.button.button = (Uint8)button;
	e.button.down = down;
	e.button.x = gx;
	e.button.y = gy;
	e.button.clicks = 1;
	SDL_PushEvent(&e);
}

static void push_foreign_button_up(Uint32 owner_id, int button, float lx, float ly) {
	SDL_Event e;
	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_BUTTON_UP;
	e.button.windowID = owner_id;
	e.button.button = (Uint8)button;
	e.button.down = false;
	e.button.x = lx;
	e.button.y = ly;
	e.button.clicks = 1;
	SDL_PushEvent(&e);
}

static float approx(float a, float b) { return (a - b < 0 ? b - a : a - b) < EPS; }

/* Последняя mouse_button запись raw-снапшота окна или NULL. */
static const FormaRawEvent *last_button(const FormaPlatformWindow *w) {
	FormaRawEventBatch b = forma_platform_raw_events(w);
	for (size_t i = b.count; i > 0; i--)
		if (b.items[i - 1].type == FORMA_RAW_EVENT_MOUSE_BUTTON)
			return &b.items[i - 1];
	return NULL;
}

int forma_test_entry_test_platform_evt_mouse_routing(int argc, char **argv) {
    (void)argc; (void)argv;
	CHECK(forma_platform_runtime_start());

	FormaPlatformWindow *wa = forma_platform_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("evt-a")));
	CHECK(wa != NULL);
	FormaPlatformWindow *wb = forma_platform_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("evt-b")));
	CHECK(wb != NULL);

	struct nk_context *ca = forma_platform_frame_begin(wa);
	CHECK(ca != NULL);
	struct nk_context *cb = forma_platform_frame_begin(wb);
	CHECK(cb != NULL);

	/* Атрибуция SDL_Window ↔ FormaPlatformWindow по доставке: порядок
	 * SDL_GetWindows не обязан совпадать с порядком создания. Далее все
	 * сценарии сформулированы в терминах wa/wb (держатели захвата); пара
	 * pa/pb нужна только для разового маппинга id и SDL-хендлов. */
	int count = 0;
	SDL_Window **wins = SDL_GetWindows(&count);
	/* SDL выделяет массив на каждый вызов: читаем id и хендлы, освобождаем
	 * массив до CHECK и первых выходов. */
	SDL_WindowID ida = (count == 2) ? SDL_GetWindowID(wins[0]) : 0;
	SDL_WindowID idb = (count == 2) ? SDL_GetWindowID(wins[1]) : 0;
	SDL_Window *w0 = (count == 2) ? wins[0] : NULL;
	SDL_Window *w1 = (count == 2) ? wins[1] : NULL;
	SDL_free(wins);
	CHECK(count == 2 && ida != 0 && idb != 0);
	float pre_a = ca->input.mouse.pos.x;
	push_motion_id(ida, 111, 0);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(forma_platform_frame_begin(wb) != NULL);
	FormaPlatformWindow *pa = (ca->input.mouse.pos.x != pre_a) ? wa : wb;
	SDL_Window *sdl_wa = (pa == wa) ? w0 : w1;
	SDL_Window *sdl_wb = (pa == wa) ? w1 : w0;
	Uint32 id_wa = SDL_GetWindowID(sdl_wa);
	Uint32 id_wb = SDL_GetWindowID(sdl_wb);
	CHECK(id_wa != 0 && id_wb != 0 && id_wa != id_wb &&
	      ((id_wa == ida && id_wb == idb) || (id_wa == idb && id_wb == ida)));

	/* Детерминированные позиции; фактические значения читаются обратно
	 * (WM может скорректировать), ожидания считаются от них. */
	SDL_SetWindowPosition(sdl_wa, 120, 90);
	SDL_SetWindowPosition(sdl_wb, 600, 400);
	SDL_SyncWindow(sdl_wa);
	SDL_SyncWindow(sdl_wb);
	int ax = 0, ay = 0, bx = 0, by = 0;
	SDL_GetWindowPosition(sdl_wa, &ax, &ay);
	SDL_GetWindowPosition(sdl_wb, &bx, &by);

	/* Nuklear и raw-поток делят координаты на ui_scale окна; ожидания
	 * считаются в logical space. */
	float sa = forma_platform_raw_events(wa).ui_scale;
	float sb = forma_platform_raw_events(wb).ui_scale;
	CHECK(sa > 0.0f && sb > 0.0f);

	/* Парковка: каждый input по собственному windowID. */
	push_motion_id(id_wa, 1, 2);
	push_motion_id(id_wb, 3, 4);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(forma_platform_frame_begin(wb) != NULL);
	CHECK(approx(ca->input.mouse.pos.x, 1.0f / sa) &&
	      approx(ca->input.mouse.pos.y, 2.0f / sa));
	CHECK(approx(cb->input.mouse.pos.x, 3.0f / sb) &&
	      approx(cb->input.mouse.pos.y, 4.0f / sb));

	/* --- S1: zero-id MOTION без держателей — drop (EVT-01 дефект) --------- */
	g_hold_a = false;
	g_hold_b = false;
	float pre_ca = ca->input.mouse.pos.x;
	float pre_cb = cb->input.mouse.pos.x;
	push_motion_id(0, 4000, 3000);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(forma_platform_frame_begin(wb) != NULL);
	CHECK(ca->input.mouse.pos.x == pre_ca && cb->input.mouse.pos.x == pre_cb);

	/* --- S2: держатель wa — переэкранирование global−pos, wb не затронут -- */
	forma_platform_set_capture_query(wa, query_a, NULL);
	g_hold_a = true;
	push_motion_id(0, (float)ax + 50.0f, (float)ay + 40.0f);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(forma_platform_frame_begin(wb) != NULL);
	CHECK(approx(ca->input.mouse.pos.x, 50.0f / sa));
	CHECK(approx(ca->input.mouse.pos.y, 40.0f / sa));
	CHECK(approx(cb->input.mouse.pos.x, 3.0f / sb));
	CHECK(approx(cb->input.mouse.pos.y, 4.0f / sb));

	/* --- S3: оба держателя — каждый получает свою перепроекцию ------------ */
	forma_platform_set_capture_query(wb, query_b, NULL);
	g_hold_b = true;
	push_motion_id(0, (float)ax + 30.0f, (float)ay + 20.0f);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(forma_platform_frame_begin(wb) != NULL);
	CHECK(approx(ca->input.mouse.pos.x, 30.0f / sa));
	CHECK(approx(ca->input.mouse.pos.y, 20.0f / sa));
	CHECK(approx(cb->input.mouse.pos.x, (30.0f + (float)ax - (float)bx) / sb));
	CHECK(approx(cb->input.mouse.pos.y, (20.0f + (float)ay - (float)by) / sb));

	/* --- S4: zero-id DOWN/UP доставляются держателям ---------------------- */
	push_zero_button(SDL_BUTTON_LEFT, true, (float)ax + 70.0f, (float)ay + 60.0f);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(forma_platform_frame_begin(wb) != NULL);
	CHECK(ca->input.mouse.buttons[SDL_BUTTON_LEFT - 1].down);
	CHECK(cb->input.mouse.buttons[SDL_BUTTON_LEFT - 1].down);
	push_zero_button(SDL_BUTTON_LEFT, false, (float)ax + 70.0f, (float)ay + 60.0f);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(forma_platform_frame_begin(wb) != NULL);
	CHECK(!ca->input.mouse.buttons[SDL_BUTTON_LEFT - 1].down);
	CHECK(!cb->input.mouse.buttons[SDL_BUTTON_LEFT - 1].down);

	/* --- S5: EVT-02 — чужой UP (владелец wb): wb оригинал, wa копия ------- */
	g_hold_b = false;
	push_foreign_button_up(id_wb, SDL_BUTTON_LEFT, 12.0f, 34.0f);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(forma_platform_frame_begin(wb) != NULL);
	const FormaRawEvent *rb = last_button(wb);
	CHECK(rb != NULL && rb->as.mouse_button.button == SDL_BUTTON_LEFT &&
	      !rb->as.mouse_button.down);
	CHECK(approx(rb->as.mouse_button.x, 12.0f / sb));
	CHECK(approx(rb->as.mouse_button.y, 34.0f / sb));
	const FormaRawEvent *ra = last_button(wa);
	CHECK(ra != NULL && ra->as.mouse_button.button == SDL_BUTTON_LEFT &&
	      !ra->as.mouse_button.down);
	CHECK(approx(ra->as.mouse_button.x, (12.0f + (float)bx - (float)ax) / sa));
	CHECK(approx(ra->as.mouse_button.y, (34.0f + (float)by - (float)ay) / sa));

	/* --- S6: чужой UP без держателей — только владельцу ------------------- */
	g_hold_a = false;
	push_foreign_button_up(id_wb, SDL_BUTTON_RIGHT, 55.0f, 66.0f);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(forma_platform_frame_begin(wb) != NULL);
	CHECK(last_button(wa) == NULL ||
	      last_button(wa)->as.mouse_button.button != SDL_BUTTON_RIGHT);
	rb = last_button(wb);
	CHECK(rb != NULL && rb->as.mouse_button.button == SDL_BUTTON_RIGHT &&
	      approx(rb->as.mouse_button.x, 55.0f / sb) &&
	      approx(rb->as.mouse_button.y, 66.0f / sb));

	/* --- S7: одноконный fallback — legacy доставка без переэкранирования -- */
	forma_platform_window_destroy(wb);
	push_motion_id(0, 123.0f, 45.0f);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(approx(ca->input.mouse.pos.x, 123.0f / sa));
	CHECK(approx(ca->input.mouse.pos.y, 45.0f / sa));
	/* Чужой windowID уничтоженного окна без держателей — отбрасывается. */
	g_hold_a = false;
	push_foreign_button_up(id_wb, SDL_BUTTON_LEFT, 9.0f, 9.0f);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(last_button(wa) == NULL ||
	      last_button(wa)->as.mouse_button.button != SDL_BUTTON_LEFT ||
	      last_button(wa)->as.mouse_button.x != 9.0f ||
	      last_button(wa)->as.mouse_button.y != 9.0f);

	/* --- S8: неизвестный/уничтоженный windowID + держатель захвата ---------
	 * Координаты события относятся к исчезнувшему кадру — фиктивные
	 * (0,0)/(9,9) недопустимы. UP развивается по фактической глобальной
	 * позиции курсора, выведенной из потока событий (последний трекаемый
	 * mouse); MOTION/DOWN отбрасываются. */
	const Uint32 bogus_id = 0x0BADF00D;
	g_hold_a = true;
	/* Трекаемый глобальный курсор после S7: (123,45) из zero-id MOTION. */
	push_motion_id(bogus_id, 4000.0f, 3000.0f);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(approx(ca->input.mouse.pos.x, 123.0f / sa) &&
	      approx(ca->input.mouse.pos.y, 45.0f / sa));
	/* DOWN с неизвестным id: ложный press не ставится, записи нет. */
	{
		SDL_Event e;
		SDL_zero(e);
		e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
		e.button.windowID = bogus_id;
		e.button.button = SDL_BUTTON_MIDDLE;
		e.button.down = true;
		e.button.x = 7.0f;
		e.button.y = 7.0f;
		e.button.clicks = 1;
		SDL_PushEvent(&e);
	}
	CHECK(forma_platform_frame_begin(wa) != NULL);
	CHECK(!ca->input.mouse.buttons[SDL_BUTTON_MIDDLE - 1].down);
	CHECK(last_button(wa) == NULL);
	/* UP с неизвестным id: держателю — трекаемый курсор (123,45) в его
	 * локалях, а не координаты события (9,9) и не (0,0). */
	push_foreign_button_up(bogus_id, SDL_BUTTON_LEFT, 9.0f, 9.0f);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	const FormaRawEvent *ru = last_button(wa);
	CHECK(ru != NULL && ru->as.mouse_button.button == SDL_BUTTON_LEFT &&
	      !ru->as.mouse_button.down);
	CHECK(approx(ru->as.mouse_button.x, (123.0f - (float)ax) / sa));
	CHECK(approx(ru->as.mouse_button.y, (45.0f - (float)ay) / sa));
	/* Позиция следует за курсором: новый zero-id MOTION задаёт глобальный
	 * (250,350) (одноконный fallback доставляет его окну как есть),
	 * следующий неизвестный UP развивается уже по нему. */
	push_motion_id(0, 250.0f, 350.0f);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	push_foreign_button_up(bogus_id, SDL_BUTTON_RIGHT, 9.0f, 9.0f);
	CHECK(forma_platform_frame_begin(wa) != NULL);
	ru = last_button(wa);
	CHECK(ru != NULL && ru->as.mouse_button.button == SDL_BUTTON_RIGHT &&
	      !ru->as.mouse_button.down);
	CHECK(approx(ru->as.mouse_button.x, (250.0f - (float)ax) / sa));
	CHECK(approx(ru->as.mouse_button.y, (350.0f - (float)ay) / sa));

	forma_platform_window_destroy(wa);
	forma_platform_runtime_stop();
	printf("test_platform_evt_mouse_routing: PASS\n");
	return 0;
}
