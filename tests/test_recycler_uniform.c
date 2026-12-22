#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <forma/forma.h>
#include "core/components/recycler/forma_recycler_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * P05: uniform-высотный recycler (height_fn == NULL) живёт без prefix-массива:
 * set_count O(1), геометрия записей арифметическая. Дифференциал против
 * variable-пути с height_fn-константой; переход uniform -> variable через
 * forma_recycler_set материализует префикс.
 */

static FormaWindow *g_window;

static FormaWidget *u_create(unsigned template_id, void *userdata) {
	(void)template_id;
	FormaWindow *window = userdata;
	return forma_label_create(window, forma_label_config(
		.text = forma_string("x"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(0.0f)));
}

static void u_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item; (void)index; (void)userdata;
}

static float u_height_fn(uint64_t index, void *userdata) {
	(void)index; (void)userdata;
	return 24.0f;
}

static float u_height_varied(uint64_t index, void *userdata) {
	(void)userdata;
	return (float)(10 + (index % 7) * 5);
}

/* Привязанные позиции attached-экземпляров относительно начала Recycler:
 * bounds захвачены последним кадром, позиции главной оси материализуются
 * рендером (курсор Box), а не хранятся как hints. */
static int u_collect_positions(FormaWidget *recycler, double *out_index, double *out_y, size_t max, size_t *out_count) {
	FormaRecycler *rec = (FormaRecycler *)recycler;
	FormaRect rec_rect;
	if (!forma_widget_get_bounds(recycler, &rec_rect)) return 4;
	*out_count = 0;
	for (uint32_t i = 0; i < rec->instance_count; i++) {
		const FormaRecyclerInstance *inst = &rec->instances[i];
		if (!inst->attached) continue;
		if (*out_count >= max) return 1;
		if (!inst->root) return 2;
		FormaRect rect;
		if (!forma_widget_get_bounds(inst->root, &rect)) return 3;
		out_index[*out_count] = (double)inst->index;
		out_y[*out_count] = (double)rect.y - (double)rec_rect.y;
		(*out_count)++;
	}
	return 0;
}

static int u_check_uniform(void) {
	FormaWidget *root = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	FormaWidget *recycler = forma_recycler_create(g_window, forma_recycler_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(120.0f),
		.default_item_height = forma_metric(24.0f),
		/* overscan 0: диапазон привязки совпадает с видимым окном, проверки
		 * нижних границ индексов точны. */
		.overscan = forma_metric(0.0f)));
	if (!root || !recycler || !forma_window_set_root(g_window, root) || !forma_widget_add(root, recycler))
		return 1;
	FormaRecyclerTemplate tpl = {.template_id = 1u, .create = u_create, .bind = u_bind, .userdata = g_window};
	if (!forma_recycler_add_template(recycler, &tpl)) return 2;

	/* set_count(1M) на uniform-пути не выделяет prefix: O(1) память. */
	if (!forma_recycler_set_count(recycler, 1000000u)) return 3;
	FormaRecycler *rec = (FormaRecycler *)recycler;
	if (rec->prefix != NULL || rec->prefix_capacity != 0) {
		fprintf(stderr, "uniform prefix allocated: %p cap %llu\n",
			(void *)rec->prefix, (unsigned long long)rec->prefix_capacity);
		return 4;
	}

	forma_window_render(g_window);
	/* V = 120/24 = 5 записей с нулевого индекса. */
	if (rec->instance_count < 5u) return 5;
	for (uint32_t i = 0; i < rec->instance_count; i++) {
		const FormaRecyclerInstance *inst = &rec->instances[i];
		if (!inst->attached || inst->index >= 5u) continue;
		if (!inst->root) return 6;
		FormaRect rect;
		if (!forma_widget_get_bounds(inst->root, &rect)) return 6;
		double expected = (double)inst->index * 24.0;
		if (fabs((double)rect.y - expected) > 0.01) {
			fprintf(stderr, "uniform top %f expected %f\n", rect.y, expected);
			return 7;
		}
	}

	/* Прыжок в конец списка: арифметика больших индексов без prefix. */
	if (!forma_recycler_scroll_to(recycler, 999990u)) return 8;
	forma_window_render(g_window);
	double jump_offset = (double)rec->box.scroll.offset.y;
	for (uint32_t i = 0; i < rec->instance_count; i++) {
		const FormaRecyclerInstance *inst = &rec->instances[i];
		if (!inst->attached) continue;
		if (inst->index < 999990u) {
			fprintf(stderr, "jump end: bound stale index %llu\n", (unsigned long long)inst->index);
			return 9;
		}
		if (!inst->root) { fprintf(stderr, "jump: null root idx %llu\n", (unsigned long long)inst->index); return 10; }
		FormaRect rect;
		if (!forma_widget_get_bounds(inst->root, &rect)) { fprintf(stderr, "jump: bounds false idx %llu\n", (unsigned long long)inst->index); return 10; }
		double expected = (double)inst->index * 24.0 - jump_offset;
		if (fabs((double)rect.y - expected) > 0.01) { fprintf(stderr, "jump: y %.4f expected %.4f idx %llu off %.4f\n", rect.y, expected, (unsigned long long)inst->index, jump_offset); return 10; }
	}

	/* Spacer в конце виртуальной высоты 24M. */
	if (!forma_recycler_scroll_to(recycler, 0u)) return 11;
	forma_window_render(g_window);
	return 0;
}

/* Дифференциал: uniform (default 24) и height_fn-константа 24 дают одну
 * геометрию при одинаковых прыжках. */
static int u_check_differential(void) {
	FormaWidget *root = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	FormaWidget *uniform_rc = forma_recycler_create(g_window, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.default_item_height = forma_metric(24.0f)));
	FormaWidget *variable_rc = forma_recycler_create(g_window, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = u_height_fn));
	if (!root || !uniform_rc || !variable_rc ||
		!forma_window_set_root(g_window, root) ||
		!forma_widget_add(root, uniform_rc) || !forma_widget_add(root, variable_rc))
		return 1;
	FormaRecyclerTemplate tpl = {.template_id = 1u, .create = u_create, .bind = u_bind, .userdata = g_window};
	if (!forma_recycler_add_template(uniform_rc, &tpl) ||
		!forma_recycler_add_template(variable_rc, &tpl)) return 2;
	if (!forma_recycler_set_count(uniform_rc, 5000u) ||
		!forma_recycler_set_count(variable_rc, 5000u)) return 3;

	static const uint64_t jumps[] = {0, 17, 1337, 4096, 4990};
	for (size_t j = 0; j < sizeof(jumps) / sizeof(jumps[0]); j++) {
		if (!forma_recycler_scroll_to(uniform_rc, jumps[j]) ||
			!forma_recycler_scroll_to(variable_rc, jumps[j])) return 4;
		forma_window_render(g_window);

		double idx_a[64], y_a[64], idx_b[64], y_b[64];
		size_t n_a = 0, n_b = 0;
		if (u_collect_positions(uniform_rc, idx_a, y_a, 64, &n_a)) return 5;
		if (u_collect_positions(variable_rc, idx_b, y_b, 64, &n_b)) return 5;
		if (n_a != n_b || n_a == 0) {
			fprintf(stderr, "diff jump %zu: attached %zu vs %zu\n", j, n_a, n_b);
			return 6;
		}
		for (size_t i = 0; i < n_a; i++) {
			if (idx_a[i] != idx_b[i] || fabs(y_a[i] - y_b[i]) > 0.01) {
				fprintf(stderr, "diff jump %zu pos %zu: (%.3f,%.3f) vs (%.3f,%.3f)\n",
					j, i, idx_a[i], y_a[i], idx_b[i], y_b[i]);
				return 7;
			}
		}
	}
	return 0;
}

/* Переход uniform -> variable через forma_recycler_set. */
static int u_check_transition(void) {
	FormaWidget *root = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	FormaWidget *recycler = forma_recycler_create(g_window, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(200.0f),
		.default_item_height = forma_metric(24.0f)));
	if (!root || !recycler || !forma_window_set_root(g_window, root) || !forma_widget_add(root, recycler))
		return 1;
	FormaRecyclerTemplate tpl = {.template_id = 1u, .create = u_create, .bind = u_bind, .userdata = g_window};
	if (!forma_recycler_add_template(recycler, &tpl)) return 2;
	if (!forma_recycler_set_count(recycler, 1000u)) return 3;
	forma_window_render(g_window);
	FormaRecycler *rec = (FormaRecycler *)recycler;
	if (rec->prefix != NULL) return 4;

	if (!forma_recycler_set(recycler, forma_recycler_config(.height_fn = u_height_varied))) return 5;
	if (rec->prefix == NULL || rec->prefix_capacity < 1001u) return 6;
	forma_window_render(g_window);
	for (uint32_t i = 0; i < rec->instance_count; i++) {
		const FormaRecyclerInstance *inst = &rec->instances[i];
		if (!inst->attached || !inst->root) continue;
		FormaRect rect;
		if (!forma_widget_get_bounds(inst->root, &rect)) continue;
		double expected = 0.0;
		for (uint64_t k = 0; k < inst->index; k++) expected += (double)u_height_varied(k, NULL);
		if (fabs((double)rect.y - expected) > 0.01) return 7;
	}

	/* Обратный сценарий не поддержан API (height_fn не сбрасывается) —
	 * документировано в forma_recycler_set. */
	return 0;
}

/* SONUS D02: пустой recycler (item_count == 0) переходит uniform -> variable:
 * резерв prefix обязателен даже без записей - prefix[0] член массива,
 * prefix_rebuild пишет его безусловно. Ранее: NULL-write при refresh. */
static int u_check_empty_transition(void) {
	FormaWidget *root = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	FormaWidget *recycler = forma_recycler_create(g_window, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(120.0f),
		.default_item_height = forma_metric(24.0f)));
	if (!root || !recycler || !forma_window_set_root(g_window, root) || !forma_widget_add(root, recycler))
		return 1;
	FormaRecyclerTemplate tpl = {.template_id = 1u, .create = u_create, .bind = u_bind, .userdata = g_window};
	if (!forma_recycler_add_template(recycler, &tpl)) return 2;
	FormaRecycler *rec = (FormaRecycler *)recycler;
	if (rec->item_count != 0 || rec->prefix != NULL) return 3;

	/* Переход на variable при пустом списке: prefix материализуется
	 * (минимум prefix[0]), refresh не пишет через NULL. */
	if (!forma_recycler_set(recycler, forma_recycler_config(.height_fn = u_height_varied))) return 4;
	if (rec->prefix == NULL) return 5;
	if (!forma_recycler_refresh(recycler)) return 6;

	/* Последующее добавление элементов: префикс и геометрия корректны. */
	if (!forma_recycler_set_count(recycler, 10u)) return 7;
	forma_window_render(g_window);
	if (rec->instance_count == 0u) return 8;
	for (uint32_t i = 0; i < rec->instance_count; i++) {
		const FormaRecyclerInstance *inst = &rec->instances[i];
		if (!inst->attached || !inst->root) continue;
		FormaRect rect;
		if (!forma_widget_get_bounds(inst->root, &rect)) continue;
		double expected = 0.0;
		for (uint64_t k = 0; k < inst->index; k++) expected += (double)u_height_varied(k, NULL);
		if (fabs((double)rect.y - expected) > 0.01) return 9;
	}
	return 0;
}

/* SONUS D04: uniform-режим, insert/remove и смена default_item_height
 * обновляют физическую геометрию привязанных экземпляров независимо от
 * height_fn. */
static int u_check_uniform_geometry(void) {
	FormaWidget *root = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	FormaWidget *recycler = forma_recycler_create(g_window, forma_recycler_config(
		.size.width = forma_size_fixed(100.0f), .size.height = forma_size_fixed(200.0f),
		.default_item_height = forma_metric(24.0f),
		.overscan = forma_metric(0.0f)));
	if (!root || !recycler || !forma_window_set_root(g_window, root) || !forma_widget_add(root, recycler))
		return 1;
	FormaRecyclerTemplate tpl = {.template_id = 1u, .create = u_create, .bind = u_bind, .userdata = g_window};
	if (!forma_recycler_add_template(recycler, &tpl)) return 2;
	if (!forma_recycler_set_count(recycler, 100u)) return 3;
	forma_window_render(g_window);
	FormaRecycler *rec = (FormaRecycler *)recycler;
	if (rec->instance_count < 4u) return 4;

	/* Insert в начало: все привязанные индексы сдвигаются, физические
	 * позиции обязаны переехать (sync рендера их пропускает). */
	if (!forma_recycler_notify_inserted(recycler, 0, 1)) return 5;
	forma_window_render(g_window);
	for (uint32_t i = 0; i < rec->instance_count; i++) {
		const FormaRecyclerInstance *inst = &rec->instances[i];
		if (!inst->attached || inst->index >= 100u) continue;
		if (!inst->root) return 6;
		FormaRect rect;
		if (!forma_widget_get_bounds(inst->root, &rect)) return 6;
		double expected = (double)inst->index * 24.0;
		if (fabs((double)rect.y - expected) > 0.01) {
			fprintf(stderr, "insert: index %llu y %f expected %f\n",
				(unsigned long long)inst->index, rect.y, expected);
			return 7;
		}
	}

	/* Remove из начала: обратный сдвиг. */
	if (!forma_recycler_notify_removed(recycler, 0, 1)) return 8;
	forma_window_render(g_window);
	for (uint32_t i = 0; i < rec->instance_count; i++) {
		const FormaRecyclerInstance *inst = &rec->instances[i];
		if (!inst->attached || inst->index >= 99u) continue;
		double expected = (double)inst->index * 24.0;
		if (!inst->root) return 9;
		FormaRect rect;
		if (!forma_widget_get_bounds(inst->root, &rect)) return 9;
		if (fabs((double)rect.y - expected) > 0.01) return 9;
	}

	/* Смена default_item_height 24 -> 48: set перепозиционирует привязанные
	 * экземпляры и высоты сам; refresh повторяет то же состояние. */
	if (!forma_recycler_set(recycler, forma_recycler_config(
			.default_item_height = forma_metric(48.0f)))) return 10;
	forma_window_render(g_window);
	for (uint32_t i = 0; i < rec->instance_count; i++) {
		const FormaRecyclerInstance *inst = &rec->instances[i];
		if (!inst->attached || inst->index >= 99u) continue;
		double expected_y = (double)inst->index * 48.0;
		if (!inst->root) return 11;
		FormaRect rect;
		if (!forma_widget_get_bounds(inst->root, &rect)) return 11;
		if (fabs((double)rect.y - expected_y) > 0.01) return 11;
		if (fabs(inst->root->dimensions.height.value - 48.0f) > 0.01) return 12;
	}
	if (!forma_recycler_refresh(recycler)) return 13;
	forma_window_render(g_window);
	for (uint32_t i = 0; i < rec->instance_count; i++) {
		const FormaRecyclerInstance *inst = &rec->instances[i];
		if (!inst->attached || inst->index >= 99u) continue;
		double expected_y = (double)inst->index * 48.0;
		if (!inst->root) return 14;
		FormaRect rect;
		if (!forma_widget_get_bounds(inst->root, &rect)) return 14;
		if (fabs((double)rect.y - expected_y) > 0.01) return 14;
		if (fabs(inst->root->dimensions.height.value - 48.0f) > 0.01) return 15;
	}
	return 0;
}

int forma_test_entry_test_recycler_uniform(int argc, char **argv) {
    (void)argc; (void)argv;
	g_window = forma_window_create(forma_window_config(
		.title = forma_string("P05 recycler uniform metadata"), .width = 400, .height = 600
	));
	if (!g_window) return 1;
	FormaFont *font = forma_font_load(g_window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(g_window, font)) { forma_window_destroy(g_window); return 2; }

	int rc = u_check_uniform();
	if (rc) { fprintf(stderr, "u_check_uniform FAIL %d\n", rc); forma_window_destroy(g_window); return rc; }
	rc = u_check_differential();
	if (rc) { fprintf(stderr, "u_check_differential FAIL %d\n", rc); forma_window_destroy(g_window); return 20 + rc; }
	rc = u_check_transition();
	if (rc) { fprintf(stderr, "u_check_transition FAIL %d\n", rc); forma_window_destroy(g_window); return 40 + rc; }
	rc = u_check_empty_transition();
	if (rc) { fprintf(stderr, "u_check_empty_transition FAIL %d\n", rc); forma_window_destroy(g_window); return 60 + rc; }
	rc = u_check_uniform_geometry();
	if (rc) { fprintf(stderr, "u_check_uniform_geometry FAIL %d\n", rc); forma_window_destroy(g_window); return 80 + rc; }
	forma_window_destroy(g_window);
	puts("OK recycler uniform metadata: no prefix array, O(1) set_count, geometry parity with height_fn constant, uniform->variable transition");
	return 0;
}
