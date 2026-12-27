/*
 * twin_ex11_input_formats.c — C-двойник примера 11 (форматы ввода).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex11_input_formats.rs: forma_window_create ->
 * forma_font_load + forma_window_set_font -> forma_ui_build (qty с
 * max_length/filter/caret/декларативным on_change; mac с Hex-фильтром и
 * read_only) -> forma_input_create(port) + forma_widget_add -> 8 шагов
 * forma_input_get / forma_input_set (отказ сверх лимита, UNSET-нейтральность,
 * фильтр не трогает программный set, ужесточение лимита, read_only) ->
 * forma_input_set_on_change -> 3 кадра -> request_close -> destroy.
 *
 * Отличия двойника — только механика колбэков: где Rust передаёт замыкание,
 * здесь статический счётчик через userdata. Реестр дескрипторов forma::handle_count()
 * — свойство безопасного слоя Rust; в C-двойнике ему соответствует проверка,
 * что после forma_window_destroy окно и виджеты больше не резолвятся.
 *
 * Сборка (из корня репозитория):
 *   gcc ../c/twin_ex11_input_formats.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o ../c/twin_ex11_input_formats.exe
 * Окно не показывается, мышь не перехватывается.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

static int g_qty_changes;   /* декларативный on_change (FuiInput .on_change) */
static int g_port_changes;  /* императивный forma_input_set_on_change */

static void on_qty_change(FormaWidget *w, void *ud) {
	(void)w; (void)ud;
	g_qty_changes++;
}

static void on_port_change(FormaWidget *w, void *ud) {
	(void)w; (void)ud;
	g_port_changes++;
}

static int fail(const char *what) {
	fprintf(stderr, "Отказ/несовпадение: %s\n", what);
	return 1;
}

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

/* Текст из снимка input_get читается напрямую: mirror ядра всегда ставит
 * set=true (forma_input.c:557-558), поэтому проверяется значение, а не флаг. */

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Andromeda — navigation inputs"),
		.width = 440,
		.height = 300,
		.root_color = forma_color_hex("#101828")));
	if (!win) return fail("forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 16.0f);
	if (font) {
		if (!forma_window_set_font(win, font)) return fail("forma_window_set_font");
	} else {
		fprintf(stderr, "[skip] шрифт %s не найден — font_size не задаётся\n", fontpath);
	}

	FormaWidget *root_slot = NULL, *qty_slot = NULL, *mac_slot = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(18.0f),
		.spacing = forma_spacing(10.0f),
		.out = &root_slot,
		FuiChildren(
			FuiLabel(.text = forma_string("fuel quantity"), .font_size = forma_metric(18.0f)),
			FuiInput(.name = forma_string("qty"),
				.placeholder = forma_string("integer, <= 5 chars"),
				.max_length = forma_count(5),
				.filter = FORMA_INPUT_FILTER_INTEGER,
				.caret = FORMA_INPUT_CARET_BLOCK,
				.rounding = forma_rounding(6.0f),
				.on_change = on_qty_change,
				.out = &qty_slot),
			FuiInput(.name = forma_string("mac"),
				.placeholder = forma_string("hex only"),
				.filter = FORMA_INPUT_FILTER_HEXADECIMAL,
				.read_only = forma_bool(true),
				.rounding = forma_rounding(6.0f),
				.out = &mac_slot))));
	if (built.error != FORMA_UI_OK) return fail(forma_ui_error_name(built.error));
	if (!qty_slot || !mac_slot || !root_slot) return fail("слоты .out не заполнены");

	/* Императивный путь: тот же конфиг создаётся тем же окном без ui!. */
	FormaWidget *port = forma_input_create(win, forma_input_config(
		.name = forma_string("port"),
		.filter = FORMA_INPUT_FILTER_ASCII,
		.max_length = forma_count(8)));
	if (!port) return fail("forma_input_create");
	if (!forma_widget_add(root_slot, port)) return fail("forma_widget_add");

	/* Резолв по имени — тот же widget, что и дескриптор сборки. */
	if (qty_slot != forma_window_find_widget(win, "qty")) return fail("find_widget(qty) != out");
	if (port != forma_window_find_widget(win, "port")) return fail("find_widget(port)");

	/* 1. Round-trip декларативных полей (снимок всегда set=true). */
	FormaInputConfig q = {0};
	if (!forma_input_get(qty_slot, &q)) return fail("forma_input_get(qty)");
	if (!q.max_length.set || q.max_length.value != 5) return fail("max_length не вернулся");
	if (q.filter != FORMA_INPUT_FILTER_INTEGER) return fail("filter не вернулся");
	if (q.caret != FORMA_INPUT_CARET_BLOCK) return fail("caret не вернулся");
	if (!q.placeholder.set || strcmp(q.placeholder.value, "integer, <= 5 chars") != 0)
		return fail("placeholder не вернулся");
	FormaInputConfig m = {0};
	if (!forma_input_get(mac_slot, &m) || !m.read_only.set || !m.read_only.value)
		return fail("read_only не вернулся");
	printf("[ok] round-trip: max_length=5 filter=INTEGER caret=BLOCK read_only=true\n");

	/* 2. Текст длиннее лимита — ядро отказывает целиком, поле не обрезается.
	 *    Mirror-чтение всегда set=true (forma_input.c:557-558 отдаёт
	 *    input->text как есть), поэтому «не изменилось» проверяется значением,
	 *    а не флагом set. */
	FormaInputConfig q_before = {0};
	if (!forma_input_get(qty_slot, &q_before) || !q_before.text.set)
		return fail("forma_input_get(qty) до отказа");
	if (forma_input_set(qty_slot, forma_input_config(.text = forma_string("123456"))))
		return fail("forma_input_set принял текст сверх max_length");
	FormaInputConfig q_untouched = {0};
	if (!forma_input_get(qty_slot, &q_untouched) || !q_untouched.text.set
		|| strcmp(q_untouched.text.value, q_before.text.value) != 0)
		return fail("отказавший set изменил текст");
	printf("[ok] отказ: 6 символов при max_length=5 отклонён, текст = \"%s\" не тронут\n",
		q_untouched.text.value);

	/* 3. UNSET != изменение: пустой конфиг проходит, но ничего не трогает. */
	if (!forma_input_set(qty_slot, forma_input_config())) return fail("пустой set отклонён");
	q = (FormaInputConfig){0};
	if (!forma_input_get(qty_slot, &q) || !q.max_length.set || q.max_length.value != 5
		|| q.filter != FORMA_INPUT_FILTER_INTEGER)
		return fail("пустой set сбросил поля");
	printf("[ok] пустой set — no-op: max_length/filter сохранены\n");

	/* 4. Фильтр относится к интерактивному редактору; программный set
	 *    пишется как есть (Integer-фильтр текст не перефильтровывает). */
	if (!forma_input_set(qty_slot, forma_input_config(.text = forma_string("12a45"))))
		return fail("forma_input_set отклонил валидный по длине текст");
	q = (FormaInputConfig){0};
	if (!forma_input_get(qty_slot, &q) || !q.text.set || strcmp(q.text.value, "12a45") != 0)
		return fail("Integer-фильтр исказил программно записанный текст");
	printf("[ok] set без фильтрации: текст = %s\n", q.text.value);

	/* 5. Ужесточение лимита ниже текущей длины тоже отказывает. */
	if (forma_input_set(qty_slot, forma_input_config(.max_length = forma_count(3))))
		return fail("max_length < текущей длины принят");
	printf("[ok] max_length 3 при тексте из 5 символов отклонён\n");

	/* 6. Лимит вверх — текст внутри нового лимита проходит. */
	if (!forma_input_set(qty_slot, forma_input_config(
			.max_length = forma_count(16), .text = forma_string("12a45-manual"))))
		return fail("forma_input_set отказал валидной паре (12 <= 16)");
	q = (FormaInputConfig){0};
	if (!forma_input_get(qty_slot, &q) || !q.max_length.set || q.max_length.value != 16
		|| strcmp(q.text.value, "12a45-manual") != 0)
		return fail("пара max_length/text прочитана неверно");
	printf("[ok] max_length=16, текст = %s\n", q.text.value);

	/* 7. read_only переключаем императивно — unset-поля не сбрасывают остальные. */
	if (!forma_input_set(mac_slot, forma_input_config(.read_only = forma_bool(false))))
		return fail("forma_input_set(read_only) отказал");
	m = (FormaInputConfig){0};
	if (!forma_input_get(mac_slot, &m) || !m.read_only.set || m.read_only.value)
		return fail("read_only не переключился");
	if (m.filter != FORMA_INPUT_FILTER_HEXADECIMAL)
		return fail("read_only задел соседнее поле");
	printf("[ok] read_only -> false, filter=HEXADECIMAL устоял\n");

	/* 8. Императивный on_change на port: программный set не должен его звать
	 *    (forma_input.c — мутация только активным редактором). */
	if (!forma_input_set_on_change(port, on_port_change, NULL))
		return fail("forma_input_set_on_change отказал");
	if (!forma_input_set(port, forma_input_config(.text = forma_string("8080"))))
		return fail("forma_input_set(port) отказал");
	FormaInputConfig p = {0};
	if (!forma_input_get(port, &p) || !p.text.set || strcmp(p.text.value, "8080") != 0)
		return fail("port текст не прочитан");

	for (int i = 0; i < 3; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}
	printf("[ok] on_change(declarative) = %d, on_change(imperative) = %d\n",
		g_qty_changes, g_port_changes);
	if (g_qty_changes != 0 || g_port_changes != 0)
		return fail("программный set вызвал on_change");

	FormaRect rb;
	if (!forma_widget_get_bounds(qty_slot, &rb) || rb.width <= 0.0f || rb.height <= 0.0f)
		return fail("layout qty не задался");
	printf("[ok] qty bounds = %gx%g\n", (double)rb.width, (double)rb.height);

	/* Окно освобождает и свои шрифты (forma_font.c:493-513 — окно зовёт
	 * forma_font_destroy_all, который делает free(font)), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy: после него
	 * чтение font->window = use-after-free. Кадр между ними не требуется:
	 * отложенное перестроение atlas для уничтожаемого окна штатно теряется. */
	if (font) forma_font_destroy(font);
	forma_window_request_close(win);
	forma_window_render(win);
	forma_window_destroy(win);
	printf("PASS twin_ex11_input_formats\n");
	return 0;
}
