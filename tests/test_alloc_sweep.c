#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/object/forma_object_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * B02: переносимое покрытие отказов аллокатора на уровне всей библиотеки.
 *
 * Исполняемый файл линкуется с -Wl,--wrap=malloc/calloc/realloc/free, поэтому
 * все аллокации forma_test_instrumented (статическая линковка исходников
 * библиотеки) и статической SDL проходят через обёртки ниже. Это переносимая
 * механика GNU ld/lld (MinGW, Linux) — в отличие от Windows-only guard-page
 * раннеров oom_hardening она не зависит от VEH.
 *
 * Протокол сценария: окно с шрифтом живёт весь сценарий (churn от пересоздания
 * окон и повторной загрузки шрифта исключён — именно он давал ложные «утечки»
 * из внутренних кэшей SDL). Тёплый прогон без отказов фиксирует число аллокаций
 * региона M; затем для каждого N из 1..M повтор с отказом N-й аллокации
 * региона. Критерии каждой итерации: тело сценария отработало чисто (успех или
 * корректный отказ), восстановление при включённой памяти возвращает полную
 * функциональность, live-счётчик после полного цикла «тело -> teardown ->
 * восстановление» вернулся к значению до итерации. Одноразовый рост ленивых
 * кэшей допускается один раз: повтор той же итерации обязан быть стабильным,
 * иначе это утечка, и она атрибутируется по aseq — монотонному номеру аллокации.
 * Регион начинается после создания окна и загрузки шрифта: отказ внутри
 * SDL-создания окна и stb-выпечки атласа покрывается раннерами oom_hardening,
 * здесь тестируется путь библиотеки.
 *
 * Отказ realloc существующего блока не моделируется: настоящая реализация уже
 * перенесла бы блок, и «отказ» после переноса означал бы UAF в самом тесте.
 * Растущий realloc считается шагом последовательности, но отказ на нём не
 * вводится — итерация проходит чисто (дублирующее покрытие).
 */

/* ---------- обёртки аллокатора ---------- */

void *__real_malloc(size_t size);
void *__real_calloc(size_t nmemb, size_t size);
void *__real_realloc(void *ptr, size_t size);
void __real_free(void *ptr);

static size_t g_seq;        /* все аллокации процесса через обёртки */
static size_t g_region_at;  /* g_seq на входе в регион отказа */
static size_t g_fail_at;    /* 0 = без отказов; иначе N-я аллокация региона */
static size_t g_live;       /* живые блоки */
static bool g_counting;     /* регион активен */
static size_t g_alloc_id;   /* монотонный идентификатор успешных аллокаций */

/*
 * Реестр живых блоков для атрибуции утечек: каждый блок помечен монотонным
 * aseq в момент отслеживания; после итерации утечками считаются блоки с
 * aseq >= маркера начала итерации. Переиспользование адресов при этом не
 * мешает — утёкший блок либо ещё жив в таблице под своим aseq, либо его нет.
 * Размер 2^16 покрывает живые блоки процесса с запасом; удаление —
 * tombstone-пробинг.
 */
typedef struct {
	void *ptr;
	size_t size;
	size_t aseq;
	void *site;
} LiveSlot;

#define LIVE_TBL_SIZE (1u << 16)
/* Линейный пробинг с удалением: пусто = NULL, могила = TOMB. Поиск проходит
 * сквозь могилы, вставка их переиспользует. */
#define LIVE_TOMB ((void *)(uintptr_t)1)
static LiveSlot g_live_tbl[LIVE_TBL_SIZE];

static void live_track(void *ptr, size_t size, void *site) {
	if (!ptr) return;
	size_t mask = LIVE_TBL_SIZE - 1;
	size_t i = ((size_t)(uintptr_t)ptr >> 4) & mask;
	for (;;) {
		if (!g_live_tbl[i].ptr || g_live_tbl[i].ptr == LIVE_TOMB) {
			g_live_tbl[i].ptr = ptr;
			g_live_tbl[i].size = size;
			g_live_tbl[i].aseq = g_alloc_id++;
			g_live_tbl[i].site = site;
			return;
		}
		i = (i + 1) & mask;
	}
}

static void live_untrack(void *ptr) {
	if (!ptr) return;
	size_t mask = LIVE_TBL_SIZE - 1;
	size_t i = ((size_t)(uintptr_t)ptr >> 4) & mask;
	for (;;) {
		if (!g_live_tbl[i].ptr) return;
		if (g_live_tbl[i].ptr == ptr) {
			g_live_tbl[i].ptr = LIVE_TOMB;
			return;
		}
		i = (i + 1) & mask;
	}
}

static void live_track_update_size(void *ptr, size_t size) {
	if (!ptr) return;
	size_t mask = LIVE_TBL_SIZE - 1;
	size_t i = ((size_t)(uintptr_t)ptr >> 4) & mask;
	for (;;) {
		if (!g_live_tbl[i].ptr) return;
		if (g_live_tbl[i].ptr == ptr) {
			g_live_tbl[i].size = size;
			return;
		}
		i = (i + 1) & mask;
	}
}

/* Живые блоки, отслеженные не раньше min_seq, — кандидаты в утечки текущей
 * итерации. Блоки, пережившие переаллокацию, получают свежий aseq и тоже
 * попадают в отчёт. */
static void live_report(size_t min_seq) {
	size_t leaks = 0;
	for (size_t i = 0; i < LIVE_TBL_SIZE; i++) {
		const LiveSlot *s = &g_live_tbl[i];
		if (!s->ptr || s->ptr == LIVE_TOMB) continue;
		if (s->aseq < min_seq) continue;
		fprintf(stderr, "[LEAK] size=%zu aseq=%zu site=%p (addr2line -f -C -i -e <exe> %p)\n",
		        s->size, s->aseq, s->site, s->site);
		leaks++;
	}
	fprintf(stderr, "[LEAK] всего: %zu при aseq >= %zu\n", leaks, min_seq);
}

static size_t region_index(void) { return g_seq - g_region_at; }

static void region_begin(void) {
	g_region_at = g_seq;
	g_counting = true;
}

static void region_end(void) {
	g_counting = false;
	g_fail_at = 0;
}

void *__wrap_malloc(size_t size) {
	void *p = __real_malloc(size);
	g_seq++;
	if (p) {
		g_live++;
		live_track(p, size, __builtin_return_address(0));
	}
	if (g_counting && g_fail_at && region_index() == g_fail_at) {
		__real_free(p);
		g_live--;
		live_untrack(p);
		return NULL;
	}
	return p;
}

void *__wrap_calloc(size_t nmemb, size_t size) {
	void *p = __real_calloc(nmemb, size);
	g_seq++;
	if (p) {
		g_live++;
		live_track(p, nmemb * size, __builtin_return_address(0));
	}
	if (g_counting && g_fail_at && region_index() == g_fail_at) {
		__real_free(p);
		g_live--;
		live_untrack(p);
		return NULL;
	}
	return p;
}

void *__wrap_realloc(void *ptr, size_t size) {
	void *p = __real_realloc(ptr, size);
	g_seq++;
	if (p && !ptr) {
		g_live++;
		live_track(p, size, __builtin_return_address(0));
	} else if (p && ptr && p != ptr) {
		live_untrack(ptr);
		live_track(p, size, __builtin_return_address(0));
	} else if (p && ptr) {
		live_track_update_size(ptr, size);
	}
	if (g_counting && g_fail_at && region_index() == g_fail_at) {
		if (p && !ptr) { /* новый блок: отказ моделируем честно */
			__real_free(p);
			g_live--;
			live_untrack(p);
			return NULL;
		}
		/* существующий блок: отказ не моделируем (см. шапку) */
	}
	return p;
}

void __wrap_free(void *ptr) {
	if (ptr) {
		g_live--;
		live_untrack(ptr);
	}
	__real_free(ptr);
}

/* ---------- общая часть сценариев ---------- */

#define WINDOW_W 800.0f
#define WINDOW_H 600.0f
#define RECYCLER_ROWS 8u
#define RECYCLER_TARGET 20u
#define UI_LABELS 30u

static long g_enter_events;
static FormaWindow *g_sweep_window;
static FormaWidget *g_recycler;

static void enter_event_cb(FormaEvent *event, void *userdata) {
	(void)event;
	(*(long *)userdata)++;
}

static FormaWindow *sweep_window(const char *title) {
	return forma_window_create(forma_window_config(
		.title = title, .width = (int)WINDOW_W, .height = (int)WINDOW_H
	));
}

/* Шрифт вне региона: отказы stb-выпечки и атласа — не цель этого теста. */
static void prepare_font(FormaWindow *window) {
	g_sweep_window = window;
	if (!window) return;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (font) forma_window_set_font(window, font);
}

static void sweep_reset_root(FormaWindow *window) {
	(void)forma_window_set_root(window, NULL);
}

static const FormaBoxConfig *sweep_box_cfg(void) {
	static FormaBoxConfig cfg;
	static bool init;
	if (!init) {
		cfg = *forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f));
		init = true;
	}
	return &cfg;
}

static const FormaLabelConfig *sweep_label_cfg(void) {
	static FormaLabelConfig cfg;
	static bool init;
	if (!init) {
		cfg = *forma_label_config(
			.text = "sweep label", .height = forma_size_fixed(20.0f));
		init = true;
	}
	return &cfg;
}

/* ---------- census-хелперы (зеркало test_recycler.c) ---------- */

static FormaWidget *recycler_viewport(FormaWindow *window, FormaWidget *recycler) {
	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&recycler->object));
	if (node == FORMA_NODE_INVALID) return NULL;
	for (FormaNodeIndex child = forma_tree_first_child(tree, node); child != FORMA_NODE_INVALID; child = forma_tree_next_sibling(tree, child)) {
		FormaWidget *widget = forma_tree_widget(tree, child);
		if (widget && forma_float_scroll(widget)) return widget;
	}
	return NULL;
}

static int recycler_attached(FormaWindow *window, FormaWidget *recycler) {
	FormaWidget *viewport = recycler_viewport(window, recycler);
	if (!viewport) return -1;
	FormaTree *tree = &window->tree;
	FormaNodeIndex viewport_node = forma_tree_find(tree, forma_object_id(&viewport->object));
	if (viewport_node == FORMA_NODE_INVALID) return -1;
	int attached = 0;
	for (FormaNodeIndex child = forma_tree_first_child(tree, viewport_node); child != FORMA_NODE_INVALID; child = forma_tree_next_sibling(tree, child)) {
		FormaWidget *widget = forma_tree_widget(tree, child);
		if (!widget) continue;
		if (widget->layout.width.mode == FORMA_SIZE_FIXED && widget->layout.width.value == 0.0f) continue;
		if (!forma_tree_is_detached(tree, child)) attached++;
	}
	return attached;
}

static int tree_child_count(FormaWindow *window, FormaWidget *widget) {
	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&widget->object));
	if (node == FORMA_NODE_INVALID) return -1;
	int count = 0;
	for (FormaNodeIndex child = forma_tree_first_child(tree, node); child != FORMA_NODE_INVALID; child = forma_tree_next_sibling(tree, child))
		count++;
	return count;
}

/* ---------- сценарий A: конструкция виджетов + первый кадр ---------- */

static int sweep_body_construction(FormaWindow *window) {
	if (!window) return 1;
	FormaWidget *root = forma_box_create(window, sweep_box_cfg());
	if (!root) return 0; /* отказ на корне — чисто */
	if (!forma_window_set_root(window, root)) {
		(void)forma_widget_destroy(root);
		return 0;
	}
	FormaWidget *label = forma_label_create(window, sweep_label_cfg());
	if (label) {
		if (!forma_widget_add(root, label)) {
			(void)forma_widget_destroy(label);
		} else {
			(void)forma_widget_set_name(label, "sweep_name");
			(void)forma_widget_on(label, FORMA_EVENT_MOUSE_ENTER, enter_event_cb, &g_enter_events);
			(void)forma_label_set(label, forma_label_config(.text = "renamed"));
		}
	}
	forma_window_render(window);
	return 0;
}

/* Полная пересборка при включённой памяти: корень, label, кадр — и снова
 * чистое окно (self-cleaning, состояние S0). */
static int sweep_recover_construction(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, sweep_box_cfg());
	if (!root) return 1;
	if (!forma_window_set_root(window, root)) {
		(void)forma_widget_destroy(root);
		return 2;
	}
	FormaWidget *probe = forma_label_create(window, sweep_label_cfg());
	if (!probe) return 3;
	if (!forma_widget_add(root, probe)) {
		(void)forma_widget_destroy(probe);
		return 4;
	}
	if (tree_child_count(window, root) != 1) return 5;
	forma_window_render(window);
	sweep_reset_root(window);
	return 0;
}

/* ---------- сценарий B: Recycler sync под отказом ---------- */

/* bind/unbind без аллокаций: обновления текста сдвинули бы нумерацию
 * аллокаций региона и сделали бы N недетерминированным. */
static FormaWidget *sweep_recycler_create(unsigned template_id, void *userdata) {
	(void)template_id;
	(void)userdata;
	return forma_box_create(g_sweep_window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fixed(24.0f),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
}

static void sweep_recycler_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item;
	(void)index;
	(void)userdata;
}

static void sweep_recycler_unbind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item;
	(void)index;
	(void)userdata;
}

static FormaRecyclerTemplate sweep_recycler_template(void) {
	FormaRecyclerTemplate t = {0};
	t.template_id = 1;
	t.create = sweep_recycler_create;
	t.bind = sweep_recycler_bind;
	t.unbind = sweep_recycler_unbind;
	return t;
}

/* Сцена S0: root -> recycler с шаблоном и RECYCLER_ROWS записями. */
static int sweep_recycler_scene(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, sweep_box_cfg());
	if (!root) return 1;
	if (!forma_window_set_root(window, root)) {
		(void)forma_widget_destroy(root);
		return 2;
	}
	g_recycler = forma_recycler_create(window, &(FormaRecyclerConfig){
		.width = forma_size_fill(), .height = forma_size_fill()
	});
	if (!g_recycler) return 3;
	if (!forma_widget_add(root, g_recycler)) {
		(void)forma_widget_destroy(g_recycler);
		g_recycler = NULL;
		return 4;
	}
	FormaRecyclerTemplate t = sweep_recycler_template();
	if (!forma_recycler_add_template(g_recycler, &t)) return 5;
	if (!forma_recycler_set_count(g_recycler, RECYCLER_ROWS)) return 6;
	forma_window_render(window);
	if (recycler_attached(window, g_recycler) != (int)RECYCLER_ROWS) return 7;
	return 0;
}

static int sweep_baseline_recycler(FormaWindow *window) {
	return sweep_recycler_scene(window);
}

static void sweep_cleanup_recycler(FormaWindow *window) {
	(void)forma_window_set_root(window, NULL);
	g_recycler = NULL;
}

/* Тело: рост count с RECYCLER_ROWS до RECYCLER_TARGET — 12 новых экземпляров
 * материализуются в sync-фазе render уже под отказом. */
static int sweep_body_recycler(FormaWindow *window) {
	(void)window;
	if (!g_recycler) return 1;
	(void)forma_recycler_set_count(g_recycler, RECYCLER_TARGET);
	forma_window_render(window);
	return 0;
}

/* Полная пересборка сцены при включённой памяти: реклаймер обязан показать
 * все RECYCLER_ROWS записей независимо от того, что осталось после отказа. */
static int sweep_recover_recycler(FormaWindow *window) {
	return sweep_recycler_scene(window);
}

/* ---------- сценарий C: forma_ui_build под отказом ---------- */

static const FormaUINode *sweep_ui_root(void) {
	static FormaUILabelNode label_cfg;
	static FormaUIBoxNode box_cfg;
	static FormaUINode labels[UI_LABELS];
	static const FormaUINode *label_items[UI_LABELS];
	static FormaUIChildren label_children;
	static FormaUINode root;
	static bool init;
	if (!init) {
		label_cfg = (FormaUILabelNode){
			.text = "ui row", .height = forma_size_fixed(20.0f)};
		box_cfg = (FormaUIBoxNode){
			.width = forma_size_fill(), .height = forma_size_fill(),
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)};
		for (size_t i = 0; i < UI_LABELS; i++) {
			labels[i].kind = FORMA_UI_LABEL;
			labels[i].label = &label_cfg;
			label_items[i] = &labels[i];
		}
		label_children.items = label_items;
		label_children.count = UI_LABELS;
		root.kind = FORMA_UI_BOX;
		root.box = &box_cfg;
		box_cfg.children = &label_children;
		init = true;
	}
	return &root;
}

static int sweep_body_ui_build(FormaWindow *window) {
	FormaUIResult result = forma_ui_build(window, sweep_ui_root());
	if (forma_ui_ok(result)) {
		if (tree_child_count(window, result.root) != (int)UI_LABELS) return 1;
	} else if (result.root) {
		return 2; /* контракт отказа: root == NULL, окно без корня */
	}
	return 0;
}

static int sweep_recover_ui_build(FormaWindow *window) {
	FormaUIResult result = forma_ui_build(window, sweep_ui_root());
	if (!forma_ui_ok(result) || !result.root) return 1;
	if (tree_child_count(window, result.root) != (int)UI_LABELS) return 2;
	forma_window_render(window);
	sweep_reset_root(window);
	return 0;
}

/* ---------- драйвер свипа ---------- */

typedef struct {
	const char *name;
	void (*prepare)(FormaWindow *window);
	int (*baseline)(FormaWindow *window);  /* состояние S0 перед каждой итерацией */
	int (*body)(FormaWindow *window);      /* регион отказа */
	void (*cleanup)(FormaWindow *window);  /* teardown -> S0 */
	int (*recover)(FormaWindow *window);   /* проверка полного восстановления; -> S0 */
} SweepScenario;

/* Один проход итерации N: тело под отказом -> teardown -> восстановление.
 * Возврат 0 = live стабилен; 7 = live сдвинулся (кандидат на повтор);
 * прочие коды = нарушение контракта. */
static int sweep_cycle(const SweepScenario *sc, FormaWindow *window, size_t n, int stage, size_t *out_pre_seq) {
	size_t pre_live = g_live;
	size_t pre_seq = g_alloc_id;
	*out_pre_seq = pre_seq;
	region_begin();
	g_fail_at = n;
	int rc = sc->body(window);
	region_end();
	if (rc) {
		fprintf(stderr, "sweep %s: тело сценария нечисто при N=%zu (код %d, проход %d)\n",
		        sc->name, n, rc, stage);
		return 5;
	}
	if (sc->cleanup) sc->cleanup(window);
	if (sc->recover && sc->recover(window)) {
		fprintf(stderr, "sweep %s: восстановление не удалось при N=%zu (проход %d)\n",
		        sc->name, n, stage);
		return 6;
	}
	return g_live == pre_live ? 0 : 7;
}

static int sweep_run(const SweepScenario *sc, size_t *out_total) {
	FormaWindow *window = sweep_window(sc->name);
	if (!window) return 1;
	if (sc->prepare) sc->prepare(window);
	if (sc->baseline && sc->baseline(window)) { forma_window_destroy(window); return 2; }

	/* Прогрев: без отказов. Фиксирует M — число аллокаций тела сценария. */
	region_begin();
	int rc = sc->body(window);
	if (rc) { forma_window_destroy(window); return 3; }
	size_t total = region_index();
	region_end();
	if (sc->cleanup) sc->cleanup(window);
	if (sc->recover && sc->recover(window)) { forma_window_destroy(window); return 4; }
	if (g_seq == 0) { forma_window_destroy(window); return 77; }

	for (size_t n = 1; n <= total; n++) {
		size_t pre_seq = 0;
		int rc2 = sweep_cycle(sc, window, n, 1, &pre_seq);
		if (rc2 == 7) {
			/* Повтор той же итерации: одноразовый рост ленивых кэшей допустим,
			 * второй повтор обязан вернуть live на место. */
			rc2 = sweep_cycle(sc, window, n, 2, &pre_seq);
		}
		if (rc2 == 7) {
			fprintf(stderr, "sweep %s: утечка на пути отказа при N=%zu\n", sc->name, n);
			live_report(pre_seq);
			forma_window_destroy(window);
			return 9;
		}
		if (rc2) { forma_window_destroy(window); return rc2; }
	}

	forma_window_destroy(window);
	*out_total = total;
	return 0;
}

int main(void) {
	printf("test_alloc_sweep: portable --wrap allocator-failure sweep\n");

	size_t total = 0;
	int rc;
	const SweepScenario scenarios[] = {
		{"sweep construction", prepare_font, NULL, sweep_body_construction, sweep_reset_root, sweep_recover_construction},
		{"sweep recycler", prepare_font, sweep_baseline_recycler, sweep_body_recycler, sweep_cleanup_recycler, sweep_recover_recycler},
		{"sweep ui_build", prepare_font, NULL, sweep_body_ui_build, sweep_reset_root, sweep_recover_ui_build},
	};

	for (size_t i = 0; i < sizeof(scenarios) / sizeof(scenarios[0]); i++) {
		rc = sweep_run(&scenarios[i], &total);
		if (rc == 77) {
			printf("SKIP %s: --wrap перехват не активен\n", scenarios[i].name);
			return 77;
		}
		if (rc) {
			fprintf(stderr, "%s: FAIL [%d]\n", scenarios[i].name, rc);
			return (int)(i * 10 + rc);
		}
		printf("OK %s: %zu аллокаций пройдено отказом по одной, live стабилен\n",
		       scenarios[i].name, total);
	}

	printf("test_alloc_sweep: OK\n");
	return 0;
}
