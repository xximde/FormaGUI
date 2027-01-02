/* HIGH-2 stress test: Nuklear configuration-stack exhaustion under nested groups.
 *
 * Reproduces the exact style-push pattern forma_box.c uses around
 * nk_group_scrolled_offset_begin()/nk_group_end():
 *   old - window.group_padding vec2 push (and, for scrollable boxes, the
 *         scroll-highlight style_item push) are held for the whole subtree;
 *         N nesting levels consume N stack slots and overflow
 *         NK_VECTOR_STACK_SIZE (16) / NK_STYLE_ITEM_STACK_SIZE (16).
 *   new - the same pushes are transient: one around group begin, one around
 *         group end, where Nuklear actually reads them (nk_panel_begin,
 *         nk_panel_end, nk_group_scrolled_end, scrollbar drawing inside
 *         nk_scope_close); subtree depth no longer consumes stack slots.
 *
 * Run without -DNDEBUG the overflow assert aborts the process, which is the
 * shipped Debug failure mode. With -DNDEBUG the pushes return 0 and the
 * counters below report the silent style loss.
 *
 * usage: test_style_stack_stress <old-static|new-static|old-scroll|new-scroll> [levels] [frames]
 * exit: 0 = no stack push failures, 1 = stack overflow observed, >=2 harness error
 */
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

static float dummy_font_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

static struct nk_user_font dummy_font;
static struct nk_context stress_ctx;

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо `nk_begin`: под
 * тестом стек стилей у вложенных групп, корневому кадру нужны только layout и
 * canvas. Носитель — память теста (кадрового GC больше нет), снимается со
 * списка явно перед nk_free. С K5a у групп больше нет и таблиц состояния:
 * смещения прокрутки принадлежат уровню рекурсии — так же, как они принадлежат
 * вызывающему коду forma_box.c. */
static struct nk_window carrier;      /* нули статической эпохи — calloc-эквивалент */

static int pattern_old, scrollable;
static int failures_vec2, failures_item, failures_float;
static int begin_failures, end_calls;

static nk_bool push_vec2(struct nk_context *nk, struct nk_vec2 value) {
	nk_bool ok = nk_style_push_vec2(nk, &nk->style.window.group_padding, value);
	if (!ok) failures_vec2++;
	return ok;
}

static nk_bool push_highlight(struct nk_context *nk) {
	nk_bool ok = nk_style_push_style_item(nk, &nk->style.scrollv.cursor_normal, nk->style.scrollv.cursor_hover);
	if (!ok) failures_item++;
	return ok;
}

/* One nested Box level, mirroring forma_box.c enter/leave. */
static void level(struct nk_context *nk, int depth, int total) {
	char name[32];
	nk_uint x_offset = 0, y_offset = 0;	/* K5a: смещения группы принадлежат уровню */
	snprintf(name, sizeof(name), "box_%d", depth);
	nk_layout_row_dynamic(nk, 1000.0f, 1);

	nk_flags flags = scrollable ? 0 : NK_WINDOW_NO_SCROLLBAR;

	/* ---- enter ---- */
	nk_bool padding = push_vec2(nk, nk_vec2(1.0f, 1.0f));
	unsigned floats = 0;
	floats += nk_style_push_float(nk, &nk->style.window.group_border, 0.0f);
	floats += nk_style_push_float(nk, &nk->style.window.rounding, 2.0f);
	if (floats < 2) failures_float++;
	nk_bool background = nk_style_push_style_item(nk, &nk->style.window.fixed_background, nk_style_item_color(nk_rgba(0, 0, 0, 0)));
	if (!background) failures_item++;

	nk_bool opened = nk_group_scrolled_offset_begin(nk, &x_offset, &y_offset, name, flags);
	while (floats--) nk_style_pop_float(nk);
	if (background) nk_style_pop_style_item(nk);
	if (!opened) {
		begin_failures++;
		if (padding) nk_style_pop_vec2(nk);
		return;
	}

	/* Old pattern: group_padding stays pushed across the whole subtree.
	 * New pattern: pop it immediately; it is only needed transiently around
	 * begin and end, where Nuklear reads it. */
	if (!pattern_old && padding) {
		nk_style_pop_vec2(nk);
		padding = false;
	}

	/* Old pattern: the scroll highlight push is held across the subtree. */
	nk_bool highlight = false;
	if (scrollable && pattern_old) highlight = push_highlight(nk);

	if (depth + 1 < total) level(nk, depth + 1, total);

	if (pattern_old && highlight) nk_style_pop_style_item(nk);

	/* ---- leave ---- */
	if (!pattern_old) {
		/* New pattern: transient re-push around the end call. */
		if (push_vec2(nk, nk_vec2(1.0f, 1.0f))) padding = true;
		if (scrollable) highlight = push_highlight(nk);
	}
	nk_group_end(nk);
	end_calls++;
	if (padding) nk_style_pop_vec2(nk);
	if (highlight) nk_style_pop_style_item(nk);
}

int main(int argc, char **argv) {
	int total, frames, i;
	nk_bool ok;

	if (argc < 2) { fprintf(stderr, "usage: %s <old-static|new-static|old-scroll|new-scroll> [levels] [frames]\n", argv[0]); return 2; }
	pattern_old = strncmp(argv[1], "old", 3) == 0;
	scrollable = strstr(argv[1], "scroll") != NULL;
	if (strncmp(argv[1], "old", 3) != 0 && strncmp(argv[1], "new", 3) != 0) { fprintf(stderr, "bad mode\n"); return 2; }
	total = argc > 2 ? atoi(argv[2]) : 20;
	if (total < 1 || total > 256) { fprintf(stderr, "bad depth\n"); return 2; }
	frames = argc > 3 ? atoi(argv[3]) : 1;
	if (frames < 1 || frames > 1024) { fprintf(stderr, "bad frame count\n"); return 2; }

	dummy_font.userdata = nk_handle_ptr(NULL);
	dummy_font.height = 14.0f;
	dummy_font.width = dummy_font_width;
	ok = nk_init_default(&stress_ctx, &dummy_font);
	if (!ok) { fprintf(stderr, "nk_init_default failed\n"); return 3; }

	for (i = 0; i < frames; i++) {
		struct nk_rect bounds = nk_rect(0.0f, 0.0f, 4000.0f, 4000.0f);
		nk_input_begin(&stress_ctx);
		nk_input_end(&stress_ctx);
		nk_scope_publish(&stress_ctx, &carrier);      /* порядок списка = порядок открытий */
		nk_scope_set_active(&stress_ctx, &carrier);   /* зеркало ctx->active — решение теста */
		if (!nk_scope_open(&stress_ctx, &carrier, bounds, 0)) { nk_free(&stress_ctx); return 4; }
		level(&stress_ctx, 0, total);
		nk_scope_close(&stress_ctx);
		nk_clear(&stress_ctx);
	}

	printf("mode=%s levels=%d vec2_fail=%d item_fail=%d float_fail=%d begin_fail=%d end_calls=%d\n",
		argv[1], total, failures_vec2, failures_item, failures_float, begin_failures, end_calls);
	nk_scope_unlink(&stress_ctx, &carrier);
	nk_free(&stress_ctx);
	return (failures_vec2 || failures_item || failures_float || begin_failures) ? 1 : 0;
}
