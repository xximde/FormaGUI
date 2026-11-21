/* forma_recycler_item_set_height / forma_recycler_item_get_height.
 *
 * Контракт: setter принимает корень физического экземпляра (как получен в
 * bind()), определяет логическую запись по привязке экземпляра и пишет
 * явную высоту в map override'ов — высота принадлежит СОДЕРЖИМОМУ записи.
 * getter видит запись setter'а немедленно (map синхронный), в том числе
 * внутри bind(). Геометрия (prefix/reposition/spacer) применяется после
 * завершения колбэка в end_mutation; вне колбэков — синхронно.
 *
 * Сценарии:
 *   bind()-time setter: getter == 50 внутри bind, prefix отложен, после
 *     кадра prefix применён, layout корня = 50, переиспользование экземпляра
 *     для другой записи не наследует override, override переживает
 *     unbind/rebind и повторный bind, повторный set той же высоты — no-op
 *     по геометрии;
 *   прямой setter вне колбэков: prefix/spacer/layout немедленно;
 *   ошибки: NULL, сам recycler, child-виджет, unset/NaN/inf/отрицательная
 *     высота, pooled-экземпляр;
 *   notify_removed/notify_inserted/set_count: ключи override'ов следуют за
 *     содержимым записей, override удалённой записи умирает;
 *   uniform-режим: первый override материализует prefix+heights, смена
 *     default_item_height не трогает override-высоту;
 *   D5 (height_fn с fallback-записями): смена default_item_height
 *     инвалидирует heights-кэш (heights_default); следующий mutator
 *     пересчитывает fallback-высоты по новому default, override'ы
 *     сохраняются, prefix/spacer согласованы после refresh;
 *   D1 (height_fn -> NULL при живых override'ах): flush при невалидном
 *     кэше уходит в prefix_rebuild_from (height_of), а не в арифметику
 *     протухшего heights; после refresh heights[]/prefix/spacer/layout
 *     согласованы;
 *   10c/10d (spacer): изменение высот через height_fn + notify_changed/
 *     refresh — spacer согласован с prefix total на кадре (ensure_viewport
 *     пересинхронизирует его до потребителей позиции в том же проходе);
 *   OOM: отказ резерва override'ов и отказ материализации оставляют
 *     состояние неизменным (setter false).
 *
 * usage: test_recycler_item_height
 * exit: 0 = pass, >0 = код упавшей проверки
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/components/recycler/forma_recycler_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("recycler_item_height: FAIL %s (line %d)\n", #cond, __LINE__); \
	goto out; \
} } while (0)

static int g_bind_fail;
#define BIND_CHECK(cond) do { if (!(cond)) { \
	printf("recycler_item_height: BIND FAIL %s (line %d)\n", #cond, __LINE__); \
	g_bind_fail++; \
} } while (0)

static FormaWindow *g_window;
static FormaWidget *g_recycler1;
static FormaRecycler *g_rc1;
static FormaWidget *g_child_probe;
static int g_phase;

static float fn_height(uint64_t index, void *userdata) {
	(void)userdata;
	return 30.0f + (float)(index % 5u) * 2.0f;
}

/* D5: невалидная высота для нечётных записей — fallback на
 * default_item_height; чётные возвращают fn-высоту. */
static float fn_height_fallback(uint64_t index, void *userdata) {
	(void)userdata;
	if (index % 2u) return -1.0f;
	return 30.0f + (float)(index % 5u) * 2.0f;
}

/* Фазы 10c/10d: две сменные height_fn для проверки согласованности spacer
 * после notify_changed/refresh при изменении высот через height_fn. */
static float fn_height_a(uint64_t index, void *userdata) {
	(void)userdata;
	return 20.0f + (float)(index % 3u) * 10.0f;
}

static float fn_height_b(uint64_t index, void *userdata) {
	(void)userdata;
	return 25.0f + (float)(index % 4u) * 5.0f;
}

static FormaWidget *make_row(unsigned template_id, void *userdata) {
	(void)template_id; (void)userdata;
	FormaWidget *root = forma_box_create(g_window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fixed(30.0f)
	));
	FormaWidget *label = forma_label_create(g_window, forma_label_config(.text = "row"));
	if (root && label && forma_widget_add(root, label) && !g_child_probe)
		g_child_probe = label;
	return root;
}

static void bind_row(FormaWidget *item, uint64_t index, void *userdata) {
	(void)userdata;
	switch (g_phase) {
	case 1:
		if (index == 2) {
			float seen = -1.0f;
			BIND_CHECK(forma_recycler_item_set_height(item, forma_metric(50.0f)));
			BIND_CHECK(forma_recycler_item_get_height(item, &seen));
			BIND_CHECK(seen == 50.0f);
			/* Геометрия отложена до конца колбэка: prefix ещё прежний
			 * (fn-высоты: 30+32+34). */
			BIND_CHECK(g_rc1->prefix[3] == 96.0);
		}
		break;
	case 4:
		if (index == 2) {
			float seen = -1.0f;
			/* Override пережил unbind и переиспользование экземпляра. */
			BIND_CHECK(forma_recycler_item_get_height(item, &seen));
			BIND_CHECK(seen == 50.0f);
			/* Повторный set той же высоты допустим. */
			BIND_CHECK(forma_recycler_item_set_height(item, forma_metric(50.0f)));
		}
		break;
	case 10:
		if (index == 1) {
			float seen = -1.0f;
			BIND_CHECK(forma_recycler_item_set_height(item, forma_metric(44.0f)));
			BIND_CHECK(forma_recycler_item_get_height(item, &seen));
			BIND_CHECK(seen == 44.0f);
		}
		break;
	default:
		break;
	}
}

static FormaWidget *instance_root(FormaRecycler *rc, uint64_t index) {
	for (uint32_t i = 0; i < rc->instance_count; i++) {
		FormaRecyclerInstance *inst = &rc->instances[i];
		if (inst->attached && inst->index == index) return inst->root;
	}
	return NULL;
}

static FormaWidget *pooled_root(FormaRecycler *rc) {
	for (uint32_t i = 0; i < rc->instance_count; i++) {
		FormaRecyclerInstance *inst = &rc->instances[i];
		if (!inst->attached && inst->index == FORMA_RECYCLER_UNBOUND_INDEX) return inst->root;
	}
	return NULL;
}

static double spacer_y(FormaRecycler *rc) {
	FormaTree *tree = &rc->widget.window->tree;
	FormaNodeIndex node = forma_tree_find(tree, rc->spacer_id);
	FormaWidget *spacer = forma_tree_widget(tree, node);
	return spacer ? (double)spacer->position_y.value : -1.0;
}

static int g_oom_calls;
static int g_oom_fail_at;
static void *oom_hook(void *ptr, size_t size) {
	g_oom_calls++;
	if (g_oom_fail_at == g_oom_calls) return NULL;
	return realloc(ptr, size);
}

int main(void) {
	int code = 100;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = "recycler item height", .width = 800, .height = 600
	));
	if (!window) { printf("recycler_item_height: FAIL window_create\n"); return code; }
	g_window = window;
	FormaWidget *recycler2 = NULL;
	FormaRecycler *rc2 = NULL;
	FormaWindow *window2 = NULL;
	FormaWidget *recycler3 = NULL;
	FormaRecycler *rc3 = NULL;
	FormaWindow *window3 = NULL;
	do {
		FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
		CHECK(font && forma_window_set_font(window, font));

		FormaWidget *root = forma_box_create(window, forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
		));
		CHECK(root && forma_window_set_root(window, root));

		FormaRecyclerTemplate tmpl;
		memset(&tmpl, 0, sizeof(tmpl));
		tmpl.template_id = 1;
		tmpl.create = make_row;
		tmpl.bind = bind_row;
		g_recycler1 = forma_recycler_create(window, forma_recycler_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.height_fn = fn_height
		));
		CHECK(g_recycler1 && forma_widget_add(root, g_recycler1));
		CHECK(forma_recycler_add_template(g_recycler1, &tmpl));
		g_rc1 = (FormaRecycler *)g_recycler1;

		/* Фаза 1: set_count + render — bind записи 2 ставит override 50.
		 * Внутри bind getter уже видит 50, prefix отложен; после кадра
		 * prefix применён. */
		g_phase = 1;
		CHECK(forma_recycler_set_count(g_recycler1, 50));
		forma_window_render(window);
		CHECK(g_bind_fail == 0);
		CHECK(g_rc1->prefix[3] == 112.0);
		CHECK(g_rc1->override_count == 1);
		CHECK(g_rc1->overrides[0].index == 2 && g_rc1->overrides[0].height == 50.0);

		/* getter по корню экземпляра после кадра; layout корня = слот. */
		FormaWidget *root2 = instance_root(g_rc1, 2);
		CHECK(root2);
		float seen = -1.0f;
		CHECK(forma_recycler_item_get_height(root2, &seen));
		CHECK(seen == 50.0f);
		CHECK(root2->layout.height.mode == FORMA_SIZE_FIXED && root2->layout.height.value == 50.0f);

		/* Фаза 2: прямой setter вне колбэков — prefix/spacer/layout
		 * применяются немедленно (запись 10: fn 30 -> 90). */
		FormaWidget *root10 = instance_root(g_rc1, 10);
		CHECK(root10);
		CHECK(forma_recycler_item_set_height(root10, forma_metric(90.0f)));
		CHECK(g_rc1->prefix[10] == 356.0);
		CHECK(g_rc1->prefix[11] == 446.0);
		CHECK(root10->layout.height.mode == FORMA_SIZE_FIXED && root10->layout.height.value == 90.0f);
		CHECK(spacer_y(g_rc1) == 1776.0);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(root10, &seen));
		CHECK(seen == 90.0f);

		/* Повторный set той же высоты: pin сохраняется, геометрия не меняется. */
		CHECK(forma_recycler_item_set_height(root10, forma_metric(90.0f)));
		CHECK(g_rc1->override_count == 2);
		CHECK(g_rc1->overrides[1].index == 10 && g_rc1->overrides[1].height == 90.0);
		CHECK(g_rc1->prefix[11] == 446.0);

		/* Фаза 3: ошибки валидации и принадлежности. */
		CHECK(!forma_recycler_item_set_height(NULL, forma_metric(50.0f)));
		CHECK(!forma_recycler_item_set_height(g_recycler1, forma_metric(50.0f)));
		CHECK(g_child_probe && !forma_recycler_item_set_height(g_child_probe, forma_metric(50.0f)));
		CHECK(!forma_recycler_item_get_height(g_child_probe, &seen));
		CHECK(!forma_recycler_item_get_height(root2, NULL));
		FormaMetric unset_metric = {0};
		CHECK(!forma_recycler_item_set_height(root2, unset_metric));
		CHECK(!forma_recycler_item_set_height(root2, forma_metric((float)NAN)));
		CHECK(!forma_recycler_item_set_height(root2, forma_metric((float)INFINITY)));
		CHECK(!forma_recycler_item_set_height(root2, forma_metric(-5.0f)));
		CHECK(g_rc1->prefix[3] == 112.0 && g_rc1->override_count == 2);

		/* Фаза 4: прокрутка — переиспользованный экземпляр не наследует
		 * override записи 2; pooled-экземпляр отвергается; override'ы
		 * сохраняются. */
		g_phase = 3;
		CHECK(forma_recycler_scroll_to(g_recycler1, 40));
		forma_window_render(window);
		CHECK(g_bind_fail == 0);
		CHECK(g_rc1->override_count == 2);
		for (uint32_t i = 0; i < g_rc1->instance_count; i++) {
			FormaRecyclerInstance *inst = &g_rc1->instances[i];
			if (!inst->attached || inst->index == FORMA_RECYCLER_UNBOUND_INDEX) continue;
			seen = -1.0f;
			CHECK(forma_recycler_item_get_height(inst->root, &seen));
			CHECK(seen == 30.0f + (float)(inst->index % 5u) * 2.0f);
		}
		FormaWidget *pool = pooled_root(g_rc1);
		CHECK(pool);
		CHECK(!forma_recycler_item_set_height(pool, forma_metric(77.0f)));
		CHECK(!forma_recycler_item_get_height(pool, &seen));

		/* Фаза 5: возврат — bind записи 2 читает сохранённый override. */
		g_phase = 4;
		CHECK(forma_recycler_scroll_to(g_recycler1, 0));
		forma_window_render(window);
		CHECK(g_bind_fail == 0);
		CHECK(g_rc1->prefix[3] == 112.0);
		CHECK(g_rc1->override_count == 2);
		g_phase = 0;

		/* Фаза 6: notify_removed — ключи следуют за содержимым
		 * ({2:50,10:90} -> {0:50,8:90}), высоты удалённых умирают. */
		CHECK(forma_recycler_notify_removed(g_recycler1, 0, 2));
		CHECK(g_rc1->item_count == 48);
		CHECK(g_rc1->override_count == 2);
		CHECK(g_rc1->overrides[0].index == 0 && g_rc1->overrides[0].height == 50.0);
		CHECK(g_rc1->overrides[1].index == 8 && g_rc1->overrides[1].height == 90.0);
		CHECK(g_rc1->prefix[1] == 50.0);
		CHECK(g_rc1->prefix[9] == 384.0);
		CHECK(spacer_y(g_rc1) == 1714.0);

		/* Фаза 7: notify_inserted — ключи >= index сдвигаются вверх,
		 * новые записи override не получают. */
		CHECK(forma_recycler_notify_inserted(g_recycler1, 1, 2));
		CHECK(g_rc1->item_count == 50);
		CHECK(g_rc1->overrides[0].index == 0 && g_rc1->overrides[0].height == 50.0);
		CHECK(g_rc1->overrides[1].index == 10 && g_rc1->overrides[1].height == 90.0);
		CHECK(g_rc1->prefix[3] == 116.0);
		CHECK(g_rc1->prefix[11] == 450.0);
		CHECK(spacer_y(g_rc1) == 1780.0);

		/* Фаза 8: удаление записи с override убивает override
		 * ({0:50,10:90} -> {9:90}). */
		CHECK(forma_recycler_notify_removed(g_recycler1, 0, 1));
		CHECK(g_rc1->item_count == 49);
		CHECK(g_rc1->override_count == 1);
		CHECK(g_rc1->overrides[0].index == 9 && g_rc1->overrides[0].height == 90.0);
		CHECK(g_rc1->prefix[1] == 32.0);
		CHECK(g_rc1->prefix[10] == 400.0);

		/* Фаза 9: усечение set_count отбрасывает override за границей. */
		CHECK(forma_recycler_set_count(g_recycler1, 5));
		CHECK(g_rc1->item_count == 5);
		CHECK(g_rc1->override_count == 0);
		CHECK(g_rc1->prefix[5] == 170.0);
		CHECK(spacer_y(g_rc1) == 170.0);

		/* Фаза 10: OOM — отказ резерва override'ов (третий override растит
		 * массив): setter false, состояние не изменилось. После мутаций
		 * привязанные экземпляры — записи 2..4 (0..1 ушли в pool). */
		FormaWidget *r2 = instance_root(g_rc1, 2);
		FormaWidget *r3 = instance_root(g_rc1, 3);
		FormaWidget *r4 = instance_root(g_rc1, 4);
		CHECK(r2 && r3 && r4);
		CHECK(forma_recycler_item_set_height(r2, forma_metric(77.0f)));
		CHECK(forma_recycler_item_set_height(r3, forma_metric(78.0f)));
		CHECK(g_rc1->prefix[3] == 143.0);
		CHECK(g_rc1->prefix[4] == 221.0);
		CHECK(g_rc1->prefix[5] == 251.0);
		forma_recycler_alloc_hook = oom_hook;
		g_oom_calls = 0;
		g_oom_fail_at = 1;
		CHECK(!forma_recycler_item_set_height(r4, forma_metric(79.0f)));
		CHECK(g_oom_calls == 1);
		CHECK(g_rc1->override_count == 2);
		CHECK(g_rc1->overrides[0].index == 2 && g_rc1->overrides[0].height == 77.0);
		CHECK(g_rc1->overrides[1].index == 3 && g_rc1->overrides[1].height == 78.0);
		CHECK(g_rc1->prefix[3] == 143.0);
		CHECK(g_rc1->prefix[4] == 221.0);
		CHECK(g_rc1->prefix[5] == 251.0);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(r4, &seen));
		/* height_fn — функция индекса: запись 4 после сдвигов датасета
		 * возвращает fn(4) (override'а нет; memmove-кэш — отдельная
		 * договорённость OPT-03, проверяется prefix-инвариантами). */
		CHECK(seen == 38.0f);
		forma_recycler_alloc_hook = NULL;

		/* Фаза 10a (D5): height_fn с fallback-записями; смена
		 * default_item_height инвалидирует heights-кэш (heights_default),
		 * следующий mutator пересчитывает fallback-высоты по новому
		 * default, override'ы сохраняются. */
		FormaRecyclerConfig cfg_fb;
		memset(&cfg_fb, 0, sizeof(cfg_fb));
		cfg_fb.height_fn = fn_height_fallback;
		CHECK(forma_recycler_set(g_recycler1, &cfg_fb));
		/* Базовая линия: refresh перечитывает кэш новой fn (записи 1 и 3 —
		 * fallback 24; записи 2 и 3 перекрыты override'ами 77/78). */
		CHECK(forma_recycler_refresh(g_recycler1));
		CHECK(g_rc1->heights[1] == 24.0);
		CHECK(g_rc1->prefix[2] == 54.0);
		CHECK(g_rc1->prefix[5] == 247.0);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(r2, &seen) && seen == 77.0f);
		CHECK(forma_recycler_item_get_height(r4, &seen) && seen == 38.0f);

		FormaRecyclerConfig cfg_def;
		memset(&cfg_def, 0, sizeof(cfg_def));
		cfg_def.default_item_height = forma_metric(40.0f);
		CHECK(forma_recycler_set(g_recycler1, &cfg_def));
		/* Смена default префикс не перестраивает (документированный
		 * контракт), но кэш обязан стать невалидным (heights_default). */
		CHECK(g_rc1->prefix[5] == 247.0);
		CHECK(g_rc1->heights[1] == 24.0);

		/* notify_changed вне fallback-диапазона: при невалидном кэше prefix
		 * перечитывается через height_of — fallback-записи получают новый
		 * default 40, override'ы сохраняются. Протухший кэш дал бы
		 * prefix[5] = 247 (старый fallback 24 в heights[1]). */
		CHECK(forma_recycler_notify_changed(g_recycler1, 0, 1));
		CHECK(g_rc1->prefix[2] == 70.0);
		CHECK(g_rc1->prefix[5] == 263.0);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(r2, &seen) && seen == 77.0f);
		CHECK(forma_recycler_item_get_height(r3, &seen) && seen == 78.0f);

		/* Полная согласованность после refresh: heights = [30,40,77,78,38].
		 * Spacer при refresh/notify_changed не синхронизируется мутатором:
		 * его позицию каждый кадр, до единственных потребителей (extent
		 * FloatLayout, scroll core), пересинхронизирует ensure_viewport из
		 * forma_recycler_total (prefix). Согласованность spacer на кадре
		 * проверяется в фазах 10c/10d; здесь spacer ещё держит значение
		 * прошлого flush — между мутацией и кадром его никто не читает. */
		CHECK(forma_recycler_refresh(g_recycler1));
		CHECK(g_rc1->heights[1] == 40.0);
		CHECK(g_rc1->prefix[3] == 147.0);
		CHECK(g_rc1->prefix[5] == 263.0);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(r2, &seen) && seen == 77.0f);
		CHECK(forma_recycler_item_get_height(r4, &seen) && seen == 38.0f);
		CHECK(r4->layout.height.mode == FORMA_SIZE_FIXED && r4->layout.height.value == 38.0f);
		CHECK(r4->position_y.value == 225.0f);

		/* Фаза 10b (D1): сброс height_fn в NULL при живых override'ах.
		 * heights_fn остаётся прежним — кэш невалиден; flush setter'а
		 * обязан пересчитать suffix префикса через height_of (override >
		 * default), а не арифметикой протухшего heights. */
		FormaRecyclerConfig cfg_null_fn;
		memset(&cfg_null_fn, 0, sizeof(cfg_null_fn));
		cfg_null_fn.height_userdata = (void *)1;
		CHECK(forma_recycler_set(g_recycler1, &cfg_null_fn));
		CHECK(g_rc1->height_fn == NULL);
		/* getter уже видит новый источник высоты: без fn и override —
		 * default 40 (fn-высота записи 4 была 38). */
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(r4, &seen) && seen == 40.0f);

		/* setter вне колбэков: flush. Невалидный кэш -> prefix_rebuild_from:
		 * prefix[5] = prefix[4] + override 80 = 305. Арифметика кэша дала бы
		 * 263 (heights[4] = 38 от прежней fn). */
		CHECK(forma_recycler_item_set_height(r4, forma_metric(80.0f)));
		CHECK(g_rc1->prefix[4] == 225.0);
		CHECK(g_rc1->prefix[5] == 305.0);
		CHECK(spacer_y(g_rc1) == 305.0);
		CHECK(r4->layout.height.mode == FORMA_SIZE_FIXED && r4->layout.height.value == 80.0f);
		CHECK(r4->position_y.value == 225.0f);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(r4, &seen) && seen == 80.0f);
		CHECK(forma_recycler_item_get_height(r2, &seen) && seen == 77.0f);
		CHECK(g_rc1->heights[4] == 38.0);

		/* refresh: полный пересчёт по height_of — fallback-высоты по
		 * default 40, override'ы на месте; кэш перезаполняется и
		 * становится валидным. */
		CHECK(forma_recycler_refresh(g_recycler1));
		CHECK(g_rc1->heights[0] == 40.0);
		CHECK(g_rc1->heights[1] == 40.0);
		CHECK(g_rc1->heights[2] == 77.0);
		CHECK(g_rc1->heights[3] == 78.0);
		CHECK(g_rc1->heights[4] == 80.0);
		CHECK(g_rc1->prefix[3] == 157.0);
		CHECK(g_rc1->prefix[5] == 315.0);
		CHECK(r4->layout.height.mode == FORMA_SIZE_FIXED && r4->layout.height.value == 80.0f);
		CHECK(r4->position_y.value == 235.0f);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(r2, &seen) && seen == 77.0f);

		/* Фаза 10c: изменение высот через height_fn (A -> B) и последующий
		 * notify_changed. Контракт: смена fn префикс не перестраивает;
		 * notify_changed при невалидном кэше пересчитывает prefix через
		 * height_of. Spacer мутатором не синхронизируется — согласованность
		 * с prefix total проверяется на кадре: ensure_viewport пересчитывает
		 * позицию spacer из forma_recycler_total до потребителей (extent
		 * FloatLayout, scroll core) в том же проходе рендера. */
		FormaRecyclerConfig cfg_fn_a;
		memset(&cfg_fn_a, 0, sizeof(cfg_fn_a));
		cfg_fn_a.height_fn = fn_height_a;
		CHECK(forma_recycler_set(g_recycler1, &cfg_fn_a));
		/* uniform -> variable: prefix материализуется сразу, spacer
		 * синхронизируется eagerly. Override'ы {2:77,3:78,4:80} на месте:
		 * 20 + 30 + 77 + 78 + 80 = 285. */
		CHECK(g_rc1->prefix[5] == 285.0);
		CHECK(spacer_y(g_rc1) == 285.0);

		FormaRecyclerConfig cfg_fn_b;
		memset(&cfg_fn_b, 0, sizeof(cfg_fn_b));
		cfg_fn_b.height_fn = fn_height_b;
		CHECK(forma_recycler_set(g_recycler1, &cfg_fn_b));
		/* A -> B: префикс не перестраивается (документированный контракт),
		 * heights-кэш невалиден. */
		CHECK(g_rc1->prefix[5] == 285.0);
		CHECK(g_rc1->heights[0] == 20.0);

		CHECK(forma_recycler_notify_changed(g_recycler1, 0, 1));
		/* prefix пересчитан через height_of: записи 0/1 получили высоты
		 * fn_b (25/30), override'ы сохранены: 25 + 30 + 77 + 78 + 80 = 290. */
		CHECK(g_rc1->prefix[2] == 55.0);
		CHECK(g_rc1->prefix[5] == 290.0);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(r2, &seen) && seen == 77.0f);
		CHECK(forma_recycler_item_get_height(r4, &seen) && seen == 80.0f);

		/* Кадр — момент, когда геометрия актуальна по контракту. */
		forma_window_render(window);
		CHECK(g_bind_fail == 0);
		CHECK(spacer_y(g_rc1) == 290.0);
		CHECK(g_rc1->prefix[5] == 290.0);
		{
			FormaWidget *root0 = instance_root(g_rc1, 0);
			CHECK(root0);
			CHECK(root0->position_y.value == 0.0f);
			CHECK(root0->layout.height.mode == FORMA_SIZE_FIXED && root0->layout.height.value == 25.0f);
			seen = -1.0f;
			CHECK(forma_recycler_item_get_height(root0, &seen) && seen == 25.0f);
		}
		CHECK(r2->position_y.value == 55.0f);
		CHECK(r2->layout.height.mode == FORMA_SIZE_FIXED && r2->layout.height.value == 77.0f);
		CHECK(r3->position_y.value == 132.0f);
		CHECK(r3->layout.height.mode == FORMA_SIZE_FIXED && r3->layout.height.value == 78.0f);
		CHECK(r4->position_y.value == 210.0f);
		CHECK(r4->layout.height.mode == FORMA_SIZE_FIXED && r4->layout.height.value == 80.0f);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(r3, &seen) && seen == 78.0f);

		/* Фаза 10d: изменение высот через height_fn (B -> A) и последующий
		 * refresh — полный пересчёт heights/prefix; spacer согласован на
		 * кадре. */
		CHECK(forma_recycler_set(g_recycler1, &cfg_fn_a));
		CHECK(g_rc1->prefix[5] == 290.0);
		CHECK(forma_recycler_refresh(g_recycler1));
		CHECK(g_rc1->heights[0] == 20.0);
		CHECK(g_rc1->heights[1] == 30.0);
		CHECK(g_rc1->heights[2] == 77.0);
		CHECK(g_rc1->heights[3] == 78.0);
		CHECK(g_rc1->heights[4] == 80.0);
		CHECK(g_rc1->prefix[3] == 127.0);
		CHECK(g_rc1->prefix[5] == 285.0);
		CHECK(r2->position_y.value == 50.0f);
		CHECK(r2->layout.height.mode == FORMA_SIZE_FIXED && r2->layout.height.value == 77.0f);
		CHECK(r4->position_y.value == 205.0f);
		CHECK(r4->layout.height.mode == FORMA_SIZE_FIXED && r4->layout.height.value == 80.0f);

		forma_window_render(window);
		CHECK(g_bind_fail == 0);
		CHECK(spacer_y(g_rc1) == 285.0);
		CHECK(g_rc1->prefix[5] == 285.0);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(r2, &seen) && seen == 77.0f);
		CHECK(forma_recycler_item_get_height(r4, &seen) && seen == 80.0f);

		/* Окно 1 отработало: следующие фазы — по одному живому окну. */
		forma_window_set_root(window, NULL);
		forma_window_destroy(window);
		window = NULL;
		g_window = NULL;
		g_recycler1 = NULL;
		g_rc1 = NULL;
		g_child_probe = NULL;

		/* Фаза 11: uniform-режим — первый override материализует массивы;
		 * смена default_item_height не трогает override. */
		window2 = forma_window_create(forma_window_config(
			.title = "recycler item uniform", .width = 400, .height = 300
		));
		CHECK(window2);
		FormaFont *font2 = forma_font_load(window2, "fonts/sharetech.otf", 18.0f);
		CHECK(font2 && forma_window_set_font(window2, font2));
		FormaWidget *root_u = forma_box_create(window2, forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
		));
		CHECK(root_u && forma_window_set_root(window2, root_u));
		g_window = window2;
		recycler2 = forma_recycler_create(window2, forma_recycler_config(
			.width = forma_size_fill(), .height = forma_size_fill()
		));
		CHECK(recycler2 && forma_widget_add(root_u, recycler2));
		CHECK(forma_recycler_add_template(recycler2, &tmpl));
		rc2 = (FormaRecycler *)recycler2;
		CHECK(forma_recycler_set_count(recycler2, 30));
		g_phase = 10;
		forma_window_render(window2);
		g_phase = 0;
		CHECK(g_bind_fail == 0);
		CHECK(rc2->prefix && rc2->heights);
		CHECK(rc2->prefix[2] == 68.0);
		CHECK(rc2->prefix[30] == 740.0);
		CHECK(rc2->override_count == 1);
		FormaWidget *u_root1 = instance_root(rc2, 1);
		CHECK(u_root1);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(u_root1, &seen));
		CHECK(seen == 44.0f);

		FormaRecyclerConfig set_cfg;
		memset(&set_cfg, 0, sizeof(set_cfg));
		set_cfg.default_item_height = forma_metric(40.0f);
		CHECK(forma_recycler_set(recycler2, &set_cfg));
		CHECK(rc2->prefix[2] == 84.0);
		CHECK(rc2->prefix[30] == 1204.0);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(u_root1, &seen));
		CHECK(seen == 44.0f);
		g_window = NULL;
		forma_window_set_root(window2, NULL);
		forma_window_destroy(window2);
		window2 = NULL;

		/* Фаза 12: OOM материализации (heights-резерв) — setter false,
		 * override'ов нет, getter видит default; повторный setter после
		 * снятия отказа дозаполняет массивы. */
		window3 = forma_window_create(forma_window_config(
			.title = "recycler item oom", .width = 400, .height = 300
		));
		CHECK(window3);
		FormaFont *font3 = forma_font_load(window3, "fonts/sharetech.otf", 18.0f);
		CHECK(font3 && forma_window_set_font(window3, font3));
		FormaWidget *root_oom = forma_box_create(window3, forma_box_config(
			.width = forma_size_fill(), .height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
		));
		CHECK(root_oom && forma_window_set_root(window3, root_oom));
		g_window = window3;
		recycler3 = forma_recycler_create(window3, forma_recycler_config(
			.width = forma_size_fill(), .height = forma_size_fill()
		));
		CHECK(recycler3 && forma_widget_add(root_oom, recycler3));
		CHECK(forma_recycler_add_template(recycler3, &tmpl));
		rc3 = (FormaRecycler *)recycler3;
		CHECK(forma_recycler_set_count(recycler3, 10));
		forma_window_render(window3);
		FormaWidget *o_root3 = instance_root(rc3, 3);
		CHECK(o_root3);
		forma_recycler_alloc_hook = oom_hook;
		g_oom_calls = 0;
		g_oom_fail_at = 3;
		CHECK(!forma_recycler_item_set_height(o_root3, forma_metric(50.0f)));
		/* Отказ heights-резерва внутри материализации: данных нет
		 * (override_count == 0, heights NULL); резерв override'ов мог успеть
		 * вырасти — рост ёмкости данных не меняет. */
		CHECK(rc3->override_count == 0 && rc3->heights == NULL);
		seen = -1.0f;
		CHECK(forma_recycler_item_get_height(o_root3, &seen));
		CHECK(seen == 24.0f);
		g_oom_fail_at = 0;
		CHECK(forma_recycler_item_set_height(o_root3, forma_metric(50.0f)));
		CHECK(rc3->override_count == 1);
		CHECK(rc3->prefix[4] == 122.0);
		CHECK(rc3->prefix[10] == 266.0);
		forma_recycler_alloc_hook = NULL;
		g_window = NULL;

		printf("recycler_item_height: PASS\n");
		code = 0;
	} while (0);
out:
	if (code != 0) printf("recycler_item_height: FAILED\n");
	g_phase = 0;
	g_window = NULL;
	forma_recycler_alloc_hook = NULL;
	if (window3) {
		forma_window_set_root(window3, NULL);
		forma_window_destroy(window3);
	}
	if (window2) {
		forma_window_set_root(window2, NULL);
		forma_window_destroy(window2);
	}
	if (window) {
		forma_window_set_root(window, NULL);
		forma_window_destroy(window);
	}
	return code;
}
