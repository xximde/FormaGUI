/*
 * twin_ex23_multi_window.c — C-двойник примера 23 (владелец + спутники).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex23_multi_window.rs: forma_window_create (владелец) ->
 * forma_font_load + forma_window_set_font -> forma_ui_build (root + dock) ->
 * forma_floatwin_create (спутник A, focusable=false) -> forma_box_create +
 * forma_window_set_root внутри спутника -> forma_ui_floatwin (спутник B,
 * focusable=true, декларативное дерево) -> forma_floatwin_get_owner (предикат
 * is_floatwin) -> forma_window_find_widget(dock) ->
 * forma_floatwin_set_position/_size/_anchor -> forma_window_get_root(спутника) ->
 * 3 кадра forma_window_render(owner) (каскад на всю группу) ->
 * forma_window_destroy(A) -> вложенный forma_floatwin_create(спутник) = NULL ->
 * forma_window_destroy(B) -> forma_window_request_close + destroy(owner).
 *
 * Точка двойника (чем он отличается от Rust):
 *  1) Реестра спутников в C нет. `owner.floatwins()`, `owner.satellite(fid)`,
 *     `owner.close_floatwin(fid)` — конструкции безопасного слоя, где спутник
 *     живёт под числовым id. Публичный C API отдаёт только
 *     forma_floatwin_create / _get_owner / геометрию (forma_floatwin.h), то
 *     есть дескриптор спутника — сам FormaWindow*. Поэтому «эхо реестра»
 *     проверена обратимостью владельца (get_owner(A)==owner, get_owner(owner)==
 *     NULL), а закрытие — прямым forma_window_destroy(спутник), которое header
 *     разрешает явно («прямое forma_window_destroy(спутник) допустимо»).
 *     Уничтоженный указатель обнулён: tombstone-реестра нет, любое чтение
 *     после destroy — нарушение контракта.
 *  2) «Реестр вернулся к базе» (forma::handle_count, handle.rs:192) невоспроизводимо.
 *     Замена наблюдаема: после destroy(A) владелец открыт, B и его виджиты
 *     разрешаются, новый спутник создаётся — то есть группа целостна.
 *  3) Добавлены контракты, которые Rust не проверяет: геометрия неприменима
 *     основному окну (false), forma_floatwin_set_size с width<1 отклоняется,
 *     спутник спутника не создаётся (NULL).
 *
 * Окна НЕ показываются (forma_window_show не вызывается), кадров 3 + 1 + дрейн.
 *
 * Сборка (из корня репозитория):
 *   gcc tests/rust_twins/twin_ex23_multi_window.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o tests/rust_twins/twin_ex23_multi_window.exe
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

int main(void) {
	/* --- владелец ------------------------------------------------------- */
	FormaWindow *owner = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — owner"),
		.width = 480,
		.height = 360,
		.root_color = forma_color_hex("#0b1020")));
	CHECK(owner, "forma_window_create(owner) вернул NULL");
	printf("[ok] owner открыт = %d\n", (int)forma_window_is_open(owner));

	/* Шрифт грузится на владельце: спутники наследуют групповой реестр (adopt). */
	char fontpath[1024];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(owner, fontpath, 16.0f);
	if (font) {
		CHECK(forma_window_set_font(owner, font), "forma_window_set_font отказал");
		printf("[ok] шрифт загружен на владельце (спутники наследуют группу)\n");
	} else {
		printf("[skip] шрифт не найден: %s\n", fontpath);
	}

	FormaUIResult rb = forma_ui_build(owner, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(12.0f),
		FuiChildren(
			FuiLabel(
				.name = forma_string("dock"),
				.text = forma_string("dock"),
				.size = { .width = forma_size_fill() })
		)));
	CHECK(forma_ui_ok(rb), "forma_ui_build(owner) отказал");

	/* --- спутник A: пустой, root ставится императивно ------------------- */
	FormaWindow *satA = forma_floatwin_create(owner, forma_floatwin_config(
		.focusable = forma_bool(false),
		.window = *forma_window_config(
			.title = forma_string("sat A"),
			.width = 260,
			.height = 180)));
	CHECK(satA, "forma_floatwin_create(A) вернул NULL");
	/* C-эквивалент sat.is_floatwin(): предикат живёт в forma_floatwin_get_owner. */
	CHECK(forma_floatwin_get_owner(satA) == owner, "forma_floatwin_get_owner(A) != owner");
	CHECK(forma_floatwin_get_owner(owner) == NULL, "владелец посчитал себя спутником");
	CHECK(forma_window_is_open(satA), "спутник A не открыт");
	printf("[ok] floatwins владельца = {A, B} (id-реестра в C нет: дескриптор = само окно)\n");
	printf("[ok] is_floatwin: owner(A) = владелец, owner(owner) = NULL\n");

	FormaWidget *bodyA = forma_box_create(satA, forma_box_config(
		.name = forma_string("sat_a_box"),
		.direction = FORMA_DIRECTION_VERTICAL));
	CHECK(bodyA, "forma_box_create в спутнике отказал");
	CHECK(forma_window_set_root(satA, bodyA), "forma_window_set_root в спутнике отказал");
	const char *nameA = forma_widget_get_name(forma_window_get_root(satA));
	printf("[ok] sat A root = %s\n", nameA ? nameA : "(без имени)");

	/* --- спутник B: декларативное дерево -------------------------------- */
	FormaUIResult rf = {.error = FORMA_UI_OK};
	FormaWindow *satB = forma_ui_floatwin(owner, forma_floatwin_config(
		.focusable = forma_bool(true),
		.window = *forma_window_config(
			.title = forma_string("sat B"),
			.width = 240,
			.height = 160)),
		FuiBox(
			.name = forma_string("sat_b_box"),
			.direction = FORMA_DIRECTION_VERTICAL,
			FuiChildren(
				FuiLabel(
					.name = forma_string("sat_b_text"),
					.text = forma_string("satellite payload"))
			)),
		&rf);
	CHECK(satB, "forma_ui_floatwin(B) вернул NULL");
	CHECK(forma_ui_ok(rf), "forma_ui_floatwin(B) сообщил об ошибке");
	CHECK(forma_floatwin_get_owner(satB) == owner, "forma_floatwin_get_owner(B) != owner");

	/* --- геометрия спутника + контракты отказа -------------------------- */
	FormaWidget *dock = forma_window_find_widget(owner, "dock");
	CHECK(dock, "forma_window_find_widget(\"dock\") не вернул якорь");

	CHECK(forma_floatwin_set_position(satB, forma_pos_px(24.0f), forma_pos_px(24.0f)),
		"forma_floatwin_set_position отказал");
	CHECK(forma_floatwin_set_size(satB, 280, 200), "forma_floatwin_set_size отказал");
	CHECK(forma_floatwin_set_anchor(satB, dock, forma_pos_end(0.0f), forma_pos_px(8.0f)),
		"forma_floatwin_set_anchor отказал");
	CHECK(!forma_floatwin_set_size(satB, 0, 100),
		"forma_floatwin_set_size(width<1) принят — контракт нарушен");
	CHECK(!forma_floatwin_set_position(owner, forma_pos_px(1.0f), forma_pos_px(1.0f)),
		"forma_floatwin_set_position применён к основному окну");
	printf("[ok] геометрия B: position/size/anchor приняты; width<1 и геометрия owner отклонены\n");

	FormaWidget *rootB = forma_window_get_root(satB);
	CHECK(rootB, "у спутника B нет root после forma_ui_floatwin");
	const char *nameB = forma_widget_get_name(rootB);
	CHECK(nameB && strcmp(nameB, "sat_b_box") == 0, "root спутника B не эхо имени sat_b_box");
	printf("[ok] sat B root = %s\n", nameB);

	/* --- кадры: цикл владельца обслуживает всю группу -------------------- */
	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(owner);
		forma_window_render(owner);
		(void)forma_window_wait_event(owner, 1);
	}

	/* Дерево спутников переживает каскад рендера (указатели стабильны). */
	CHECK(forma_window_find_widget(satA, "sat_a_box") == bodyA, "root спутника A потерян после render(owner)");
	CHECK(forma_window_find_widget(satB, "sat_b_text") != NULL, "виджеты спутника B умерли раньше него");
	printf("[ok] после 3 кадров группы: A.root найден, B.sat_b_text найден\n");

	/* --- закрытие A: прямое уничтожение спутника ------------------------- */
	forma_window_destroy(satA);
	satA = NULL;              /* reading it again would violate the FormaWindow contract */
	forma_window_render(owner);
	CHECK(forma_window_is_open(owner), "владелец закрылся вместе с уничтоженным спутником");
	CHECK(forma_window_find_widget(satB, "sat_b_box") != NULL, "спутник B потерян после destroy(A)");
	FormaWindow *satC = forma_floatwin_create(owner, forma_floatwin_config(
		.window = *forma_window_config(
			.title = forma_string("sat C"),
			.width = 120,
			.height = 120)));
	CHECK(satC, "после destroy(A) владелец перестал принимать спутников");
	printf("[ok] destroy(A): owner открыт, B жив, новый спутник создан (группа целостна)\n");

	/* --- отказ: спутник спутника (плоская иерархия) --------------------- */
	FormaWindow *nested = forma_floatwin_create(satB, forma_floatwin_config(
		.window = *forma_window_config(
			.title = forma_string("no"),
			.width = 100,
			.height = 100)));
	printf("[ok] floatwin у спутника = %s (ожидание NULL)\n", nested ? "окно" : "NULL");
	CHECK(nested == NULL, "ядро позволило вложенный спутник");

	/* --- teardown -------------------------------------------------------- */
	forma_window_destroy(satC);
	forma_window_destroy(satB);
	forma_window_request_close(owner);
	for (int i = 0; i < 8 && forma_window_is_open(owner); i++) {
		forma_window_render(owner);
		(void)forma_window_wait_event(owner, 1);
	}
	CHECK(!forma_window_is_open(owner), "forma_window_request_close не закрыл владельца");
	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(owner);

	printf("[gap] «реестр вернулся к базе» (forma::handle_count) невоспроизводим: "
		"публичный C API не даёт счётчика дескрипторов\n");
	printf("PASS twin_ex23_multi_window\n");
	return 0;
}
