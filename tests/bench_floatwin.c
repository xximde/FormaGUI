/* Этап 3 (FloatWin): замер стоимости спутников. Ручной запуск из Release-
 * каталога (в CTest не регистрируется: времена зависят от машины), из корня
 * репозитория - paths шрифтов/ассетов относительные.
 *
 * Сценарии: root + N спутников (N = 0, 1, 4, 8, 32), у каждого минимальное
 * дерево (box + кнопка). Единый цикл группы: кадр группы = forma_window_render
 * (root) с каскадом спутников (frame-epoch). Замеры на конфигурацию:
 *   - create: время создания root+N спутников и деревьев;
 *   - active: кадр группы, каждый спутник форсированно dirty
 *     (forma_window_invalidate) - полная перекадровка всех поверхностей
 *     (лучший из 3 повторов);
 *   - dirty: кадр группы без изменений - dirty-gate спутников
 *     (лучший из 3 повторов) - стоимость дежурной группы;
 *   - hidden: спутники скрыты (forma_window_hide), кадр группы - стоимость
 *     «скрытых потребителей»;
 *   - RSS: рабочий set процесса после создания конфигурации.
 * Правильность не проверяется (только отсутствие отказов создания и
 * крахов); печать - таблицей в stdout.
 *
 * AUD-04 (реестр 2026-12-04): интерактивные режимы на фиксированной группе
 * N=4 — root-motion (движение корня каждый кадр + проверка, что спутники
 * следуют анкеру), satellite-scroll (wheel-поток в спутник), cross-surface-
 * drag (нажатие на корне, маршрут через спутник, отпускание на спутнике).
 * Самонастраивающийся бюджет: интерактивный кадр не дороже полного
 * active-рефрейма группы N=4 + 0.5 мс; превышение или отказ anchor-следования —
 * код выхода 2 (шлюз PERF-11 для R7).
 * swap interval = 0 фиксируется явно (урок AUD-01: цифры снимаются только
 * при известном swap-режиме) и печатается в шапке. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

enum { FRAMES = 30, REPS = 3 };

static double pacing_buf[FRAMES];

static size_t rss_kb(void) {
#if defined(_WIN32)
	PROCESS_MEMORY_COUNTERS pmc;
	if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
		return (size_t)(pmc.WorkingSetSize / 1024);
	return 0;
#else
	struct rusage ru;
	if (getrusage(RUSAGE_SELF, &ru) == 0) return (size_t)ru.ru_maxrss;
	return 0;
#endif
}

static FormaWidget *mini_tree(FormaWindow *window) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!box || !forma_window_set_root(window, box)) return NULL;
	FormaWidget *btn = forma_button_create(window, forma_button_config(
		.text = forma_string("S"), .size.width = forma_size_fixed(80.0f), .size.height = forma_size_fixed(24.0f)));
	if (!btn || !forma_widget_add(box, btn)) return NULL;
	return box;
}

/* AUD-04: прокручиваемое содержимое — box со scrollable и переполнением. */
static FormaWidget *scroll_tree(FormaWindow *window) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.scrollable = forma_bool(true),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(4.0f)));
	if (!box || !forma_window_set_root(window, box)) return NULL;
	for (int i = 0; i < 8; i++) {
		FormaWidget *lbl = forma_label_create(window, forma_label_config(
			.text = forma_string("scroll item"), .size.width = forma_size_fill(),
			.size.height = forma_size_fixed(40.0f)));
		if (!lbl || !forma_widget_add(box, lbl)) return NULL;
	}
	return box;
}

/* Кадр группы: render(root) - каскад выполняет кадры спутников (frame-epoch);
 * active=true форсирует dirty каждого спутника на кадр. */
static double best_of_frames(FormaWindow *root, FormaWindow **sats, int count,
	bool active, double *pacing) {
	double best = 1e30;
	for (int rep = 0; rep < REPS; rep++) {
		double rep_pacing[FRAMES];
		uint64_t total0 = SDL_GetPerformanceCounter();
		for (int f = 0; f < FRAMES; f++) {
			uint64_t t0 = SDL_GetPerformanceCounter();
			if (active)
				for (int i = 0; i < count; i++) forma_window_invalidate(sats[i]);
			forma_window_render(root);
			rep_pacing[f] = (double)(SDL_GetPerformanceCounter() - t0) *
				1000.0 / (double)SDL_GetPerformanceFrequency();
		}
		double per_frame = (double)(SDL_GetPerformanceCounter() - total0) *
			1000.0 / (double)SDL_GetPerformanceFrequency() / (double)FRAMES;
		if (per_frame < best) {
			best = per_frame;
			if (pacing) memcpy(pacing, rep_pacing, (size_t)FRAMES * sizeof(*pacing));
		}
	}
	return best;
}

static int cmp_double(const void *a, const void *b) {
	double x = *(const double *)a, y = *(const double *)b;
	return (x > y) - (x < y);
}

static void pacing_stats(const double *frames_ms, double *p50, double *p95, double *max) {
	double sorted[FRAMES];
	memcpy(sorted, frames_ms, (size_t)FRAMES * sizeof(*sorted));
	qsort(sorted, (size_t)FRAMES, sizeof(*sorted), cmp_double);
	*p50 = sorted[FRAMES / 2];
	*p95 = sorted[(int)((double)FRAMES * 0.95)];
	*max = sorted[FRAMES - 1];
}

/* ---------- AUD-04 helpers ---------- */

/* Платформенный SDL-хэндл окна (тест-аксессор): идентичность надёжна,
 * в отличие от матчинга по позиции — после движения root абсолютные
 * координаты спутника-попапа уходят от кэша platform. */
static SDL_Window *plat_win(FormaWindow *window) {
	return (SDL_Window *)forma_platform_test_window_handle(window->platform);
}

/* SDL3: позиция popup-окна (спутника) относительна родителя — суммируем
 * цепочку родителей до экранных координат. */
static void win_abs(SDL_Window *w, int *x, int *y) {
	int ax = 0, ay = 0;
	SDL_GetWindowPosition(w, &ax, &ay);
	*x = ax; *y = ay;
	for (SDL_Window *p = SDL_GetWindowParent(w); p; p = SDL_GetWindowParent(p)) {
		int px = 0, py = 0;
		SDL_GetWindowPosition(p, &px, &py);
		*x += px; *y += py;
	}
}

static void push_motion_to(SDL_WindowID id, float x, float y) {
	SDL_Event e; SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION; e.motion.windowID = id;
	e.motion.x = x; e.motion.y = y;
	SDL_PushEvent(&e);
}

static void push_button_to(SDL_WindowID id, bool down, float x, float y) {
	SDL_Event e; SDL_zero(e);
	e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	e.button.windowID = id; e.button.button = SDL_BUTTON_LEFT;
	e.button.x = x; e.button.y = y; e.button.down = down; e.button.clicks = 1;
	SDL_PushEvent(&e);
}

static void push_wheel_to(SDL_WindowID id, float dy) {
	SDL_Event e; SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_WHEEL; e.wheel.windowID = id;
	e.wheel.y = dy;
	SDL_PushEvent(&e);
}

typedef void (*mode_action)(int frame, void *ud);

static double mode_best_of_frames(FormaWindow *root, mode_action action, void *ud,
	double *out_p50, double *out_p95) {
	double best = 1e30;
	for (int rep = 0; rep < REPS; rep++) {
		double rep_pacing[FRAMES];
		uint64_t total0 = SDL_GetPerformanceCounter();
		for (int f = 0; f < FRAMES; f++) {
			uint64_t t0 = SDL_GetPerformanceCounter();
			if (action) action(f, ud);
			forma_window_render(root);
			rep_pacing[f] = (double)(SDL_GetPerformanceCounter() - t0) *
				1000.0 / (double)SDL_GetPerformanceFrequency();
		}
		double per_frame = (double)(SDL_GetPerformanceCounter() - total0) *
			1000.0 / (double)SDL_GetPerformanceFrequency() / (double)FRAMES;
		if (per_frame < best) {
			best = per_frame;
			if (out_p50) {
				memcpy(pacing_buf, rep_pacing, sizeof(pacing_buf));
				double mx;
				pacing_stats(pacing_buf, out_p50, out_p95, &mx);
			}
		}
	}
	return best;
}

struct root_motion_state { SDL_Window *win; int x0, y0; };
static void action_root_motion(int frame, void *ud) {
	struct root_motion_state *st = ud;
	/* Короткий шаг 1px: реальный пользовательский драг окна мелкими шагами;
	 * чётный кадр возвращает базу — каждый кадр позиция меняется. */
	int dx = (frame & 1) ? 1 : 0, dy = (frame & 1) ? 1 : 0;
	SDL_SetWindowPosition(st->win, st->x0 + dx, st->y0 + dy);
}

struct scroll_state { SDL_WindowID id; };
static void action_satellite_scroll(int frame, void *ud) {
	struct scroll_state *st = ud;
	(void)frame;
	push_motion_to(st->id, 80.0f, 60.0f);
	push_wheel_to(st->id, -1.0f);
}

struct drag_state { SDL_WindowID root_id; SDL_WindowID sat_id; };
static void action_cross_drag(int frame, void *ud) {
	struct drag_state *st = ud;
	if (frame == 0) {
		push_motion_to(st->root_id, 60.0f, 30.0f);
		push_button_to(st->root_id, true, 60.0f, 30.0f);
		return;
	}
	if (frame == FRAMES - 1) {
		push_button_to(st->sat_id, false, 80.0f, 60.0f);
		return;
	}
	/* Маршрут туда-обратно через поверхность спутника: чередующийся
	 * windowID — нагрузка на per-surface hit-test и drag-роутинг. */
	if (frame & 1) push_motion_to(st->sat_id, 80.0f, 60.0f);
	else push_motion_to(st->root_id, 60.0f, 30.0f);
	push_motion_to(st->root_id, 60.0f + (float)frame, 30.0f);
}

int main(void) {
	static const int counts[] = {0, 1, 4, 8, 16, 32};
	static const char *fmt =
		"N=%2d  create %7.1f ms  active %7.3f ms/frame (%6.3f/window)  "
		"dirty %7.3f ms/frame  hidden %7.3f ms/frame  RSS %8zu KB\n";

	printf("bench_floatwin (FRAMES=%d, best-of-%d, swap interval 0 - AUD-01)\n", FRAMES, REPS);
	printf("%s", "N       create             active                   dirty             hidden           RSS\n");

	FormaWindow *root = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("bench-fw")));
	if (!root) return 1;
	/* WGL default swap interval = 1: bench измеряет стоимость CPU-конвейера
	 * библиотеки, а не каденцию дисплея (root present иначе ждёт ~10 мс). */
	SDL_GL_SetSwapInterval(0);
	FormaFont *font = forma_font_load(root, "fonts/cascadia.ttf", 13.0f);
	if (!font || !forma_window_set_font(root, font)) return 1;
	(void)mini_tree(root);
	/* прогрев: bake атласа до цикла замеров */
	forma_window_render(root);
	forma_window_render(root);

	double dirty_ref4 = 0.0;  /* AUD-04: справочные стоимости N=4 */
	double active_ref4 = 0.0;
	for (unsigned n = 0; n < sizeof(counts) / sizeof(counts[0]); n++) {
		int count = counts[n];
		FormaWindow *sats[32];
		uint64_t t0 = SDL_GetPerformanceCounter();
		for (int i = 0; i < count; i++) {
			char title[32];
			snprintf(title, sizeof(title), "bench-fw-%d", i);
			FormaWindow *sat = forma_floatwin_create(root,
				forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string(title)}));
			if (!sat) return 1;
			if (!mini_tree(sat)) return 1;
			forma_window_show(sat);
			/* WGL default swap interval = 1: bench измеряет CPU-конвейер
			 * библиотеки, а не каденцию дисплея. Интервал применяется к
			 * текущему контексту - после первого кадра спутника его
			 * контекст current. */
			forma_window_invalidate(sat);
			forma_window_render(sat);
			SDL_GL_SetSwapInterval(0);
			sats[i] = sat;
		}
		double create_ms = (double)(SDL_GetPerformanceCounter() - t0) *
			1000.0 / (double)SDL_GetPerformanceFrequency();

		double active_ms = best_of_frames(root, sats, count, true, pacing_buf);
		double p50, p95, max;
		pacing_stats(pacing_buf, &p50, &p95, &max);
		double dirty_ms = best_of_frames(root, sats, count, false, NULL);
		if (count == 4) { dirty_ref4 = dirty_ms; active_ref4 = active_ms; }

		double hidden_ms = dirty_ms;
		if (count > 0) {
			for (int i = 0; i < count; i++) forma_window_hide(sats[i]);
			hidden_ms = best_of_frames(root, sats, count, false, NULL);
			for (int i = 0; i < count; i++) forma_window_show(sats[i]);
		}

		printf(fmt, count, create_ms, active_ms,
			count > 0 ? active_ms / (double)(count + 1) : active_ms,
			dirty_ms, hidden_ms, rss_kb());
		printf("        pacing p50 %7.3f  p95 %7.3f  max %7.3f ms\n", p50, p95, max);

		for (int i = count - 1; i >= 0; i--) forma_window_destroy(sats[i]);
	}

	/* ---------- AUD-04: интерактивные режимы (фиксированная группа N=4).
	 * Бюджет самонастраивающийся: p50(mode) <= dirty(N=4) + 0.5 мс;
	 * превышение или потеря анкерного следования — код выхода 2. ---------- */
	enum { MODE_N = 4 };
	FormaWindow *msats[MODE_N];
	int mode_rc = 0;
	for (int i = 0; i < MODE_N; i++) {
		char title[32];
		snprintf(title, sizeof(title), "bench-fw-m%d", i);
		FormaWindow *sat = forma_floatwin_create(root,
			forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string(title)}));
		if (!sat) return 1;
		if (!(i == 0 ? scroll_tree(sat) : mini_tree(sat))) return 1;
		if (!forma_floatwin_set_position(sat, forma_pos_px(30.0f + 30.0f * (float)i),
			forma_pos_px(30.0f + 25.0f * (float)i))) return 1;
		forma_window_show(sat);
		forma_window_invalidate(sat);
		forma_window_render(sat);
		SDL_GL_SetSwapInterval(0);
		msats[i] = sat;
	}
	forma_window_render(root);  /* применить явные позиции спутников */

	double p50, p95;
	/* M1 root-motion: шаг сетки каждый кадр; отдельно — проверка, что
	 * спутники перепозиционируются относительно корня. Осевой ориентир —
	 * ФАКТИЧЕСКАЯ позиция root после SetWindowPosition (Windows клампит
	 * к рабочей области; заявленный +1px может не примениться целиком).
	 * Бюджет: интерактивный кадр не дороже полного active-рефрейма той
	 * же группы + 0.5 мс (PERF-11 шлюз; dirty-idle для движения — не
	 * инвариант, перестановка поверхностей сама по себе стоит). */
	SDL_Window *rootwin = plat_win(root);
	SDL_Window *sat0w = msats[0] ? plat_win(msats[0]) : NULL;
	int rx = 0, ry = 0, s0x = -1, s0y = -1, s1x = -1, s1y = -1;
	if (!rootwin || !sat0w) {
		fprintf(stderr, "AUD-04: root or satellite SDL handle unavailable\n");
		mode_rc = 2;
	} else {
		win_abs(sat0w, &s0x, &s0y);
		win_abs(rootwin, &rx, &ry);
		struct root_motion_state rms = { rootwin, rx, ry };
		double m = mode_best_of_frames(root, action_root_motion, &rms, &p50, &p95);
		SDL_SetWindowPosition(rootwin, rx + 1, ry + 1);
		int ax = 0, ay = 0;
		win_abs(rootwin, &ax, &ay);  /* факт после клампинга */
		forma_window_render(root);
		forma_window_render(root);
		win_abs(sat0w, &s1x, &s1y);
		bool follow = s0x >= 0 && s1x == s0x + (ax - rx) && s1y == s0y + (ay - ry);
		printf("AUD-04 root-motion : %7.3f ms/frame  p50 %7.3f  p95 %7.3f  follow=%s\n",
			m, p50, p95, follow ? "ok" : "FAIL");
		if (!follow) mode_rc = 2;
		if (active_ref4 > 0.0 && p50 > active_ref4 + 0.5) {
			printf("AUD-04 BUDGET: root-motion p50 > active(N=4)+0.5 ms\n");
			mode_rc = 2;
		}
		SDL_SetWindowPosition(rootwin, rx, ry);
		forma_window_render(root);
	}

	/* M2 satellite-scroll: wheel-поток в scrollable-спутник. ID стабилен после
	 * движения окна — берём из сохранённого указателя, не перематчингом. */
	SDL_WindowID sid0 = sat0w ? SDL_GetWindowID(sat0w) : 0;
	if (!sid0) {
		fprintf(stderr, "AUD-04: scroll target not found\n");
		mode_rc = 2;
	} else {
		struct scroll_state ss = { sid0 };
		double m = mode_best_of_frames(root, action_satellite_scroll, &ss, &p50, &p95);
		printf("AUD-04 sat-scroll  : %7.3f ms/frame  p50 %7.3f  p95 %7.3f\n", m, p50, p95);
		if (active_ref4 > 0.0 && p50 > active_ref4 + 0.5) {
			printf("AUD-04 BUDGET: sat-scroll p50 > active(N=4)+0.5 ms\n");
			mode_rc = 2;
		}
	}

	/* M3 cross-surface-drag: down на корне, маршрут через спутник, up на
	 * спутнике — нагрузка на per-surface hit-test и перенос drag-состояния. */
	if (!rootwin || !sid0) {
		fprintf(stderr, "AUD-04: drag surfaces unavailable\n");
		mode_rc = 2;
	} else {
		struct drag_state ds = { SDL_GetWindowID(rootwin), sid0 };
		double m = mode_best_of_frames(root, action_cross_drag, &ds, &p50, &p95);
		printf("AUD-04 cross-drag  : %7.3f ms/frame  p50 %7.3f  p95 %7.3f\n", m, p50, p95);
		if (active_ref4 > 0.0 && p50 > active_ref4 + 0.5) {
			printf("AUD-04 BUDGET: cross-drag p50 > active(N=4)+0.5 ms\n");
			mode_rc = 2;
		}
	}
	printf("AUD-04 baseline: dirty(N=4) %.3f  active(N=4) %.3f ms/frame, budget +0.5 ms\n",
		dirty_ref4, active_ref4);

	for (int i = MODE_N - 1; i >= 0; i--) forma_window_destroy(msats[i]);
	if (mode_rc) {
		printf("bench_floatwin: AUD-04 FAIL\n");
		forma_window_destroy(root);
		return mode_rc;
	}

	forma_window_destroy(root);
	printf("bench_floatwin: DONE\n");
	return 0;
}
