/*
 * MEM-03: уничтожение виджета с подписками внутри dispatch.
 *
 * Фаза доставки события (core->dispatching) читает подписки цели напрямую из
 * виджета, а dirty-список окна хранит сырые указатели на виджеты с
 * отложенными отписками. Публичный forma_widget_destroy в этой фазе
 * отклоняется (render_depth), но внутренний funnel
 * forma_widget_destroy_unchecked (popup-откаты, Recycler, tooltip-панели,
 * forma_tree) гейта dispatch не имел: подписки помечались tombstone'ами,
 * виджет попадал в dirty_widgets и сразу освобождался - цикл emit читал
 * освобождённую память цели, а forma_event_core_sweep уплотнял массив
 * мёртвого виджета.
 *
 * Проверяется (бело-ящичный seam того же класса, что реальные потребители):
 *  1. уничтожение виджета-цели из собственной подписки - доставка
 *     прекращается, оставшийся подписчик не вызывается, кадр штатен;
 *  2. уничтожение другого подписанного виджета из колбэка - он снимается из
 *     dirty-списка до освобождения, sweep конца dispatch не трогает мёртвую
 *     память;
 *  3. в обоих случаях после кадра dirty_count == 0, owner-список окна не
 *     содержит освобождённый виджет, кадры после уничтожения исполняются.
 */
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/forma_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_widget_dispatch_release: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static FormaWidget *g_kill_target;
static int g_destroy_calls;
static int g_after_destroy_calls;
static int g_victim_calls;

/* Колбэк выполняется внутри forma_event_emit: dispatching == true. */
static void cb_destroy_self(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_destroy_calls++;
	FormaWidget *victim = g_kill_target;
	if (!victim) return;
	g_kill_target = NULL;
	forma_widget_destroy_unchecked(victim);
}

static void cb_after_destroy(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_after_destroy_calls++;
}

static void cb_count(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_victim_calls++;
}

static void cb_kill_other(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_destroy_calls++;
	FormaWidget *victim = g_kill_target;
	if (!victim) return;
	g_kill_target = NULL;
	forma_widget_destroy_unchecked(victim);
}

static void push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void push_button(int button, bool down, float x, float y) {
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

static bool owns(FormaWindow *window, const FormaWidget *widget) {
	for (const FormaWidget *w = window->widgets_head; w; w = w->owner_next)
		if (w == widget) return true;
	return false;
}

static FormaWidget *add_button(FormaWidget *root, const char *text, float height) {
	FormaWidget *button = forma_button_create(root->window, forma_button_config(
		.text = forma_string(text), .size.width = forma_size_fill(), .size.height = forma_size_fixed(height)));
	if (!button || !forma_widget_add(root, button)) return NULL;
	return button;
}

int forma_test_entry_test_widget_dispatch_release(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);

	FormaWindow *window = forma_window_create(
		forma_window_config(.width = 400, .height = 400, .title = forma_string("dispatch-release")));
	CHECK(window != NULL);
	CHECK(forma_font_load(window, "fonts/sharetech.otf", 16.0f) != NULL);

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	CHECK(root != NULL);
	FormaWidget *target = add_button(root, "target", 60.0f);
	FormaWidget *victim = add_button(root, "victim", 60.0f);
	CHECK(target != NULL && victim != NULL);
	CHECK(forma_window_set_root(window, root));

	/* --- 1: цель уничтожает себя из собственной подписки --------------------- */
	CHECK(forma_widget_on(target, FORMA_EVENT_MOUSE_DOWN, cb_destroy_self, NULL) != 0);
	CHECK(forma_widget_on(target, FORMA_EVENT_MOUSE_DOWN, cb_after_destroy, NULL) != 0);
	CHECK(forma_widget_on(victim, FORMA_EVENT_MOUSE_DOWN, cb_count, NULL) != 0);

	push_motion(50.0f, 30.0f);
	forma_window_render(window);                 /* hit-регионы кадра N-1 */

	g_kill_target = target;
	g_destroy_calls = g_after_destroy_calls = 0;
	push_button(1, true, 50.0f, 30.0f);
	forma_window_render(window);
	push_button(1, false, 50.0f, 30.0f);
	forma_window_render(window);

	CHECK(g_destroy_calls == 1);
	/* Доставка не продолжается по освобождённой цели. */
	CHECK(g_after_destroy_calls == 0);
	CHECK(!owns(window, target));
	CHECK(window->event_core.dirty_count == 0);
	/* Victim жив и продолжает получать события. После уничтожения target
	 * layout переупаковался: victim занял верхний слот [0,60). */
	g_victim_calls = 0;
	push_motion(50.0f, 30.0f);
	forma_window_render(window);
	push_button(1, true, 50.0f, 30.0f);
	forma_window_render(window);
	CHECK(g_victim_calls == 1);
	push_button(1, false, 50.0f, 30.0f);
	forma_window_render(window);
	CHECK(window->event_core.dirty_count == 0);

	/* --- 2: из колбэка цели уничтожается другой подписанный виджет ----------- */
	FormaWidget *host = add_button(root, "host", 60.0f);
	CHECK(host != NULL);
	/* victim [0,60), host [60,120): наведение на host. */
	push_motion(50.0f, 90.0f);
	forma_window_render(window);

	CHECK(forma_widget_on(host, FORMA_EVENT_MOUSE_DOWN, cb_kill_other, NULL) != 0);
	CHECK(forma_widget_on(victim, FORMA_EVENT_MOUSE_MOVE, cb_count, NULL) != 0);
	g_kill_target = victim;
	g_destroy_calls = g_victim_calls = 0;
	/* Наведение на victim сначала: его MOVE-подписка должна пережить кадр,
	 * в котором host удалит victim из колбэка своего DOWN. */
	push_button(1, true, 50.0f, 90.0f);
	forma_window_render(window);
	push_button(1, false, 50.0f, 90.0f);
	forma_window_render(window);

	CHECK(g_destroy_calls == 1);
	CHECK(!owns(window, victim));
	CHECK(window->event_core.dirty_count == 0);
	forma_window_render(window);
	CHECK(window->event_core.dirty_count == 0);
	CHECK(owns(window, host));

	forma_window_destroy(window);
	CHECK(!forma_runtime_is_active());
	printf("test_widget_dispatch_release: PASS\n");
	return 0;
}
