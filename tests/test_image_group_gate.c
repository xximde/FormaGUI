#include <stdio.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/forma_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * MEM-06: forma_image_destroy гейтится по окну-владельцу image, хотя
 * ссылки на текстуру групповые (виджеты любого окна share group).
 *
 * Дефект: гейт смотрел только image->window->render_depth. Спутник
 * загружает image, виджет root его использует; forma_image_destroy из
 * колбэка root-кадра проходил гейт (render_depth спутника == 0) и удалял
 * текстуру на групповом контексте посреди незавершённого кадра root.
 * Исправление: групповой предикат forma_window_group_rendering (тот же,
 * что у шрифтовых мутаций).
 *
 * Проверка: из подписки root на MOUSE_DOWN (исполняется при
 * root->render_depth == 1) destroy image спутника отклоняется, image и
 * ссылка виджета живы; вне кадра группы destroy проходит.
 */

static FormaImage *g_probe_image;
static bool g_destroy_in_frame;
static bool g_width_after;

static void cb_probe_destroy(FormaEvent *event, void *userdata) {
	(void)event;
	(void)userdata;
	/* Исполняется в dispatch-фазе кадра root: гейт группы обязан отклонить. */
	g_destroy_in_frame = forma_image_destroy(g_probe_image);
	g_width_after = forma_image_get_width(g_probe_image) > 0;
}

static void push_motion(Uint32 window_id, float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.windowID = window_id;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

static void push_button(Uint32 window_id, int button, bool down, float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	event.button.windowID = window_id;
	event.button.button = (Uint8)button;
	event.button.x = x;
	event.button.y = y;
	event.button.clicks = 1;
	event.button.down = down;
	SDL_PushEvent(&event);
}

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_image_group_gate: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

int forma_test_entry_test_image_group_gate(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);

	FormaWindow *root = forma_window_create(
		forma_window_config(.width = 400, .height = 400, .title = forma_string("image-group-gate")));
	CHECK(root != NULL);
	CHECK(forma_font_load(root, "fonts/sharetech.otf", 16.0f) != NULL);

	FormaWidget *root_box = forma_box_create(root, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	CHECK(root_box != NULL);
	CHECK(forma_window_set_root(root, root_box));

	/* Спутник группы: владелец image. */
	FormaWindow *sat = forma_floatwin_create(root, forma_floatwin_config(
		.window = {.width = 200, .height = 150, .title = forma_string("image-owner")}));
	CHECK(sat != NULL);
	FormaWidget *sat_root = forma_box_create(sat, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	CHECK(sat_root != NULL);
	CHECK(forma_window_set_root(sat, sat_root));

	/* Image загружен спутником; ссылка - у виджета root (групповое владение
	 * текстурой, обслуживается adoption/swip'ом группы). */
	FormaImage *img = forma_image_load(sat, "demos/assets/studio_image.png");
	CHECK(img != NULL);
	FormaWidget *imgw = forma_image_create(root, forma_image_config(
		.source = img, .size.width = forma_size_fill(), .size.height = forma_size_fixed(100.0f)));
	CHECK(imgw != NULL);
	CHECK(forma_widget_add(root_box, imgw));

	for (int f = 0; f < 2; f++) {
		forma_window_render(root);
		forma_window_render(sat);
	}
	CHECK(forma_image_get_width(img) > 0);

	/* --- destroy из кадра root: отклоняется групповым гейтом ---------------- */
	CHECK(forma_widget_on(imgw, FORMA_EVENT_MOUSE_DOWN, cb_probe_destroy, NULL) != 0);
	g_probe_image = img;
	/* Инъекция с windowID root'а: zero-id mouse-события в группе окон без
	 * держателей захвата отбрасываются (EVT-01), колбэк бы не сработал. */
	Uint32 rid = SDL_GetWindowID(
		(SDL_Window *)forma_platform_test_window_handle(root->platform));
	CHECK(rid != 0);
	push_motion(rid, 50.0f, 30.0f);
	forma_window_render(root);                 /* hit-регионы кадра N-1 */
	push_button(rid, 1, true, 50.0f, 30.0f);
	forma_window_render(root);                 /* dispatch в кадре root */
	push_button(rid, 1, false, 50.0f, 30.0f);
	forma_window_render(root);

	CHECK(g_destroy_in_frame == false);
	CHECK(g_width_after == true);              /* image жив, ссылка снята не была */

	/* --- вне кадра группы: штатный destroy --------------------------------- */
	forma_window_render(root);
	forma_window_render(sat);
	CHECK(forma_image_destroy(img) == true);

	forma_window_destroy(root);
	CHECK(!forma_runtime_is_active());
	printf("test_image_group_gate: PASS\n");
	return 0;
}
