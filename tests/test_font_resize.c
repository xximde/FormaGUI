/* FONT-02: динамическая смена размера шрифта (forma_font_set_size) и
 * отложенное применение set_ranges/set_spans.
 *
 * Проверки:
 *   1. Синхронный set_size вне render: идентичность FormaFont*, ровно одно
 *      перестроение atlas, описания (size/platform_size) сходятся.
 *   2. Повторный вызов с тем же размером — no-op (0 перестроений).
 *   3. Невалидные аргументы отклоняются без перестроений.
 *   4. Метрики виджетов пересчитываются (bounds label растут), чужой font
 *      не затрагивается.
 *   5. set_size из event-callback (dispatch внутри render) откладывается:
 *      true, целевое описание обновлено, bake отсутствует; применяется в
 *      drain-фазе следующего кадра.
 *   6. Отказ постановки apply-задачи (OOM-hook) откатывает целевое
 *      описание и возвращает false.
 *   7. Recycler: prefix/высоты перечитываются через height_fn в drain,
 *      rebind не выполняется.
 *   8. Отказ bake (файл font'а удалён) — транзакционный откат: false,
 *      прежнее поколение atlas живо, описания восстановлены.
 *
 * usage: test_font_resize
 * exit: 0 = pass, >0 = код упавшей проверки
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>

#include "platform/platform.h"
#include "core/window/forma_window_internal.h"
#include "core/resources/forma_font_internal.h"
#include "core/components/recycler/forma_recycler_internal.h"

extern void (*forma_platform_fonts_build_hook)(void);
extern void *(*forma_window_task_alloc_hook)(size_t size);

static int g_builds;
static void hook_count(void) { g_builds++; }

#define CHECK(cond) do { if (!(cond)) { \
	printf("font_resize: FAIL %s (line %d)\n", #cond, __LINE__); \
	return 1; \
} } while (0)

static void push_focus(bool gained) {
	SDL_Event event;
	SDL_zero(event);
	event.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
	SDL_PushEvent(&event);
}

static FormaWindow *test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 400, .height = 300
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static FormaWidget *test_root(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	return root;
}

/* ---------- 1. Синхронный set_size: идентичность, один bake, метрики ---------- */

static int test_sync_resize(void) {
	FormaWindow *window = test_window("font resize sync");
	CHECK(window);
	FormaWidget *root = test_root(window);
	CHECK(root);
	FormaFont *font = forma_window_get_font(window);

	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("Проверка размера шрифта"), .size.width = forma_size_auto(), .size.height = forma_size_auto()
	));
	CHECK(label && forma_widget_add(root, label));
	forma_window_render(window);

	FormaRect before = {0};
	CHECK(forma_widget_get_bounds(label, &before));

	g_builds = 0;
	CHECK(forma_font_set_size(font, 26.0f));
	CHECK(font == forma_window_get_font(window)); /* идентичность */
	CHECK(g_builds == 1);
	CHECK(font->size == 26.0f);
	CHECK(font->platform_size == 26.0f);
	CHECK(font->description_pending == false);

	forma_window_render(window);
	FormaRect after = {0};
	CHECK(forma_widget_get_bounds(label, &after));
	CHECK(after.height > before.height);
	CHECK(after.width > before.width);

	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. No-op повтор ---------- */

static int test_noop_repeat(void) {
	FormaWindow *window = test_window("font resize noop");
	CHECK(window);
	FormaFont *font = forma_window_get_font(window);
	CHECK(test_root(window));

	forma_window_render(window);
	g_builds = 0;
	CHECK(forma_font_set_size(font, 18.0f));
	CHECK(g_builds == 0);
	/* Двойной повтор того же размера после реального изменения: второй no-op. */
	CHECK(forma_font_set_size(font, 21.0f));
	CHECK(forma_font_set_size(font, 21.0f));
	CHECK(g_builds == 1);
	CHECK(font->size == 21.0f && font->platform_size == 21.0f);

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. Невалидные аргументы ---------- */

static int test_invalid_args(void) {
	FormaWindow *window = test_window("font resize invalid");
	CHECK(window);
	FormaFont *font = forma_window_get_font(window);
	CHECK(test_root(window));
	forma_window_render(window);

	g_builds = 0;
	CHECK(!forma_font_set_size(NULL, 20.0f));
	CHECK(!forma_font_set_size(font, 0.0f));
	CHECK(!forma_font_set_size(font, -3.0f));
	CHECK(!forma_font_set_size(font, NAN));
	CHECK(!forma_font_set_size(font, INFINITY));
	CHECK(g_builds == 0);
	CHECK(font->size == 18.0f);

	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. Два font'а: чужой не затрагивается ---------- */

static int test_multiple_fonts(void) {
	FormaWindow *window = test_window("font resize multiple");
	CHECK(window);
	FormaWidget *root = test_root(window);
	CHECK(root);
	FormaFont *font_a = forma_window_get_font(window);
	FormaFont *font_b = forma_font_load(window, "fonts/sharetech.otf", 20.0f);
	CHECK(font_b);

	FormaWidget *label_a = forma_label_create(window, forma_label_config(
		.text = forma_string("Шрифт A"), .size.width = forma_size_auto(), .size.height = forma_size_auto()
	));
	FormaWidget *label_b = forma_label_create(window, forma_label_config(
		.text = forma_string("Шрифт B"), .size.width = forma_size_auto(), .size.height = forma_size_auto()
	));
	CHECK(label_a && label_b);
	CHECK(forma_widget_set_font(label_b, font_b));
	CHECK(forma_widget_add(root, label_a) && forma_widget_add(root, label_b));
	forma_window_render(window);

	FormaRect bounds_a = {0}, bounds_b = {0};
	CHECK(forma_widget_get_bounds(label_a, &bounds_a));
	CHECK(forma_widget_get_bounds(label_b, &bounds_b));

	g_builds = 0;
	CHECK(forma_font_set_size(font_b, 34.0f));
	CHECK(g_builds == 1);
	CHECK(font_a->size == 18.0f && font_a->platform_size == 18.0f);
	CHECK(font_b->size == 34.0f);

	forma_window_render(window);
	FormaRect bounds_a2 = {0}, bounds_b2 = {0};
	CHECK(forma_widget_get_bounds(label_a, &bounds_a2));
	CHECK(forma_widget_get_bounds(label_b, &bounds_b2));
	CHECK(bounds_b2.height > bounds_b.height);
	CHECK(bounds_a2.height == bounds_a.height);
	CHECK(bounds_a2.width == bounds_a.width);

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. Отложенное применение из event-callback ---------- */

static FormaWindow *g_defer_window;
static FormaFont *g_defer_font;
static int g_cb_calls;
static bool g_cb_result;

static void defer_cb(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_cb_calls++;
	g_cb_result = forma_font_set_size(g_defer_font, 24.0f);
}

static int test_deferred_apply(void) {
	FormaWindow *window = test_window("font resize deferred");
	CHECK(window);
	FormaWidget *root = test_root(window);
	CHECK(root);
	FormaFont *font = forma_window_get_font(window);
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("Отложенный размер"), .size.width = forma_size_auto(), .size.height = forma_size_auto()
	));
	CHECK(label && forma_widget_add(root, label));
	forma_window_render(window);
	FormaRect before = {0};
	CHECK(forma_widget_get_bounds(label, &before));

	CHECK(forma_window_on(window, FORMA_EVENT_WINDOW_FOCUS, defer_cb, NULL));

	g_defer_window = window;
	g_defer_font = font;
	g_cb_calls = 0;
	g_cb_result = false;
	g_builds = 0;
	push_focus(true);
	forma_window_render(window);
	CHECK(g_cb_calls == 1);
	CHECK(g_cb_result == true);       /* отложенное применение: true */
	CHECK(g_builds == 0);             /* bake не выполнялся во время render */
	CHECK(font->size == 24.0f);       /* целевое описание обновлено */
	CHECK(font->platform_size == 18.0f); /* якорь прежнего поколения */
	CHECK(font->description_pending == true);

	/* Следующий кадр: drain применяет отложенное описание. */
	forma_window_render(window);
	CHECK(g_builds == 1);
	CHECK(font->platform_size == 24.0f);
	CHECK(font->description_pending == false);
	forma_window_render(window);
	FormaRect after = {0};
	CHECK(forma_widget_get_bounds(label, &after));
	CHECK(after.height > before.height);

	forma_window_destroy(window);
	g_defer_window = NULL;
	g_defer_font = NULL;
	return 0;
}

/* ---------- 6. Отказ постановки apply-задачи откатывает описание ---------- */

static void *failing_alloc(size_t size) {
	(void)size;
	return NULL;
}

static void defer_fail_cb(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
	g_cb_calls++;
	/* OOM-hook подменяет malloc узла task-очереди: forma_window_post
	 * отказывает, set_size обязан откатить целевое описание. */
	forma_window_task_alloc_hook = failing_alloc;
	g_cb_result = forma_font_set_size(g_defer_font, 30.0f);
	forma_window_task_alloc_hook = NULL;
}

static int test_deferred_post_failure(void) {
	FormaWindow *window = test_window("font resize defer fail");
	CHECK(window);
	CHECK(test_root(window));
	FormaFont *font = forma_window_get_font(window);
	forma_window_render(window);
	CHECK(forma_window_on(window, FORMA_EVENT_WINDOW_FOCUS, defer_fail_cb, NULL));

	g_cb_calls = 0;
	g_cb_result = true;
	push_focus(true);
	forma_window_render(window);
	CHECK(g_cb_calls == 1);
	CHECK(g_cb_result == false);
	CHECK(font->size == 18.0f);
	CHECK(font->platform_size == 18.0f);
	CHECK(font->description_pending == false);

	forma_window_destroy(window);
	return 0;
}

/* ---------- 7. Recycler: перечитывание высот без rebind ---------- */

static double g_row_size;
static unsigned long long g_h_calls;
static unsigned g_bind_calls;

static float row_height(uint64_t index, void *userdata) {
	(void)index; (void)userdata;
	g_h_calls++;
	return (float)g_row_size;
}

static FormaWindow *g_rc_window;
static FormaWidget *make_row(unsigned template_id, void *userdata) {
	(void)template_id; (void)userdata;
	return forma_label_create(g_rc_window, forma_label_config(.text = forma_string("row")));
}

static void bind_row(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item; (void)index; (void)userdata;
	g_bind_calls++;
}

static int test_recycler_recompute(void) {
	FormaWindow *window = test_window("font resize recycler");
	CHECK(window);
	FormaWidget *root = test_root(window);
	CHECK(root);
	FormaFont *font = forma_window_get_font(window);
	g_rc_window = window;

	FormaRecyclerTemplate tmpl;
	memset(&tmpl, 0, sizeof(tmpl));
	tmpl.template_id = 1;
	tmpl.create = make_row;
	tmpl.bind = bind_row;
	FormaWidget *recycler_widget = forma_recycler_create(window, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = row_height
	));
	CHECK(recycler_widget && forma_widget_add(root, recycler_widget));
	CHECK(forma_recycler_add_template(recycler_widget, &tmpl));

	g_row_size = 20.0;
	g_h_calls = 0;
	g_bind_calls = 0;
	CHECK(forma_recycler_set_count(recycler_widget, 100));
	forma_window_render(window);
	FormaRecycler *rc = (FormaRecycler *)recycler_widget;
	CHECK(rc->prefix[100] == 2000.0);
	unsigned long long binds_before = g_bind_calls;

	/* Пользователь пересчитал высоты под новый размер; set_size синхронный,
	 * пересчёт prefix'а происходит в drain следующего кадра. */
	g_row_size = 32.0;
	CHECK(forma_font_set_size(font, 30.0f));
	CHECK(rc->prefix[100] == 2000.0); /* ещё прежняя геометрия */

	g_h_calls = 0;
	forma_window_render(window);
	CHECK(g_h_calls == 100);          /* полный перезапрос height_fn */
	CHECK(rc->prefix[100] == 3200.0);
	CHECK(g_bind_calls == binds_before); /* rebind не выполнялся */

	forma_window_destroy(window);
	g_rc_window = NULL;
	return 0;
}

/* ---------- 8. Отказ bake: файл удалён — транзакционный откат ---------- */

static int test_bake_failure_rollback(void) {
	static const char tmp_path[] = "fonts/_resize_rollback_tmp.otf";
	FILE *src = fopen("fonts/sharetech.otf", "rb");
	CHECK(src);
	FILE *dst = fopen(tmp_path, "wb");
	CHECK(dst);
	char buffer[65536];
	size_t read_bytes;
	while ((read_bytes = fread(buffer, 1, sizeof(buffer), src)) > 0)
		fwrite(buffer, 1, read_bytes, dst);
	fclose(src);
	fclose(dst);

	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("font resize rollback"), .width = 400, .height = 300
	));
	CHECK(window);
	CHECK(test_root(window));
	FormaFont *font = forma_font_load(window, tmp_path, 18.0f);
	CHECK(font);
	FormaPlatformFont *live_handle = font->platform;
	forma_window_render(window);

	/* Файл удалён: bake при set_size отказывает. */
	SDL_RemovePath(tmp_path);

	g_builds = 0;
	CHECK(!forma_font_set_size(font, 24.0f));
	CHECK(g_builds == 1); /* попытка была */
	CHECK(font->size == 18.0f);           /* откат целевого описания */
	CHECK(font->platform_size == 18.0f);
	CHECK(font->description_pending == false);
	/* Прежнее поколение atlas живо: handle принят, кадр рендерится. */
	CHECK(forma_platform_font_set(window->platform, live_handle));
	forma_window_render(window);

	/* Успешное восстановление: font с пропавшим файлом удаляется несмотря
	 * на отказ bake (destroy не удерживает), следующий rebuild проходит. */
	CHECK(forma_font_destroy(font));
	FormaFont *font2 = forma_font_load(window, "fonts/sharetech.otf", 14.0f);
	CHECK(font2);
	CHECK(forma_font_set_size(font2, 16.0f));
	CHECK(font2->size == 16.0f && font2->platform_size == 16.0f);
	forma_window_render(window);

	forma_window_destroy(window);
	SDL_RemovePath(tmp_path);
	return 0;
}

int forma_test_entry_test_font_resize(int argc, char **argv) {
    (void)argc; (void)argv;
	forma_platform_fonts_build_hook = hook_count;

	int rc = test_sync_resize();
	if (rc) { fprintf(stderr, "font_resize FAIL %d (sync_resize)\n", rc); return rc; }
	rc = test_noop_repeat();
	if (rc) { fprintf(stderr, "font_resize FAIL %d (noop_repeat)\n", rc); return 10 + rc; }
	rc = test_invalid_args();
	if (rc) { fprintf(stderr, "font_resize FAIL %d (invalid_args)\n", rc); return 20 + rc; }
	rc = test_multiple_fonts();
	if (rc) { fprintf(stderr, "font_resize FAIL %d (multiple_fonts)\n", rc); return 30 + rc; }
	rc = test_deferred_apply();
	if (rc) { fprintf(stderr, "font_resize FAIL %d (deferred_apply)\n", rc); return 40 + rc; }
	rc = test_deferred_post_failure();
	if (rc) { fprintf(stderr, "font_resize FAIL %d (deferred_post_failure)\n", rc); return 50 + rc; }
	rc = test_recycler_recompute();
	if (rc) { fprintf(stderr, "font_resize FAIL %d (recycler_recompute)\n", rc); return 60 + rc; }
	rc = test_bake_failure_rollback();
	if (rc) { fprintf(stderr, "font_resize FAIL %d (bake_failure_rollback)\n", rc); return 70 + rc; }

	printf("OK font resize: identity preserved, sync/deferred apply, no-op repeat, per-font isolation, recycler recompute, transactional rollback\n");
	return 0;
}
