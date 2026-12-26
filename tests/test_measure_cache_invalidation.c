/* OPT-02: mutator-driven invalidation кэша measure.
 *
 * Контракт:
 *   1. Кэш measure переживает enter-колбэки прохода: рендер глубокого
 *      AUTO-дерева даёт O(depth) измерений (число промахов ~ число
 *      различных ключей), а не O(depth^2), как при прежней blanket-
 *      инвалидации вокруг каждого enter.
 *   2. Мутация измеряемого входа из колбэка прохода видна измерениям
 *      после колбэка в том же кадре: label_set внутри on_click кнопки
 *      меняет высоту label в SIBLING-поддереве, измеряемом позже, уже
 *      в кадре клика.
 *
 * usage: test_measure_cache_invalidation
 * exit: 0 = pass, >0 = код упавшей проверки
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/layouts/forma_box_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/object/forma_object_internal.h"
#include "platform/platform.h"

#define DEPTH 96

static int step_failed(int code, const char *what) {
	printf("opt02: step FAILED (%d): %s\n", code, what);
	return code;
}

/* ---- OOM-шим: точечный отказ calloc роста таблицы ----
 *
 * Тест линкуется с forma_test_instrumented_oom: аллокации библиотеки
 * (включая calloc роста measure-кэша в begin) идут через эти хуки.
 * Без активного флага поведение прозрачно; флаг + размер дают отказ
 * ровно одной попытки роста. */

#include <stdlib.h>

#include "forma_test_fixture.h"

static int g_fail_growth_calloc;
static size_t g_growth_calloc_size;
static size_t g_hook_allocs;

static void *fixture_malloc(size_t size, void *site) {
	(void)site;
	void *p = malloc(size);
	g_hook_allocs++;
	return p;
}

static void *fixture_calloc(size_t nmemb, size_t size, void *site) {
	(void)site;
	void *p = calloc(nmemb, size);
	g_hook_allocs++;
	if (g_fail_growth_calloc && p && nmemb * size == g_growth_calloc_size) {
		free(p);
		g_fail_growth_calloc = 0;
		return NULL;
	}
	return p;
}

static void *fixture_realloc(void *ptr, size_t size, void *site) {
	(void)site;
	g_hook_allocs++;
	return realloc(ptr, size);
}

static void fixture_free(void *ptr) {
	free(ptr);
}

static const forma_test_alloc_vtable s_fixture_vtable = {
	fixture_malloc, fixture_calloc, fixture_realloc, fixture_free,
};

/* ---- 1. Выживание кэша через enter: O(depth) промахов ---- */

static FormaWidget *build_chain(FormaWindow *window, int depth) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root) return NULL;
	if (!forma_window_set_root(window, root)) return NULL;
	FormaWidget *parent = root;
	for (int i = 0; i < depth; i++) {
		FormaWidget *box = forma_box_create(window, forma_box_config(
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
		));
		if (!box || !forma_widget_add(parent, box)) return NULL;
		parent = box;
	}
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("chain leaf")
	));
	if (!label || !forma_widget_add(parent, label)) return NULL;
	return root;
}

static int test_cache_survives_enter(void) {
	int code = 100;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI opt02 cache survival"), .width = 800, .height = 600
	));
	if (!window) return step_failed(code + 0, "window_create");
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font) { forma_window_destroy(window); return step_failed(code + 1, "font_load"); }
	if (!forma_window_set_font(window, font)) { forma_window_destroy(window); return step_failed(code + 2, "set_font"); }
	FormaWidget *root = build_chain(window, DEPTH);
	if (!root) { forma_window_destroy(window); return step_failed(code + 3, "build_chain"); }

	/* Прогрев: первый кадр создаёт atlas/первичный layout. */
	for (int i = 0; i < 2; i++) forma_window_render(window);

	forma_measure_cache_stats.hits = 0;
	forma_measure_cache_stats.misses = 0;
	forma_window_render(window);
	size_t misses = forma_measure_cache_stats.misses;
	size_t hits = forma_measure_cache_stats.hits;

	/* Ровно один установившийся кадр без мутаций (persistent-семантика MC5):
	 * записи выживают enter и кадры — hits не меньше двух ключей на узел
	 * (constrained + intrinsic); blanket-инвалидация и квадратичный возврат
	 * прежней blanket-политики (промах порядка depth^2, ~2*DEPTH^2/2 = 9216)
	 * исключены. Промахи допускаются только от вытеснения при 3+ коллизии
	 * ключей в одном слоте 2-way таблицы (единицы, зависят от раскладки
	 * heap); их верхняя граница 4*DEPTH одновременно исключает пересборку
	 * кэша за кадр pass-вариантов. Однокадровое устаревание значения ловит
	 * дифференциальный тест (test_measure_differential) — здесь статистика. */
	if (misses > (size_t)4 * DEPTH || hits < (size_t)2 * DEPTH) {
		printf("opt02 cache: FAIL misses=%zu (hits=%zu, bound=%d)\n",
			misses, hits, 4 * DEPTH);
		goto out;
	}
	printf("opt02 cache: ok misses=%zu hits=%zu (depth=%d, old-policy ~%d)\n",
		misses, hits, DEPTH, DEPTH * (DEPTH - 1));
	code = 0;
out:
	forma_window_destroy(window);
	return code;
}

/* ---- 2. Мутация из колбэка видна измерениям после колбэка ---- */

static FormaWidget *g_target_label;
static const char *g_new_text = "expanded label text after click";

static void forma_test_click_expand(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	if (g_target_label) {
		FormaLabelConfig cfg;
		if (forma_label_get(g_target_label, &cfg)) {
			cfg.text = forma_string(g_new_text);
			(void)forma_label_set(g_target_label, &cfg);
		}
	}
}

static int test_callback_mutation_visible_same_frame(void) {
	int code = 200;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI opt02 callback mutation"), .width = 800, .height = 600
	));
	if (!window) return step_failed(code + 0, "window_create");
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font) { forma_window_destroy(window); return step_failed(code + 1, "font_load"); }
	if (!forma_window_set_font(window, font)) { forma_window_destroy(window); return step_failed(code + 2, "set_font"); }

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("click"), .size.width = forma_size_fill()
	));
	FormaWidget *sibling = forma_box_create(window, forma_box_config(
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("short")
	));
	if (!root || !button || !sibling || !label) {
		forma_window_destroy(window);
		return step_failed(code + 3, "create widgets");
	}
	if (!forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return step_failed(code + 4, "set_root");
	}
	if (!forma_widget_add(root, button) || !forma_widget_add(root, sibling) ||
		!forma_widget_add(sibling, label)) {
		forma_window_destroy(window);
		return step_failed(code + 5, "add widgets");
	}
	if (!forma_button_set_on_click(button, forma_test_click_expand, NULL)) {
		forma_window_destroy(window);
		return step_failed(code + 6, "set_on_click");
	}
	g_target_label = label;

	/* Кнопка первой строкой root (FILL-ширина, y 0..~высота строки);
	 * клик гарантированно внутри по (400, 15). */
	for (int i = 0; i < 2; i++) forma_window_render(window);

	/* Парковка nk-позиции мыши вне окна: эмуляция xvfb-окружения CI,
	 * где в окно не приходит ни одного motion-события. */
	SDL_Event park; SDL_zero(park);
	park.type = SDL_EVENT_MOUSE_MOTION;
	park.motion.x = 99000.0f;
	park.motion.y = 99000.0f;
	SDL_PushEvent(&park);
	forma_window_render(window);

	FormaRect before;
	if (!forma_widget_get_bounds(label, &before)) {
		forma_window_destroy(window);
		return step_failed(code + 6, "get_bounds before");
	}

	/* Hover-кадра нет: координаты DOWN синхронизируют mouse.pos в
	 * nk_input_button (позиционный фикс форка), поэтому клик срабатывает
	 * без предшествующего MOTION — регрессионный сценарий CI/xvfb, где
	 * в окно не приходит ни одного движения мыши. */
	SDL_Event down, up;
	SDL_zero(down); SDL_zero(up);
	down.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
	down.button.button = 1;
	down.button.x = 400.0f;
	down.button.y = 15.0f;
	down.button.down = true;
	down.button.clicks = 1;
	up = down;
	up.type = SDL_EVENT_MOUSE_BUTTON_UP;
	up.button.down = false;
	SDL_PushEvent(&down);
	forma_window_render(window);
	SDL_PushEvent(&up);
	forma_window_render(window);

	FormaRect after;
	if (!forma_widget_get_bounds(label, &after)) {
		forma_window_destroy(window);
		return step_failed(code + 7, "get_bounds after");
	}

	/* Label живёт в sibling-поддереве, которое traversal посещает ПОСЛЕ
	 * кнопки: его AUTO-ширина в кадре клика уже по новому тексту. Оба ключа
	 * (label, unconstrained/constrained) закэшированы до клика спуском из
	 * root children_begin; без mutator-инвалидации ширина осталась бы
	 * прежней. */
	if (after.width <= before.width) {
		printf("opt02 mutation: FAIL width %.3f -> %.3f (expected growth)\n",
			before.width, after.width);
		goto out;
	}

	/* Кадр оседания: layout целиком согласован, ширина не дрейфует. */
	forma_window_render(window);
	FormaRect settled;
	if (!forma_widget_get_bounds(label, &settled)) {
		forma_window_destroy(window);
		return step_failed(code + 8, "get_bounds settled");
	}
	if (settled.width != after.width) {
		printf("opt02 mutation: FAIL settle %.3f != %.3f\n",
			after.width, settled.width);
		goto out;
	}
	printf("opt02 mutation: ok width %.3f -> %.3f\n", before.width, after.width);
	code = 0;
out:
	g_target_label = NULL;
	forma_window_destroy(window);
	return code;
}

/* ---- 3. A4: address reuse в одном кадре не даёт stale hit ---- */

/*
 * Виджеты — heap-calloc; destroy освобождает блок. Запись кэша валидируется
 * адресом виджета, поэтому измерение A, destroy A и create B по тому же
 * адресу в ОДНОМ кадровом окне кэша — без идентификатора объекта — даёт
 * measure(B) stale-размер A. Достижимо в продукте: destroy staged/unattached
 * виджета освобождает немедленно (forma_widget_destroy_unchecked), а create
 * Box НЕ инвалидирует кэш (forma_box_state_init коммитит layout напрямую,
 * в отличие от классов-виджетов, чей create идёт через forma_widget_set_
 * layout → invalidate — та защита случайна и не покрывает Box/FloatLayout).
 * Регрессия фиксируется ObjectId: идентификатор процесса монотонен,
 * адрес+ObjectId однозначно идентифицируют живой виджет.
 *
 * Адрес закрепляется детерминированно парой тестовых швов forma_box_alloc_
 * hook/forma_box_free_hook (пул из одного слота): A и B живут в одном блоке,
 * хост-аллокатор в сценарии не участвует. Прежний цикл естественного reuse
 * (64 пробы) зависел от истории аллокатора — состояния tcache после
 * предыдущих шагов сюиты, числа ре-бейзлайнов test_tooltip — и на релизных
 * осях CI флакал «address reuse not observed» как окружение, а не как
 * регрессия. Под ASan блок не уходит в free-очередь аллокатора, поэтому
 * шаг покрыт на всех осях (бывший ASan-skip снят вместе с флаканием).
 */
static void *o2_pool_block;

static void *o2_pool_alloc(size_t size) {
	void *block = o2_pool_block;
	o2_pool_block = NULL;
	return block ? block : malloc(size);
}

static void o2_pool_free(void *ptr) {
	if (!o2_pool_block) o2_pool_block = ptr;
	else free(ptr);
}

static void o2_pool_drain(void) {
	if (o2_pool_block) {
		free(o2_pool_block);
		o2_pool_block = NULL;
	}
}

static int test_address_reuse_no_stale_hit(void) {
	int code = 200;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI opt02 address reuse"), .width = 800, .height = 600
	));
	if (!window) return step_failed(code + 0, "window_create");
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font) { forma_window_destroy(window); return step_failed(code + 1, "font_load"); }
	if (!forma_window_set_font(window, font)) { forma_window_destroy(window); return step_failed(code + 2, "set_font"); }
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return step_failed(code + 3, "root");
	}
	forma_window_render(window);

	FormaWidgetSize size_a = {0}, size_b = {0}, fresh = {0};
	FormaWidget *b = NULL;
	uintptr_t addr_a = 0;

	/* Реальный nk_context: measure применяет шрифт через nk-стиль. */
	struct nk_context *nk = forma_platform_frame_begin(window->platform);
	if (!nk) {
		forma_window_destroy(window);
		return step_failed(code + 4, "frame_begin");
	}

	/* Кадровое окно кэша: measure A -> destroy A -> create B -> measure B.
	 * A и B — Box разного padding (разные intrinsic-ширины, сценарий
	 * дискриминативен). Швы ставятся до create A: весь жизненный цикл
	 * блока принадлежит пулу, хостный free ему не грозит. */
	forma_widget_measure_cache_begin();
	forma_box_alloc_hook = o2_pool_alloc;
	forma_box_free_hook = o2_pool_free;
	FormaWidget *a = forma_box_create(window, forma_box_config(
		.padding = forma_padding(40.0f), .spacing = forma_spacing(0.0f)));
	if (!a) {
		forma_box_alloc_hook = NULL;
		forma_box_free_hook = NULL;
		o2_pool_drain();
		forma_widget_measure_cache_end();
		forma_platform_frame_end(window->platform);
		forma_window_destroy(window);
		return step_failed(code + 4, "box a");
	}
	size_a = forma_widget_measure(a, nk);
	addr_a = (uintptr_t)a;
	/* Staged/unattached виджет: destroy освобождает блок в слот пула —
	 * без инвалидации кэша и без отложенной очереди (не в дереве). */
	forma_widget_destroy(a);
	b = forma_box_create(window, forma_box_config(
		.padding = forma_padding(2.0f), .spacing = forma_spacing(0.0f)));
	forma_box_alloc_hook = NULL;
	forma_box_free_hook = NULL;
	if (!b || (uintptr_t)b != addr_a) {
		forma_widget_measure_cache_end();
		forma_platform_frame_end(window->platform);
		if (b) forma_widget_destroy(b);
		o2_pool_drain();
		forma_window_destroy(window);
		return step_failed(code + (b ? 6 : 5), b ? "alias address mismatch" : "box b");
	}
	size_b = forma_widget_measure(b, nk);
	forma_widget_measure_cache_end();
	forma_platform_frame_end(window->platform);

	/* Свежее измерение B вне кадра A: entry не валидна (begin бампнул
	 * generation), получаем истинный размер узкого box. */
	nk = forma_platform_frame_begin(window->platform);
	if (!nk) {
		code = step_failed(code + 4, "frame_begin fresh");
		goto out;
	}
	forma_widget_measure_cache_begin();
	fresh = forma_widget_measure(b, nk);
	forma_widget_measure_cache_end();
	forma_platform_frame_end(window->platform);

	if (size_a.width == fresh.width) {
		printf("opt02 reuse: FAIL boxes measure identically (%.3f) - scenario not discriminating\n",
			fresh.width);
		goto out;
	}
	if (size_b.width != fresh.width) {
		printf("opt02 reuse: FAIL stale hit: B measured %.3f, fresh %.3f (A was %.3f)\n",
			size_b.width, fresh.width, size_a.width);
		goto out;
	}
	printf("opt02 reuse: ok B@reused-addr measured %.3f == fresh %.3f (A was %.3f)\n",
		size_b.width, fresh.width, size_a.width);
	code = 0;
out:
	if (b) forma_widget_destroy(b);
	o2_pool_drain();
	forma_window_destroy(window);
	return code;
}

/* ---- 4. Teardown освобождает хранилище; повторный runtime начинается чистым ----
 *
 * Хранилище persistent-кэша (MC5) привязано к окну: forma_window_destroy
 * вызывает forma_widget_measure_cache_reset, память возвращается, повторный
 * create начинает с базовой ёмкости.
 */
static int test_teardown_release_and_reinit(void) {
	int code = 300;
	float width_a = 0.0f, height_a = 0.0f;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI opt02 teardown"), .width = 800, .height = 600
	));
	if (!window) return step_failed(code + 0, "window_create");
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font) { forma_window_destroy(window); return step_failed(code + 1, "font_load"); }
	if (!forma_window_set_font(window, font)) { forma_window_destroy(window); return step_failed(code + 2, "set_font"); }
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	FormaWidget *label = root ? forma_label_create(window, forma_label_config(
		.text = forma_string("teardown probe"))) : NULL;
	if (!root || !label || !forma_widget_add(root, label) ||
		!forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return step_failed(code + 3, "tree");
	}
	forma_window_render(window);
	forma_window_render(window);
	width_a = label->bounds_w;
	height_a = label->bounds_h;
	if (width_a <= 0.0f || height_a <= 0.0f) {
		forma_window_destroy(window);
		return step_failed(code + 4, "label not measured");
	}
	if (forma_measure_cache_memory_bytes() == 0) {
		forma_window_destroy(window);
		return step_failed(code + 5, "cache storage not allocated after render");
	}
	forma_window_destroy(window);
	if (forma_measure_cache_memory_bytes() != 0) {
		return step_failed(code + 6, "cache storage not released after teardown");
	}

	/* Повторный runtime: свежая таблица, метрики детерминированы. */
	window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI opt02 reinit"), .width = 800, .height = 600
	));
	if (!window) return step_failed(code + 7, "window_create reinit");
	font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font) { forma_window_destroy(window); return step_failed(code + 8, "font_load reinit"); }
	if (!forma_window_set_font(window, font)) { forma_window_destroy(window); return step_failed(code + 9, "set_font reinit"); }
	root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	label = root ? forma_label_create(window, forma_label_config(
		.text = forma_string("teardown probe"))) : NULL;
	if (!root || !label || !forma_widget_add(root, label) ||
		!forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return step_failed(code + 10, "tree reinit");
	}
	forma_window_render(window);
	if (label->bounds_w != width_a || label->bounds_h != height_a) {
		printf("opt02 teardown: FAIL reinit bounds %.3fx%.3f != first runtime %.3fx%.3f\n",
			label->bounds_w, label->bounds_h, width_a, height_a);
		forma_window_destroy(window);
		return step_failed(code + 11, "stale measure after reinit");
	}
	forma_window_destroy(window);
	if (forma_measure_cache_memory_bytes() != 0) {
		return step_failed(code + 12, "cache storage not released after reinit teardown");
	}
	printf("opt02 teardown: ok storage released, reinit measures identical (%.3fx%.3f)\n",
		width_a, height_a);
	return 0;
}

/* ---- 5. Отказ calloc роста: кэш продолжает работать на прежней ёмкости ----
 *
 * Давление создаётся одним виджетом: (widget, available_width) — различные
 * ключи на каждую ширину, 8000 ширин дают ~8000 вытеснений живых записей
 * при базовой ёмкости 4096 слотов (порог роста 3/4 = 3072). Отказ ровно
 * одной попытки роста обязан оставить прежнюю таблицу рабочей; следующий
 * проход растит таблицу штатно.
 */
static int pressure_pass(FormaWindow *window, FormaWidget *probe) {
	struct nk_context *nk = forma_platform_frame_begin(window->platform);
	if (!nk) return 1;
	forma_widget_measure_cache_begin();
	for (float w = 100.0f; w < 8100.0f; w += 1.0f)
		(void)forma_widget_measure_constrained(probe, nk, w);
	forma_widget_measure_cache_end();
	forma_platform_frame_end(window->platform);
	return 0;
}

static int test_oom_growth_keeps_working(void) {
	int code = 400;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI opt02 oom growth"), .width = 800, .height = 600
	));
	if (!window) return step_failed(code + 0, "window_create");
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font) { forma_window_destroy(window); return step_failed(code + 1, "font_load"); }
	if (!forma_window_set_font(window, font)) { forma_window_destroy(window); return step_failed(code + 2, "set_font"); }
	FormaWidget *probe = forma_box_create(window, forma_box_config(
		.padding = forma_padding(40.0f), .spacing = forma_spacing(0.0f)));
	if (!probe) { forma_window_destroy(window); return step_failed(code + 3, "probe box"); }

	/* Базовая ёмкость: таблицаcalloc-ится на первом begin. */
	struct nk_context *nk = forma_platform_frame_begin(window->platform);
	if (!nk) { forma_window_destroy(window); return step_failed(code + 4, "frame_begin"); }
	forma_widget_measure_cache_begin();
	FormaWidgetSize base_size = forma_widget_measure(probe, nk);
	forma_widget_measure_cache_end();
	forma_platform_frame_end(window->platform);
	size_t base_bytes = forma_measure_cache_memory_bytes();
	if (base_bytes == 0) {
		forma_window_destroy(window);
		return step_failed(code + 5, "adaptive cache not allocated (static build?)");
	}

	/* Давление вытеснений: порог роста превышен, begin обязан попытаться
	 * удвоить таблицу. */
	if (pressure_pass(window, probe)) { forma_window_destroy(window); return step_failed(code + 4, "frame_begin pressure"); }

	/* Отказ ровно одной попытки роста. */
	g_growth_calloc_size = base_bytes * 2;
	g_fail_growth_calloc = 1;
	forma_widget_measure_cache_begin();
	forma_widget_measure_cache_end();
	g_growth_calloc_size = 0;
	if (g_fail_growth_calloc) {
		forma_window_destroy(window);
		return step_failed(code + 6, "growth not attempted (pressure below threshold)");
	}
	if (forma_measure_cache_memory_bytes() != base_bytes) {
		forma_window_destroy(window);
		return step_failed(code + 7, "storage changed after failed growth");
	}

	/* Кэш жив на прежней ёмкости: измерение работает и совпадает с базой. */
	nk = forma_platform_frame_begin(window->platform);
	if (!nk) { forma_window_destroy(window); return step_failed(code + 4, "frame_begin after oom"); }
	forma_widget_measure_cache_begin();
	FormaWidgetSize post_oom = forma_widget_measure(probe, nk);
	forma_widget_measure_cache_end();
	forma_platform_frame_end(window->platform);
	if (post_oom.width != base_size.width || post_oom.height != base_size.height) {
		forma_window_destroy(window);
		return step_failed(code + 8, "measure broken after failed growth");
	}

	/* Повторное давление: рост проходит штатно. */
	if (pressure_pass(window, probe)) { forma_window_destroy(window); return step_failed(code + 4, "frame_begin regrow"); }
	forma_widget_measure_cache_begin();
	size_t grown_bytes = forma_measure_cache_memory_bytes();
	forma_widget_measure_cache_end();
	if (grown_bytes != base_bytes * 2) {
		forma_window_destroy(window);
		return step_failed(code + 9, "growth did not double storage on retry");
	}

	printf("opt02 oom-growth: ok base=%zu bytes kept under calloc failure, grew to %zu on retry\n",
		base_bytes, grown_bytes);
	forma_window_destroy(window);
	return 0;
}

/* ---- 6. Значимое уменьшение дерева ----
 *
 * Ёмкость только растёт (упажащения нет — таблица сошлась к пиковому
 * рабочему набору), записи при этом мрут каждый проход: после удаления
 * 99% дерева измерения оставшихся виджетов обязаны быть корректными,
 * хранилище остаётся на достигнутом уровне.
 */
static int test_tree_shrink_keeps_correct(void) {
	int code = 500;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI opt02 shrink"), .width = 800, .height = 600
	));
	if (!window) return step_failed(code + 0, "window_create");
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font) { forma_window_destroy(window); return step_failed(code + 1, "font_load"); }
	if (!forma_window_set_font(window, font)) { forma_window_destroy(window); return step_failed(code + 2, "set_font"); }
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return step_failed(code + 3, "root");
	}
	FormaWidget *keep = forma_label_create(window, forma_label_config(
		.text = forma_string("kept after shrink")));
	if (!keep || !forma_widget_add(root, keep)) {
		forma_window_destroy(window);
		return step_failed(code + 4, "kept label");
	}
	for (size_t i = 0; i < 2000; i++) {
		FormaWidget *row = forma_box_create(window, forma_box_config(
			.size.height = forma_size_fixed(20.0f),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
		if (!row) break;
		FormaWidget *label = forma_label_create(window, forma_label_config(
			.text = forma_string("row")));
		if (label && forma_widget_add(row, label)) {
			(void)forma_widget_add(root, row);
		} else {
			(void)forma_widget_destroy(row);
		}
	}
	forma_window_render(window);
	forma_window_render(window);
	size_t peak_bytes = forma_measure_cache_memory_bytes();
	if (peak_bytes == 0) {
		forma_window_destroy(window);
		return step_failed(code + 5, "cache not allocated");
	}

	/* Срез: keep (первый child root) остаётся, все последующие удаляются
	 * через forma_widget_delete (attached-путь, синхронно вне кадра). */
	for (int i = 0; i < 2010; i++) {
		FormaTree *tree = &window->tree;
		FormaNodeIndex root_node = forma_tree_find(tree, forma_object_id(&root->object));
		if (root_node == FORMA_NODE_INVALID) break;
		FormaNodeIndex victim = forma_tree_next_sibling(
			tree, forma_tree_first_child(tree, root_node));
		if (victim == FORMA_NODE_INVALID) break;
		if (!forma_widget_delete(tree->nodes[victim].widget)) break;
	}
	forma_window_render(window);
	forma_window_render(window);
	if (forma_measure_cache_memory_bytes() != peak_bytes) {
		printf("opt02 shrink: note storage %zu -> %zu (no shrink by design)\n",
			peak_bytes, forma_measure_cache_memory_bytes());
	}
	if (keep->bounds_w <= 0.0f || keep->bounds_h <= 0.0f) {
		forma_window_destroy(window);
		return step_failed(code + 6, "kept label lost bounds after shrink");
	}
	/* Контроль эталоном: та же конфигурация в чистом проходе после полного
	 * сброса даёт тот же размер. */
	float keep_w = keep->bounds_w;
	float keep_h = keep->bounds_h;
	forma_window_destroy(window);
	window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI opt02 shrink ref"), .width = 800, .height = 600
	));
	if (!window) return step_failed(code + 7, "window_create ref");
	font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font) { forma_window_destroy(window); return step_failed(code + 8, "font_load ref"); }
	if (!forma_window_set_font(window, font)) { forma_window_destroy(window); return step_failed(code + 9, "set_font ref"); }
	root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	FormaWidget *ref = root ? forma_label_create(window, forma_label_config(
		.text = forma_string("kept after shrink"))) : NULL;
	if (!root || !ref || !forma_widget_add(root, ref) ||
		!forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return step_failed(code + 10, "ref tree");
	}
	forma_window_render(window);
	if (ref->bounds_w != keep_w || ref->bounds_h != keep_h) {
		printf("opt02 shrink: FAIL kept %.3fx%.3f != fresh %.3fx%.3f\n",
			keep_w, keep_h, ref->bounds_w, ref->bounds_h);
		forma_window_destroy(window);
		return step_failed(code + 11, "stale measure after shrink");
	}
	forma_window_destroy(window);
	printf("opt02 shrink: ok kept label measures identically after 99%% removal (%.3fx%.3f)\n",
		keep_w, keep_h);
	return 0;
}

/* ---- LAY-04/05: weight/position/pivot mutators touch the cache ---- */

static int test_geometry_setters_touch(void) {
	int code = 700;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI lay04 setters"), .width = 800, .height = 600
	));
	if (!window) return step_failed(code + 0, "window_create");
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window); return step_failed(code + 1, "font");
	}
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *hb = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	/* Те же условия, что в репродукторе lay04: wrap-оверфлов и min_width,
	 * иначе перенос (и функциональный след веса) ненаблюдаем. */
	FormaWidget *a = forma_label_create(window, forma_label_config(
		.text = forma_string("aaaa bbbb cccc dddd eeee ffff"), .size.width = forma_size_fill(),
		.size.height = forma_size_auto(), .constraints.min_width = forma_metric(40.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP));
	FormaWidget *b = forma_label_create(window, forma_label_config(
		.text = forma_string("BBBB"), .size.width = forma_size_fill(),
		.size.height = forma_size_auto(), .constraints.min_width = forma_metric(40.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP));
	FormaWidget *next = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f)));
	if (!root || !hb || !a || !b || !next || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, hb) || !forma_widget_add(hb, a) ||
		!forma_widget_add(hb, b) || !forma_widget_add(root, next)) {
		forma_window_destroy(window); return step_failed(code + 2, "build");
	}
	for (int i = 0; i < 3; i++) forma_window_render(window);

	FormaRect next0 = {0};
	if (!forma_widget_get_bounds(next, &next0) || next0.y <= 0.0f) {
		forma_window_destroy(window); return step_failed(code + 3, "bounds T0");
	}

	uint32_t rev_b = b->measure_revision, rev_hb = hb->measure_revision, rev_root = root->measure_revision;
	window->needs_render = false;
	if (!forma_widget_set_weight(b, 12.0f)) {
		forma_window_destroy(window); return step_failed(code + 4, "set_weight");
	}
	/* touch: свои revisions + цепочка предков, и dirty-gate окна. */
	if (b->measure_revision == rev_b || hb->measure_revision == rev_hb ||
		root->measure_revision == rev_root) {
		forma_window_destroy(window); return step_failed(code + 5, "weight revisions");
	}
	if (!window->needs_render) {
		forma_window_destroy(window); return step_failed(code + 6, "weight needs_render");
	}
	forma_window_render(window);
	/* Функциональный след: у́же A -> перенос -> высота HBox и NEXT.y живут. */
	FormaRect next1 = {0};
	if (!forma_widget_get_bounds(next, &next1) || next1.y == next0.y) {
		printf("lay04: next.y stale %g -> %g\n", (double)next0.y, (double)next1.y);
		forma_window_destroy(window); return step_failed(code + 7, "weight functional");
	}

	/* position/pivot: тот же механизм инвалидации. */
	uint32_t rev_a2 = a->measure_revision;
	window->needs_render = false;
	if (!forma_widget_set_position(a, forma_pos_px(10.0f), forma_pos_px(5.0f)) ||
		a->measure_revision == rev_a2 || !window->needs_render) {
		forma_window_destroy(window); return step_failed(code + 8, "position touch");
	}
	rev_a2 = a->measure_revision;
	window->needs_render = false;
	if (!forma_widget_set_pivot(a, 0.5f, 0.5f) ||
		a->measure_revision == rev_a2 || !window->needs_render) {
		forma_window_destroy(window); return step_failed(code + 9, "pivot touch");
	}

	/* Отклонённые значения не инвалидируют кэш и не трогают свойства. */
	FormaPos px0, py0;
	if (!forma_widget_get_position(a, &px0, &py0)) {
		forma_window_destroy(window); return step_failed(code + 10, "get_position");
	}
	rev_a2 = a->measure_revision;
	window->needs_render = false;
	if (forma_widget_set_position(a, forma_pos_px(40000.0f), forma_pos_px(0.0f)) ||
		forma_widget_set_pivot(a, 40000.0f, 0.0f) ||
		forma_widget_set_weight(a, -1.0f)) {
		forma_window_destroy(window); return step_failed(code + 11, "invalid accepted");
	}
	if (a->measure_revision != rev_a2 || window->needs_render) {
		forma_window_destroy(window); return step_failed(code + 12, "rejected mutated state");
	}
	FormaPos px1, py1;
	if (!forma_widget_get_position(a, &px1, &py1) ||
		px1.value != px0.value || py1.value != py0.value) {
		forma_window_destroy(window); return step_failed(code + 13, "position overwritten");
	}
	if (a->pivot_x != 0.5f || a->weight == -1.0f) {
		forma_window_destroy(window); return step_failed(code + 14, "pivot/weight overwritten");
	}

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_measure_cache_invalidation(int argc, char **argv) {
	(void)argc;
	(void)argv;
	forma_test_fixture_install(&s_fixture_vtable);
	int fails = 0;
	fails += test_cache_survives_enter();
	fails += test_callback_mutation_visible_same_frame();
	fails += test_address_reuse_no_stale_hit();
	fails += test_teardown_release_and_reinit();
	fails += test_oom_growth_keeps_working();
	fails += test_tree_shrink_keeps_correct();
	fails += test_geometry_setters_touch();
	if (fails) {
		printf("test_measure_cache_invalidation: FAILED\n");
		return fails;
	}
	printf("test_measure_cache_invalidation: PASS\n");
	return 0;
}
