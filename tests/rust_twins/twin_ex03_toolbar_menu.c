/*
 * twin_ex03_toolbar_menu.c — C-двойник примера 03 (тулбар + выпадающее меню).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex03_toolbar_menu.rs: forma_window_create -> forma_font_load +
 * forma_window_set_font -> forma_ui_build (тулбар: FuiBox/FuiButton/FuiSeparator +
 * canvas-метка) -> forma_ui_popup (декларативное меню отдельным деревом) ->
 * forma_window_find_widget -> forma_button_create + forma_widget_add +
 * forma_button_set_on_click + forma_widget_set_tooltip -> forma_window_on(KEY_DOWN) ->
 * 2 кадра -> forma_popup_set_bounds + forma_popup_set_anchor + forma_popup_open +
 * forma_popup_is_open -> forma_popup_get_content + forma_widget_get_bounds ->
 * forma_button_get(mi_quit) -> forma_popup_close -> forma_window_off ->
 * forma_popup_destroy -> request_close -> destroy.
 *
 * Чем двойник отличается от Rust (это и есть цель):
 *  1) Rust зовёт `m.open()` СРАЗУ после `set_anchor`. Ядро требует bounds_set
 *     (forma_popup.c:353 `!popup->bounds_set -> false`; контракт зафиксирован в
 *     двойником forma_popup_open). forma_ui_popup bounds НЕ
 *     выставляет (forma_ui.c:1451-1500), безопасный слой — тоже (popup.rs:110
 *     только пробрасывает вызов). Здесь вызов forma_popup_set_bounds вставлен
 *     явно; в Rust-примере его нет -> assert `m.open()` обязан упасть.
 *  2) `window.popup(id)` / `FormaPopup::build` возвращают id панели, а
 *     `window.popups()` — её список. В публичном C API реестра панелей нет:
 *     forma_ui_popup сразу отдаёт FormaPopup*, идентификатора панели нет вовсе.
 *     Учёт панели здесь ведёт сам вызывающий код (одна локальная переменная).
 *  3) `m.handles()` (дескрипторы содержимого, реестр безопасного слоя) в C
 *     отсутствует. Число пунктов меню проверяется обратным чтением имён через
 *     forma_window_find_widget — тот же наблюдемый факт, другой механизм.
 *  4) `window.subscription_count()` в C нет: учёт подписок — поле Rust-обёртки.
 *     Двойник проверяет тот же контракт парой off(true)/повторный off(false).
 *  5) `Rc<Cell<u32>>` в замыкании on_click — в C статический контекст:
 *     колбэки ядра свободны от времени жизни, захват заменить нечем.
 *
 * Окно не показывается, модальных диалогов нет, кадров — 2 + 1.
 *
 * Сборка (из корня репозитория):
 *   gcc tests/rust_twins/twin_ex03_toolbar_menu.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o tests/rust_twins/twin_ex03_toolbar_menu.exe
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

/* Замок Rc<Cell<u32>> из Rust здесь — статика: у C-колбэка ядра нет захвата. */
static int g_comms_clicks;
static int g_key_events;

static void on_comms_click(FormaWidget *w, void *ud) {
	(void)w; (void)ud;
	g_comms_clicks++;
}

static void on_window_key(FormaEvent *ev, void *ud) {
	(void)ud;
	if (ev && ev->type == FORMA_EVENT_KEY_DOWN) g_key_events++;
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — flight deck"),
		.width = 640, .height = 400,
		.root_color = forma_color_hex("#0a0f1e")));
	CHECK(win, "forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) CHECK(forma_window_set_font(win, font), "forma_window_set_font");
	else fprintf(stderr, "[skip] шрифт %s не найден\n", fontpath);

	/* --- декларативный тулбар ------------------------------------------- */
	FormaWidget *root_slot = NULL, *toolbar = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.spacing = forma_spacing(0.0f),
		.padding = forma_padding_trbl(8.0f, 10.0f, 8.0f, 10.0f),
		.out = &root_slot,
		FuiChildren(
			FuiBox(.name = forma_string("toolbar"),
				.direction = FORMA_DIRECTION_HORIZONTAL,
				.spacing = forma_spacing(6.0f),
				.padding = forma_padding_xy(6.0f, 4.0f),
				.background = forma_color_rgb((uint8_t)18, (uint8_t)26, (uint8_t)48),
				.rounding = forma_rounding(6.0f),
				.out = &toolbar,
				FuiChildren(
					FuiButton(.name = forma_string("tb_new"), .text = forma_string("New"),
						.rounding = forma_rounding(4.0f)),
					FuiButton(.name = forma_string("tb_open"), .text = forma_string("Open"),
						.rounding = forma_rounding(4.0f)),
					FuiSeparator(.size = { .width = forma_size_fixed(1.0f),
						.height = forma_size_fixed(22.0f) }),
					FuiButton(.name = forma_string("tb_file"), .text = forma_string("File"),
						.rounding = forma_rounding(4.0f),
						.background = forma_color_rgb((uint8_t)32, (uint8_t)46, (uint8_t)84)))),
			FuiLabel(.name = forma_string("canvas"), .text = forma_string("main console"),
				.size = { .width = forma_size_fill(), .height = forma_size_fill() },
				.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_CENTER,
				.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER))));
	CHECK(built.error == FORMA_UI_OK, forma_ui_error_name(built.error));
	CHECK(root_slot && toolbar, "out-слоты root/toolbar не заполнены");

	/* --- декларативное меню: отдельное popup-дерево ---------------------- */
	FormaWidget *menu_root = NULL;
	FormaUIResult perr = {0};
	FormaPopup *menu = forma_ui_popup(win, forma_popup_config(
		.close_on_escape = forma_bool(true),
		.close_on_outside_click = forma_bool(true),
		.background = forma_color_hex("#141d36"),
		.rounding = forma_rounding(8.0f)),
		FuiBox(.name = forma_string("menu"),
			.direction = FORMA_DIRECTION_VERTICAL,
			.spacing = forma_spacing(2.0f),
			.padding = forma_padding(6.0f),
			.size.width = forma_size_fixed(180.0f),
			.out = &menu_root,
			FuiChildren(
				FuiButton(.name = forma_string("mi_manifest"), .text = forma_string("Crew manifest"),
					.rounding = forma_rounding(4.0f)),
				FuiButton(.name = forma_string("mi_charts"), .text = forma_string("Star charts"),
					.rounding = forma_rounding(4.0f)),
				FuiSeparator(),
				FuiButton(.name = forma_string("mi_quit"), .text = forma_string("Dock and exit"),
					.rounding = forma_rounding(4.0f),
					.text_color = forma_color_rgb((uint8_t)255, (uint8_t)120, (uint8_t)120)))),
		&perr);
	CHECK(perr.error == FORMA_UI_OK, "forma_ui_popup (FORMA_UI popup-сборка)");
	CHECK(menu && menu_root, "forma_ui_popup вернул NULL/пустой корень");

	FormaWidget *tb_file = forma_window_find_widget(win, "tb_file");
	CHECK(tb_file, "forma_window_find_widget(tb_file)");

	/* --- императивная ветка: та же кнопка, что даёт Rc-замыкание --------- */
	FormaWidget *comms = forma_button_create(win, &(FormaButtonConfig){
		.name = forma_string("tb_comms"), .text = forma_string("Comms"),
		.rounding = forma_rounding(4.0f)});
	CHECK(comms, "forma_button_create");
	CHECK(forma_widget_add(toolbar, comms), "forma_widget_add отказал");
	CHECK(forma_button_set_on_click(comms, on_comms_click, NULL), "forma_button_set_on_click");
	CHECK(forma_widget_set_tooltip(comms, "long-range array"), "forma_widget_set_tooltip");

	/* Подписка уровня окна: Escape обрабатывает ядро попапа, своей логики нет. */
	FormaSubscription sub = forma_window_on(win, FORMA_EVENT_KEY_DOWN, on_window_key, NULL);
	CHECK(sub != 0, "forma_window_on вернул нулевой id");
	printf("[ok] window subscription id = %llu (счётчика подписок в C API нет)\n",
		(unsigned long long)sub);

	for (int i = 0; i < 2; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}

	/* --- панель: bounds -> anchor -> open --------------------------------- */
	CHECK(!forma_popup_is_open(menu), "панель открылась сама");
	/* ЭТОГО ШАГА НЕТ В RUST-ПРИМЕРЕ: ядро отвергает open() без bounds_set. */
	CHECK(forma_popup_set_bounds(menu, 0.0f, 0.0f, 180.0f, 96.0f), "forma_popup_set_bounds");
	CHECK(forma_popup_set_anchor(menu, tb_file), "forma_popup_set_anchor");
	CHECK(forma_popup_open(menu), "forma_popup_open");
	CHECK(forma_popup_is_open(menu), "forma_popup_is_open после open = false");

	FormaWidget *host = forma_popup_get_content(menu);
	CHECK(host, "forma_popup_get_content");
	forma_window_render(win);

	FormaRect hb = {0};
	CHECK(forma_widget_get_bounds(host, &hb), "forma_widget_get_bounds(content host)");
	printf("[ok] menu bounds = %gx%g @ %g,%g\n", hb.width, hb.height, hb.x, hb.y);
	CHECK(hb.width >= 170.0f && hb.height > 40.0f, "меню не разложено");

	/* handles() в C нет: пункты проверяются обратным чтением имён дерева. */
	int n_items = 0;
	const char *menu_names[4] = {"menu", "mi_manifest", "mi_charts", "mi_quit"};
	for (int i = 0; i < 4; i++)
		if (forma_window_find_widget(win, menu_names[i])) n_items++;
	printf("[ok] menu items resolvable = %d/4 (instead of popup handles)\n", n_items);
	CHECK(n_items >= 4, "декларативные пункты меню не связаны с панелью");

	/* Пункт меню читается как обычный виджет окна. */
	FormaWidget *quit = forma_window_find_widget(win, "mi_quit");
	CHECK(quit, "forma_window_find_widget(mi_quit)");
	FormaButtonConfig qc = {0};
	CHECK(forma_button_get(quit, &qc), "forma_button_get(mi_quit)");
	CHECK(qc.text.set && strcmp(qc.text.value, "Dock and exit") == 0, "текст пункта прочитан не тот");
	printf("[ok] mi_quit text = \"%s\"\n", qc.text.value);

	CHECK(forma_popup_close(menu), "forma_popup_close");
	CHECK(!forma_popup_is_open(menu), "панель не закрылась");
	forma_window_render(win);

	CHECK(forma_window_off(win, sub), "forma_window_off");
	CHECK(!forma_window_off(win, sub), "повторная отписка обязана вернуть false (аналог count==0)");
	printf("[ok] subscriptions after off: повторный off = false\n");
	CHECK(g_comms_clicks == 0, "клик пришёл без ввода");
	CHECK(g_key_events == 0, "KeyDown пришёл без ввода");

	/* Счётчик кнопок тулбара: декларативные + императивная сосуществуют.
	 * is_alive() в C нет — живость = имя резолвится и config читается. */
	int n_tb = 0;
	const char *tb_names[4] = {"tb_new", "tb_open", "tb_file", "tb_comms"};
	for (int i = 0; i < 4; i++) {
		FormaWidget *w = forma_window_find_widget(win, tb_names[i]);
		FormaButtonConfig bc = {0};
		if (w && forma_button_get(w, &bc)) n_tb++;
	}
	printf("[ok] toolbar buttons alive = %d/4\n", n_tb);
	CHECK(n_tb == 4, "кнопки тулбара не все живы");

	/* Панель переживает request_close только по милости ядра (forma_window.c
	 * чистит попапы вместе с окном); двойник освобождает её явно — тот же
	 * порядок, что у drop(FormaPopup) перед drop(window) в Rust. */
	CHECK(forma_popup_destroy(menu), "forma_popup_destroy");
	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex03_toolbar_menu\n");
	return 0;
}
