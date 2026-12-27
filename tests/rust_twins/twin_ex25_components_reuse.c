/*
 * twin_ex25_components_reuse.c — C-двойник примера 25 (переиспользование компонентов).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex25_components_reuse.rs: forma_window_create ->
 * forma_font_load + forma_window_set_font -> forma_ui_build (root + header/body/
 * footer, в каждом FuiComponent с одним кодом сборки) -> 3 кадра ->
 * forma_window_find_widget(badge_*) + forma_widget_get_bounds + forma_label_get ->
 * forma_ui_build с тем же именем «root» (занято живым деревом) -> отказ ->
 * forma_window_request_close -> forma_window_destroy.
 *
 * Точка двойника (чем он отличается от Rust):
 *  1) Компонент в C — это НЕ замыкание, а пара { FormaUIComponentFn build;
 *     void *userdata } (forma_ui.h:159-164). Rust-фабрика badge(tag, log, parents)
 *     возвращает FuiComponent с захваченными Rc<RefCell<Vec<String>>>; здесь тот
 *     же код обслуживает три точки вставки одной функцией, а «захваты» разведены
 *     на static-журналы (общее состояние) и userdata = метка вставки. Различие
 *     родителей компонент читает из аргумента parent (forma_widget_get_name):
 *     отдельного forma_widget_get_parent в публичном C API нет.
 *  2) `is_alive()` в C нет: живость виджета проверяется обратным чтением —
 *     forma_window_find_widget по имени + forma_widget_get_bounds/forma_label_get
 *     (мёртвый указатель разыгрывать запрещено, tombstone-реестра нет).
 *  3) Ключевой гэп SDK/ядра: `FormaError::NameOccupied` синтезируется безопасным
 *     слоем ДО вызова ядра (node.rs:200 -> handle::live_name_taken ->
 *     forma_window_find_widget). В публичном C API такого кода нет:
 *     FormaUIError ограничивается ERR_CREATE/ERR_ROOT_INSTALL, а занятость имени
 *     решает сам конструктор виджета. Двойник печатает фактический код отказа и
 *     проверяет то, что в C действительно наблюдаемо: отказ + целость прежнего
 *     дерева + неизменность журнала сборок.
 *
 * Окно не показывается; кадров 3.
 *
 * Сборка (из корня репозитория):
 *   gcc tests/rust_twins/twin_ex25_components_reuse.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o tests/rust_twins/twin_ex25_components_reuse.exe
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

/* --- «захваты» замыкания: общее состояние трёх экземпляров ---------------- */
#define JCAP 8
static char g_log[JCAP][40];        /* «build:<tag>» — журнал вызовов сборки */
static int g_log_n;
static char g_parents[JCAP][40];    /* имена родителей точек вставки */
static int g_parents_n;
static int g_built;                 /* успешно построенных поддереев компонента */

static char TAG_HEADER[] = "header";
static char TAG_BODY[] = "body";
static char TAG_FOOTER[] = "footer";

static void journal(char (*dst)[40], int *n, const char *s) {
	if (*n < JCAP) snprintf(dst[*n], 40, "%s", s);
	(*n)++;
}

/* Один и тот же код сборки для трёх мест вставки: FuiComponent{build, userdata}. */
static FormaUIResult badge_build(FormaWidget *parent, void *userdata) {
	const char *tag = (const char *)userdata;
	char line[40];
	snprintf(line, sizeof line, "build:%s", tag ? tag : "?");
	journal(g_log, &g_log_n, line);
	journal(g_parents, &g_parents_n, parent ? (forma_widget_get_name(parent) ? forma_widget_get_name(parent) : "") : "");

	char boxname[40], lblname[40];
	snprintf(boxname, sizeof boxname, "badge_%s", tag ? tag : "?");
	snprintf(lblname, sizeof lblname, "badge_%s_text", tag ? tag : "?");

	FormaWidget *made = NULL;
	FormaUIResult r = forma_ui_add(parent, FuiBox(
		.name = forma_string(boxname),
		.direction = FORMA_DIRECTION_HORIZONTAL,
		FuiChildren(
			FuiLabel(
				.name = forma_string(lblname),
				.text = forma_string("component"))),
		.out = &made));
	if (forma_ui_ok(r) && made) g_built++;
	return r;
}

/* Rust-фабрика badge(tag, log, parents) в C: узел с компонентом-указателем. */
#define FUI_BADGE(tag) FuiComponent(&(const FormaUIComponent){ badge_build, (tag) })

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — reusable components"),
		.width = 440,
		.height = 320,
		.root_color = forma_color_hex("#0b1020")));
	CHECK(win, "forma_window_create отказал");

	char fontpath[1024];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) {
		CHECK(forma_window_set_font(win, font), "forma_window_set_font отказал");
		printf("[ok] шрифт загружен и назначен\n");
	} else {
		printf("[skip] шрифт не найден: %s\n", fontpath);
	}

	/* Один код — три точки вставки. */
	FormaUIResult rb = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(12.0f),
		.spacing = forma_spacing(6.0f),
		FuiChildren(
			FuiBox(.name = forma_string("header"), FuiChildren(FUI_BADGE(TAG_HEADER))),
			FuiBox(.name = forma_string("body"), FuiChildren(FUI_BADGE(TAG_BODY))),
			FuiBox(.name = forma_string("footer"), FuiChildren(FUI_BADGE(TAG_FOOTER)))
		)));
	CHECK(forma_ui_ok(rb), "forma_ui_build с тремя компонентами отказал");

	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}

	/* 1) Один код — три экземпляра: build вызван трижды, родители разные. */
	static const char *EXP_LOG[3] = { "build:header", "build:body", "build:footer" };
	static const char *EXP_PARENT[3] = { "header", "body", "footer" };
	CHECK(g_log_n == 3, "компонент вошёл не трижды");
	CHECK(g_parents_n == 3, "журнал родителей разошёлся с журналом сборок");
	for (int i = 0; i < 3; i++)
		CHECK(strcmp(g_log[i], EXP_LOG[i]) == 0, "журнал сборок не эхо точек вставки");
	for (int i = 0; i < 3; i++)
		CHECK(strcmp(g_parents[i], EXP_PARENT[i]) == 0, "родитель компонента определён неверно");
	printf("[ok] component builds = %d (родители: %s, %s, %s)\n",
		g_log_n, g_parents[0], g_parents[1], g_parents[2]);

	/* 2) Каждый экземпляр построил свои виджеты — проверяем обратным чтением. */
	CHECK(g_built == 3, "успешно построенных поддереев компонента != 3");
	for (int i = 0; i < 3; i++) {
		char n1[40], n2[40];
		snprintf(n1, sizeof n1, "badge_%s", EXP_PARENT[i]);
		snprintf(n2, sizeof n2, "badge_%s_text", EXP_PARENT[i]);
		FormaWidget *bx = forma_window_find_widget(win, n1);
		FormaWidget *tx = forma_window_find_widget(win, n2);
		CHECK(bx && tx, "виджет компонента не найден обратным чтением");
		FormaRect rect = {0};
		CHECK(forma_widget_get_bounds(bx, &rect), "forma_widget_get_bounds отказал");
		FormaLabelConfig lc;
		memset(&lc, 0, sizeof lc);
		CHECK(forma_label_get(tx, &lc), "forma_label_get внутри компонента отказал");
		CHECK(lc.text.set && lc.text.value && strcmp(lc.text.value, "component") == 0,
			"текст метки внутри компонента не эхо описания");
	}
	printf("[ok] badge_* и badge_*_text разрешены во всех трёх точках, текст = \"component\"\n");

	FormaWidget *bh = forma_window_find_widget(win, "badge_header");
	FormaWidget *bf = forma_window_find_widget(win, "badge_footer");
	FormaRect hb = {0}, fb = {0};
	CHECK(bh && bf, "якорные бейджи не найдены");
	CHECK(forma_widget_get_bounds(bh, &hb) && forma_widget_get_bounds(bf, &fb), "bounds бейджей отказали");
	printf("[ok] badge rects: header y=%.0f, footer y=%.0f (разные места дерева)\n",
		(double)hb.y, (double)fb.y);
	CHECK(fb.y > hb.y, "компоненты встали не в свои контейнеры");

	/* 3) Повторная сборка с занятым именем: отказ, живое дерево не повреждено. */
	FormaUIResult rr = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		FuiChildren(FUI_BADGE(TAG_HEADER))));
	printf("[ok] rebuild rejected: error = %s (depth = %u, child = %u, root = %p)\n",
		forma_ui_error_name(rr.error), rr.depth, rr.child_index, (void *)rr.root);
	CHECK(!forma_ui_ok(rr), "пересборка с занятым именем не отклонена");
	CHECK(forma_window_find_widget(win, "badge_body") != NULL,
		"отказавшая пересборка повредила живое дерево");
	CHECK(g_log_n == 3, "компонент построился несмотря на отказ сборки");

	/* request_close -> destroy: каскад снимает и компоненты, и их виджеты. */
	forma_window_request_close(win);
	forma_window_render(win);
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);

	printf("[gap] FormaUIError не знает NAME_OCCUPIED: в Rust отказ синтезирует безопасный слой ");
	printf("(node.rs:200 -> forma_window_find_widget), ядро отвечает кодом %s\n",
		forma_ui_error_name(rr.error));
	printf("[gap] forma_widget_get_parent/is_alive/handle_count в C API нет — "
		"живость проверена обратным чтением\n");
	printf("PASS twin_ex25_components_reuse\n");
	return 0;
}
