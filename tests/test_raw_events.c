#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Этап 2 сырой событийной системы: захват в растущий буфер с
 * переиспользованием capacity, коалесценция смежных mouse-motion,
 * сигнал complete при OOM.
 *
 * Проверяются: порядок событий (смежные маркерные блоки исключают влияние
 * случайных системных событий вокруг блока), DOWN+UP в одном кадре, поля
 * кнопки/кликов, поля клавиши (keycode/scancode/mods/repeat), wheel и flip,
 * логические координаты по формуле 1/ui_scale, коалесценция motion,
 * сброс буфера на границе кадра, геометрический рост без потери порядка,
 * переиспользование capacity между кадрами, OOM-инъекция через
 * forma_platform_raw_event_alloc_hook и восстановление, события фокуса
 * окна и отсутствие записи текстового ввода.
 *
 * Координаты проверяются как окно-координата / batch.ui_scale: замокать
 * display scale нельзя (SDL_SetWindowDisplayScale в vendored SDL нет);
 * при 100% масштабе ui_scale = 1.0 и формула вырождается в тождество.
 */

#define EPS 0.02f

static FormaWindow *forma_test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600
	));
	if (!window) return NULL;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root) ||
		!forma_font_load(window, "fonts/sharetech.otf", 18.0f)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static FormaRawEventBatch forma_test_batch(const FormaWindow *window) {
	return forma_platform_raw_events(window->platform);
}

static void forma_test_push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	event.motion.xrel = 0.0f;
	event.motion.yrel = 0.0f;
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

static void forma_test_push_key(SDL_Keycode code, SDL_Keymod mod, bool down, bool repeat) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.key = code;
	event.key.scancode = SDL_GetScancodeFromKey(code, NULL);
	event.key.mod = mod;
	event.key.down = down;
	event.key.repeat = repeat;
	SDL_PushEvent(&event);
}

static void forma_test_push_wheel(float x, float y, bool flipped) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_WHEEL;
	event.wheel.x = x;
	event.wheel.y = y;
	event.wheel.direction = flipped ? SDL_MOUSEWHEEL_FLIPPED : SDL_MOUSEWHEEL_NORMAL;
	SDL_PushEvent(&event);
}

static void forma_test_push_focus(bool gained) {
	SDL_Event event;
	SDL_zero(event);
	event.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
	SDL_PushEvent(&event);
}

static void forma_test_push_window_state(SDL_EventType type) {
	SDL_Event event;
	SDL_zero(event);
	event.type = type;
	SDL_PushEvent(&event);
}

static void forma_test_push_text(const char *text) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = text;
	SDL_PushEvent(&event);
}

/* Тип события - mouse move с ожидаемыми логическими координатами. */
static bool forma_test_is_move(const FormaRawEvent *event, float scale, float x, float y) {
	return event->type == FORMA_RAW_EVENT_MOUSE_MOVE &&
		isfinite(event->as.mouse_move.x) && isfinite(event->as.mouse_move.y) &&
		fabsf(event->as.mouse_move.x - x / scale) <= EPS &&
		fabsf(event->as.mouse_move.y - y / scale) <= EPS;
}

/*
 * Поиск смежного блока заданных типов (случайное системное событие между
 * двумя pushed-событиями возможно только в микросекундном окне между
 * SDL_PushEvent и рендером, поэтому смежность - достаточная защита).
 * Возвращает индекс начала или -1.
 */
static int forma_test_find_block(const FormaRawEventBatch *batch, const int *types, int count) {
	if (batch->count < (size_t)count) return -1;
	for (size_t start = 0; start + (size_t)count <= batch->count; start++) {
		bool matched = true;
		for (int i = 0; i < count; i++) {
			if ((int)batch->items[start + (size_t)i].type != types[i]) {
				matched = false;
				break;
			}
		}
		if (matched) return (int)start;
	}
	return -1;
}

/* Чередование motion/wheel: коалесценция не применяется, порядок виден. */
static void forma_test_push_alternating(int count) {
	for (int i = 0; i < count; i++) {
		if (i % 2 == 0) forma_test_push_motion(1000.0f + (float)i, 5.0f);
		else forma_test_push_wheel(0.0f, 1.0f, false);
	}
}

/* ---------- 1. порядок событий и DOWN+UP в одном кадре ---------- */

static int test_event_sequence(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw sequence");
	if (!window) return 1;

	forma_window_render(window); /* flush событий создания окна */

	forma_test_push_motion(501.0f, 502.0f);
	forma_test_push_button(SDL_BUTTON_LEFT, true, 10.0f, 20.0f, 1);
	forma_test_push_button(SDL_BUTTON_LEFT, false, 10.0f, 20.0f, 1);
	forma_test_push_key(SDLK_A, SDL_KMOD_LSHIFT, true, false);
	forma_test_push_key(SDLK_A, SDL_KMOD_LSHIFT, false, false);
	forma_test_push_wheel(0.0f, -1.0f, false);
	forma_test_push_motion(503.0f, 504.0f);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	printf("  ui_scale = %.3f, count = %zu\n", batch.ui_scale, batch.count);
	if (!batch.complete) { forma_window_destroy(window); return 5; }

	const int expected[] = {
		FORMA_RAW_EVENT_MOUSE_MOVE,
		FORMA_RAW_EVENT_MOUSE_BUTTON, FORMA_RAW_EVENT_MOUSE_BUTTON,
		FORMA_RAW_EVENT_KEY, FORMA_RAW_EVENT_KEY,
		FORMA_RAW_EVENT_MOUSE_WHEEL,
		FORMA_RAW_EVENT_MOUSE_MOVE
	};
	int start = forma_test_find_block(&batch, expected, 7);
	if (start < 0) { forma_window_destroy(window); return 2; }

	/* Границы блока - маркерные motion, между ними всё в точности ожидаемо:
	 * DOWN и UP соседние позиции одного кадра. */
	if (!forma_test_is_move(&batch.items[(size_t)start], batch.ui_scale, 501.0f, 502.0f) ||
		!forma_test_is_move(&batch.items[(size_t)start + 6], batch.ui_scale, 503.0f, 504.0f)) {
		forma_window_destroy(window);
		return 3;
	}
	const FormaRawEvent *down = &batch.items[(size_t)start + 1];
	const FormaRawEvent *up = &batch.items[(size_t)start + 2];
	if (!down->as.mouse_button.down || up->as.mouse_button.down ||
		down->as.mouse_button.button != SDL_BUTTON_LEFT ||
		up->as.mouse_button.button != SDL_BUTTON_LEFT) {
		forma_window_destroy(window);
		return 4;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. поля кнопки: клики, координаты ---------- */

static int test_button_fields(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw button fields");
	if (!window) return 10;

	forma_window_render(window);

	forma_test_push_motion(601.0f, 602.0f);
	forma_test_push_button(SDL_BUTTON_RIGHT, true, 30.0f, 40.0f, 2);
	forma_test_push_motion(603.0f, 604.0f);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	const int expected[] = {
		FORMA_RAW_EVENT_MOUSE_MOVE, FORMA_RAW_EVENT_MOUSE_BUTTON, FORMA_RAW_EVENT_MOUSE_MOVE
	};
	int start = forma_test_find_block(&batch, expected, 3);
	if (start < 0) { forma_window_destroy(window); return 11; }

	const FormaRawEvent *button = &batch.items[(size_t)start + 1];
	if (!button->as.mouse_button.down ||
		button->as.mouse_button.button != SDL_BUTTON_RIGHT ||
		button->as.mouse_button.clicks != 2 ||
		fabsf(button->as.mouse_button.x - 30.0f / batch.ui_scale) > EPS ||
		fabsf(button->as.mouse_button.y - 40.0f / batch.ui_scale) > EPS) {
		forma_window_destroy(window);
		return 12;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. поля клавиши: keycode/scancode/mods/repeat ---------- */

static int test_key_fields(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw key fields");
	if (!window) return 20;

	forma_window_render(window);

	SDL_Keymod combo = (SDL_Keymod)(SDL_KMOD_CTRL | SDL_KMOD_SHIFT);
	forma_test_push_motion(701.0f, 702.0f);
	forma_test_push_key(SDLK_A, combo, true, false);
	forma_test_push_key(SDLK_A, combo, true, true);
	forma_test_push_key(SDLK_A, SDL_KMOD_NONE, false, false);
	forma_test_push_motion(703.0f, 704.0f);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	const int expected[] = {
		FORMA_RAW_EVENT_MOUSE_MOVE,
		FORMA_RAW_EVENT_KEY, FORMA_RAW_EVENT_KEY, FORMA_RAW_EVENT_KEY,
		FORMA_RAW_EVENT_MOUSE_MOVE
	};
	int start = forma_test_find_block(&batch, expected, 5);
	if (start < 0) { forma_window_destroy(window); return 21; }

	const FormaRawEvent *down = &batch.items[(size_t)start + 1];
	const FormaRawEvent *repeat = &batch.items[(size_t)start + 2];
	const FormaRawEvent *up = &batch.items[(size_t)start + 3];
	if (down->as.key.keycode != (unsigned)SDLK_A ||
		down->as.key.scancode != (int)SDL_SCANCODE_A ||
		down->as.key.mods != (unsigned)combo ||
		!down->as.key.down || down->as.key.repeat) {
		forma_window_destroy(window);
		return 22;
	}
	if (!repeat->as.key.down || !repeat->as.key.repeat) {
		forma_window_destroy(window);
		return 23;
	}
	if (up->as.key.down || up->as.key.repeat || up->as.key.mods != 0) {
		forma_window_destroy(window);
		return 24;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. wheel: значения и flip ---------- */

static int test_wheel_fields(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw wheel");
	if (!window) return 30;

	forma_window_render(window);

	forma_test_push_motion(801.0f, 802.0f);
	forma_test_push_wheel(1.5f, -2.5f, false);
	forma_test_push_wheel(3.0f, 4.0f, true);
	forma_test_push_motion(803.0f, 804.0f);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	const int expected[] = {
		FORMA_RAW_EVENT_MOUSE_MOVE,
		FORMA_RAW_EVENT_MOUSE_WHEEL, FORMA_RAW_EVENT_MOUSE_WHEEL,
		FORMA_RAW_EVENT_MOUSE_MOVE
	};
	int start = forma_test_find_block(&batch, expected, 4);
	if (start < 0) { forma_window_destroy(window); return 31; }

	const FormaRawEvent *normal = &batch.items[(size_t)start + 1];
	const FormaRawEvent *flipped = &batch.items[(size_t)start + 2];
	if (fabsf(normal->as.mouse_wheel.x - 1.5f) > EPS || fabsf(normal->as.mouse_wheel.y - -2.5f) > EPS ||
		normal->as.mouse_wheel.flipped) {
		forma_window_destroy(window);
		return 32;
	}
	/* flip не разворачивается: сохраняются значения SDL + признак flipped. */
	if (fabsf(flipped->as.mouse_wheel.x - 3.0f) > EPS || fabsf(flipped->as.mouse_wheel.y - 4.0f) > EPS ||
		!flipped->as.mouse_wheel.flipped) {
		forma_window_destroy(window);
		return 34;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. логические координаты: формула 1/ui_scale ---------- */

static int test_logical_coords(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw logical coords");
	if (!window) return 40;

	forma_window_render(window);

	forma_test_push_motion(640.0f, 480.0f);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	if (batch.ui_scale <= 0.0f || !isfinite(batch.ui_scale)) {
		forma_window_destroy(window);
		return 41;
	}
	bool found = false;
	for (size_t i = 0; i < batch.count; i++) {
		if (forma_test_is_move(&batch.items[i], batch.ui_scale, 640.0f, 480.0f)) {
			found = true;
			break;
		}
	}
	if (!found) { forma_window_destroy(window); return 42; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. коалесценция смежных mouse-motion ---------- */

static int test_motion_coalescing(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw coalescing");
	if (!window) return 45;

	forma_window_render(window);

	/* Три смежных motion -> одно событие с координатами последнего;
	 * wheel разрывает серию -> после него новая серия -> одно событие. */
	forma_test_push_motion(100.0f, 100.0f);
	forma_test_push_motion(200.0f, 200.0f);
	forma_test_push_motion(300.0f, 300.0f);
	forma_test_push_wheel(0.0f, 1.0f, false);
	forma_test_push_motion(400.0f, 400.0f);
	forma_test_push_motion(500.0f, 500.0f);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	const int expected[] = {
		FORMA_RAW_EVENT_MOUSE_MOVE, FORMA_RAW_EVENT_MOUSE_WHEEL, FORMA_RAW_EVENT_MOUSE_MOVE
	};
	int start = forma_test_find_block(&batch, expected, 3);
	if (start < 0) { forma_window_destroy(window); return 46; }

	if (!forma_test_is_move(&batch.items[(size_t)start], batch.ui_scale, 300.0f, 300.0f) ||
		!forma_test_is_move(&batch.items[(size_t)start + 2], batch.ui_scale, 500.0f, 500.0f)) {
		forma_window_destroy(window);
		return 47;
	}
	if (!batch.complete) { forma_window_destroy(window); return 48; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6b. незаписываемые события разрывают серию motion ---------- */

static int test_motion_series_broken_by_skipped(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw series break");
	if (!window) return 46;

	forma_window_render(window);

	/* TEXT_INPUT между motion не записывается, но разрывает серию: обе
	 * позиции наблюдаются (промежуточный тип не должен терять наблюдения). */
	forma_test_push_motion(100.0f, 100.0f);
	static const char text[] = "hi";
	forma_test_push_text(text);
	forma_test_push_motion(200.0f, 200.0f);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	/* 0.9.1: TEXT_INPUT записывается в raw-снимок inline (payload подписчикам
	 * forma_window_on); серия motion по-прежнему разрывается на три события. */
	const int expected[] = {FORMA_RAW_EVENT_MOUSE_MOVE, FORMA_RAW_EVENT_TEXT_INPUT, FORMA_RAW_EVENT_MOUSE_MOVE};
	int start = forma_test_find_block(&batch, expected, 3);
	if (start < 0) { forma_window_destroy(window); return 47; }

	/* Смежная пара обязана иметь координаты ДО и ПОСЛЕ текстового события. */
	if (!forma_test_is_move(&batch.items[(size_t)start], batch.ui_scale, 100.0f, 100.0f) ||
		!forma_test_is_move(&batch.items[(size_t)start + 2], batch.ui_scale, 200.0f, 200.0f)) {
		forma_window_destroy(window);
		return 48;
	}
	/* Текст события копируется в inline-буфер raw-события. */
	const FormaRawEvent *text_event = &batch.items[(size_t)start + 1];
	if (text_event->as.text_input.length != 2 ||
		text_event->as.text_input.text[0] != 'h' || text_event->as.text_input.text[1] != 'i') {
		forma_window_destroy(window);
		return 49;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. сброс буфера на границе кадра ---------- */

static int test_frame_boundary_clear(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw frame clear");
	if (!window) return 50;

	forma_window_render(window);

	forma_test_push_motion(111.0f, 222.0f);
	forma_test_push_wheel(0.0f, 1.0f, false);
	forma_window_render(window);
	FormaRawEventBatch batch = forma_test_batch(window);
	if (batch.count < 2 || !batch.complete) {
		forma_window_destroy(window);
		return 51;
	}

	/* Кадр без событий: предыдущий кадр стёрт, capacity сохранён. */
	forma_window_render(window);
	batch = forma_test_batch(window);
	if (batch.count != 0 || !batch.complete) {
		forma_window_destroy(window);
		return 52;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 8. геометрический рост буфера без потери порядка ---------- */

static int test_buffer_growth(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw growth");
	if (!window) return 60;

	forma_window_render(window);

	/* 150 чередующихся событий: рост 0 -> 64 -> 128 -> 256, все сохранены
	 * в исходном порядке, ни одно не вытеснено. */
	forma_test_push_alternating(150);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	if (batch.count != 150) { forma_window_destroy(window); return 61; }
	if (!batch.complete) { forma_window_destroy(window); return 62; }

	/* Порядок: чётные - motion с координатой 1000+i, нечётные - wheel. */
	for (int i = 0; i < 150; i++) {
		const FormaRawEvent *event = &batch.items[(size_t)i];
		if (i % 2 == 0) {
			if (event->type != FORMA_RAW_EVENT_MOUSE_MOVE ||
				fabsf(event->as.mouse_move.x * batch.ui_scale - (1000.0f + (float)i)) > EPS) {
				forma_window_destroy(window);
				return 63;
			}
		} else {
			if (event->type != FORMA_RAW_EVENT_MOUSE_WHEEL ||
				fabsf(event->as.mouse_wheel.y - 1.0f) > EPS) {
				forma_window_destroy(window);
				return 63;
			}
		}
	}

	/* Рост не портит состояние: следующий кадр чист. */
	forma_window_render(window);
	batch = forma_test_batch(window);
	if (batch.count != 0 || !batch.complete) {
		forma_window_destroy(window);
		return 64;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- учёт вызовов аллокатора роста ---------- */

static int forma_test_alloc_calls = 0;

static void *forma_test_counting_alloc(void *old_ptr, size_t size) {
	forma_test_alloc_calls++;
	return realloc(old_ptr, size);
}

/* ---------- 9. переиспользование capacity между кадрами ---------- */

static int test_capacity_reuse(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw reuse");
	if (!window) return 70;

	forma_window_render(window);

	/* Детерминированный pre-grow до включения счётчика: capacity 0 -> 64
	 * (реальные события flush-рендера недетерминированы). */
	forma_test_push_motion(1.0f, 1.0f);
	forma_window_render(window);

	/* Кадр роста: 64 -> 128 -> 256, два вызова аллокатора. */
	forma_test_alloc_calls = 0;
	forma_platform_raw_event_alloc_hook = forma_test_counting_alloc;
	forma_test_push_alternating(150);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	if (batch.count != 150) { forma_window_destroy(window); return 71; }
	if (forma_test_alloc_calls != 2) { forma_window_destroy(window); return 72; }

	/* Кадр с событиями в пределах capacity: аллокатор не вызывается. */
	forma_test_push_alternating(100);
	forma_window_render(window);
	batch = forma_test_batch(window);
	if (batch.count != 100 || !batch.complete) { forma_window_destroy(window); return 73; }
	if (forma_test_alloc_calls != 2) { forma_window_destroy(window); return 74; }

	/* Пустой кадр: buffer/capacity сохраняются, аллокатор не вызывается. */
	forma_window_render(window);
	batch = forma_test_batch(window);
	if (batch.count != 0) { forma_window_destroy(window); return 75; }
	if (forma_test_alloc_calls != 2) { forma_window_destroy(window); return 76; }

	forma_platform_raw_event_alloc_hook = NULL;
	forma_window_destroy(window);
	return 0;
}

/* ---------- 10. OOM: сигнал complete, сохранение записанного, восстановление ---------- */

static void *forma_test_oom_alloc(void *old_ptr, size_t size) {
	/* Разрешаем первый рост до 64 событий, отказываем на росте дальше. */
	if (size > 64 * sizeof(FormaRawEvent)) return NULL;
	return realloc(old_ptr, size);
}

static int test_oom_recovery(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw oom");
	if (!window) return 80;

	forma_window_render(window);

	/* Отказ роста на 65-м событии: 64 записаны, не вытеснены, complete=false. */
	forma_platform_raw_event_alloc_hook = forma_test_oom_alloc;
	forma_test_push_alternating(150);
	forma_window_render(window);
	forma_platform_raw_event_alloc_hook = NULL;

	FormaRawEventBatch batch = forma_test_batch(window);
	if (batch.count != 64) { forma_window_destroy(window); return 81; }
	if (batch.complete) { forma_window_destroy(window); return 82; }

	/* Записанные события валидны и в исходном порядке. */
	for (int i = 0; i < 64; i++) {
		const FormaRawEvent *event = &batch.items[(size_t)i];
		if (i % 2 == 0) {
			if (event->type != FORMA_RAW_EVENT_MOUSE_MOVE) {
				forma_window_destroy(window);
				return 83;
			}
		} else {
			if (event->type != FORMA_RAW_EVENT_MOUSE_WHEEL) {
				forma_window_destroy(window);
				return 83;
			}
		}
	}

	/* Восстановление: frame_begin сбрасывает oom, кадр снова корректен. */
	forma_window_render(window);
	batch = forma_test_batch(window);
	if (batch.count != 0 || !batch.complete) {
		forma_window_destroy(window);
		return 84;
	}

	/* capacity 64 сохранён: 50 событий помещаются без роста. */
	forma_test_push_alternating(50);
	forma_window_render(window);
	batch = forma_test_batch(window);
	if (batch.count != 50 || !batch.complete) {
		forma_window_destroy(window);
		return 85;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 11. события фокуса окна ---------- */

static int test_window_focus_events(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw focus");
	if (!window) return 90;

	forma_window_render(window);

	forma_test_push_motion(901.0f, 902.0f);
	forma_test_push_focus(true);
	forma_test_push_focus(false);
	forma_test_push_motion(903.0f, 904.0f);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	const int expected[] = {
		FORMA_RAW_EVENT_MOUSE_MOVE,
		FORMA_RAW_EVENT_WINDOW_FOCUS, FORMA_RAW_EVENT_WINDOW_FOCUS,
		FORMA_RAW_EVENT_MOUSE_MOVE
	};
	int start = forma_test_find_block(&batch, expected, 4);
	if (start < 0) { forma_window_destroy(window); return 91; }

	if (!forma_test_is_move(&batch.items[(size_t)start], batch.ui_scale, 901.0f, 902.0f) ||
		!forma_test_is_move(&batch.items[(size_t)start + 3], batch.ui_scale, 903.0f, 904.0f)) {
		forma_window_destroy(window);
		return 92;
	}
	if (!batch.items[(size_t)start + 1].as.window_focus.gained ||
		batch.items[(size_t)start + 2].as.window_focus.gained) {
		forma_window_destroy(window);
		return 93;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 12. текстовый ввод записывается inline ---------- */

static int test_text_input_recorded_inline(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw text input");
	if (!window) return 100;

	forma_window_render(window);

	static const char text[] = "hi";
	forma_test_push_motion(951.0f, 952.0f);
	forma_test_push_text(text);
	forma_test_push_wheel(0.0f, 1.0f, false);
	forma_test_push_motion(953.0f, 954.0f);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);

	/* Смежный блок [MOVE, TEXT_INPUT, WHEEL, MOVE]: текстовый ввод записан
	 * inline между маркерами и сохраняет порядок относительно них. */
	const int expected[] = {
		FORMA_RAW_EVENT_MOUSE_MOVE, FORMA_RAW_EVENT_TEXT_INPUT,
		FORMA_RAW_EVENT_MOUSE_WHEEL, FORMA_RAW_EVENT_MOUSE_MOVE
	};
	int start = forma_test_find_block(&batch, expected, 4);
	if (start < 0) { forma_window_destroy(window); return 101; }
	if (!forma_test_is_move(&batch.items[(size_t)start], batch.ui_scale, 951.0f, 952.0f) ||
		!forma_test_is_move(&batch.items[(size_t)start + 3], batch.ui_scale, 953.0f, 954.0f)) {
		forma_window_destroy(window);
		return 102;
	}
	const FormaRawEvent *text_event = &batch.items[(size_t)start + 1];
	if (text_event->as.text_input.length != 2 ||
		text_event->as.text_input.text[0] != 'h' || text_event->as.text_input.text[1] != 'i') {
		forma_window_destroy(window);
		return 103;
	}
	forma_window_destroy(window);
	return 0;
}

/* ---------- 13. пересоздание окна: события не переносятся между окнами ---------- */

static int test_destroy_recreate_clean(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw recreate 1");
	if (!window) return 110;

	forma_window_render(window);

	/* Уникальный маркер старого окна. */
	forma_test_push_wheel(0.0f, 7.5f, false);
	forma_window_render(window);
	FormaRawEventBatch batch = forma_test_batch(window);
	bool marker_found = false;
	for (size_t i = 0; i < batch.count; i++) {
		if (batch.items[i].type == FORMA_RAW_EVENT_MOUSE_WHEEL &&
			fabsf(batch.items[i].as.mouse_wheel.y - 7.5f) <= EPS) {
			marker_found = true;
		}
	}
	if (!marker_found) { forma_window_destroy(window); return 111; }

	forma_window_destroy(window);

	/* Новое окно: реальный ввод (motion при попадании курсора, фокус)
	 * допустим, но маркера уничтоженного окна быть не должно. */
	window = forma_test_window("FormaGUI raw recreate 2");
	if (!window) return 112;
	forma_window_render(window);
	batch = forma_test_batch(window);
	for (size_t i = 0; i < batch.count; i++) {
		if (batch.items[i].type == FORMA_RAW_EVENT_MOUSE_WHEEL &&
			fabsf(batch.items[i].as.mouse_wheel.y - 7.5f) <= EPS) {
			forma_window_destroy(window);
			return 113;
		}
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 15. фильтрация чужих windowID и SDL_EVENT_QUIT ---------- */

/* 0xF0000000 недостижим для реальной последовательности windowID. */
#define FORMA_TEST_FOREIGN_WINDOW_ID 0xF0000000u

static void forma_test_push_motion_foreign(float x, float y, SDL_WindowID window_id) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	event.motion.xrel = 0.0f;
	event.motion.yrel = 0.0f;
	event.motion.windowID = window_id;
	SDL_PushEvent(&event);
}

static bool forma_test_batch_has_move_at(const FormaRawEventBatch *batch, float x, float y) {
	for (size_t i = 0; i < batch->count; i++) {
		if (batch->items[i].type == FORMA_RAW_EVENT_MOUSE_MOVE &&
			fabsf(batch->items[i].as.mouse_move.x - x) <= EPS &&
			fabsf(batch->items[i].as.mouse_move.y - y) <= EPS) return true;
	}
	return false;
}

static int test_foreign_window_events(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw foreign");
	if (!window) return 1;
	forma_window_render(window); /* flush событий создания окна */

	/* Чужой windowID: motion не доходит до raw-потока и до Nuklear. */
	forma_test_push_motion_foreign(7777.0f, 8888.0f, FORMA_TEST_FOREIGN_WINDOW_ID);
	forma_window_render(window);
	FormaRawEventBatch batch = forma_test_batch(window);
	if (forma_test_batch_has_move_at(&batch, 7777.0f, 8888.0f)) {
		forma_window_destroy(window);
		return 2;
	}

	/* Чужой focus и чужой close-request: не записываются, окно не закрывается. */
	SDL_Event focus;
	SDL_zero(focus);
	focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
	focus.window.windowID = FORMA_TEST_FOREIGN_WINDOW_ID;
	SDL_PushEvent(&focus);
	SDL_Event close_req;
	SDL_zero(close_req);
	close_req.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
	close_req.window.windowID = FORMA_TEST_FOREIGN_WINDOW_ID;
	SDL_PushEvent(&close_req);
	forma_window_render(window);
	batch = forma_test_batch(window);
	for (size_t i = 0; i < batch.count; i++) {
		if (batch.items[i].type == FORMA_RAW_EVENT_WINDOW_FOCUS) {
			forma_window_destroy(window);
			return 3;
		}
	}
	if (!forma_window_is_open(window)) {
		forma_window_destroy(window);
		return 4;
	}

	/* События с windowID == 0 (инъекции тестов) обрабатываются как прежде. */
	forma_test_push_motion(500.0f, 500.0f);
	forma_window_render(window);
	batch = forma_test_batch(window);
	if (!forma_test_batch_has_move_at(&batch, 500.0f, 500.0f)) {
		forma_window_destroy(window);
		return 5;
	}

	forma_window_destroy(window);
	return 0;
}

static int test_quit_closes_window(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw quit");
	if (!window) return 1;
	forma_window_render(window);

	SDL_Event quit;
	SDL_zero(quit);
	quit.type = SDL_EVENT_QUIT;
	SDL_PushEvent(&quit);
	forma_window_render(window);
	if (forma_window_is_open(window)) { forma_window_destroy(window); return 2; }

	/* Двойного закрытия нет: флаг идемпотентен, render после закрытия
	 * безопасен и не меняет состояние. */
	SDL_Event quit_again;
	SDL_zero(quit_again);
	quit_again.type = SDL_EVENT_QUIT;
	SDL_PushEvent(&quit_again);
	forma_window_render(window);
	if (forma_window_is_open(window)) { forma_window_destroy(window); return 3; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2.0: события состояния окна и программный close ---------- */

static int test_window_state_recorded(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw state");
	if (!window) return 1;

	forma_window_render(window);
	forma_test_push_window_state(SDL_EVENT_WINDOW_MINIMIZED);
	forma_test_push_window_state(SDL_EVENT_WINDOW_MAXIMIZED);
	forma_test_push_window_state(SDL_EVENT_WINDOW_RESTORED);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	if (!batch.complete) { forma_window_destroy(window); return 2; }
	const int expected[] = {
		FORMA_RAW_EVENT_WINDOW_MINIMIZED,
		FORMA_RAW_EVENT_WINDOW_MAXIMIZED,
		FORMA_RAW_EVENT_WINDOW_RESTORED
	};
	if (forma_test_find_block(&batch, expected, 3) < 0) { forma_window_destroy(window); return 3; }

	forma_window_destroy(window);
	return 0;
}

static int test_state_breaks_motion_series(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw state motion");
	if (!window) return 10;

	forma_window_render(window);
	forma_test_push_motion(10.0f, 20.0f);
	forma_test_push_window_state(SDL_EVENT_WINDOW_MINIMIZED);
	forma_test_push_motion(30.0f, 40.0f);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	if (!batch.complete) { forma_window_destroy(window); return 11; }
	const int expected[] = {
		FORMA_RAW_EVENT_MOUSE_MOVE,
		FORMA_RAW_EVENT_WINDOW_MINIMIZED,
		FORMA_RAW_EVENT_MOUSE_MOVE
	};
	int start = forma_test_find_block(&batch, expected, 3);
	if (start < 0) { forma_window_destroy(window); return 12; }
	/* Оба motion записаны отдельно: событие состояния разорвало серию. */
	if (!forma_test_is_move(&batch.items[(size_t)start], batch.ui_scale, 10.0f, 20.0f) ||
		!forma_test_is_move(&batch.items[(size_t)start + 2], batch.ui_scale, 30.0f, 40.0f)) {
		forma_window_destroy(window);
		return 13;
	}

	forma_window_destroy(window);
	return 0;
}

static int test_request_close_recorded(void) {
	FormaWindow *window = forma_test_window("FormaGUI raw reqclose");
	if (!window) return 20;

	forma_window_render(window);
	/* Программный запрос между кадрами: pending потребляется после poll
	 * frame_begin и попадает в raw-снапшот этого же кадра (одна запись). */
	forma_window_request_close(window);
	forma_window_render(window);

	FormaRawEventBatch batch = forma_test_batch(window);
	if (!batch.complete || !batch.count) { forma_window_destroy(window); return 21; }
	if (batch.items[batch.count - 1].type != FORMA_RAW_EVENT_WINDOW_CLOSE_REQUESTED) {
		forma_window_destroy(window);
		return 22;
	}
	/* Без отмены окно закрывается штатно. */
	if (forma_window_is_open(window)) { forma_window_destroy(window); return 23; }

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_raw_events(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_event_sequence())) { fprintf(stderr, "test_event_sequence: FAIL %d\n", code); return code; }
	printf("OK event order, DOWN+UP in one frame\n");
	if ((code = test_button_fields())) { fprintf(stderr, "test_button_fields: FAIL %d\n", code); return code; }
	printf("OK button fields: button/down/clicks/coords\n");
	if ((code = test_key_fields())) { fprintf(stderr, "test_key_fields: FAIL %d\n", code); return code; }
	printf("OK key fields: keycode/scancode/mods/repeat\n");
	if ((code = test_wheel_fields())) { fprintf(stderr, "test_wheel_fields: FAIL %d\n", code); return code; }
	printf("OK wheel values + flipped flag\n");
	if ((code = test_logical_coords())) { fprintf(stderr, "test_logical_coords: FAIL %d\n", code); return code; }
	printf("OK logical coords via ui_scale\n");
	if ((code = test_motion_coalescing())) { fprintf(stderr, "test_motion_coalescing: FAIL %d\n", code); return code; }
	printf("OK consecutive motion coalesced, wheel breaks series\n");
	if ((code = test_motion_series_broken_by_skipped())) { fprintf(stderr, "test_motion_series_broken_by_skipped: FAIL %d\n", code); return code; }
	printf("OK skipped event (text input) breaks motion series\n");
	if ((code = test_frame_boundary_clear())) { fprintf(stderr, "test_frame_boundary_clear: FAIL %d\n", code); return code; }
	printf("OK frame boundary clears buffer\n");
	if ((code = test_buffer_growth())) { fprintf(stderr, "test_buffer_growth: FAIL %d\n", code); return code; }
	printf("OK geometric growth: 150 events kept in order, complete\n");
	if ((code = test_capacity_reuse())) { fprintf(stderr, "test_capacity_reuse: FAIL %d\n", code); return code; }
	printf("OK capacity reused across frames (2 allocs total)\n");
	if ((code = test_oom_recovery())) { fprintf(stderr, "test_oom_recovery: FAIL %d\n", code); return code; }
	printf("OK OOM: 64 kept, complete=false, recovery next frame\n");
	if ((code = test_window_focus_events())) { fprintf(stderr, "test_window_focus_events: FAIL %d\n", code); return code; }
	printf("OK window focus gained/lost recorded\n");
	if ((code = test_text_input_recorded_inline())) { fprintf(stderr, "test_text_input_recorded_inline: FAIL %d\n", code); return code; }
	printf("OK text input not recorded\n");
	if ((code = test_destroy_recreate_clean())) { fprintf(stderr, "test_destroy_recreate_clean: FAIL %d\n", code); return code; }
	printf("OK destroy/recreate starts clean\n");
	if ((code = test_foreign_window_events())) { fprintf(stderr, "test_foreign_window_events: FAIL %d\n", code); return code; }
	printf("OK foreign windowID filtered, zero-ID injections pass\n");
	if ((code = test_quit_closes_window())) { fprintf(stderr, "test_quit_closes_window: FAIL %d\n", code); return code; }
	printf("OK SDL_EVENT_QUIT closes once, render after close is safe\n");
	if ((code = test_window_state_recorded())) { fprintf(stderr, "test_window_state_recorded: FAIL %d\n", code); return code; }
	printf("OK window state events recorded in order\n");
	if ((code = test_state_breaks_motion_series())) { fprintf(stderr, "test_state_breaks_motion_series: FAIL %d\n", code); return code; }
	printf("OK state event breaks motion series\n");
	if ((code = test_request_close_recorded())) { fprintf(stderr, "test_request_close_recorded: FAIL %d\n", code); return code; }
	printf("OK programmatic close recorded once, window closes\n");

	printf("test_raw_events: OK\n");
	return 0;
}
