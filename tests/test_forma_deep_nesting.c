/* HIGH-2 end-to-end stress: deeply nested Box/Float containers through the
 * public Forma API, rendered with the real Nuklear traversal.
 *
 * Before the fix, each nesting level held one window.group_padding style push
 * across its whole subtree; level 17 overflowed the 16-slot configuration
 * stack (assert/abort in Debug, silently lost styles in NDEBUG).
 * This test drives 48 levels (some scrollable) for several frames and must
 * finish without asserts, aborts or leaks visible in the process exit code.
 *
 * usage: test_forma_deep_nesting [depth] [frames]
 */
#include <forma/forma.h>

#include <stdio.h>
#include <stdlib.h>

int forma_test_entry_test_forma_deep_nesting(int argc, char **argv) {
	int depth = argc > 1 ? atoi(argv[1]) : 48;
	int frames = argc > 2 ? atoi(argv[2]) : 5;
	int i;
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget *parent;

	if (depth < 1 || depth > 256 || frames < 1 || frames > 1024) { fprintf(stderr, "bad arguments\n"); return 2; }

	window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI deep nesting stress"),
		.width = 800,
		.height = 600,
		.root_color = forma_color_rgb(20, 20, 20)
	));
	if (!window) { fprintf(stderr, "window create failed\n"); return 3; }

	root = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(),
		.size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(window, root)) { fprintf(stderr, "root setup failed\n"); return 4; }

	parent = root;
	int parent_is_float = 1; /* root is a Float */
	for (i = 0; i < depth; i++) {
		FormaWidget *container = NULL;
		FormaBool scrollable = i % 5 == 4 ? forma_bool(true) : forma_bool(false);
		int child_is_float = (i % 8 == 7);

		if (child_is_float) {
			container = forma_float_create(window, forma_float_config(
				.size.width = forma_size_fill(),
				.size.height = forma_size_fill(),
				.padding = forma_padding(2.0f),
				.scrollable = scrollable
			));
		} else {
			container = forma_box_create(window, forma_box_config(
				.size.width = forma_size_fill(),
				.size.height = forma_size_fill(),
				.padding = forma_padding(2.0f),
				.scrollable = scrollable
			));
		}
		if (!container) { fprintf(stderr, "container create failed at %d\n", i); return 5; }

		int added = parent_is_float
			? forma_widget_set_position(container, forma_pos_px(0.0f), forma_pos_px(0.0f)) && forma_widget_add(parent, container)
			: forma_widget_add(parent, container);
		if (!added) { fprintf(stderr, "add failed at %d (parent_is_float=%d)\n", i, parent_is_float); return 6; }

		parent = container;
		parent_is_float = child_is_float;
	}

	for (i = 0; i < frames && forma_window_is_open(window); i++) forma_window_render(window);

	forma_window_destroy(window);
	printf("OK depth=%d frames=%d\n", depth, frames);
	return 0;
}
