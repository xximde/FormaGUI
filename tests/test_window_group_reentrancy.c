/*
 * WIN-01 / MEM-02: жизненный цикл группы окон (root + FloatWin-спутники).
 *
 * Каскад `forma_window_render(root)` закрывает кадр root (`render_depth--`)
 * ДО кадров спутников, поэтому во время кадра спутника все гейты root'а
 * нулевые. Гейт отложенного уничтожения обязан учитывать состав группы через
 * существующий механизм root/owner: cleanup root каскадом освобождает
 * спутников, а кадр спутника лежит в стеке.
 *
 * Проверяется:
 *  1. destroy(root) из задачи спутника (drain-фаза чужого кадра) - отложено,
 *     список владения и нативные окна живы, повторный вызов освобождает;
 *  2. destroy(root) из подписочного колбэка спутника (dispatch внутри кадра)
 *     - тот же отложенный контракт;
 *  3. контроль семантики колбэков: самоуничтожение из собственной задачи и
 *     destroy(root) из собственного кадра остаются отложенными, уничтожение
 *     спутника между кадрами остаётся немедленным;
 *  4. MEM-02: деструктивные шрифтовые операции (destroy/load/load_many) при
 *     живом кадре ЛЮБОГО окна группы отклоняются, а не перестраивают
 *     producer-атлас root под чужим кадром; после кадра те же вызовы штатны.
 */
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/forma_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_window_group_reentrancy: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static FormaWindow *g_destroy_target;
static int g_destroy_calls;

static void cb_destroy_target(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_destroy_calls++;
	if (g_destroy_target) forma_window_destroy(g_destroy_target);
}

/* Задача спутника: уничтожение root во время drain-фазы кадра спутника. */
static void task_destroy_target(FormaWindow *window, void *userdata) {
	(void)window; (void)userdata;
	g_destroy_calls++;
	if (g_destroy_target) forma_window_destroy(g_destroy_target);
}

static void task_destroy_self(FormaWindow *window, void *userdata) {
	(void)userdata;
	forma_window_destroy(window);
}

static FormaFont *g_font_probe;
static FormaFont *g_font_loaded;
static bool g_font_destroy_result;
static bool g_font_many_result;
static bool g_font_set_size_result;
static int g_font_probe_calls;

/* Колбэк исполняется внутри кадра спутника: render_depth(sat) != 0,
 * render_depth(root) == 0 - слепая зона гейта по одному окну. */
static void cb_font_ops_in_sat_frame(FormaEvent *event, void *userdata) {
	(void)event;
	FormaWindow *root = (FormaWindow *)userdata;
	g_font_probe_calls++;
	g_font_destroy_result = forma_font_destroy(g_font_probe);
	g_font_loaded = forma_font_load(root, "fonts/sharetech.otf", 20.0f);
	FormaFontDesc desc = { .path = "fonts/sharetech.otf", .size = 14.0f,
		.glyphs = FORMA_FONT_GLYPHS_TEXT };
	FormaFont *many[1] = { NULL };
	g_font_many_result = forma_font_load_many(root, &desc, 1, many);
	if (g_font_many_result) g_font_loaded = many[0];
	g_font_set_size_result = forma_font_set_size(g_font_probe, 24.0f);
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

static void push_focus(bool gained) {
	SDL_Event event;
	SDL_zero(event);
	event.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
	SDL_PushEvent(&event);
}

/* --- 1: destroy(root) из задачи спутника ---------------------------------- */
static int scenario_task_destroy_root(void) {
	FormaWindow *root = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("reentr-r1")));
	CHECK(root != NULL);
	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("reentr-s1")}));
	CHECK(sat != NULL);
	CHECK(panel(root, "R") != NULL && panel(sat, "S") != NULL);
	forma_window_show(sat);
	forma_window_render(root);
	CHECK(native_windows() == 2);

	g_destroy_target = root;
	g_destroy_calls = 0;
	CHECK(forma_window_post(sat, task_destroy_target, NULL));
	forma_window_render(root);
	g_destroy_target = NULL;

	CHECK(g_destroy_calls == 1);
	CHECK(root->destroy_pending);
	CHECK(!forma_window_is_open(root));
	CHECK(root->floatwins_head == sat && sat->floatwin_owner == root);
	CHECK(native_windows() == 2);
	CHECK(sat->render_depth == 0 && sat->task_drain_depth == 0);

	/* Кадр группы после отложенного destroy не исполняется ни на root, ни на
	 * спутнике: окно закрыто, освобождение - за повторным вызовом. */
	uint64_t root_lf = root->layout_frame, sat_lf = sat->layout_frame;
	forma_window_render(root);
	CHECK(root->layout_frame == root_lf && sat->layout_frame == sat_lf);

	forma_window_destroy(root);
	CHECK(native_windows() == 0);
	CHECK(!forma_runtime_is_active());
	return 0;
}

/* --- 2: destroy(root) из подписочного колбэка спутника -------------------- */
static int scenario_dispatch_destroy_root(void) {
	FormaWindow *root = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("reentr-r2")));
	CHECK(root != NULL);
	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("reentr-s2")}));
	CHECK(sat != NULL);
	CHECK(panel(root, "R") != NULL && panel(sat, "S") != NULL);
	forma_window_show(sat);
	forma_window_render(root);
	CHECK(native_windows() == 2);

	CHECK(forma_window_on(sat, FORMA_EVENT_WINDOW_FOCUS, cb_destroy_target, NULL) != 0);
	g_destroy_target = root;
	g_destroy_calls = 0;
	push_focus(true);
	forma_window_render(root);
	g_destroy_target = NULL;

	CHECK(g_destroy_calls == 1);
	CHECK(root->destroy_pending);
	CHECK(!forma_window_is_open(root));
	CHECK(root->floatwins_head == sat);
	CHECK(native_windows() == 2);
	CHECK(sat->render_depth == 0);

	forma_window_destroy(root);
	CHECK(native_windows() == 0);
	CHECK(!forma_runtime_is_active());
	return 0;
}

/* --- 3: контроль существующей семантики ----------------------------------- */
static int scenario_controls(void) {
	FormaWindow *root = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("reentr-r3")));
	CHECK(root != NULL);
	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("reentr-s3")}));
	CHECK(sat != NULL);
	CHECK(panel(root, "R") != NULL && panel(sat, "S") != NULL);
	forma_window_show(sat);
	forma_window_render(root);

	/* Вне кадра: уничтожение спутника по-прежнему немедленное. */
	forma_window_destroy(sat);
	CHECK(native_windows() == 1);
	CHECK(root->floatwins_head == NULL && root->floatwins_tail == NULL);

	/* Самоуничтожение из собственной задачи: отложено. */
	FormaWindow *sat2 = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("reentr-s4")}));
	CHECK(sat2 != NULL);
	CHECK(panel(sat2, "S2") != NULL);
	forma_window_show(sat2);
	forma_window_render(root);
	CHECK(forma_window_post(sat2, task_destroy_self, NULL));
	forma_window_render(root);
	CHECK(sat2->destroy_pending && !forma_window_is_open(sat2));
	CHECK(native_windows() == 2);
	forma_window_destroy(sat2);
	CHECK(native_windows() == 1);
	CHECK(root->floatwins_head == NULL);

	/* Уничтожение root из его собственного кадра: отложено. */
	CHECK(forma_window_on(root, FORMA_EVENT_WINDOW_FOCUS, cb_destroy_target, NULL) != 0);
	g_destroy_target = root;
	g_destroy_calls = 0;
	push_focus(true);
	forma_window_render(root);
	g_destroy_target = NULL;
	CHECK(g_destroy_calls == 1);
	CHECK(root->destroy_pending && !forma_window_is_open(root));
	CHECK(native_windows() == 1);
	forma_window_destroy(root);
	CHECK(native_windows() == 0);
	CHECK(!forma_runtime_is_active());
	return 0;
}

/* --- 4 (MEM-02): деструктивные шрифтовые операции в чужом кадре ----------- */
static int scenario_font_group_gate(void) {
	FormaWindow *root = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("reentr-r4")));
	CHECK(root != NULL);
	FormaFont *base = forma_font_load(root, "fonts/sharetech.otf", 18.0f);
	CHECK(base != NULL);
	CHECK(forma_window_set_font(root, base));
	FormaWindow *sat = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("reentr-s5")}));
	CHECK(sat != NULL);
	CHECK(panel(root, "R") != NULL && panel(sat, "S") != NULL);
	forma_window_show(sat);
	forma_window_render(root);
	CHECK(sat->layout_frame == 1);

	g_font_probe = base;
	g_font_loaded = NULL;
	g_font_probe_calls = 0;
	g_font_destroy_result = g_font_many_result = g_font_set_size_result = true;
	CHECK(forma_window_on(sat, FORMA_EVENT_WINDOW_FOCUS, cb_font_ops_in_sat_frame, root) != 0);
	push_focus(true);
	forma_window_render(root);
	CHECK(g_font_probe_calls == 1);

	/* Живой кадр спутника: producer-атлас root не перестраивается. */
	CHECK(!g_font_destroy_result);
	CHECK(g_font_loaded == NULL);
	CHECK(!g_font_many_result);
	/* set_size уже использует групповой гейм: операция отложена, не отклонена. */
	CHECK(g_font_set_size_result);
	CHECK(root->fonts_head == base);

	/* Тот же шрифт после кадра группы уничтожается штатно. */
	forma_window_render(root);
	CHECK(g_font_probe_calls == 1);
	CHECK(forma_font_destroy(base));
	CHECK(root->fonts_head == NULL);
	CHECK(root->fonts_stale);
	forma_window_render(root);
	CHECK(!root->fonts_stale);

	forma_window_destroy(sat);
	forma_window_destroy(root);
	CHECK(!forma_runtime_is_active());
	return 0;
}

int forma_test_entry_test_window_group_reentrancy(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);
	int code;
	code = scenario_task_destroy_root(); if (code) return code;
	code = scenario_dispatch_destroy_root(); if (code) return code;
	code = scenario_controls(); if (code) return code;
	code = scenario_font_group_gate(); if (code) return code;
	printf("test_window_group_reentrancy: PASS\n");
	return 0;
}
