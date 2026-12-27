/*
 * twin_ex10_drop_files.c — C-двойник примера 10 (DROP файлов/текста).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex10_drop_files.rs: forma_window_create -> forma_font_load +
 * forma_window_set_font -> forma_ui_build (FuiLabel-зона + FuiInput) ->
 * forma_window_on(DROP_FILE) + forma_window_on(DROP_TEXT) ->
 * отказ forma_window_on на widget-level типе -> отказ forma_widget_on на
 * window-level DROP_FILE -> forma_widget_on(KEY_DOWN) -> 4 кадра ->
 * forma_widget_off / forma_window_off -> request_close -> destroy.
 *
 * Точка двойника (чем он отличается от Rust):
 *  1) Разбор payload. Ядро отдаёт FormaEvent* с as.drop.data /
 *     as.text_input.text, живущими только время колбэка (forma_event.h:198,211).
 *     Rust-слой делает owned String внутри Event::drop_data(); здесь тот же
 *     копировальный контракт исполняет сам двойник — strncpy в статический
 *     журнал. Без этого двойника «скопировать обязательно» остаётся словами.
 *  2) Декларативная подписка TextInput невозможна в C: FormaUIEvents имеет
 *     только именованные слоты move/down/up/double_click/wheel/enter/leave/
 *     drag_* (forma_ui.h:180-190). Rust-слой обходит это сам: Events::universal()
 *     возвращает типы без слота, и bind_widgets_in навешивает их через
 *     forma_widget_on после сборки (events.rs:313-320, popup.rs:411-415).
 *     Двойник делает ровно тот же вызов напрямую и печатает лакуну.
 *  3) `forma::handle_count()` и `window.subscription_count()` в публичном C API
 *     отсутствуют: реестр дескрипторов и учёт подписок — конструкции
 *     безопасного слоя (forma/src/handle.rs:192, window.rs:413). Проверка
 *     «реестр вернулся к базе» не воспроизводима; вместо неё — наблюдаемый
 *     эквивалент: повторная отписка даёт false, имена виджетов после churn
 *     резолвятся теми же указателями.
 *
 * SYNTH-лакуна (общая для Rust и C): публичного входа для инъекции события
 * нет, SDL в forma_test_shared не экспортируется, поэтому путь DROP
 * доказывается корректностью матрицы доставки и конечностью счётчиков, а не
 * фактической поставкой.
 *
 * Окно не показывается, кадров — 4.
 *
 * Сборка (из корня репозитория):
 *   gcc tests/rust_twins/twin_ex10_drop_files.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o tests/rust_twins/twin_ex10_drop_files.exe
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

/* Журналы: Vec<String> из Rust здесь — статика с копированием payload. */
static char g_drops[8][256];
static int g_drop_count;
static char g_texts[8][64];
static int g_text_count;
static int g_zone_keys;

static void copy_payload(char *dst, size_t cap, const char *src) {
	if (!src) { dst[0] = '\0'; return; }
	strncpy(dst, src, cap - 1);
	dst[cap - 1] = '\0';
}

/* Контракт: данные события принадлежат dispatcher — копируем СРАЗУ. */
static void on_drop_file(FormaEvent *ev, void *ud) {
	(void)ud;
	if (!ev || ev->type != FORMA_EVENT_DROP_FILE) return;
	if (g_drop_count < 8) copy_payload(g_drops[g_drop_count], 256, ev->as.drop.data);
	g_drop_count++;
}

static void on_drop_text(FormaEvent *ev, void *ud) {
	(void)ud;
	if (!ev || ev->type != FORMA_EVENT_DROP_TEXT) return;
	if (g_drop_count < 8) copy_payload(g_drops[g_drop_count], 256, ev->as.drop.data);
	g_drop_count++;
}

static void on_text_input(FormaEvent *ev, void *ud) {
	(void)ud;
	if (!ev || ev->type != FORMA_EVENT_TEXT_INPUT) return;
	if (g_text_count < 8)
		copy_payload(g_texts[g_text_count], 64, ev->as.text_input.text);
	g_text_count++;
}

static void on_zone_key(FormaEvent *ev, void *ud) {
	(void)ev; (void)ud;
	g_zone_keys++;
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — cargo bay"),
		.width = 460, .height = 300,
		.root_color = forma_color_hex("#0c1224")));
	CHECK(win, "forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) CHECK(forma_window_set_font(win, font), "forma_window_set_font");
	else fprintf(stderr, "[skip] шрифт %s не найден — font_size не задаётся\n", fontpath);

	FormaWidget *zone = NULL, *target = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(16.0f),
		.spacing = forma_spacing(8.0f),
		FuiChildren(
			FuiLabel(.name = forma_string("dropzone"), .text = forma_string("drop files here"),
				.font_size = forma_metric(18.0f),
				.text_color = forma_color_rgb((uint8_t)120, (uint8_t)190, (uint8_t)255),
				.out = &zone),
			/* Форма подписки через FuiEvents невозможна: слота text_input нет. */
			FuiInput(.name = forma_string("target"), .placeholder = forma_string("focused field"),
				.size.width = forma_size_fill(), .out = &target))));
	CHECK(built.error == FORMA_UI_OK, forma_ui_error_name(built.error));
	CHECK(zone && target, "out-слоты zone/target не заполнены");
	CHECK(zone == forma_window_find_widget(win, "dropzone"), "find_widget(dropzone) != out");

	/* Императивные подписки уровня окна на оба drop-типа. */
	FormaSubscription sub_file = forma_window_on(win, FORMA_EVENT_DROP_FILE, on_drop_file, NULL);
	CHECK(sub_file != 0, "forma_window_on(DROP_FILE) отказал");
	FormaSubscription sub_text = forma_window_on(win, FORMA_EVENT_DROP_TEXT, on_drop_text, NULL);
	CHECK(sub_text != 0, "forma_window_on(DROP_TEXT) отказал");
	printf("[ok] drop subscriptions: file=%llu text=%llu\n",
		(unsigned long long)sub_file, (unsigned long long)sub_text);

	/* Матрица доставки (forma_event.h:73-81) двусторонняя. */
	CHECK(forma_window_on(win, FORMA_EVENT_MOUSE_UP, on_zone_key, NULL) == 0,
		"forma_window_on пропустил widget-level тип");
	CHECK(forma_widget_on(zone, FORMA_EVENT_DROP_FILE, on_drop_file, NULL) == 0,
		"forma_widget_on пропустил window-level DROP_FILE");
	FormaSubscription sub_key = forma_widget_on(zone, FORMA_EVENT_KEY_DOWN, on_zone_key, NULL);
	CHECK(sub_key != 0, "forma_widget_on(KEY_DOWN) отказал");

	/* То, что Rust делает events: внутри дескриптора — тот же вызов ядра. */
	FormaSubscription sub_input = forma_widget_on(target, FORMA_EVENT_TEXT_INPUT, on_text_input, NULL);
	CHECK(sub_input != 0, "forma_widget_on(TEXT_INPUT) отказал");
	printf("[gap] FormaUIEvents не имеет слота TEXT_INPUT — подписка через forma_widget_on\n");
	/* Отклонённые подписки не оставили следа: ids принявших вызов ненулевые,
	 * оба отказа вернули 0 — наблюдаемый аналог window.subscription_count()==2. */
	printf("[ok] window-level accepted = 2/2, rejected = 2/2 (id 0)\n");

	for (int i = 0; i < 4; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}

	/* Без пользовательского ввода ни одно событие не доставлено. */
	printf("[ok] drops received = %d, text events = %d, zone keys = %d\n",
		g_drop_count, g_text_count, g_zone_keys);
	CHECK(g_drop_count == 0, "DROP пришёл без ввода");
	CHECK(g_text_count == 0, "TEXT_INPUT пришёл без ввода");
	CHECK(g_zone_keys == 0, "KEY_DOWN пришёл без ввода");

	CHECK(forma_widget_off(zone, sub_key), "forma_widget_off(KEY_DOWN) отказал");
	CHECK(!forma_widget_off(zone, sub_key), "повторная отписка обязана вернуть false");
	CHECK(forma_window_off(win, sub_file), "forma_window_off(DROP_FILE) отказал");
	CHECK(forma_window_off(win, sub_text), "forma_window_off(DROP_TEXT) отказал");
	CHECK(!forma_window_off(win, sub_file), "двойная отписка окна не отказала");
	CHECK(forma_widget_off(target, sub_input), "forma_widget_off(TEXT_INPUT) отказал");
	printf("[ok] после отписок: off=true, повторный off=false (аналог count==0)\n");

	/* Наблюдаемый эквивалент «реестр вернулся к базе»: имена резолвятся теми же
	 * указателями, т.е. churn подписок не породил и не угробил ни одного виджета. */
	CHECK(forma_window_find_widget(win, "dropzone") == zone, "dropzone потерян после churn");
	CHECK(forma_window_find_widget(win, "target") == target, "target потерян после churn");
	CHECK(forma_window_find_widget(win, "root") != NULL, "root потерян после churn");
	printf("[ok] widgets after unsubscriptions = 3/3 resolvable (same pointers)\n");

	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex10_drop_files\n");
	return 0;
}
