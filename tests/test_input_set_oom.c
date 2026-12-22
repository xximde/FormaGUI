#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/widgets/input/forma_input_internal.h"

/*
 * D08: транзакционность forma_input_set при OOM. До фикса in-place путь
 * текста (достаточная capacity) мутировал text/snapshot/length/max_length
 * ДО аллокации placeholder - отказ копии placeholder оставлял частично
 * применённый setter при false. Фикс: все способные отказать аллокации
 * (placeholder-копия, рост буферов) выполняются до первой мутации.
 *
 * Хук forma_input_alloc_hook подменяет malloc строковых копий; счётчик
 * вызовов + отказ N-го. Состояние после отказа проверяется через
 * forma_input_get: текст, placeholder и max_length не изменились.
 */

static int g_calls;
static int g_fail_at; /* 1-based; 0 - без отказа */

static void *forma_test_alloc(size_t size) {
	g_calls++;
	if (g_calls == g_fail_at) return NULL;
	return malloc(size);
}

static FormaWindow *forma_test_window(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("input set oom"), .width = 320, .height = 240
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 16.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static FormaWidget *forma_test_input(FormaWindow *window) {
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.text = forma_string("hello"), .max_length = forma_count(32),
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(28.0f)
	));
	if (!input) return NULL;
	FormaWidget *root = forma_window_get_root(window);
	if (!forma_widget_add(root, input)) return NULL;
	forma_window_render(window);
	forma_window_render(window);
	return input;
}

static int forma_test_runes(FormaWidget *input) {
	return ((FormaInput *)input)->rune_count;
}

static bool forma_test_state_is(FormaWidget *input, const char *text, const char *placeholder, size_t max_length) {
	FormaInputConfig got;
	if (!forma_input_get(input, &got)) return false;
	if (strcmp(got.text.value, text) != 0) {
		fprintf(stderr, "state: text '%s' != '%s'\n", got.text.value, text);
		return false;
	}
	if (strcmp(got.placeholder.value, placeholder ? placeholder : "") != 0) {
		fprintf(stderr, "state: placeholder '%s' != '%s'\n", got.placeholder.value, placeholder ? placeholder : "");
		return false;
	}
	if (got.max_length.value != max_length) {
		fprintf(stderr, "state: max_length %zu != %zu\n", got.max_length.value, max_length);
		return false;
	}
	return true;
}

int forma_test_entry_test_input_set_oom(int argc, char **argv) {
    (void)argc; (void)argv;
	forma_input_alloc_hook = forma_test_alloc;
	int failures = 0;

	/* In-place путь + OOM placeholder: false, состояние не тронуто. */
	{
		FormaWindow *window = forma_test_window();
		FormaWidget *input = window ? forma_test_input(window) : NULL;
		if (!input) { fprintf(stderr, "setup FAIL\n"); return 1; }

		g_calls = 0; g_fail_at = 1;
		bool ok = forma_input_set(input, forma_input_config(
			.text = forma_string("changed"), .placeholder = forma_string("ph")));
		g_fail_at = 0;
		if (ok || g_calls != 1) failures++;
		if (!forma_test_state_is(input, "hello", "", 32)) failures++;
		/* D08: rune-кэш не расходится с длиной - отказ не мутировал ничего. */
		if (forma_test_runes(input) != 5) failures++;

		/* Штатный повтор после отказа работает: in-place + rune-кэш. */
		if (!forma_input_set(input, forma_input_config(.text = forma_string("changed"), .placeholder = forma_string("ph")))) failures++;
		if (!forma_test_state_is(input, "changed", "ph", 32)) failures++;
		if (forma_test_runes(input) != 7) failures++;
		forma_window_destroy(window);
		printf(failures ? "in-place: FAIL %d\n" : "in-place: OK\n", failures);
	}

	/* Рост буферов: отказ new_text (вызов 1) и new_snapshot (вызов 2) -
	 * false, состояние не тронуто, повторный штатный set работает. */
	{
		FormaWindow *window = forma_test_window();
		FormaWidget *input = window ? forma_test_input(window) : NULL;
		if (!input) { fprintf(stderr, "setup FAIL\n"); return 1; }
		const char *long_text = "0123456789012345678901234567890123456789"; /* 40 > 32 */

		g_calls = 0; g_fail_at = 1;
		bool ok = forma_input_set(input, forma_input_config(
			.text = forma_string(long_text), .max_length = forma_count(64)));
		/* Оба malloc выполняются до проверки: отказ new_text (вызов 1),
		 * new_snapshot (вызов 2) аллоцируется и уходит в rollback. */
		if (ok || g_calls != 2) failures++;
		if (!forma_test_state_is(input, "hello", "", 32)) failures++;

		g_calls = 0; g_fail_at = 2;
		ok = forma_input_set(input, forma_input_config(
			.text = forma_string(long_text), .max_length = forma_count(64)));
		if (ok || g_calls != 2) failures++;
		if (!forma_test_state_is(input, "hello", "", 32)) failures++;

		g_fail_at = 0;
		if (!forma_input_set(input, forma_input_config(.text = forma_string(long_text), .max_length = forma_count(64)))) failures++;
		if (!forma_test_state_is(input, long_text, "", 64)) failures++;
		forma_window_destroy(window);
		printf(failures ? "growth: FAIL total %d\n" : "growth: OK\n", failures);
	}

	/* OOM placeholder без текста: false, прежний текст не потерян. */
	{
		FormaWindow *window = forma_test_window();
		FormaWidget *input = window ? forma_test_input(window) : NULL;
		if (!input) { fprintf(stderr, "setup FAIL\n"); return 1; }

		g_calls = 0; g_fail_at = 1;
		bool ok = forma_input_set(input, forma_input_config(.placeholder = forma_string("only ph")));
		g_fail_at = 0;
		if (ok || g_calls != 1) failures++;
		if (!forma_test_state_is(input, "hello", "", 32)) failures++;
		forma_window_destroy(window);
		printf(failures ? "placeholder-only: FAIL total %d\n" : "placeholder-only: OK\n", failures);
	}

	forma_input_alloc_hook = NULL;
	if (failures) {
		fprintf(stderr, "test_input_set_oom: FAIL (%d)\n", failures);
		return 1;
	}
	printf("test_input_set_oom: OK\n");
	return 0;
}
