#include <stdio.h>
#include <stdlib.h>

#include <forma/forma.h>
#include "core/components/recycler/forma_recycler_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * P04: синхронизация recycler с indexed-путём (bound_slots + free-цепочки)
 * на большом V × P. Равномерная высота 1px даёт ~600 видимых экземпляров,
 * прыжки scroll_to + notify-мутации гоняют переиспользование пула. Инвариант
 * после каждого кадра: attached-экземпляры покрывают [min..max] без пропусков
 * и дублей, template_id каждого равен template_for(index), pool в пределах
 * max_instances.
 */

#define ITEM_H 1.0f
#define ITEM_COUNT 30000u
#define MAX_INSTANCES 3000u
#define JUMPS 30

static FormaWindow *g_window;

static FormaWidget *scale_create(unsigned template_id, void *userdata) {
	(void)template_id;
	FormaWindow *window = userdata;
	return forma_label_create(window, forma_label_config(
		.text = forma_string("x"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ITEM_H)));
}

static void scale_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item; (void)index; (void)userdata;
}

static unsigned scale_template_for(uint64_t index, void *userdata) {
	(void)userdata;
	return (unsigned)(index % 4u) + 1u;
}

static int scale_check_invariants(FormaWidget *recycler, const char *stage) {
	/* Тест сам передаёт recycler-виджет; каст без klass-проверки. */
	FormaRecycler *rec = (FormaRecycler *)recycler;
	if (!rec) return 1;

	uint64_t lo = 0, hi = 0;
	uint32_t attached = 0, pooled = 0;
	int first = 1;
	for (uint32_t i = 0; i < rec->instance_count; i++) {
		const FormaRecyclerInstance *inst = &rec->instances[i];
		if (inst->attached) {
			attached++;
			if (first || inst->index < lo) lo = inst->index;
			if (first || inst->index > hi) hi = inst->index;
			first = 0;
		} else {
			pooled++;
		}
	}
	if (attached == 0) { fprintf(stderr, "%s: no attached instances\n", stage); return 2; }
	if (hi - lo + 1 != (uint64_t)attached) {
		fprintf(stderr, "%s: range %llu..%llu covers %llu, attached %u\n", stage,
			(unsigned long long)lo, (unsigned long long)hi,
			(unsigned long long)(hi - lo + 1), attached);
		return 3;
	}
	if (pooled > MAX_INSTANCES) {
		fprintf(stderr, "%s: pooled %u exceeds max_instances\n", stage, pooled);
		return 4;
	}

	/* Побитовое покрытие диапазона: ни пропусков, ни дублей. */
	size_t bytes = (size_t)(hi - lo + 7) / 8 + 1;
	unsigned char *seen = calloc(bytes, 1);
	if (!seen) return 5;
	int rc = 0;
	for (uint32_t i = 0; i < rec->instance_count && !rc; i++) {
		const FormaRecyclerInstance *inst = &rec->instances[i];
		if (!inst->attached) continue;
		if (inst->template_id != (unsigned)(inst->index % 4u) + 1u) {
			fprintf(stderr, "%s: index %llu has template %u expected %u\n", stage,
				(unsigned long long)inst->index, inst->template_id,
				(unsigned)(inst->index % 4u) + 1u);
			rc = 6;
			break;
		}
		uint64_t bit = inst->index - lo;
		if (seen[bit / 8] & (unsigned char)(1u << (bit % 8))) {
			fprintf(stderr, "%s: duplicate binding of index %llu\n", stage,
				(unsigned long long)inst->index);
			rc = 7;
			break;
		}
		seen[bit / 8] |= (unsigned char)(1u << (bit % 8));
	}
	free(seen);
	return rc;
}

int forma_test_entry_test_recycler_sync_scale(int argc, char **argv) {
    (void)argc; (void)argv;
	g_window = forma_window_create(forma_window_config(
		.title = forma_string("P04 recycler sync scale"), .width = 400, .height = 600
	));
	if (!g_window) return 1;
	FormaFont *font = forma_font_load(g_window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(g_window, font)) { forma_window_destroy(g_window); return 2; }

	FormaWidget *root = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	FormaWidget *recycler = forma_recycler_create(g_window, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.default_item_height = forma_metric(ITEM_H),
		.template_fn = scale_template_for,
		.template_userdata = NULL,
		.max_instances = forma_count(MAX_INSTANCES)
	));
	if (!root || !recycler || !forma_window_set_root(g_window, root) || !forma_widget_add(root, recycler)) {
		forma_window_destroy(g_window);
		return 3;
	}

	for (unsigned t = 1; t <= 4; t++) {
		FormaRecyclerTemplate tpl = {
			.template_id = t,
			.create = scale_create,
			.bind = scale_bind,
			.userdata = g_window
		};
		if (!forma_recycler_add_template(recycler, &tpl)) { forma_window_destroy(g_window); return 4; }
	}
	if (!forma_recycler_set_count(recycler, ITEM_COUNT)) { forma_window_destroy(g_window); return 5; }

	forma_window_render(g_window);
	int rc = scale_check_invariants(recycler, "initial");
	if (rc) { forma_window_destroy(g_window); return 10 + rc; }

	srand(0x5C43E3u);
	uint64_t index = 0;
	for (int jump = 0; jump < JUMPS; jump++) {
		unsigned action = (unsigned)rand() % 10u;
		if (action < 7) {
			/* 70% прыжки: половина близкие, половина через весь список. */
			index = (rand() % 2) ? (index + 1u + (uint64_t)(rand() % 40u))
			                     : ((uint64_t)rand() * 32768u + rand()) % ITEM_COUNT;
			if (!forma_recycler_scroll_to(recycler, index)) { rc = 1; break; }
		} else if (action == 7) {
			uint64_t at = ((uint64_t)rand() * 32768u + rand()) % (ITEM_COUNT - 10u);
			if (!forma_recycler_notify_changed(recycler, at, 5)) { rc = 2; break; }
		} else if (action == 8) {
			uint64_t at = ((uint64_t)rand() * 32768u + rand()) % (ITEM_COUNT - 10u);
			if (!forma_recycler_notify_removed(recycler, at, 3)) { rc = 3; break; }
		} else {
			uint64_t at = ((uint64_t)rand() * 32768u + rand()) % (ITEM_COUNT - 10u);
			if (!forma_recycler_notify_inserted(recycler, at, 2)) { rc = 4; break; }
		}
		forma_window_render(g_window);
		char stage[32];
		snprintf(stage, sizeof(stage), "jump %d", jump);
		rc = scale_check_invariants(recycler, stage);
		if (rc) break;
	}
	forma_window_destroy(g_window);
	if (rc) { fprintf(stderr, "test_recycler_sync_scale FAIL %d\n", 10 + rc); return 10 + rc; }
	puts("OK recycler sync scale: coverage, template correctness, no dupes, pool cap under jumps and notify churn");
	return 0;
}
