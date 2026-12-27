/*
 * twin_ex02_recycler.c — C-двойник примера 02 (список экипажа, Recycler).
 *
 * Та же последовательность, что в rust/examples/ex02_recycler.rs:
 * forma_window_create -> forma_font_load + forma_window_set_font -> forma_ui_build
 * (FuiBox + FuiLabel + FuiRecycler) -> forma_recycler_add_template (create/bind/fill
 * через FormaRecyclerTemplate) -> forma_recycler_set_count -> кадры ->
 * forma_recycler_scroll_to -> notify_inserted/removed/changed -> refresh ->
 * forma_widget_get_dimensions/get_bounds -> forma_recycler_destroy.
 *
 * Окно не показывается, нативные диалоги не поднимаются, foreground не меняется.
 *
 * Сборка (из корня репозитория):
 *   gcc twin_ex02_recycler.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o twin_ex02_recycler.exe
 * Запуск: PATH содержит каталог с forma_test_shared.dll; FORMA_FONTS_DIR — каталог шрифтов.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

static const char *CREW[40] = {
	"Cmdr. Vega", "Nav. Ilyushin", "Eng. Okonkwo", "Med. Sato", "Comms. Duarte",
	"Pilot. Novak", "Sci. Almeida", "Tech. Brenner", "Gunn. Mbeki", "Ops. Larsen",
	"Dr. Petrova", "Astro. Kaur", "Mech. Osei", "Sensor. Ruiz", "Dock. Ivanov",
	"Reactor. Haddad", "Life-supp. Lund", "Comms. Tanaka", "EVA. Moreau", "Med. Ali",
	"Nav. Chen", "Pilot. Silva", "Sci. Kowalski", "Tech. Nguyen", "Gunn. Diallo",
	"Ops. Ferreira", "Dr. Shah", "Astro. Bianchi", "Mech. Weber", "Sensor. Park",
	"Dock. Volkov", "Reactor. Mensah", "Life-supp. Berg", "Comms. Serrano", "EVA. Popov",
	"Med. Nkemdi", "Nav. Rossi", "Pilot. Haugen", "Sci. Yusuf", "Tech. Marchetti"
};

/* Счётчики и ассоциация «корень строки -> её ярлыки». В Rust это Rc<RefCell<..>>
 * внутри замыкания; в C — статика, потому что колбэки ядра свободны от времени
 * жизни. Форма хранения отличается, набор вызовов ядра — нет. */
static size_t g_created, g_bound;
static FormaWidget *g_row_root[64], *g_row_num[64], *g_row_name[64];
static size_t g_rows;

static FormaWidget *tpl_create(unsigned template_id, void *userdata) {
	(void)template_id;
	/* Ядро не передаёт окно в create — единственный способ достать его из
	 * колбэка = userdata. Rust-слой решает это FormaUiContext. */
	FormaWindow *win = (FormaWindow *)userdata;
	g_created++;
	return forma_box_create(win, &(FormaBoxConfig){
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.padding = forma_padding_xy(8.0f, 4.0f),
		.spacing = forma_spacing(10.0f),
		.rounding = forma_rounding(4.0f)});
}

static void tpl_fill(FormaWidget *root, unsigned template_id, void *userdata) {
	(void)template_id;
	FormaWindow *win = (FormaWindow *)userdata;
	if (g_rows >= 64) return;
	FormaWidget *num = forma_label_create(win, &(FormaLabelConfig){
		.size.width = forma_size_fixed(46.0f),
		.text_color = forma_color_hex("#5f7fbf")});
	FormaWidget *name = forma_label_create(win, &(FormaLabelConfig){
		.size.width = forma_size_fill()});
	if (!num || !name) return;
	if (!forma_widget_add(root, num) || !forma_widget_add(root, name)) return;
	g_row_root[g_rows] = root;
	g_row_num[g_rows] = num;
	g_row_name[g_rows] = name;
	g_rows++;
}

static void tpl_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)userdata;
	g_bound++;
	size_t slot = g_rows;
	for (size_t i = 0; i < g_rows; i++) {
		if (g_row_root[i] == item) { slot = i; break; }
	}
	if (slot >= g_rows) return;
	const char *who = CREW[index % 40];
	char buf[16];
	snprintf(buf, sizeof buf, "%03llu", (unsigned long long)(index + 1));
	FormaLabelConfig num = {0};
	num.text = forma_string(buf);
	(void)forma_label_set(g_row_num[slot], &num);
	FormaLabelConfig nm = {0};
	nm.text = forma_string(who);
	(void)forma_label_set(g_row_name[slot], &nm);
	(void)forma_widget_set_tooltip(g_row_name[slot], who);
	FormaColor stripe = (index % 2 == 0)
		? forma_color_rgb((uint8_t)16, (uint8_t)24, (uint8_t)48)
		: forma_color_rgb((uint8_t)22, (uint8_t)32, (uint8_t)62);
	(void)forma_widget_set_background(item, stripe);
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — crew manifest"),
		.width = 480, .height = 420,
		.root_color = forma_color_hex("#070b18")));
	if (!win) { fprintf(stderr, "forma_window_create отказал\n"); return 1; }

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) {
		if (!forma_window_set_font(win, font)) { fprintf(stderr, "forma_window_set_font отказал\n"); return 1; }
	} else {
		fprintf(stderr, "[skip] шрифт %s не найден — font_size не задаётся\n", fontpath);
	}

	FormaWidget *list = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(12.0f),
		.spacing = forma_spacing(8.0f),
		.background = forma_color_rgb((uint8_t)7, (uint8_t)11, (uint8_t)24),
		.clip = forma_bool(true),
		FuiChildren(
			FuiLabel(.name = forma_string("title"), .text = forma_string("CREW MANIFEST"),
				.font_size = forma_metric(18.0f),
				.text_color = forma_color_rgb((uint8_t)120, (uint8_t)190, (uint8_t)255)),
			FuiRecycler(.name = forma_string("crew"),
				.size.width = forma_size_fill(), .size.height = forma_size_fill(),
				.direction = FORMA_DIRECTION_VERTICAL,
				.spacing = forma_spacing(3.0f),
				.default_item_height = forma_metric(28.0f),
				.max_instances = forma_count(6),
				.scrollable = forma_bool(true),
				.clip = forma_bool(true),
				.overscan = forma_metric(60.0f),
				.out = &list))));
	if (built.error != FORMA_UI_OK || !list) {
		fprintf(stderr, "forma_ui_build отказал: %s\n", forma_ui_error_name(built.error));
		return 1;
	}

	FormaRecyclerTemplate tpl = {0};
	tpl.template_id = 1;
	tpl.create = tpl_create;
	tpl.bind = tpl_bind;
	tpl.fill = tpl_fill;
	tpl.userdata = win; /* окно прокидывается через userdata — см. tpl_create */
	if (!forma_recycler_add_template(list, &tpl)) {
		fprintf(stderr, "forma_recycler_add_template отказал\n");
		return 1;
	}
	if (!forma_recycler_set_count(list, 40) || forma_recycler_get_count(list) != 40) {
		fprintf(stderr, "forma_recycler_set_count/get_count не сошлись\n");
		return 1;
	}

	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}
	printf("[ok] viewport: instances created = %zu, binds = %zu\n", g_created, g_bound);
	if (!(g_created > 0 && g_bound == g_created)) { fprintf(stderr, "первичная привязка некорректна\n"); return 1; }

	size_t created0 = g_created;
	if (!forma_recycler_scroll_to(list, 20)) { fprintf(stderr, "forma_recycler_scroll_to отказал\n"); return 1; }
	for (int i = 0; i < 2; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}
	printf("[ok] after scroll_to(20): created = %zu, binds = %zu\n", g_created, g_bound);
	if (!(g_bound > g_created && g_bound - g_created >= 10 && g_created <= 2 * created0)) {
		fprintf(stderr, "переиспользование не подтверждено\n");
		return 1;
	}

	/* Вставка сдвигает и число записей: set_count перед notify не вызывается. */
	if (!forma_recycler_notify_inserted(list, 0, 5) || forma_recycler_get_count(list) != 45) {
		fprintf(stderr, "notify_inserted: count не равен 45\n");
		return 1;
	}
	forma_window_render(win);
	if (!forma_recycler_notify_removed(list, 0, 5) || forma_recycler_get_count(list) != 40) {
		fprintf(stderr, "notify_removed: count не равен 40\n");
		return 1;
	}
	forma_window_render(win);
	if (!forma_recycler_notify_changed(list, 20, 1) || !forma_recycler_refresh(list)) {
		fprintf(stderr, "notify_changed/refresh отказали\n");
		return 1;
	}
	for (int i = 0; i < 2; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}

	FormaDimensions dims = forma_widget_get_dimensions(list);
	FormaRect b;
	if (!forma_widget_get_bounds(list, &b)) { fprintf(stderr, "forma_widget_get_bounds отказал\n"); return 1; }
	printf("[ok] recycler size = width.mode=%d height.mode=%d, bounds = %fx%f\n",
		(int)dims.width.mode, (int)dims.height.mode, b.width, b.height);
	if (!(b.width > 100.0f && b.height > 100.0f)) { fprintf(stderr, "размер списка не сошёлся\n"); return 1; }

	if (!forma_recycler_destroy(list)) { fprintf(stderr, "forma_recycler_destroy отказал\n"); return 1; }
	forma_window_render(win);
	printf("[ok] rows still tracked = %zu\n", g_rows);

	forma_window_request_close(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex02_recycler\n");
	return 0;
}
