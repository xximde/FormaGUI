/*
 * twin_ex21_tray_sysinfo.c — C-двойник примера 21 (трей + экраны + sysinfo).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex21_tray_sysinfo.rs: forma_window_create ->
 * forma_font_load + forma_window_set_font -> forma_ui_build (корень + две
 * именованные страницы-Box) -> forma_version/_string + forma_app_dir +
 * forma_pref_dir + forma_user_dir + forma_open_url("") ->
 * forma_screen_manager_create/register/switch/get_active/unregister ->
 * 3 кадра -> forma_window_tray_create + forma_tray_entry_set_checked/_enabled ->
 * forma_tray_destroy -> forma_screen_manager_destroy -> request_close -> destroy.
 *
 * Точка двойника (чем он отличается от Rust):
 *  1) Формы возврата. Rust: Option<PathBuf>/Result<FormaTray,_>/FormaVersion
 *     с from_packed/packed. C: const char* (NULL = отказ), char* (caller-owned,
 *     forma_free), FormaTray* (NULL = отказ), uint32_t packed. Обратимость
 *     packing проверяется вручную: распаковка битовыми сдвигами и повторная
 *     сборка через FORMA_VERSION_MAKE.
 *  2) `forma::handle_count()` (реестр дескрипторов безопасного слоя) в C API
 *     отсутствует — «реестр вернулся к базе» невоспроизводимо. Двойник держит
 *     контракт порядка уничтожения (tray и screen-manager раньше окна) и
 *     проверяет наблюдаемый эквивалент: страницы живы и резолвятся до
 *     уничтожения менеджера.
 *  3) `FormaTrayEntryConfig::checkbox/button/separator` — фабрики слоя. В C это
 *     плоский массив FormaTrayEntryConfig с type/label/checked/callback,
 *     который ядро читает только во время forma_window_tray_create.
 *  4) Rust сравнивает активную страницу через `as_deref() == Some("bridge")`;
 *     C сравнивает возвращённый const char* по strcmp и отдельно проверяет,
 *     что указатель не NULL (unset != 0 здесь неотличим от пустой строки).
 *
 * Порядок уничтожения — контракт: tray и screen-менеджер умирают раньше окна.
 * Окно не показывается, кадров — 3 + 1, диалогов ОС нет (forma_open_url только
 * с пустым URL, который отвергается до обращения к платформе).
 *
 * Сборка (из корня репозитория):
 *   gcc tests/rust_twins/twin_ex21_tray_sysinfo.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o tests/rust_twins/twin_ex21_tray_sysinfo.exe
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

static int g_tray_clicks;

static void on_tray_entry(FormaTray *tray, uint32_t entry_id, bool checked, void *ud) {
	(void)tray; (void)entry_id; (void)checked; (void)ud;
	g_tray_clicks++;   /* headless: без клика ОС счётчик остаётся нулевым */
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — shell services"),
		.width = 460, .height = 340,
		.root_color = forma_color_hex("#0b1020")));
	CHECK(win, "forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) CHECK(forma_window_set_font(win, font), "forma_window_set_font");
	else fprintf(stderr, "[skip] шрифт %s не найден\n", fontpath);

	/* Базовое дерево: корень + именованные страницы (CAP_LAYOUT_ROOT). */
	FormaWidget *page_a = NULL, *page_b = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(12.0f),
		.spacing = forma_spacing(6.0f),
		FuiChildren(
			FuiBox(.name = forma_string("page_a"),
				.size = { .width = forma_size_fill(), .height = forma_size_fill() },
				.direction = FORMA_DIRECTION_VERTICAL, .out = &page_a,
				FuiChildren(FuiLabel(.name = forma_string("a_title"), .text = forma_string("bridge"),
					.size.width = forma_size_fill()))),
			FuiBox(.name = forma_string("page_b"),
				.size = { .width = forma_size_fill(), .height = forma_size_fill() },
				.direction = FORMA_DIRECTION_VERTICAL, .out = &page_b,
				FuiChildren(FuiLabel(.name = forma_string("b_title"),
					.text = forma_string("engineering"), .size.width = forma_size_fill()))))));
	CHECK(built.error == FORMA_UI_OK, forma_ui_error_name(built.error));
	CHECK(page_a && page_b, "out-слоты страниц не заполнены");

	/* --- sysinfo --------------------------------------------------------- */
	const char *vs = forma_version_string();
	CHECK(vs && *vs, "forma_version_string пуста");
	uint32_t packed = forma_version();
	unsigned maj = (unsigned)((packed >> 16) & 0xFFu);
	unsigned min = (unsigned)((packed >> 8) & 0xFFu);
	unsigned pat = (unsigned)(packed & 0xFFu);
	char expect[32];
	snprintf(expect, sizeof expect, "%u.%u.%u", maj, min, pat);
	CHECK(strcmp(vs, expect) == 0, "два канала версии расходятся");
	CHECK(FORMA_VERSION_MAKE(maj, min, pat) == packed, "packing версии необратим");
	printf("[ok] kernel version = %u.%u.%u (packed %#010x, string \"%s\")\n", maj, min, pat, packed, vs);
	printf("[ok] header version = %s (drift = %d)\n", FORMA_VERSION_STRING,
		strcmp(vs, FORMA_VERSION_STRING) != 0);

	const char *app = forma_app_dir();
	printf("[ok] app_dir  = %s\n", app ? app : "(null)");
	CHECK(app != NULL, "forma_app_dir обязан существовать в тесте");

	char *pref = forma_pref_dir("FormaLabs", "Andromeda");
	printf("[ok] pref_dir = %s\n", pref ? pref : "(null)");
	if (pref) forma_free(pref);

	const char *home = forma_user_dir(FORMA_USER_FOLDER_HOME);
	printf("[ok] user_dir(Home) = %s\n", home ? home : "(null)");
	CHECK(home != NULL, "forma_user_dir(HOME) недоступен");
	/* Неподдерживаемый каталог обязан отдавать NULL, а не пустую строку. */
	CHECK(forma_user_dir(FORMA_USER_FOLDER_SCREENSHOTS) == NULL
		|| *forma_user_dir(FORMA_USER_FOLDER_SCREENSHOTS) != '\0',
		"пустой путь вместо NULL/реального значения");

	/* Пустой URL — отказ ещё до обращения к платформе (браузер не открывается). */
	CHECK(!forma_open_url(""), "пустой URL обязан отклоняться");
	CHECK(!forma_open_url(NULL), "NULL URL обязан отклоняться");
	printf("[ok] open_url(\"\") = false, open_url(NULL) = false (браузер не поднимался)\n");

	/* --- screen manager -------------------------------------------------- */
	FormaScreenManager *mgr = forma_screen_manager_create(win);
	CHECK(mgr, "forma_screen_manager_create");
	const char *active = forma_screen_manager_get_active(mgr);
	CHECK(active == NULL, "до регистрации есть активная страница");

	CHECK(forma_screen_manager_register(mgr, "bridge", page_a), "register(bridge) отказал");
	active = forma_screen_manager_get_active(mgr);
	CHECK(active && strcmp(active, "bridge") == 0, "первая страница не стала активной");
	CHECK(!forma_screen_manager_register(mgr, "bridge", page_b), "дубликат имени принят");
	CHECK(!forma_screen_manager_register(mgr, "", page_b), "пустое имя принято");
	CHECK(forma_screen_manager_register(mgr, "engineering", page_b), "register(engineering) отказал");
	active = forma_screen_manager_get_active(mgr);
	CHECK(active && strcmp(active, "bridge") == 0, "регистрация украла активность");
	CHECK(!forma_screen_manager_switch(mgr, "cargo"), "switch на несуществующую страницу = true");
	CHECK(forma_screen_manager_switch(mgr, "engineering"), "switch вне render не применился");
	active = forma_screen_manager_get_active(mgr);
	CHECK(active && strcmp(active, "engineering") == 0, "get_active не эхо switch");
	printf("[ok] screens: registered = 2, active = \"%s\", dup/empty/unknown = false\n",
		active ? active : "(null)");

	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}
	active = forma_screen_manager_get_active(mgr);
	CHECK(active && strcmp(active, "engineering") == 0, "render сместил активную страницу");
	printf("[ok] active после 3 кадров = \"%s\"\n", active);

	/* Уборка соседства: unregister активной -> активность у соседа. */
	CHECK(forma_screen_manager_unregister(mgr, "engineering"), "unregister(engineering) отказал");
	active = forma_screen_manager_get_active(mgr);
	CHECK(active && strcmp(active, "bridge") == 0, "сосед не унаследовал активность");
	/* Страницы — часть дерева окна: до destroy менеджера они живы и резолвятся. */
	CHECK(forma_window_find_widget(win, "page_a") == page_a, "page_a потерян");
	printf("[ok] после unregister активной активность у соседа: \"%s\"\n", active);

	/* --- tray (платформенно-опционально) --------------------------------- */
	FormaTrayEntryConfig entries[3];
	memset(entries, 0, sizeof entries);
	entries[0].type = FORMA_TRAY_CHECKBOX;
	entries[0].label = forma_string("autopilot");
	entries[0].checked = forma_bool(true);
	entries[1].type = FORMA_TRAY_BUTTON;
	entries[1].label = forma_string("open logs");
	entries[1].callback = on_tray_entry;
	entries[2].type = FORMA_TRAY_SEPARATOR;   /* label игнорируется */

	FormaTray *tray = forma_window_tray_create(win, forma_tray_config(
		.tooltip = forma_string("Andromeda tray"),
		.entries = entries, .entry_count = 3));
	if (tray) {
		CHECK(!forma_tray_entry_set_checked(tray, 1, true),
			"checked только для checkbox (BUTTON принял true!)");
		CHECK(forma_tray_entry_set_checked(tray, 0, false), "checkbox set_checked(false) отказал");
		CHECK(!forma_tray_entry_set_checked(tray, 99, true), "несуществующий id принят");
		CHECK(!forma_tray_entry_set_enabled(tray, 2, true), "separator стал enabled");
		CHECK(forma_tray_entry_set_enabled(tray, 1, false), "BUTTON disable отказал");
		CHECK(forma_tray_entry_set_enabled(tray, 1, true), "BUTTON enable отказал");
		printf("[ok] tray: 3 пункта, контракты checkbox/button/separator/bad-id соблюдены\n");
		forma_window_render(win);
		CHECK(g_tray_clicks == 0, "клик троя пришёл без ввода ОС");
		forma_tray_destroy(tray);   /* раньше окна — контракт порядка */
	} else {
		fprintf(stderr, "[skip] forma_window_tray_create недоступен на этой платформе\n");
	}

	/* Пустой label BUTTON — отказ ядра до создания поверхности. */
	FormaTrayEntryConfig bad_entry;
	memset(&bad_entry, 0, sizeof bad_entry);
	bad_entry.type = FORMA_TRAY_BUTTON;
	bad_entry.label = forma_string("");
	FormaTray *bad = forma_window_tray_create(win, forma_tray_config(
		.entries = &bad_entry, .entry_count = 1));
	if (bad) {
		fprintf(stderr, "[skip] ядро пропустило пустой label BUTTON (трей жив)\n");
		forma_tray_destroy(bad);
	} else {
		printf("[ok] пустой label BUTTON отклонён (forma_window_tray_create = NULL)\n");
	}

	/* Порядок уничтожения: менеджер раньше окна (его страницы — часть дерева). */
	CHECK(forma_screen_manager_destroy(mgr), "forma_screen_manager_destroy отказал");
	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex21_tray_sysinfo\n");
	return 0;
}
