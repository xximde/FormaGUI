/*
 * twin_ex20_keyboard_focus.c — C-двойник примера 20 (клавиатурный фокус).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex20_keyboard_focus.rs: forma_window_create ->
 * forma_font_load + forma_window_set_font -> forma_ui_build (два FuiInput +
 * FuiButton) -> 3 кадра -> forma_window_find_widget -> forma_window_on(KEY_DOWN)
 * + forma_window_on(WINDOW_FOCUS) + forma_widget_on(TEXT_INPUT/KEY_DOWN) ->
 * forma_widget_set_focus / forma_widget_is_focused / forma_window_get_focused ->
 * forma_widget_clear_focus -> 3 кадра -> forma_window_off / forma_widget_off ->
 * request_close -> destroy.
 *
 * Точка двойника (чем он отличается от Rust):
 *  1) `window.focused().map(|w| w.id())` в Rust сравнивает ObjectId дескриптора.
 *     В C указателя достаточно: forma_window_get_focused возвращает виджет окна,
 *     сравнение — прямое равенство указателей. Двойник проверяет и то, что
 *     указатель совпадает с тем же самым дескриптором, что дал .out/Fui-слот.
 *  2) `is_focused() -> Option<bool>` различает «виджет не жив» (None) и
 *     «не в фокусе» (Some(false)). У C-сигнатуры этой гранулярности нет:
 *     forma_widget_is_focused(NULL) == false, false же для виджета другого окна.
 *     Контракт «unset != 0» здесь проверяется как is_focused(f_mail)==false
 *     до и после переезда фокуса — т.е. ложное значение активно, а не отсутствие.
 *  3) `window.subscription_count()` (window.rs:413) — поле Rust-обёртки;
 *     публичного счётчика подписок в C API нет. Двойник восстанавливает тот же
 *     факт парой off(true) -> повторный off(false) и печатает лакуну.
 *  4) `forma::handle_count()` (handle.rs:192) — реестр безопасного слоя, в C
 *     отсутствует. substitute: после churn имена резолвятся теми же указателями.
 *  5) Замыкания с Rc<Cell<u32>> -> счётчики в статике (колбэк ядра не имеет
 *     захвата; userdata — единственный канал, здесь он не нужен).
 *
 * Гэп ядра (общий для обоих языков): отдельного виджетного FOCUS-события нет —
 * из 21 типа только FORMA_EVENT_WINDOW_FOCUS с булем gained, поэтому
 * Tab-навигация доказывается сменой фокус-виджета, а не событием.
 *
 * Окно не показывается, кадров — 3 + 1 + 1 + 1 + 3.
 *
 * Сборка (из корня репозитория):
 *   gcc tests/rust_twins/twin_ex20_keyboard_focus.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o tests/rust_twins/twin_ex20_keyboard_focus.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); return 1; } } while (0)

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

static int g_win_keys, g_focus_flips, g_last_focus_gained = -1, g_mail_texts, g_name_keys;

static void on_win_key(FormaEvent *ev, void *ud) {
	(void)ud;
	if (ev && ev->type == FORMA_EVENT_KEY_DOWN) g_win_keys++;
}

/* Контракт: у WINDOW_FOCUS есть буль фокуса — читаем as.window_focus.gained. */
static void on_win_focus(FormaEvent *ev, void *ud) {
	(void)ud;
	if (!ev || ev->type != FORMA_EVENT_WINDOW_FOCUS) return;
	g_focus_flips++;
	g_last_focus_gained = ev->as.window_focus.gained ? 1 : 0;
}

static void on_mail_text(FormaEvent *ev, void *ud) {
	(void)ev; (void)ud;
	g_mail_texts++;
}

static void on_name_key(FormaEvent *ev, void *ud) {
	(void)ev; (void)ud;
	g_name_keys++;
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — keyboard focus"),
		.width = 420, .height = 300,
		.root_color = forma_color_hex("#0b1020")));
	CHECK(win, "forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) CHECK(forma_window_set_font(win, font), "forma_window_set_font");
	else fprintf(stderr, "[skip] шрифт %s не найден\n", fontpath);

	FormaWidget *f_name = NULL, *f_mail = NULL, *go = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(16.0f),
		.spacing = forma_spacing(8.0f),
		FuiChildren(
			FuiInput(.name = forma_string("f_name"), .placeholder = forma_string("name"),
				.size.width = forma_size_fill(), .out = &f_name),
			FuiInput(.name = forma_string("f_mail"), .placeholder = forma_string("mail"),
				.size.width = forma_size_fill(), .out = &f_mail),
			FuiButton(.name = forma_string("go"), .text = forma_string("launch"),
				.size.width = forma_size_fixed(120.0f), .out = &go))));
	CHECK(built.error == FORMA_UI_OK, forma_ui_error_name(built.error));
	CHECK(f_name && f_mail && go, "out-слоты не заполнены");

	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}

	/* Дескрипты из .out совпадают с поиском окна — тот же канал, что widget(). */
	CHECK(forma_window_find_widget(win, "f_name") == f_name, "find(f_name) != out");
	CHECK(forma_window_find_widget(win, "f_mail") == f_mail, "find(f_mail) != out");
	CHECK(forma_window_find_widget(win, "go") == go, "find(go) != out");

	/* Подписки: id != 0 — ядро приняло. */
	FormaSubscription s_key = forma_window_on(win, FORMA_EVENT_KEY_DOWN, on_win_key, NULL);
	FormaSubscription s_focus = forma_window_on(win, FORMA_EVENT_WINDOW_FOCUS, on_win_focus, NULL);
	FormaSubscription s_mail_txt = forma_widget_on(f_mail, FORMA_EVENT_TEXT_INPUT, on_mail_text, NULL);
	FormaSubscription s_name_key = forma_widget_on(f_name, FORMA_EVENT_KEY_DOWN, on_name_key, NULL);
	printf("[ok] subscription ids: win.key=%llu win.focus=%llu mail.text=%llu name.key=%llu\n",
		(unsigned long long)s_key, (unsigned long long)s_focus,
		(unsigned long long)s_mail_txt, (unsigned long long)s_name_key);
	CHECK(s_key != 0, "forma_window_on(KEY_DOWN) отказал");
	CHECK(s_focus != 0, "forma_window_on(WINDOW_FOCUS) отказал");
	CHECK(s_mail_txt != 0, "forma_widget_on(TEXT_INPUT) отказал");
	CHECK(s_name_key != 0, "forma_widget_on(KEY_DOWN) отказал");
	printf("[gap] subscription_count/handle_count в публичном C API нет (реестр слоя Rust)\n");

	/* Переключение фокуса: ровно один виджет в фокусе, старый его теряет. */
	CHECK(forma_widget_set_focus(f_name), "forma_widget_set_focus(f_name)");
	forma_window_render(win);
	CHECK(forma_widget_is_focused(f_name), "f_name не в фокусе после set_focus");
	CHECK(!forma_widget_is_focused(f_mail), "второй input обязан вернуть false, а не «нет данных»");
	CHECK(forma_window_get_focused(win) == f_name, "focus-эхо окна не совпало");
	printf("[ok] focus -> f_name (focused=%d, echo=%d)\n",
		forma_widget_is_focused(f_name), forma_window_get_focused(win) == f_name);

	/* Ловушка adoption (forma_focus.c:55-72): `forma_focus_begin_dispatch`
	 * сверяет edit_focus_id со СНИМКОМ, снятым до обхода, поэтому программный
	 * set_focus на другой Input между dispatch и обходом откатывается на
	 * старый виджет в этом же кадре. Детерминированное средство — сначала
	 * снять фокус со старого (forma_focus.c:103-112). */
	CHECK(forma_widget_set_focus(f_mail), "forma_widget_set_focus(f_mail)");
	forma_window_render(win);
	CHECK(!forma_widget_is_focused(f_mail), "ожидался откат на старый Input (adoption)");
	CHECK(forma_widget_is_focused(f_name), "adoption не вернул старый фокус");
	printf("[ok] без clear_focus set_focus на другой Input откатился (forma_focus.c:64-68)\n");

	CHECK(forma_widget_clear_focus(f_name), "forma_widget_clear_focus(f_name)");
	CHECK(forma_widget_set_focus(f_mail), "повторный forma_widget_set_focus(f_mail)");
	forma_window_render(win);
	CHECK(forma_widget_is_focused(f_mail), "f_mail не в фокусе после clear+set");
	CHECK(!forma_widget_is_focused(f_name), "фокус не переехал");
	CHECK(forma_window_get_focused(win) == f_mail, "focus-эхо после переезда не совпало");
	printf("[ok] focus -> f_mail (clear+set: смена фокус-виджета, события нет)\n");

	CHECK(forma_widget_clear_focus(f_mail), "forma_widget_clear_focus");
	forma_window_render(win);
	CHECK(!forma_widget_is_focused(f_mail), "f_mail остался фокусным после clear");
	CHECK(forma_window_get_focused(win) == NULL, "после clear_focus окно держит фокус-виджет");
	printf("[ok] clear_focus -> форма окна без фокуса (get_focused = NULL)\n");

	/* Маршрутизация в headless: без ОС-ввода колбэки не зовём. Falsifiable. */
	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}
	printf("[ok] counters: win.key=%d win.focus-flips=%d mail.text=%d name.key=%d\n",
		g_win_keys, g_focus_flips, g_mail_texts, g_name_keys);
	CHECK(g_win_keys == 0, "KeyDown пришёл без источника ОС");
	CHECK(g_mail_texts == 0, "TextInput пришёл без источника ОС");
	CHECK(g_name_keys == 0, "widget-KeyDown пришёл без источника ОС");
	CHECK(g_focus_flips == 0, "WINDOW_FOCUS пришёл без источника ОС");
	CHECK(g_last_focus_gained == -1, "payload window_focus прочитан без события");

	/* Отписка: окно снимает свои, виджет — свои; повтор отказывает. */
	CHECK(forma_window_off(win, s_key), "forma_window_off(win.key)");
	CHECK(forma_window_off(win, s_focus), "forma_window_off(win.focus)");
	CHECK(forma_widget_off(f_mail, s_mail_txt), "forma_widget_off(mail.text)");
	CHECK(!forma_window_off(win, s_key), "двойная отписка обязана вернуть false");
	CHECK(!forma_widget_off(f_mail, s_mail_txt), "двойная виджетная отписка обязана вернуть false");
	printf("[ok] window.off x2 = true, widget.off = true, повторные = false (аналог 4 -> 0)\n");

	/* Кнопка остаётся живой после churn подписок и переездов фокуса. */
	CHECK(forma_window_find_widget(win, "go") == go, "go умер после churn");
	FormaButtonConfig gc = {0};
	CHECK(forma_button_get(go, &gc), "forma_button_get(go) после churn");
	CHECK(gc.text.set && strcmp(gc.text.value, "launch") == 0, "текст go не прочитан");
	printf("[ok] go alive after churn, text = \"%s\"\n", gc.text.value);

	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex20_keyboard_focus\n");
	return 0;
}
