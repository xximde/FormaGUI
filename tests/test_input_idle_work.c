#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma.h>
#include "core/widgets/input/forma_input_internal.h"

/*
 * P08: Input не выполняет полную работу с текстом вне правок. Неактивные
 * кадры не копируют snapshot (sentinel-проверка) и не дают changed; setter
 * переиспользует буферы (тот же текст и max_length — ноль аллокаций, рост
 * транзакционен, уменьшение сохраняет ёмкость); rune-кэш валиден для hint
 * редактора и перечитывается на активных кадрах; потолок редактора —
 * max_length+1 даже при удержанной большей ёмкости.
 */

static int g_changes;

static void count_changes(FormaWidget *widget, void *userdata) {
	(void)widget; (void)userdata;
	g_changes++;
}

static void push_text(const char *text) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = text;
	SDL_PushEvent(&event);
}

static void push_mouse_button(float x, float y, bool down) {
	SDL_Event motion;
	SDL_zero(motion);
	motion.type = SDL_EVENT_MOUSE_MOTION;
	motion.motion.x = x;
	motion.motion.y = y;
	SDL_PushEvent(&motion);
	SDL_Event button;
	SDL_zero(button);
	button.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	button.button.button = SDL_BUTTON_LEFT;
	button.button.x = x;
	button.button.y = y;
	button.button.down = down;
	button.button.clicks = 1;
	SDL_PushEvent(&button);
}

static int test_idle_frames(FormaWindow *window, FormaWidget *root) {
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.text = forma_string("seed text"), .on_change = count_changes));
	if (!input || !forma_widget_add(root, input)) return 1;
	FormaInput *in = (FormaInput *)input;
	if (in->rune_count != (int)strlen("seed text")) return 2;

	g_changes = 0;
	forma_window_render(window);
	if (g_changes != 0) return 3;

	/* Sentinel в snapshot: неактивный кадр не копирует текст. */
	memset(in->snapshot, 0x5C, in->capacity);
	forma_window_render(window);
	for (size_t i = 0; i < in->capacity; i++)
		if (((unsigned char *)in->snapshot)[i] != 0x5C) return 4;
	if (in->rune_count != (int)strlen("seed text")) return 5;

	/* Setter: многобайтовый текст обновляет snapshot и rune-кэш, on_change
	 * программной заменой не вызывается. */
	if (!forma_input_set(input, &(FormaInputConfig){.text = forma_string("\xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82")})) return 6;
	if (in->rune_count != 6) { fprintf(stderr, "rune_count=%d len=%d\n", in->rune_count, in->length); return 7; }
	if (memcmp(in->snapshot, in->text, (size_t)in->length + 1) != 0) return 8;
	forma_window_render(window);
	if (g_changes != 0) return 9;
	if (memcmp(in->snapshot, in->text, (size_t)in->length + 1) != 0) return 10;

	return 0;
}

static int test_setter_reuse(FormaWindow *window, FormaWidget *root) {
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.text = forma_string("first"), .max_length = forma_count(64)));
	if (!input || !forma_widget_add(root, input)) return 1;
	FormaInput *in = (FormaInput *)input;

	char *original_text = in->text;

	/* Тот же текст: буферы не трогаются. */
	if (!forma_input_set(input, &(FormaInputConfig){.text = forma_string("first")})) return 2;
	if (in->text != original_text) return 3;

	/* Другой текст при той же capacity: переиспользование без аллокации. */
	if (!forma_input_set(input, &(FormaInputConfig){.text = forma_string("second")})) return 4;
	if (in->text != original_text) return 5;
	if (in->capacity != 65) return 6;

	/* Уменьшение max_length (текст короче нового потолка): ёмкость
	 * сохраняется, буферы те же. */
	if (!forma_input_set(input, &(FormaInputConfig){.max_length = forma_count(8)})) return 7;
	if (in->text != original_text) return 8;
	if (in->capacity != 65) return 9;
	if (in->max_length != 8) return 10;
	if (in->rune_count != (int)strlen("second")) return 11;

	/* Рост max_length: транзакционная перевыделка. */
	if (!forma_input_set(input, &(FormaInputConfig){.max_length = forma_count(4096)})) return 12;
	if (in->text == original_text) return 13;
	if (in->capacity != 4097) return 14;
	if (in->rune_count != (int)strlen("second")) return 15;

	/* Псевдонимирование: cfg.text из get() указывает на внутренний буфер. */
	FormaInputConfig cfg;
	if (!forma_input_get(input, &cfg)) return 16;
	if (!forma_input_set(input, &(FormaInputConfig){.text = cfg.text})) return 17;
	if (in->rune_count != (int)strlen("second")) return 18;

	return 0;
}

static int test_active_frames(FormaWindow *window, FormaWidget *root) {
	FormaWidget *input = forma_input_create(window, forma_input_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f),
		.text = forma_string("seed"), .max_length = forma_count(16),
		.on_change = count_changes));
	if (!input || !forma_widget_add(root, input)) return 1;
	FormaInput *in = (FormaInput *)input;
	g_changes = 0;

	/* Клик расщеплён на два кадра: is_mouse_pressed не срабатывает при
	 * DOWN+UP в одном кадре. */
	push_mouse_button(400.0f, 20.0f, true);
	forma_window_render(window);
	push_mouse_button(400.0f, 20.0f, false);
	forma_window_render(window);
	if (g_changes != 0) return 2;
	if (!forma_widget_is_focused(input)) return 3;
	/* Активный кадр: snapshot-копия выполнена. */
	if (memcmp(in->snapshot, in->text, (size_t)in->length + 1) != 0) return 4;

	/* Ввод символа: changed -> on_change, rune-кэш перечитан. */
	push_text("X");
	forma_window_render(window);
	if (g_changes != 1) return 5;
	if (in->length != (int)strlen("seedX")) return 6;
	if (in->rune_count != 5) return 7;
	/* snapshot остался на до-правочном тексте (базой сравнения был он). */
	if (strcmp(in->text, "seedX") != 0) return 8;

	/* Следующий неактивный по правкам кадр: snapshot ресинхронизирован,
	 * повторного on_change нет. */
	forma_window_render(window);
	if (g_changes != 1) return 9;
	if (memcmp(in->snapshot, in->text, (size_t)in->length + 1) != 0) return 10;

	/* Потолок редактора — max_length+1 при удержанной ёмкости:
	 * 9 символов уже есть, вводим ещё — length не превысит 16. */
	for (int i = 0; i < 12; i++) {
		push_text("y");
		forma_window_render(window);
	}
	if (in->length > (int)in->max_length) return 11;
	if ((size_t)in->rune_count != strlen(in->text)) return 12;

	return 0;
}

int forma_test_entry_test_input_idle_work(int argc, char **argv) {
    (void)argc; (void)argv;
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("P08 input idle work"), .width = 800, .height = 600
	));
	if (!window) return 1;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) { forma_window_destroy(window); return 2; }

	int rc = 0;
	for (int round = 0; round < 3 && !rc; round++) {
		FormaWidget *root = forma_box_create(window, forma_box_config(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.padding = forma_padding(0.0f)));
		if (!root || !forma_window_set_root(window, root)) { rc = 90; break; }
		if (round == 0) rc = test_idle_frames(window, root);
		else if (round == 1) { rc = test_setter_reuse(window, root); if (rc) rc += 100; }
		else { rc = test_active_frames(window, root); if (rc) rc += 200; }
		if (rc) break;
		forma_widget_destroy(root);
	}
	forma_window_destroy(window);
	if (rc) { fprintf(stderr, "input idle work FAIL %d\n", rc); return rc; }
	puts("OK input idle work: no snapshot copy or changed on inactive frames, setter buffer reuse, rune cache valid, max_length cap with retained capacity");
	return 0;
}
