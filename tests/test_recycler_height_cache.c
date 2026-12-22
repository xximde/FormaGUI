/* OPT-03: heights-кэш variable-height RecyclerView.
 *
 * Модель данных контракта: высота принадлежит СОДЕРЖИМОМУ записи и
 * движется вместе с ней при notify_inserted/notify_removed (fn читает
 * датасет по индексу; вставка/удаление сдвигают содержимое, не меняя
 * высоты существующих записей). Тест симулирует датасет массивом D[]:
 * height_fn возвращает D[index], мутации датасета выполняет тест.
 *
 * Локальные мутации при валидном кэше перечитывают высоты только
 * затронутого диапазона (счётчик height_fn):
 *   notify_removed  — 0 вызовов (высоты сдвинутых записей переносятся
 *                     memmove),
 *   notify_inserted — count новых записей,
 *   notify_changed  — count перечитанных высот,
 *   set_count рост  — только новые записи; усечение — 0 (set_count
 *                     GEOMETRY-ONLY).
 * Смена height_fn инвалидирует кэш целиком: следующая мутация перечитывает
 * высоты по прежней семантике (notify_changed — все записи >= index).
 * Геометрия сверяется префиксными инвариантами против ожидаемых сумм D[].
 *
 * usage: test_recycler_height_cache
 * exit: 0 = pass, >0 = код упавшей проверки
 */
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/components/recycler/forma_recycler_internal.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("recycler_height_cache: FAIL %s (line %d)\n", #cond, __LINE__); \
	goto out; \
} } while (0)

#define DATASET_MAX 1500

/* Симулируемый датасет пользователя: height_fn читает его по индексу. */
static double dataset[DATASET_MAX];
static unsigned long long h_calls;

static float counting_height(uint64_t index, void *userdata) {
	(void)userdata;
	h_calls++;
	return (float)dataset[index];
}
static float counting_height_alt(uint64_t index, void *userdata) {
	(void)userdata;
	h_calls++;
	return 30.0f + (float)(index % 5u) * 3.0f;
}

static double base_height(uint64_t index) {
	return 20.0 + (double)(index % 7u) * 4.0;
}

static FormaWindow *g_window;
static FormaWidget *make_row(unsigned template_id, void *userdata) {
	(void)template_id; (void)userdata;
	return forma_label_create(g_window, forma_label_config(.text = forma_string("row")));
}
static void bind_row(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item; (void)index; (void)userdata;
}

int forma_test_entry_test_recycler_height_cache(int argc, char **argv) {
    (void)argc; (void)argv;
	int code = 100;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("recycler height cache"), .width = 800, .height = 600
	));
	if (!window) { printf("recycler_height_cache: FAIL window_create\n"); return code; }
	g_window = window;
	FormaWidget *recycler_widget = NULL;
	do {
		FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
		CHECK(font && forma_window_set_font(window, font));

		FormaWidget *root = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
		));
		CHECK(root && forma_window_set_root(window, root));

		FormaRecyclerTemplate tmpl;
		memset(&tmpl, 0, sizeof(tmpl));
		tmpl.template_id = 1;
		tmpl.create = make_row;
		tmpl.bind = bind_row;
		recycler_widget = forma_recycler_create(window, forma_recycler_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.height_fn = counting_height
		));
		CHECK(recycler_widget && forma_widget_add(root, recycler_widget));
		CHECK(forma_recycler_add_template(recycler_widget, &tmpl));

		FormaRecycler *rc = (FormaRecycler *)recycler_widget;

		/* Датасет: 1000 записей с базовыми высотами. Материализация —
		 * полный перезапрос. */
		for (uint64_t i = 0; i < 1000; i++) dataset[i] = base_height(i);
		h_calls = 0;
		CHECK(forma_recycler_set_count(recycler_widget, 1000));
		CHECK(h_calls == 1000);
		forma_window_render(window);

		/* Пользователь удаляет записи [900, 905): содержимое сдвигается,
		 * высоты записей не меняются. Библиотека переносит heights memmove:
		 * 0 вызовов height_fn. */
		double p900 = rc->prefix[900], p905 = rc->prefix[905], p1000 = rc->prefix[1000];
		memmove(dataset + 900, dataset + 905, (1000 - 905) * sizeof(double));
		h_calls = 0;
		CHECK(forma_recycler_notify_removed(recycler_widget, 900, 5));
		CHECK(h_calls == 0);
		CHECK(rc->item_count == 995);
		CHECK(rc->prefix[900] == p900);
		CHECK(rc->prefix[995] == p1000 - (p905 - p900));

		/* Пользователь вставляет 2 записи с высотами 41/27 на позиции 10.
		 * Перезапрос — только новые записи. */
		double p10 = rc->prefix[10], p995 = rc->prefix[995];
		memmove(dataset + 12, dataset + 10, (995 - 10) * sizeof(double));
		dataset[10] = 41.0;
		dataset[11] = 27.0;
		h_calls = 0;
		CHECK(forma_recycler_notify_inserted(recycler_widget, 10, 2));
		CHECK(h_calls == 2);
		CHECK(rc->item_count == 997);
		CHECK(rc->prefix[10] == p10);
		CHECK(rc->prefix[12] == p10 + 41.0 + 27.0);
		CHECK(rc->prefix[997] == p995 + 41.0 + 27.0);

		/* Пользователь меняет содержимое записей [20, 23) — высоты
		 * перечитываются (3 вызова), префикс за диапазоном — арифметика. */
		double p20 = rc->prefix[20], p997 = rc->prefix[997];
		double delta = (50.0 + 26.0 + 33.0) - (dataset[20] + dataset[21] + dataset[22]);
		dataset[20] = 50.0;
		dataset[21] = 26.0;
		dataset[22] = 33.0;
		h_calls = 0;
		CHECK(forma_recycler_notify_changed(recycler_widget, 20, 3));
		CHECK(h_calls == 3);
		CHECK(rc->item_count == 997);
		CHECK(rc->prefix[20] == p20);
		CHECK(rc->prefix[997] == p997 + delta);

		/* set_count рост: датасет расширяется новыми записями. */
		double sum_tail = 0.0;
		for (uint64_t i = 997; i < 1500; i++) { dataset[i] = base_height(i); sum_tail += dataset[i]; }
		h_calls = 0;
		CHECK(forma_recycler_set_count(recycler_widget, 1500));
		CHECK(h_calls == 1500 - 997);
		CHECK(rc->prefix[1500] == p997 + delta + sum_tail);

		/* set_count усечение: GEOMETRY-ONLY, 0 вызовов. */
		double p500 = rc->prefix[500];
		h_calls = 0;
		CHECK(forma_recycler_set_count(recycler_widget, 500));
		CHECK(h_calls == 0);
		CHECK(rc->item_count == 500);
		CHECK(rc->prefix[500] == p500);

		forma_window_render(window);

		/* Смена height_fn инвалидирует кэш целиком: notify_changed
		 * перечитывает все записи >= index (прежняя семантика
		 * prefix_rebuild_from); высоты теперь alt-формулы. */
		FormaRecyclerConfig swap;
		memset(&swap, 0, sizeof(swap));
		swap.height_fn = counting_height_alt;
		CHECK(forma_recycler_set(recycler_widget, &swap));
		h_calls = 0;
		CHECK(forma_recycler_notify_changed(recycler_widget, 0, 1));
		CHECK(h_calls == 500);
		double sum_alt = 0.0;
		for (uint64_t i = 0; i < 500; i++) sum_alt += 30.0 + (double)(i % 5u) * 3.0;
		CHECK(rc->prefix[500] == sum_alt);

		/* refresh: полный перезапрос по контракту. */
		h_calls = 0;
		CHECK(forma_recycler_refresh(recycler_widget));
		CHECK(h_calls == 500);
		CHECK(rc->prefix[500] == sum_alt);

		/* После refresh кэш снова валиден: удаление снова 0 вызовов. */
		double p5 = rc->prefix[5], p_end = rc->prefix[500];
		h_calls = 0;
		CHECK(forma_recycler_notify_removed(recycler_widget, 0, 5));
		CHECK(h_calls == 0);
		CHECK(rc->item_count == 495);
		CHECK(rc->prefix[495] == p_end - (p5 - rc->prefix[0]));

		forma_window_render(window);

		printf("recycler_height_cache: PASS\n");
		code = 0;
	} while (0);
out:
	if (code != 0) {
		printf("recycler_height_cache: FAILED\n");
		code = 100;
	}
	g_window = NULL;
	forma_window_set_root(window, NULL);
	forma_window_destroy(window);
	return code;
}
