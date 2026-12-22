#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma.h>
#include "core/widgets/forma_text_internal.h"

/*
 * P07: label/button выделяют ellipsis-буфер лениво (только режим ELLIPSIS),
 * сохраняют ёмкость между обновлениями и не перераспределяют буферы при
 * установке того же текста. Хук forma_text_ellipsis_alloc_hook считает
 * выделения только ellipsis-буфера (копии текста идут мимо него).
 */

static long g_alloc_calls;
static bool g_fail_next;

static void *ellipsis_alloc(void *ptr, size_t size) {
	g_alloc_calls++;
	if (g_fail_next) return NULL;
	return realloc(ptr, size);
}

static void hook_reset(void) {
	g_alloc_calls = 0;
	g_fail_next = false;
	forma_text_ellipsis_alloc_hook = NULL;
}

static void hook_arm(void) {
	g_alloc_calls = 0;
	g_fail_next = false;
	forma_text_ellipsis_alloc_hook = ellipsis_alloc;
}

static int label_checks(FormaWindow *window, FormaWidget *root) {
	hook_arm();

	/* CLIP (default): ellipsis-буфер не выделяется вовсе. */
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("start"), .size.width = forma_size_fixed(80.0f), .size.height = forma_size_fixed(20.0f)));
	if (!label || !forma_widget_add(root, label)) return 1;
	if (g_alloc_calls != 0) return 2;

	forma_window_render(window);

	/* Переход в ELLIPSIS: первая ленивая выдача. */
	if (!forma_label_set(label, &(FormaLabelConfig){.overflow = FORMA_TEXT_OVERFLOW_ELLIPSIS})) return 4;
	if (g_alloc_calls != 1) return 5;

	/* Более длинный текст растит буфер ровно один раз. */
	if (!forma_label_set(label, &(FormaLabelConfig){.text = forma_string("hello world")})) return 6;
	if (g_alloc_calls != 2) return 7;

	/* Тот же текст: ноль выделений. */
	if (!forma_label_set(label, &(FormaLabelConfig){.text = forma_string("hello world")})) return 8;
	if (g_alloc_calls != 2) return 9;

	/* Короткий текст в пределах ёмкости: ноль выделений. */
	if (!forma_label_set(label, &(FormaLabelConfig){.text = forma_string("hi")})) return 10;
	if (g_alloc_calls != 2) return 11;

	forma_window_render(window);

	/* Длинный текст сверх ёмкости: один рост. */
	if (!forma_label_set(label, &(FormaLabelConfig){.text = forma_string("a considerably longer label text")})) return 13;
	if (g_alloc_calls != 3) return 14;

	/* Уход в CLIP освобождает буфер; смена текста в CLIP не выделяет. */
	if (!forma_label_set(label, &(FormaLabelConfig){.overflow = FORMA_TEXT_OVERFLOW_CLIP})) return 15;
	if (!forma_label_set(label, &(FormaLabelConfig){.text = forma_string("another")})) return 16;
	if (g_alloc_calls != 3) return 17;

	/* Возврат в ELLIPSIS: выделение под текущий текст. */
	if (!forma_label_set(label, &(FormaLabelConfig){.overflow = FORMA_TEXT_OVERFLOW_ELLIPSIS})) return 18;
	if (g_alloc_calls != 4) return 19;

	/* OOM роста буфера отклоняет set целиком: текст и режим не меняются. */
	g_fail_next = true;
	if (forma_label_set(label, &(FormaLabelConfig){.text = forma_string("a much longer replacement text")})) return 20;
	g_fail_next = false;
	if (g_alloc_calls != 5) return 21;
	FormaLabelConfig probe;
	if (!forma_label_get(label, &probe)) return 22;
	if (!probe.text.value || strcmp(probe.text.value, "another") != 0) return 23;
	if (probe.overflow != FORMA_TEXT_OVERFLOW_ELLIPSIS) return 24;

	/* Повтор после отказа успешен. */
	if (!forma_label_set(label, &(FormaLabelConfig){.text = forma_string("a much longer replacement text")})) return 25;
	if (g_alloc_calls != 6) return 26;

	/* Псевдонимирование: cfg.text указывает на внутренний буфер. */
	if (!forma_label_get(label, &probe)) return 27;
	if (!forma_label_set(label, &probe)) return 28;
	if (g_alloc_calls != 6) return 29;

	forma_window_render(window);
	return 0;
}

static int button_checks(FormaWindow *window, FormaWidget *root) {
	hook_arm();

	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = forma_string("start"), .size.width = forma_size_fixed(80.0f), .size.height = forma_size_fixed(20.0f)));
	if (!button || !forma_widget_add(root, button)) return 1;
	if (g_alloc_calls != 0) return 2;

	forma_window_render(window);

	if (!forma_button_set(button, &(FormaButtonConfig){.overflow = FORMA_TEXT_OVERFLOW_ELLIPSIS})) return 4;
	if (g_alloc_calls != 1) return 5;

	if (!forma_button_set(button, &(FormaButtonConfig){.text = forma_string("hello world")})) return 6;
	if (g_alloc_calls != 2) return 7;

	if (!forma_button_set(button, &(FormaButtonConfig){.text = forma_string("hello world")})) return 8;
	if (g_alloc_calls != 2) return 9;

	if (!forma_button_set(button, &(FormaButtonConfig){.text = forma_string("hi")})) return 10;
	if (g_alloc_calls != 2) return 11;

	if (!forma_button_set(button, &(FormaButtonConfig){.overflow = FORMA_TEXT_OVERFLOW_CLIP, .text = forma_string("clip")})) return 12;
	if (g_alloc_calls != 2) return 13;

	/* OOM при переключении CLIP -> ELLIPSIS: режим не меняется. */
	g_fail_next = true;
	if (forma_button_set(button, &(FormaButtonConfig){.overflow = FORMA_TEXT_OVERFLOW_ELLIPSIS})) return 14;
	g_fail_next = false;
	if (g_alloc_calls != 3) return 15;
	FormaButtonConfig probe;
	if (!forma_button_get(button, &probe)) return 16;
	if (probe.overflow != FORMA_TEXT_OVERFLOW_CLIP) return 17;

	if (!forma_button_set(button, &(FormaButtonConfig){.overflow = FORMA_TEXT_OVERFLOW_ELLIPSIS})) return 18;
	if (g_alloc_calls != 4) return 19;

	forma_window_render(window);
	return 0;
}

/* Создание сразу в ELLIPSIS с длинным текстом — единственное выделение. */
static int create_ellipsis_checks(FormaWindow *window, FormaWidget *root) {
	hook_arm();
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string("created right in ellipsis mode"), .overflow = FORMA_TEXT_OVERFLOW_ELLIPSIS,
		.size.width = forma_size_fixed(40.0f), .size.height = forma_size_fixed(20.0f)));
	if (!label || !forma_widget_add(root, label)) return 1;
	if (g_alloc_calls != 1) return 2;
	forma_window_render(window);
	return 0;
}

int forma_test_entry_test_text_buffer_churn(int argc, char **argv) {
    (void)argc; (void)argv;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("P07 text buffer churn"), .width = 400, .height = 600
	));
	if (!window) return 1;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) { forma_window_destroy(window); return 2; }

	int rc = 0;
	for (int round = 0; round < 3 && !rc; round++) {
		FormaWidget *root = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.spacing = forma_spacing(4.0f)));
		if (!root || !forma_window_set_root(window, root)) { rc = 90; break; }
		if (round == 0) rc = label_checks(window, root);
		else if (round == 1) rc = button_checks(window, root);
		else rc = create_ellipsis_checks(window, root);
		hook_reset();
		if (rc) break;
		/* Пересоздание root в следующем раунде уничтожает виджеты раунда:
		 * set_root отклоняется, пока старый root жив — уничтожаем явно. */
		forma_widget_destroy(root);
	}
	forma_window_destroy(window);
	if (rc) { fprintf(stderr, "text buffer churn FAIL %d\n", rc); return rc; }
	puts("OK text buffer churn: lazy ellipsis buffers, retained capacity, same-text short-circuit, transactional OOM");
	return 0;
}
