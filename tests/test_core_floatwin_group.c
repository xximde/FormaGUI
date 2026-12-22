/* Этап 3 (FloatWin): групповой цикл рендера, dirty rendering, эффективная
 * видимость, wait-пробуждение, групповые ресурсы и центральные dirty-метки
 * через публичный API.
 * Проверяется: frame-epoch (прямой render спутника — предвыполнение кадра
 * upcoming-цикла; no-op после каскада и повторного прямого вызова; принудительный
 * кадр группы — forma_window_invalidate); dirty-gate (чистый спутник не открывает
 * traversal в каскаде — layout_frame стоит, кадр root выполняется всегда);
 * центральные dirty-метки (замечание 2 этапа 3): мутации config-сеттеров,
 * топологии, ScreenManager, Popup, RecyclerView, свипа изображений, destroy
 * шрифта и колбэка подписки открывают кадр спутника БЕЗ invalidate;
 * эффективная видимость (hide/show root синхронизирует нативную видимость
 * спутников; show спутника под скрытым root не делает поверхность видимой;
 * запрошенная видимость спутника не изменяется временной невидимостью root);
 * forma_window_wait_event(root) будится задачей и invalidate спутника;
 * forma_font_load/forma_font_load_many через спутник регистрируют ресурс у
 * root; forma_font_set_size в кадре группы (callback root) откладывается и
 * применяется drain'ом следующего кадра; destroy спутника из callback
 * (другого — немедленно), из post (своего — отложено), destroy root из
 * callback (отложено) — список владения, каскад и runtime штатны;
 * кросс-объектный отложенный destroy (TEST-04): post/callback/bind из кадра
 * спутника, уничтожающие root или другой спутник — отложение по контуру
 * группы, немедленное освобождение только когда контур цели свободен;
 * повторный runtime после shutdown. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdint.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"
#include "core/resources/forma_font_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/forma_internal.h"
#include "platform/platform.h"

extern void (*forma_platform_fonts_build_hook)(void);

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_core_floatwin_group: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static int g_builds;
static void hook_count(void) { g_builds++; }

static int g_task_done;
static void task_flag(FormaWindow *window, void *userdata) {
	(void)window; (void)userdata;
	g_task_done++;
}

static FormaWindow *g_destroy_target;

static void task_destroy_self(FormaWindow *window, void *userdata) {
	(void)userdata;
	forma_window_destroy(window);
}

static void task_destroy_target(FormaWindow *window, void *userdata) {
	(void)window; (void)userdata;
	if (g_destroy_target) forma_window_destroy(g_destroy_target);
}

static int g_destroy_cb_calls;
static void cb_destroy_window(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_destroy_cb_calls++;
	if (g_destroy_target) forma_window_destroy(g_destroy_target);
}

static FormaFont *g_size_font;
static int g_size_cb_calls;
static bool g_size_result;
static void cb_set_size(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_size_cb_calls++;
	g_size_result = forma_font_set_size(g_size_font, 24.0f);
}

static FormaWindow *g_r_window;
static FormaWidget *rtpl_create(unsigned template_id, void *userdata) {
	(void)template_id; (void)userdata;
	return forma_button_create(g_r_window, forma_button_config(
		.text = forma_string(""), .size.width = forma_size_fill(), .size.height = forma_size_fixed(24.0f)));
}

static void rtpl_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)userdata;
	char text[32];
	snprintf(text, sizeof(text), "r%llu", (unsigned long long)index);
	forma_button_set(item, forma_button_config(.text = forma_string(text)));
}

static int g_bind_destroy_calls;
static void rtpl_bind_destroy(FormaWidget *item, uint64_t index, void *userdata) {
	rtpl_bind(item, index, userdata);
	g_bind_destroy_calls++;
	if (g_destroy_target) forma_window_destroy(g_destroy_target);
}

static FormaWidget *g_mut_label;
static int g_mut_cb_calls;
static void cb_mutate_sat(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_mut_cb_calls++;
	if (g_mut_label) forma_label_set(g_mut_label, forma_label_config(.text = forma_string("M-cb")));
}

static void push_focus(bool gained) {
	SDL_Event event;
	SDL_zero(event);
	event.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
	SDL_PushEvent(&event);
}

static void drain_sdl(void) {
	SDL_Event event;
	while (SDL_PollEvent(&event)) {}
}

/* Спутники — popup-класс: title к ним не применяется (forma_floatwin.h),
 * сопоставление нативного окна — по клиентской позиции. */
static SDL_WindowID sat_win_id(FormaWindow *sat, int *used_x, int *used_y) {
	int x = 0, y = 0;
	if (!forma_platform_window_position(sat->platform, &x, &y)) return 0;
	int count = 0;
	SDL_WindowID found = 0;
	SDL_Window **wins = SDL_GetWindows(&count);
	for (int i = 0; i < count; i++) {
		int wx = 0, wy = 0;
		SDL_GetWindowPosition(wins[i], &wx, &wy);
		if (wx == x && wy == y) {
			if (used_x) *used_x = x;
			if (used_y) *used_y = y;
			found = SDL_GetWindowID(wins[i]);
			break;
		}
	}
	SDL_free(wins);
	if (!found)
		fprintf(stderr, "sat_win_id: pos (%d,%d) not found among %d windows\n", x, y, count);
	return found;
}

static void push_motion_to(SDL_WindowID id, float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.windowID = id;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void push_button_to(SDL_WindowID id, bool down, float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.windowID = id;
	event.button.button = SDL_BUTTON_LEFT;
	event.button.x = x;
	event.button.y = y;
	event.button.down = down;
	event.button.clicks = 1;
	SDL_PushEvent(&event);
}

static int g_clicks;
static void click_count_cb(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_clicks++;
}

static FormaWidget *panel(FormaWindow *window, const char *text) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!box || !forma_window_set_root(window, box)) return NULL;
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(text), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
	if (!label || !forma_widget_add(box, label)) return NULL;
	return box;
}

static int native_windows(void) {
	int count = 0;
	SDL_Window **wins = SDL_GetWindows(&count);
	SDL_free(wins);
	return count;
}

/* Секция 6 (центральные dirty-метки): после кадра-мутации GATE_KEEP проверяет
 * сходимость — мутация БЕЗ invalidate открыла traversal спутника, а кадры
 * без мутаций держат dirty-gate. Легальная мутация ВНУТРИ кадра (attach
 * экземпляров recycler, применение pending scroll) метит ещё на один кадр —
 * допускается один дополнительный открывшийся кадр, далее гейт обязан
 * держать. rl/sl — running-счётчики layout_frame. */
#define GATE_KEEP() do { \
	forma_window_render(root); \
	CHECK(root->layout_frame == rl + 1); \
	if (sat->layout_frame != sl) { \
		sl = sat->layout_frame; \
		forma_window_render(root); \
		CHECK(root->layout_frame == rl + 2); \
	} \
	CHECK(sat->layout_frame == sl); \
	rl = root->layout_frame; \
} while (0)
#define MUTATION_OPENS() do { \
	forma_window_render(root); \
	CHECK(root->layout_frame == rl + 1); \
	CHECK(sat->layout_frame == sl + 1); \
	rl = root->layout_frame; \
	sl = sat->layout_frame; \
} while (0)

int forma_test_entry_test_core_floatwin_group(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);
	/* --- 1: root + спутник, контент, начальный каскад ----------------------- */
	forma_platform_fonts_build_hook = hook_count;
	FormaWindow *root = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("group-root")));
	CHECK(root != NULL);
	/* hide→show: канонический переход, приводящий нативный флаг
	 * instrumented-поверхности в соответствие видимому ledger. */
	forma_window_hide(root);
	forma_window_show(root);
	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("group-sat")}));
	CHECK(sat != NULL);
	CHECK(forma_floatwin_get_owner(sat) == root && forma_floatwin_get_owner(root) == NULL);
	CHECK(sat->frame_cycle == UINT64_MAX);
	CHECK(panel(root, "R") != NULL);
	CHECK(panel(sat, "S") != NULL);
	forma_window_show(sat);
	CHECK(!forma_window_is_hidden(sat));
	forma_window_render(root);
	CHECK(root->layout_frame == 1 && sat->layout_frame == 1);
	CHECK(sat->floatwin_effective_visible);

	/* --- 2: frame-epoch и dirty-gate ----------------------------------------- */
	{
		uint64_t root_lf = root->layout_frame;
		uint64_t sat_lf = sat->layout_frame;
		/* Кадр текущего цикла уже выполнен каскадом: прямой вызов - no-op,
		 * даже при dirty (контент поставляется следующим render(root)). */
		forma_window_render(sat);
		CHECK(sat->layout_frame == sat_lf);
		CHECK(root->layout_frame == root_lf);
		forma_window_invalidate(sat);
		forma_window_render(sat);
		CHECK(sat->layout_frame == sat_lf);
		/* render(root): новый цикл - dirty спутник открывает traversal. */
		forma_window_render(root);
		CHECK(root->layout_frame == root_lf + 1);
		CHECK(sat->layout_frame == sat_lf + 1);
		/* Повторный прямой без render(root) - no-op того же цикла. */
		forma_window_render(sat);
		CHECK(sat->layout_frame == sat_lf + 1);
		/* Чистый спутник в новом цикле: dirty-gate держит layout_frame. */
		forma_window_render(root);
		CHECK(root->layout_frame == root_lf + 2);
		CHECK(sat->layout_frame == sat_lf + 1);
		/* Мутация спутника между кадрами открывает traversal без invalidate. */
		FormaWidget *extra = forma_label_create(sat, forma_label_config(
			.text = forma_string("X"), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
		CHECK(extra != NULL);
		forma_widget_add(forma_window_get_root(sat), extra);
		forma_window_render(root);
		CHECK(root->layout_frame == root_lf + 3);
		CHECK(sat->layout_frame == sat_lf + 2);
		/* Свежесозданный спутник: прямой render до первого render(root)
		 * исполняет upcoming-цикл; каскад кадр не повторяет. */
		FormaWindow *fresh = forma_floatwin_create(root,
			forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("group-fw")}));
		CHECK(fresh != NULL);
		CHECK(panel(fresh, "F") != NULL);
		forma_window_show(fresh);
		forma_window_render(fresh);
		CHECK(fresh->layout_frame == 1);
		forma_window_render(root);
		CHECK(fresh->layout_frame == 1);              /* каскад: уже в кадре */
		/* Created-hidden контракт: show() сам выполняет переход видимости
		 * (hidden=false + sync + set_visible) до render'а, первый кадр
		 * исполняет прямой render(fresh). X11 доставляет поздние события
		 * после show попапа (focus/expose) - каждое легитимно взводит
		 * dirty, поэтому перед строгой проверкой dirty-gate ждём тишины:
		 * две подряд итерации без нового traversal и с чистым флагом. */
		uint64_t fresh_settled = fresh->layout_frame;
		int quiet = 0;
		for (int i = 0; i < 24 && quiet < 2; i++) {
			forma_window_wait_event(root, 20);
			forma_window_render(root);
			if (fresh->layout_frame == fresh_settled && !fresh->needs_render) quiet++;
			else { fresh_settled = fresh->layout_frame; quiet = 0; }
		}
		CHECK(quiet == 2);
		forma_window_render(root);
		CHECK(fresh->layout_frame == fresh_settled);  /* чистый спутник гейт держит */
		forma_window_destroy(fresh);
		forma_window_render(root);
	}

	/* --- 3: эффективная видимость -------------------------------------------- */
	{
		forma_window_hide(root);
		CHECK(forma_window_is_hidden(root));
		CHECK(!forma_window_is_hidden(sat));         /* запрошенная видимость неизменна */
		CHECK(!sat->floatwin_effective_visible);     /* нативно скрыт sync'ом hide root */
		forma_window_show(sat);                      /* под скрытым root: поверхность невидима */
		CHECK(!forma_window_is_hidden(sat));
		CHECK(!sat->floatwin_effective_visible);
		forma_window_show(root);
		CHECK(sat->floatwin_effective_visible);      /* немедленное восстановление */
		forma_window_hide(root);
		forma_window_render(root);                   /* каскадный проход синхронизирует сам */
		CHECK(!sat->floatwin_effective_visible);
		forma_window_show(root);
		forma_window_render(root);
		CHECK(sat->floatwin_effective_visible);
	}

	/* --- 4: wait-пробуждение по спутнику ------------------------------------- */
	{
		uint64_t sat_lf = sat->layout_frame;
		g_task_done = 0;
		CHECK(forma_window_post(sat, task_flag, NULL));
		CHECK(forma_window_wait_event(root, 200) == true);
		forma_window_render(root);                   /* каскад: задача и кадр спутника */
		CHECK(g_task_done == 1);
		CHECK(sat->layout_frame == sat_lf + 1);      /* flush_tasks открыл traversal */

		sat_lf = sat->layout_frame;
		forma_window_invalidate(sat);
		CHECK(forma_window_wait_event(root, 0) == true);
		forma_window_render(root);
		CHECK(sat->layout_frame == sat_lf + 1);
	}

	/* --- 4b: geometry setters (LAY-04/05) ------------------------------ */
	/* set_position/set_weight/set_pivot идут через measure_cache_touch:
	 * открывают dirty-gate спутника и будят wait_event(root) без invalidate;
	 * отклонённое значение не помечает кадр грязным. */
	{
		FormaWidget *sroot = forma_window_get_root(sat);
		FormaWidget *geo = forma_label_create(sat, forma_label_config(
			.text = forma_string("G"), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
		CHECK(geo != NULL);
		CHECK(forma_widget_add(sroot, geo));
		forma_window_render(root);
		CHECK(!sat->needs_render);

		uint64_t sat_lf = sat->layout_frame;
		CHECK(forma_widget_set_position(geo, forma_pos_px(8.0f), forma_pos_px(4.0f)));
		CHECK(sat->needs_render);
		CHECK(forma_window_wait_event(root, 0) == true);
		forma_window_render(root);
		CHECK(sat->layout_frame == sat_lf + 1);

		sat_lf = sat->layout_frame;
		CHECK(forma_widget_set_weight(geo, 3.0f));
		CHECK(sat->needs_render);
		forma_window_render(root);
		CHECK(sat->layout_frame == sat_lf + 1);

		sat_lf = sat->layout_frame;
		CHECK(forma_widget_set_pivot(geo, 0.5f, 0.5f));
		CHECK(sat->needs_render);
		forma_window_render(root);
		CHECK(sat->layout_frame == sat_lf + 1);
		forma_window_render(root);
		CHECK(sat->layout_frame == sat_lf + 1); /* чистый: гейт держит */

		CHECK(forma_widget_set_position(geo, forma_pos_px(40000.0f), forma_pos_px(0.0f)) == false);
		CHECK(forma_widget_set_pivot(geo, 40000.0f, 0.0f) == false);
		CHECK(!sat->needs_render);

		/* Root: пробуждение wait_event после set_position (визуально кадр
		 * шёл раньше, но ждущий проспал изменение). */
		FormaWidget *rgeo = forma_label_create(root, forma_label_config(
			.text = forma_string("R"), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
		CHECK(rgeo != NULL);
		CHECK(forma_widget_add(forma_window_get_root(root), rgeo));
		forma_window_render(root);
		CHECK(!root->needs_render);
		CHECK(forma_widget_set_position(rgeo, forma_pos_px(6.0f), forma_pos_px(2.0f)));
		CHECK(root->needs_render);
		CHECK(forma_window_wait_event(root, 0) == true);
		forma_window_render(root);
	}

	/* --- 5: групповые ресурсы через спутник ---------------------------------- */
	{
		g_builds = 0;
		FormaFont *font = forma_font_load(sat, "fonts/sharetech.otf", 18.0f);
		CHECK(font != NULL);
		CHECK(font->window == root);                 /* ресурс зарегистрирован у root */
		CHECK(g_builds == 2);                        /* root-атлас + приватная перезапечка спутника (этап 7: readopt после rebuild producer'а) */
		CHECK(forma_window_set_font(root, font));
		CHECK(forma_window_set_font(sat, font));
		forma_window_render(root);
		forma_window_render(sat);

		/* set_size в кадре группы (callback root): отложено, drain следующего
		 * кадра применяет. До этапа 3 этот путь освобождал глифы атласа под
		 * живым кадром спутника (stage-2 UAF). */
		FormaSubscription size_sub = forma_window_on(root, FORMA_EVENT_WINDOW_FOCUS, cb_set_size, NULL);
		g_size_font = font;
		g_size_cb_calls = 0;
		g_size_result = false;
		g_builds = 0;
		push_focus(true);
		forma_window_render(root);
		CHECK(g_size_cb_calls == 1);
		CHECK(g_size_result == true);
		CHECK(g_builds == 0);
		CHECK(font->size == 24.0f && font->platform_size == 18.0f);
		CHECK(font->description_pending);
		forma_window_render(root);                   /* drain применяет описание */
		CHECK(g_builds == 2);                        /* rebuild root + readopt-перезапечка приватного набора спутника */
		CHECK(font->platform_size == 24.0f && !font->description_pending);
		forma_window_render(sat);                    /* спутник на новом атласе */

		/* load_many через спутник — тот же резолвер владельца. */
		FormaFontDesc desc = {.path = "fonts/cascadia.ttf", .size = 13.0f,
			.glyphs = FORMA_FONT_GLYPHS_TEXT, .ranges = 0x20};
		FormaFont *extra = NULL;
		CHECK(forma_font_load_many(sat, &desc, 1, &extra));
		CHECK(extra != NULL && extra->window == root);
		CHECK(forma_font_destroy(extra));

		/* destroy: свип ссылок обоих окон группы. */
		CHECK(forma_font_destroy(font));
		CHECK(root->font == NULL && sat->font == NULL);
		CHECK(forma_window_off(root, size_sub));
		forma_window_render(root);
		forma_window_render(sat);
	}

	/* --- 6: центральные dirty-метки мутаторов (замечание 2) -------------------
	 * Каждая категория: мутация содержимого спутника без invalidate обязана
	 * открыть traversal спутника следующим render(root); чистый проход между
	 * категориями держит dirty-gate. Posted-задачи покрыты секцией 4. */
	{
		uint64_t rl = root->layout_frame;
		uint64_t sl = sat->layout_frame;
		FormaWidget *sat_root = forma_window_get_root(sat);
		CHECK(sat_root != NULL);

		/* 6.0 шрифт спутника (нужен последующим виджетам; set_font — метка). */
		FormaFont *sat_font = forma_font_load(sat, "fonts/cascadia.ttf", 12.0f);
		CHECK(sat_font != NULL);
		CHECK(forma_window_set_font(sat, sat_font));
		MUTATION_OPENS();
		GATE_KEEP();

		/* 6.1 config-сеттер: текст label (measure_cache_touch). */
		FormaWidget *lbl = forma_label_create(sat, forma_label_config(
			.text = forma_string("M"), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
		CHECK(lbl != NULL);
		CHECK(forma_widget_add(sat_root, lbl));
		MUTATION_OPENS();
		GATE_KEEP();
		g_mut_label = lbl;
		CHECK(forma_label_set(lbl, forma_label_config(.text = forma_string("M2"))));
		MUTATION_OPENS();
		GATE_KEEP();

		/* 6.2 фон и радиус (setters touch). */
		CHECK(forma_widget_set_background(sat_root, forma_color_rgb(24, 28, 34)));
		CHECK(forma_widget_set_rounding(sat_root, 4.0f));
		MUTATION_OPENS();
		GATE_KEEP();

		/* 6.3 топология: add, detach, attach, destroy (tree hooks). */
		FormaWidget *tmp = forma_label_create(sat, forma_label_config(
			.text = forma_string("T"), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
		CHECK(tmp != NULL);
		CHECK(forma_widget_add(sat_root, tmp));
		MUTATION_OPENS();
		GATE_KEEP();
		CHECK(forma_widget_detach(tmp));
		MUTATION_OPENS();
		GATE_KEEP();
		CHECK(forma_widget_attach(tmp));
		CHECK(forma_widget_delete(tmp));
		MUTATION_OPENS();
		GATE_KEEP();

		/* 6.4 ScreenManager: register, switch, destroy — visibility-мутации. */
		FormaWidget *container = forma_box_create(sat, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
		FormaWidget *scr_a = forma_box_create(sat, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill()));
		FormaWidget *scr_b = forma_box_create(sat, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill()));
		CHECK(container != NULL && scr_a != NULL && scr_b != NULL);
		CHECK(forma_widget_add(sat_root, container));
		CHECK(forma_widget_add(container, scr_a) && forma_widget_add(container, scr_b));
		MUTATION_OPENS();
		GATE_KEEP();
		FormaScreenManager *mgr = forma_screen_manager_create(sat);
		CHECK(mgr != NULL);
		CHECK(forma_screen_manager_register(mgr, "a", scr_a));
		CHECK(forma_screen_manager_register(mgr, "b", scr_b));
		MUTATION_OPENS();                        /* register скрывает неактивные */
		GATE_KEEP();
		CHECK(forma_screen_manager_switch(mgr, "b"));
		MUTATION_OPENS();
		GATE_KEEP();
		CHECK(forma_screen_manager_destroy(mgr)); /* attach всех экранов */
		MUTATION_OPENS();
		GATE_KEEP();

		/* 6.5 Popup: set_bounds, open, close — overlay-мутации. */
		FormaPopup *popup = forma_popup_create(sat, forma_popup_config());
		CHECK(popup != NULL);
		CHECK(forma_popup_set_bounds(popup, 10.0f, 10.0f, 80.0f, 40.0f));
		MUTATION_OPENS();
		GATE_KEEP();
		CHECK(forma_popup_open(popup));
		MUTATION_OPENS();
		GATE_KEEP();
		CHECK(forma_popup_close(popup));
		MUTATION_OPENS();
		GATE_KEEP();
		CHECK(forma_popup_destroy(popup));
		GATE_KEEP();

		/* 6.6 RecyclerView: set_count, notify_changed, refresh, scroll_to —
		 * датасет-мутаторы не трогают measure-кэш, обязаны метить окно. */
		g_r_window = sat;
		FormaWidget *rec = forma_recycler_create(sat, forma_recycler_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)));
		CHECK(rec != NULL);
		CHECK(forma_widget_add(sat_root, rec));
		FormaRecyclerTemplate rt = {
			.template_id = 1, .create = rtpl_create, .bind = rtpl_bind};
		CHECK(forma_recycler_add_template(rec, &rt));
		MUTATION_OPENS();
		GATE_KEEP();
		CHECK(forma_recycler_set_count(rec, 4));
		MUTATION_OPENS();
		GATE_KEEP();
		CHECK(forma_recycler_notify_changed(rec, 0, 1));
		MUTATION_OPENS();
		GATE_KEEP();
		CHECK(forma_recycler_refresh(rec));
		MUTATION_OPENS();
		GATE_KEEP();
		CHECK(forma_recycler_scroll_to(rec, 2));
		MUTATION_OPENS();
		GATE_KEEP();
		CHECK(forma_recycler_destroy(rec));
		GATE_KEEP();

		/* 6.7 destroy изображения: свип группы чистит источник виджета. */
		FormaImage *img = forma_image_load(sat, "demos/assets/studio_image.png");
		CHECK(img != NULL);
		FormaWidget *imgw = forma_image_create(sat, forma_image_config(.source = img));
		CHECK(imgw != NULL);
		CHECK(forma_widget_add(sat_root, imgw));
		MUTATION_OPENS();
		GATE_KEEP();
		CHECK(forma_image_destroy(img));
		MUTATION_OPENS();                        /* свип снял источник у imgw */
		GATE_KEEP();
		CHECK(forma_widget_delete(imgw));
		GATE_KEEP();

		/* 6.8 destroy шрифта: fonts_stale → rebuild (пустой атлас: сброс
		 * stale + каскад) → dirty-gate спутника открывает кадр. */
		CHECK(forma_font_destroy(sat_font));
		MUTATION_OPENS();
		GATE_KEEP();

		/* 6.9 мутация в callback подписки события: forma_event_emit метит
		 * окно (P12) — потерянной инвалидации из callback нет. */
		g_mut_cb_calls = 0;
		FormaSubscription mut_sub =
			forma_window_on(sat, FORMA_EVENT_WINDOW_FOCUS, cb_mutate_sat, NULL);
		push_focus(true);
		MUTATION_OPENS();
		CHECK(g_mut_cb_calls == 1);
		CHECK(forma_window_off(sat, mut_sub));
		g_mut_label = NULL;
		GATE_KEEP();
	}

	/* --- 7: destroy из callback и post --------------------------------------- */
	{
		FormaWindow *sat2 = forma_floatwin_create(root,
			forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("group-s2")}));
		CHECK(sat2 != NULL);
		CHECK(panel(sat2, "S2") != NULL);
		forma_window_show(sat2);
		forma_window_render(root);
		CHECK(native_windows() == 3);

		CHECK(forma_window_on(root, FORMA_EVENT_WINDOW_FOCUS, cb_destroy_window, NULL));
		g_destroy_cb_calls = 0;
		g_destroy_target = sat2;
		push_focus(true);
		forma_window_render(root);                   /* callback: destroy sat2 немедленно */
		g_destroy_target = NULL;
		CHECK(g_destroy_cb_calls == 1);
		CHECK(native_windows() == 2);
		CHECK(root->floatwins_head == sat && root->floatwins_tail == sat &&
			sat->floatwin_next == NULL);
		forma_window_render(root);                   /* каскад с усечённым списком */
		forma_window_render(sat);

		/* post задачи, уничтожающей окно-исполнитель: отложенный контракт. */
		CHECK(forma_window_post(sat, task_destroy_self, NULL));
		forma_window_render(root);
		CHECK(!forma_window_is_open(sat));           /* destroy_pending: нативно жив */
		CHECK(native_windows() == 2);
		forma_window_destroy(sat);                   /* фактическое освобождение */
		CHECK(native_windows() == 1);
		CHECK(root->floatwins_head == NULL && root->floatwins_tail == NULL);
		forma_window_render(root);
		CHECK(forma_runtime_is_active());

		/* callback уничтожает сам root: отложено, кадр завершается, каскад
		 * и runtime останавливаются повторным forma_window_destroy. */
		g_destroy_target = root;
		push_focus(true);
		forma_window_render(root);
		g_destroy_target = NULL;
		CHECK(!forma_window_is_open(root));
		CHECK(native_windows() == 1);
		forma_window_destroy(root);
		CHECK(native_windows() == 0);
		CHECK(!forma_runtime_is_active());
	}

	/* --- 7b: кросс-объектный отложенный destroy (TEST-04) ----------------------
	 * Гейт WIN-01 читает контур цели вместе с её спутниками; сценарии а–г
	 * карточки проверяют четыре формы, где счётчик занятого окна — не цели,
	 * а другого окна группы (старый гейт по счётчикам цели их не видел). */
	{
		/* (а) задача спутника уничтожает root во время drain спутника:
		 * кадр root уже закрыт, но sat->task_drain_depth != 0 — отложение. */
		FormaWindow *rA = forma_window_create(
			forma_window_config(.width = 320, .height = 240, .title = forma_string("group-A")));
		CHECK(rA != NULL);
		FormaWindow *sA = forma_floatwin_create(rA,
			forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("group-a1")}));
		CHECK(sA != NULL);
		CHECK(panel(rA, "RA") != NULL && panel(sA, "SA") != NULL);
		forma_window_show(sA);
		forma_window_render(rA);
		CHECK(native_windows() == 2);
		g_destroy_target = rA;
		CHECK(forma_window_post(sA, task_destroy_target, NULL));
		forma_window_render(rA);                       /* задача исполняется в кадре sA */
		g_destroy_target = NULL;
		CHECK(!forma_window_is_open(rA));              /* destroy_pending */
		CHECK(native_windows() == 2);                  /* память цела: UAF-воспроизведение красное */
		CHECK(rA->destroy_pending && sA->floatwin_owner == rA);
		forma_window_destroy(rA);                      /* повторный destroy — фактическое освобождение */
		CHECK(native_windows() == 0);
		CHECK(!forma_runtime_is_active());

		/* (в) задача одного спутника уничтожает ДРУГОЙ спутник: контур цели
		 * (сам спутник) не занят — освобождение немедленное, список
		 * владения и каскад этого же кадра согласованы.
		 * (б) callback в кадре спутника уничтожает root: render_depth
		 * спутника != 0 — отложение по контуру группы. */
		FormaWindow *rB = forma_window_create(
			forma_window_config(.width = 320, .height = 240, .title = forma_string("group-B")));
		CHECK(rB != NULL);
		FormaWindow *sB1 = forma_floatwin_create(rB,
			forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("group-b1")}));
		FormaWindow *sB2 = forma_floatwin_create(rB,
			forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("group-b2")}));
		CHECK(sB1 != NULL && sB2 != NULL);
		CHECK(panel(rB, "RB") != NULL && panel(sB1, "SB1") != NULL && panel(sB2, "SB2") != NULL);
		forma_window_show(sB1);
		forma_window_show(sB2);
		forma_window_render(rB);
		CHECK(native_windows() == 3);
		g_destroy_target = sB2;
		CHECK(forma_window_post(sB1, task_destroy_target, NULL));
		forma_window_render(rB);
		g_destroy_target = NULL;
		CHECK(native_windows() == 2);                  /* sB2 освобождён немедленным путём */
		CHECK(rB->floatwins_head == sB1 && rB->floatwins_tail == sB1 &&
			sB1->floatwin_next == NULL);
		forma_window_render(rB);                       /* каскад по усечённому списку */
		CHECK(!rB->destroy_pending);
		CHECK(forma_window_on(sB1, FORMA_EVENT_WINDOW_FOCUS, cb_destroy_window, NULL));
		g_destroy_cb_calls = 0;
		g_destroy_target = rB;
		push_focus(true);
		forma_window_render(rB);                       /* callback в dispatch-фазе кадра sB1 */
		g_destroy_target = NULL;
		CHECK(g_destroy_cb_calls == 1);
		CHECK(!forma_window_is_open(rB));
		CHECK(rB->destroy_pending);
		CHECK(native_windows() == 2);                  /* root и sB1 ещё живы в памяти */
		forma_window_destroy(rB);                      /* освобождение отложенного root, каскад sB1 */
		CHECK(native_windows() == 0);

		/* (г) bind рециклера в спутнике уничтожает root во время traversal:
		 * render_depth спутника != 0 — отложение, повторный destroy освобождает. */
		FormaWindow *rC = forma_window_create(
			forma_window_config(.width = 320, .height = 240, .title = forma_string("group-C")));
		CHECK(rC != NULL);
		FormaWindow *sC = forma_floatwin_create(rC,
			forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("group-c1")}));
		CHECK(sC != NULL);
		FormaWidget *cRoot = panel(rC, "RC");
		FormaWidget *sRoot = panel(sC, "SC");
		CHECK(cRoot != NULL && sRoot != NULL);
		g_r_window = sC;
		FormaWidget *rec = forma_recycler_create(sC, forma_recycler_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)));
		CHECK(rec != NULL);
		CHECK(forma_widget_add(sRoot, rec));
		FormaRecyclerTemplate rt = {
			.template_id = 1, .create = rtpl_create, .bind = rtpl_bind_destroy};
		CHECK(forma_recycler_add_template(rec, &rt));
		CHECK(forma_recycler_set_count(rec, 2));
		forma_window_show(sC);
		g_destroy_target = rC;
		g_bind_destroy_calls = 0;
		forma_window_render(rC);                       /* bind внутри traversal sC */
		CHECK(g_bind_destroy_calls >= 1);
		CHECK(rC->destroy_pending);
		CHECK(!forma_window_is_open(rC));
		CHECK(native_windows() == 2);
		g_destroy_target = NULL;
		forma_window_render(rC);                       /* уничтоженный root: кадры не открываются */
		forma_window_destroy(rC);
		CHECK(native_windows() == 0);
		CHECK(!forma_runtime_is_active());
	}

	/* --- 7c: P12 control-кадр в кадре спутника (TEST-06) -----------------------
	 * Кадр, потребиший ввод, обязан быть продолжен control-кадром; у спутника
	 * флаг потребляется открытием traversal, поэтому re-assert 6f0696f здесь —
	 * отдельный путь. До фикса кейс (а) красный: needs_render(sat) ложен,
	 * root-гейт усваивает марку, спутник засыпает без контрольного кадра. */
	{
		FormaWindow *rP = forma_window_create(
			forma_window_config(.width = 320, .height = 240, .title = forma_string("p12-root")));
		CHECK(rP != NULL);
		FormaWindow *sP = forma_floatwin_create(rP,
			forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("p12-sat")}));
		FormaWindow *sQ = forma_floatwin_create(rP,
			forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("p12-btn")}));
		CHECK(sP != NULL && sQ != NULL);
		CHECK(panel(rP, "RP") != NULL && panel(sP, "SP") != NULL);
		FormaWidget *qRoot = forma_box_create(sQ, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(4.0f)));
		CHECK(qRoot != NULL && forma_window_set_root(sQ, qRoot));
		FormaWidget *labelQ = forma_label_create(sQ, forma_label_config(
			.text = forma_string("Q"), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
		CHECK(labelQ != NULL && forma_widget_add(qRoot, labelQ));
		FormaWidget *btnQ = forma_button_create(sQ, forma_button_config(
			.text = forma_string("p12"), .size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(32.0f),
			.on_click = click_count_cb));
		CHECK(btnQ != NULL && forma_widget_add(qRoot, btnQ));
		forma_window_show(sP);
		forma_window_show(sQ);
		/* Несовпадающие позиции: сопоставление спутников нативным окнам. */
		CHECK(forma_floatwin_set_position(sP, forma_pos_px(0.0f), forma_pos_px(300.0f)));
		CHECK(forma_floatwin_set_position(sQ, forma_pos_px(220.0f), forma_pos_px(300.0f)));
		forma_window_render(rP);
		forma_window_render(rP);
		drain_sdl();
		forma_window_render(rP);                       /* полное успокоение группы */
		CHECK(!forma_window_wait_event(rP, 0));

		/* (а) motion в спутник: ввод consumed → control-кадр остаётся помечен. */
		SDL_WindowID sid = sat_win_id(sP, NULL, NULL);
		CHECK(sid != 0);
		push_motion_to(sid, 40.0f, 90.0f);
		uint64_t sl = sP->layout_frame;
		forma_window_render(rP);                       /* input-кадр открыл traversal */
		CHECK(sP->layout_frame == sl + 1);
		CHECK(sP->needs_render);                       /* ре-assert P12 после потребления */
		CHECK(forma_window_wait_event(rP, 0));         /* сигнал доживает до публичного предиката */
		forma_window_render(rP);                       /* доставка control-кадра без ввода */
		CHECK(sP->layout_frame == sl + 2);
		CHECK(!sP->needs_render);                      /* control-кадр потребил марку */
		CHECK(!forma_window_wait_event(rP, 0));        /* покой: root неактивен, спутник не уснул зря */

		/* (б) клик в спутнике: on_click срабатывает, серия завершается покоем. */
		forma_window_render(rP);
		drain_sdl();
		g_clicks = 0;
		float bx = btnQ->bounds_x + btnQ->bounds_w / 2.0f;
		float by = btnQ->bounds_y + btnQ->bounds_h / 2.0f;
		SDL_WindowID qid = sat_win_id(sQ, NULL, NULL);
		CHECK(qid != 0);
		push_motion_to(qid, bx, by);
		push_button_to(qid, true, bx, by);
		int frames = 0;
		bool click_frame_marked = false;
		while (forma_window_wait_event(rP, 200) && frames < 16) {
			forma_window_render(rP);
			frames++;
			if (frames == 1) {
				click_frame_marked = sQ->needs_render; /* DOWN-кадр обязан звать контрольный */
				push_button_to(qid, false, bx, by);
			}
		}
		CHECK(click_frame_marked);
		CHECK(g_clicks == 1);
		CHECK(frames >= 2);
		drain_sdl();
		forma_window_render(rP);
		CHECK(!forma_window_wait_event(rP, 0));

		forma_window_destroy(rP);
		CHECK(native_windows() == 0);
		CHECK(!forma_runtime_is_active());
	}

	/* --- 8: повторный runtime после shutdown ---------------------------------- */
	{
		FormaWindow *root2 = forma_window_create(
			forma_window_config(.width = 320, .height = 240, .title = forma_string("group-root2")));
		CHECK(root2 != NULL);
		FormaWindow *sat3 = forma_floatwin_create(root2,
			forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("group-s3")}));
		CHECK(sat3 != NULL);
		CHECK(panel(root2, "R") != NULL && panel(sat3, "S") != NULL);
		forma_window_show(sat3);
		forma_window_render(root2);
		forma_window_destroy(root2);
		CHECK(native_windows() == 0);
	}

	forma_platform_fonts_build_hook = NULL;
	printf("test_core_floatwin_group: PASS\n");
	return 0;
}
