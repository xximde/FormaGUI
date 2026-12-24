/*
 * R2 (аудит 2026-12-04): молчаливые отказы запрещены (решение Q8). Каждый
 * отказ данного прохода сигнализирован Diagnostic Journal; тест фиксирует
 * факт записи, её параметр (value/cause), kind/category и однократность
 * streak-латчей:
 *
 *  - EVT-24 HIT_REGION_PUBLISH_FAILED (ERROR/CAT_EVENT, cause OOM): latch на
 *    streak неудач публикации hit-регионов, сброс первым успехом. форсится
 *    прямыми white-box вызовами add_hit_region (устоявшийся кадр внутри
 *    ёмкости не аллоцирует).
 *  - CLIP CLIP_RECORD_PUBLISH_FAILED (ERROR/CAT_EVENT, cause OOM): тот же
 *    streak-контракт для резерва арены funnel'а геометрической обрезки
 *    (forma_window_clip_alloc_hook); отказ деградирует контейнер к
 *    согласованному пути без маски.
 *  - WIN-25 EVENT_BATCH_INCOMPLETE (ERROR/CAT_EVENT, cause OOM) + latch;
 *    EVENT_TEXT_DROPPED (SECONDARY, value = число потерянных staging-записей)
 *    вместо прежнего тихого feed-all на неполном пакете. Рост буфера
 *    форсится wheel-событиями (motion-серии схлопываются в одну запись).
 *  - AUD-05 WINDOW_SET_ROOT_REFUSED (ERROR/CAT_TREE, value = cause):
 *    NULL-window, чужой root (спутник FloatWin — второй top-level в
 *    single-root runtime недоступен).
 *  - WIN-21 WINDOW_ROLE_UNSUPPORTED (ERROR): root-only API на спутнике —
 *    deterministic false + запись для всех четырёх входов.
 *  - LAY-24 RECYCLER_JUSTIFY_UNSUPPORTED (ERROR/CAT_UI, value = justify) для
 *    create/set; диапазон видимых записей учитывает spacing (префикс без
 *    spacing терял записи при scroll_to на lists с gap).
 *  - GFX-11 DPI_UPDATE_FAILED (ERROR/CAT_RENDER, value=1): limits проверяется
 *    до перепечки шрифтов — отказ leaves прежнюю пачку нетронутой
 *    (ни одной попытки rebuild под отказом limits).
 *
 * Швы: forma_window_hit_region_alloc_hook, forma_platform_raw_event_alloc_hook,
 * forma_platform_fonts_build_hook / _fail_hook,
 * forma_platform_apply_window_limits_fail_hook (тестовые, production NULL).
 *
 * usage: test_r2_silent_refusals
 * exit: 0 = pass, иначе число упавших проверок
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include <forma/forma_diag.h>
#include <forma/forma_floatwin.h>

#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "rendering/forma_nuklear_clip_bridge_internal.h"
#include "platform/platform.h"

extern void *(*forma_window_hit_region_alloc_hook)(void *ptr, size_t size);
extern void *(*forma_window_clip_alloc_hook)(void *ptr, size_t size);
extern void *(*forma_platform_raw_event_alloc_hook)(void *old_ptr, size_t size);
extern void (*forma_platform_fonts_build_hook)(void);
extern bool (*forma_platform_fonts_build_fail_hook)(void);
extern bool (*forma_platform_apply_window_limits_fail_hook)(void);

#define CHECK(cond, tag) do { if (!(cond)) { \
	printf("r2-silent-refusals: FAIL %s (line %d)\n", tag, __LINE__); failures++; } } while (0)

static int failures;

static void *fail_alloc(void *old_ptr, size_t size) { (void)old_ptr; (void)size; return NULL; }
static void *raw_fail_growth(void *old_ptr, size_t size) {
	if (size > 64 * sizeof(FormaRawEvent)) return NULL;
	return realloc(old_ptr, size);
}
static bool always_fail(void) { return true; }

static int font_build_attempts;
static void count_font_build(void) { font_build_attempts++; }

/* --- diag helpers ------------------------------------------------------- */

static void expect_cursor(uint16_t reason, uint32_t value, const char *tag) {
	FormaDiagError err;
	if (!forma_diag_error_last(&err)) { printf("r2: FAIL %s: no cursor\n", tag); failures++; return; }
	if (err.record.reason != reason) { printf("r2: FAIL %s: reason %u != %u\n", tag, err.record.reason, reason); failures++; }
	if (err.record.kind != FORMA_DIAG_KIND_ERROR) { printf("r2: FAIL %s: kind %u\n", tag, err.record.kind); failures++; }
	if (value != 0xFFFFFFFFu && err.record.value != value) { printf("r2: FAIL %s: value %llu != %u\n", tag, (unsigned long long)err.record.value, value); failures++; }
	forma_diag_error_clear();
}

#define JOURNAL_CAP 8192
static FormaDiagRecord journal[JOURNAL_CAP];

static uint64_t journal_last_seq(void) {
	size_t n = forma_diag_journal_snapshot(journal, JOURNAL_CAP);
	return n ? journal[n - 1].seq : 0;
}

static size_t journal_count_after(uint64_t base_seq, uint16_t reason, uint8_t kind, uint32_t *last_value) {
	size_t n = forma_diag_journal_snapshot(journal, JOURNAL_CAP);
	size_t hits = 0;
	for (size_t i = 0; i < n; i++) {
		if (journal[i].seq <= base_seq) continue;
		if (journal[i].reason != reason) continue;
		if (kind && journal[i].kind != kind) continue;
		hits++;
		if (last_value) *last_value = journal[i].value;
	}
	return hits;
}

/* --- input injection ---------------------------------------------------- */

static void push_motion(float x, float y) {
	SDL_Event e; SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION; e.motion.x = x; e.motion.y = y;
	SDL_PushEvent(&e);
}

/* WIN-25: motion-серия схлопывается в одну запись, рост буфера форсируется
 * не-объединяемыми событиями (wheel). */
static void push_wheel(void) {
	SDL_Event e; SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_WHEEL;
	e.wheel.y = -1.0f; e.wheel.integer_y = -1;
	e.wheel.mouse_x = 60.0f; e.wheel.mouse_y = 60.0f;
	SDL_PushEvent(&e);
}

static void push_text(const char *utf8) {
	/* SDL хранит указатель event.text.text до обработки события: пул живёт
	 * всё время теста. */
	static char pool[16][8];
	static size_t pool_next;
	char *slot = pool[pool_next % 16];
	pool_next++;
	strncpy(slot, utf8, 7);
	slot[7] = '\0';
	SDL_Event e; SDL_zero(e);
	e.type = SDL_EVENT_TEXT_INPUT;
	e.text.text = slot;
	SDL_PushEvent(&e);
}

static void pump(FormaWindow *window, int frames) {
	for (int i = 0; i < frames; i++) {
		forma_window_wait_event(window, 50);
		forma_window_render(window);
	}
}

/* --- recycler template capture ------------------------------------------ */

#define BOUND_MAX 64
static uint64_t bound_indices[BOUND_MAX];
static size_t bound_count;

static FormaWidget *item_create(unsigned template_id, void *userdata) {
	(void)template_id; (void)userdata;
	FormaWindow *window = (FormaWindow *)userdata;
	return forma_box_create(window, forma_box_config(.size.height = forma_size_fill()));
}

static void item_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item; (void)userdata;
	if (bound_count < BOUND_MAX) bound_indices[bound_count++] = index;
}

static float item_height(uint64_t index, void *userdata) { (void)index; (void)userdata; return 30.0f; }

static bool bounds_include(uint64_t v) {
	for (size_t i = 0; i < bound_count; i++) if (bound_indices[i] == v) return true;
	return false;
}

/* --- main --------------------------------------------------------------- */

int forma_test_entry_test_r2_silent_refusals(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);
	uint32_t value = 0;
	uint64_t base = 0;
	size_t hits = 0;
	SDL_setenv_unsafe("FORMA_UI_SCALE", "1.0", 1);
	forma_diag_set_level(FORMA_DIAG_FULL);
	forma_diag_error_clear();

	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI R2 refusals"), .width = 320, .height = 240,
		.min_width = 100, .min_height = 80));
	CHECK(window != NULL, "window create");
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	CHECK(root && forma_window_set_root(window, root), "set root");
	FormaWidget *label = forma_label_create(window, forma_label_config(.text = forma_string("R2")));
	if (label) forma_widget_add(root, label);
	forma_window_show(window);
	pump(window, 2);
	forma_diag_error_clear();

	/* ---- EVT-24: отказ публикации hit-регионов ----
	 * Direct white-box вызовы forma_window_add_hit_region: устоявшийся кадр
	 * публикует регионы в пределах ёмкости без аллокации вовсе, поэтому
	 * отказ роста форсируется заполнением ёмкости и следующим добавлением. */
	FormaObjectId root_id = root ? forma_object_id(&root->object) : 0;
	CHECK(root_id != 0, "EVT-24 root id");
	window->hit_region_count = 0;
	while (window->hit_region_count < window->hit_region_capacity) {
		if (!forma_window_add_hit_region(window, 0.0f, 0.0f, 1.0f, 1.0f, false, root_id)) {
			printf("r2: FAIL EVT-24 fill within capacity\n"); failures++; break;
		}
	}
	CHECK(window->hit_region_capacity >= 16, "EVT-24 capacity seeded");
	forma_window_hit_region_alloc_hook = fail_alloc;
	base = journal_last_seq();
	CHECK(!forma_window_add_hit_region(window, 0.0f, 0.0f, 1.0f, 1.0f, false, root_id), "EVT-24 growth refused");
	CHECK(!forma_window_add_hit_region(window, 0.0f, 0.0f, 1.0f, 1.0f, false, root_id), "EVT-24 second refusal");
	CHECK(!forma_window_add_hit_region(window, 0.0f, 0.0f, 1.0f, 1.0f, false, root_id), "EVT-24 third refusal");
	hits = journal_count_after(base, FORMA_DIAG_REASON_HIT_REGION_PUBLISH_FAILED, FORMA_DIAG_KIND_ERROR, &value);
	CHECK(hits == 1, "EVT-24 latch: one record per streak");
	CHECK(value == FORMA_DIAG_CAUSE_OOM, "EVT-24 cause OOM");
	/* Успех снимает latch: следующая streak сигнализирована заново. */
	forma_window_hit_region_alloc_hook = NULL;
	CHECK(forma_window_add_hit_region(window, 0.0f, 0.0f, 1.0f, 1.0f, false, root_id), "EVT-24 growth recovers");
	forma_window_hit_region_alloc_hook = fail_alloc;
	base = journal_last_seq();
	window->hit_region_count = 0;
	while (window->hit_region_count < window->hit_region_capacity) {
		if (!forma_window_add_hit_region(window, 0.0f, 0.0f, 1.0f, 1.0f, false, root_id)) break;
	}
	CHECK(!forma_window_add_hit_region(window, 0.0f, 0.0f, 1.0f, 1.0f, false, root_id), "EVT-24 refused again");
	hits = journal_count_after(base, FORMA_DIAG_REASON_HIT_REGION_PUBLISH_FAILED, FORMA_DIAG_KIND_ERROR, NULL);
	CHECK(hits == 1, "EVT-24 relatch after success");
	forma_window_hit_region_alloc_hook = NULL;
	window->hit_region_count = 0;
	pump(window, 1); /* кадр пересобирает регионы штатно */
	forma_diag_error_clear();

	/* ---- CLIP: OOM резерва арены funnel'а + latch ----
	 * Direct white-box вызовы forma_nuklear_clip_reserve (вьюха над ареной
	 * окна, форма funnel'а групп). Отказ резерва деградирует контейнер к
	 * согласованному пути без маски (рендер и оба hit-test'а) и сигнализирован
	 * одной записью на streak; успех снимает latch. Первая резерва кадра
	 * лениво ставит неадресуемую заглушку слота 0, поэтому счёт включает её. */
	{
		FormaWidget *clip_root = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.background = forma_color_rgbaf(0.9f, 0.9f, 0.9f, 1.0f),
			.rounding = forma_rounding(10.0f),
			.clip = forma_bool(true)));
		CHECK(clip_root != NULL, "CLIP root create");
		FormaWidget *clip_a = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fixed(20.0f), .size.height = forma_size_fixed(20.0f),
			.rounding = forma_rounding(4.0f),
			.clip = forma_bool(true)));
		FormaWidget *clip_b = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fixed(20.0f), .size.height = forma_size_fixed(20.0f),
			.rounding = forma_rounding(4.0f),
			.clip = forma_bool(true)));
		CHECK(clip_a != NULL && clip_b != NULL, "CLIP children create");
		CHECK(forma_widget_add(root, clip_root), "CLIP add");
		CHECK(forma_widget_add(clip_root, clip_a), "CLIP add a");
		CHECK(forma_widget_add(clip_root, clip_b), "CLIP add b");
		pump(window, 1);
		CHECK(window->clip_record_count == 4, "CLIP slots: dummy + 3 chains");

		FormaClipFunnelView clip_view = FORMA_CLIP_FUNNEL_VIEW(window);
		unsigned int clip_slot = 0;
		while (*clip_view.count < window->clip_record_capacity) {
			CHECK(forma_nuklear_clip_reserve(&clip_view, &clip_slot), "CLIP fill within capacity");
		}
		forma_window_clip_alloc_hook = fail_alloc;
		base = journal_last_seq();
		CHECK(!forma_nuklear_clip_reserve(&clip_view, &clip_slot), "CLIP growth refused");
		CHECK(!forma_nuklear_clip_reserve(&clip_view, &clip_slot), "CLIP second refusal");
		hits = journal_count_after(base, FORMA_DIAG_REASON_CLIP_RECORD_PUBLISH_FAILED, FORMA_DIAG_KIND_ERROR, &value);
		CHECK(hits == 1, "CLIP funnel OOM latch: one record per streak");
		CHECK(value == FORMA_DIAG_CAUSE_OOM, "CLIP cause OOM");
		/* Успех снимает latch: следующая streak сигнализирована заново. */
		forma_window_clip_alloc_hook = NULL;
		CHECK(forma_nuklear_clip_reserve(&clip_view, &clip_slot), "CLIP growth recovers");
		forma_window_clip_alloc_hook = fail_alloc;
		window->clip_record_capacity = *clip_view.count;
		base = journal_last_seq();
		CHECK(!forma_nuklear_clip_reserve(&clip_view, &clip_slot), "CLIP refused again");
		hits = journal_count_after(base, FORMA_DIAG_REASON_CLIP_RECORD_PUBLISH_FAILED, FORMA_DIAG_KIND_ERROR, NULL);
		CHECK(hits == 1, "CLIP relatch after success");
		forma_window_clip_alloc_hook = NULL;
		pump(window, 1); /* кадр пересобирает арену штатно */
		CHECK(window->clip_record_count == 4, "CLIP slots recovered");
	}
	forma_diag_error_clear();

	/* ---- WIN-25: неполный пакет + потеря staged-текста ---- */
	forma_platform_raw_event_alloc_hook = raw_fail_growth;
	base = journal_last_seq();
	for (int i = 0; i < 70; i++) push_wheel();
	pump(window, 1);
	hits = journal_count_after(base, FORMA_DIAG_REASON_EVENT_BATCH_INCOMPLETE, FORMA_DIAG_KIND_ERROR, &value);
	CHECK(hits >= 1, "WIN-25 batch record");
	CHECK(value == FORMA_DIAG_CAUSE_OOM, "WIN-25 cause OOM");
	base = journal_last_seq(); /* тот же streak: новых записей нет */
	for (int i = 0; i < 70; i++) push_wheel();
	pump(window, 1);
	hits = journal_count_after(base, FORMA_DIAG_REASON_EVENT_BATCH_INCOMPLETE, FORMA_DIAG_KIND_ERROR, NULL);
	CHECK(hits == 0, "WIN-25 latch across frames");
	/* text под тем же OOM-стаком: SECONDARY с числом потерянных записей */
	base = journal_last_seq();
	push_text("a"); push_text("b"); push_text("c");
	for (int i = 0; i < 70; i++) push_wheel();
	pump(window, 1);
	value = 0;
	hits = journal_count_after(base, FORMA_DIAG_REASON_EVENT_TEXT_DROPPED, FORMA_DIAG_KIND_SECONDARY, &value);
	CHECK(hits >= 1, "WIN-25 text dropped record");
	CHECK(value >= 3, "WIN-25 text dropped count");
	/* полный пакет сбрасывает latch, следующий OOM-streak сигнализирован заново */
	forma_platform_raw_event_alloc_hook = NULL;
	push_wheel();
	pump(window, 1);
	base = journal_last_seq();
	forma_platform_raw_event_alloc_hook = raw_fail_growth;
	for (int i = 0; i < 70; i++) push_wheel();
	pump(window, 1);
	hits = journal_count_after(base, FORMA_DIAG_REASON_EVENT_BATCH_INCOMPLETE, FORMA_DIAG_KIND_ERROR, NULL);
	CHECK(hits >= 1, "WIN-25 relatch after complete batch");
	forma_platform_raw_event_alloc_hook = NULL;
	push_wheel();
	pump(window, 1);
	forma_diag_error_clear();

	/* ---- AUD-05: отказы set_root ---- */
	CHECK(!forma_window_set_root(NULL, NULL), "AUD-05 NULL window returns false");
	expect_cursor(FORMA_DIAG_REASON_WINDOW_SET_ROOT_REFUSED, FORMA_DIAG_CAUSE_INVALID_ARGS, "AUD-05 null window");

	/* Второй top-level недоступен (single-root runtime) — чужой root берём
	 * из спутника FloatWin. */
	FormaWindow *sat = forma_floatwin_create(window, forma_floatwin_config(.window = {.width = 120, .height = 60}));
	CHECK(sat != NULL, "floatwin create");
	FormaWidget *sat_box = sat ? forma_box_create(sat, forma_box_config(.size.width = forma_size_fill(), .size.height = forma_size_fill())) : NULL;
	CHECK(sat_box && forma_window_set_root(sat, sat_box), "sat root");
	CHECK(!forma_window_set_root(window, sat_box), "AUD-05 foreign root refused");
	expect_cursor(FORMA_DIAG_REASON_WINDOW_SET_ROOT_REFUSED, FORMA_DIAG_CAUSE_PARENT_INVALID, "AUD-05 foreign root cause");

	/* ---- WIN-21: root-only API на спутнике ---- */
	if (sat) {
		CHECK(!forma_window_set_progress_state(sat, FORMA_PROGRESS_NORMAL), "WIN-21 progress state");
		expect_cursor(FORMA_DIAG_REASON_WINDOW_ROLE_UNSUPPORTED, 0, "WIN-21 progress state record");
		CHECK(!forma_window_set_progress_value(sat, 0.5f), "WIN-21 progress value");
		expect_cursor(FORMA_DIAG_REASON_WINDOW_ROLE_UNSUPPORTED, 0, "WIN-21 progress value record");
		CHECK(!forma_window_set_icon(sat, "fonts/sharetech.otf"), "WIN-21 icon");
		expect_cursor(FORMA_DIAG_REASON_WINDOW_ROLE_UNSUPPORTED, 0, "WIN-21 icon record");
		CHECK(!forma_window_flash(sat, FORMA_FLASH_BRIEFLY), "WIN-21 flash");
		expect_cursor(FORMA_DIAG_REASON_WINDOW_ROLE_UNSUPPORTED, 0, "WIN-21 flash record");
		forma_window_destroy(sat);
	}
	forma_diag_error_clear();

	/* ---- LAY-24: justify отклоняется; range учитывает spacing ---- */
	base = journal_last_seq();
	FormaWidget *bad = forma_recycler_create(window, forma_recycler_config(
		.size.height = forma_size_fixed(150),
		.justify = FORMA_JUSTIFY_CENTER));
	CHECK(bad == NULL, "LAY-24 create rejects justify");
	hits = journal_count_after(base, FORMA_DIAG_REASON_RECYCLER_JUSTIFY_UNSUPPORTED, FORMA_DIAG_KIND_ERROR, &value);
	CHECK(hits == 1, "LAY-24 create record");
	CHECK(value == FORMA_JUSTIFY_CENTER, "LAY-24 create value");

	FormaWidget *list = forma_recycler_create(window, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(150),
		.spacing = forma_spacing(10.0f),
		.default_item_height = forma_metric(30.0f),
		.height_fn = item_height,
		.max_instances = forma_count(16)));
	CHECK(list != NULL, "LAY-24 list create");
	if (list) {
		FormaRecyclerTemplate tpl = {0};
		tpl.template_id = 1;
		tpl.create = item_create;
		tpl.bind = item_bind;
		tpl.userdata = window;
		CHECK(forma_recycler_add_template(list, &tpl), "LAY-24 add template");
		CHECK(forma_widget_add(root, list), "LAY-24 add list");
		CHECK(forma_recycler_set_count(list, 100), "LAY-24 set count");
		pump(window, 2);
		bound_count = 0;
		CHECK(forma_recycler_scroll_to(list, 40), "LAY-24 scroll_to");
		pump(window, 2);
		/* top(40) = 40*(30+10) = 1600; viewport 150 => диапазон [40, ~44).
		 * Прежняя префиксная бисекция без spacing давала [53, ~58). */
		CHECK(bound_count > 0 && bounds_include(40), "LAY-24 spacing in visible range");
		CHECK(!bounds_include(53), "LAY-24 stale prefix range gone");
		base = journal_last_seq();
		CHECK(!forma_recycler_set(list, forma_recycler_config(.justify = FORMA_JUSTIFY_END)), "LAY-24 set rejects justify");
		hits = journal_count_after(base, FORMA_DIAG_REASON_RECYCLER_JUSTIFY_UNSUPPORTED, FORMA_DIAG_KIND_ERROR, &value);
		CHECK(hits == 1 && value == FORMA_JUSTIFY_END, "LAY-24 set record");
	}

	/* ---- GFX-11: limits до перепечки, отказ атомарен ---- */
	forma_platform_fonts_build_hook = count_font_build;
	forma_platform_apply_window_limits_fail_hook = always_fail;
	font_build_attempts = 0;
	base = journal_last_seq();
	SDL_setenv_unsafe("FORMA_UI_SCALE", "1.5", 1);
	pump(window, 2);
	CHECK(font_build_attempts == 0, "GFX-11 no font rebuild under limits refusal");
	hits = journal_count_after(base, FORMA_DIAG_REASON_DPI_UPDATE_FAILED, FORMA_DIAG_KIND_ERROR, &value);
	CHECK(hits >= 1, "GFX-11 limits refusal journalled");
	CHECK(value == 1, "GFX-11 value=1 limits");
	forma_platform_apply_window_limits_fail_hook = NULL;
	forma_platform_fonts_build_fail_hook = always_fail;
	base = journal_last_seq();
	font_build_attempts = 0;
	SDL_setenv_unsafe("FORMA_UI_SCALE", "2.0", 1);
	pump(window, 2);
	CHECK(font_build_attempts == 1, "GFX-11 single rebuild attempt under font failure");
	hits = journal_count_after(base, FORMA_DIAG_REASON_DPI_UPDATE_FAILED, FORMA_DIAG_KIND_ERROR, NULL);
	CHECK(hits == 0, "GFX-11 rollback success leaves no failed record");
	forma_platform_fonts_build_fail_hook = NULL;
	forma_platform_fonts_build_hook = NULL;
	SDL_setenv_unsafe("FORMA_UI_SCALE", "1.0", 1);
	pump(window, 2);

	forma_window_destroy(window);
	forma_diag_set_level(FORMA_DIAG_ERRORS);

	if (failures) {
		printf("r2-silent-refusals: FAIL %d checks\n", failures);
		return failures;
	}
	printf("r2-silent-refusals: PASS\n");
	return 0;
}
