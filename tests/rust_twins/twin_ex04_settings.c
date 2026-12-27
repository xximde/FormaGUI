/*
 * twin_ex04_settings.c — C-двойник примера 04 (панель настроек).
 *
 * Та же последовательность вызовов ядра, что в
 * rust/examples/ex04_settings.rs: forma_window_create -> forma_font_load +
 * forma_window_set_font -> forma_ui_build (checkbox/switch/slider/spinner с
 * именованными слотами on_change) -> forma_checkbox_create/forma_slider_create +
 * forma_widget_add -> 2 кадра -> forma_*_get / forma_*_set (частичный set) ->
 * forma_widget_on/off -> forma_window_on(CLOSE_REQUESTED) с prevent_default ->
 *forma_window_off -> request_close -> forma_window_destroy.
 *
 * Дополнительно (это и есть смысл двойника) здесь показан правильный вызов
 * forma_spinner_set с forma_spinner_values + forma_spinner_selection: безопасный
 * слой Rust флаг selected.set не выставляет, и выбор не закрепляется. Двойник
 * воспроизводит оба варианта — «как шлёт SDK» и «как надо», см. a/b.
 *
 * Сборка (из корня репозитория):
 *   gcc ../c/twin_ex04_settings.c -I src/includes \
 *       -L build/windows-release/tests -lforma_test_shared -o ../c/twin_ex04_settings.exe
 * Окно не показывается, нативные диалоги не поднимаются.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forma/forma.h"

static int g_chk_changes;   /* счётчик именованного слота on_change */
static int g_sld_changes;
static int g_close_deliveries;
static int g_close_saw_checked = -1;
static FormaWidget *g_chk;  /* колбэку C нужен доступ к виджету: userdata */

static void on_chk_change(FormaWidget *w, bool checked, void *ud) {
	(void)w; (void)checked; (void)ud;
	g_chk_changes++;
}

static void on_sld_change(FormaWidget *w, float value, void *ud) {
	(void)w; (void)value; (void)ud;
	g_sld_changes++;
}

static void on_widget_event(FormaEvent *ev, void *ud) {
	(void)ev; (void)ud;
}

/*
 * Поставка ядра: читает живую модель виджета и отменяет built-in закрытие.
 * Разрешённые вызовы внутри dispatch — только чтение и подписки (контракт реентерабельности ядра).
 */
static void on_close_requested(FormaEvent *ev, void *ud) {
	(void)ud;
	FormaCheckboxConfig cfg;
	if (forma_checkbox_get(g_chk, &cfg))
		g_close_saw_checked = cfg.checked.set ? (cfg.checked.value ? 1 : 0) : -1;
	if (ev->type == FORMA_EVENT_WINDOW_CLOSE_REQUESTED)
		g_close_deliveries++;
	ev->default_prevented = true;
}

static int fail(const char *what) {
	fprintf(stderr, "Отказ/несовпадение: %s\n", what);
	return 1;
}

static const char *env_or(const char *key, const char *fallback) {
	const char *v = getenv(key);
	return (v && *v) ? v : fallback;
}

int main(void) {
	FormaWindow *win = forma_window_create(forma_window_config(
		.title = forma_string("Settings"),
		.width = 480,
		.height = 360,
		.root_color = forma_color_hex("#101418")));
	if (!win) return fail("forma_window_create");

	char fontpath[4096];
	snprintf(fontpath, sizeof fontpath, "%s/sharetech.otf", env_or("FORMA_FONTS_DIR", "fonts"));
	FormaFont *font = forma_font_load(win, fontpath, 15.0f);
	if (font) {
		if (!forma_window_set_font(win, font)) return fail("forma_window_set_font");
	} else {
		fprintf(stderr, "[skip] шрифт %s не найден\n", fontpath);
	}

	FormaWidget *root_slot = NULL, *chk_slot = NULL, *sw_slot = NULL;
	FormaWidget *sl_slot = NULL, *sp_slot = NULL;
	FormaUIResult built = forma_ui_build(win, FuiBox(
		.name = forma_string("root"),
		.direction = FORMA_DIRECTION_VERTICAL,
		.padding = forma_padding(16.0f),
		.spacing = forma_spacing(8.0f),
		.out = &root_slot,
		FuiChildren(
			FuiCheckbox(.name = forma_string("chk_autostart"), .checked = forma_bool(false),
				.checked_background = forma_color_rgb((uint8_t)40, (uint8_t)120, (uint8_t)255),
				.on_change = on_chk_change, .out = &chk_slot),
			FuiSwitch(.name = forma_string("sw_dark"), .checked = forma_bool(true), .out = &sw_slot),
			FuiSlider(.name = forma_string("sl_volume"),
				.min = forma_float(0.0f), .max = forma_float(100.0f),
				.value = forma_float(40.0f), .step = forma_float(5.0f),
				.size.width = forma_size_fill(), .on_change = on_sld_change, .out = &sl_slot),
			/* Без values — ровно то же, что отдаёт безопасный слой (гэп). */
			FuiSpinner(.name = forma_string("sp_layout"), .placeholder = forma_string("Layout"),
				.item_height = forma_metric(22.0f), .out = &sp_slot))));
	if (built.error != FORMA_UI_OK)
		return fail(forma_ui_error_name(built.error));

	/* Императивная ветка тех же видов. */
	FormaWidget *im_chk = forma_checkbox_create(win, &(FormaCheckboxConfig){
		.checked = forma_bool(true), .name = forma_string("chk_im")});
	FormaWidget *im_sld = forma_slider_create(win, &(FormaSliderConfig){
		.min = forma_float(0.0f), .max = forma_float(10.0f),
		.value = forma_float(2.0f), .step = forma_float(1.0f), .name = forma_string("sl_im")});
	if (!im_chk || !im_sld) return fail("forma_checkbox_create / forma_slider_create");
	if (!forma_widget_add(root_slot, im_chk) || !forma_widget_add(root_slot, im_sld))
		return fail("forma_widget_add");

	for (int i = 0; i < 2; i++) {
		forma_window_invalidate(win);
		forma_window_render(win);
		(void)forma_window_wait_event(win, 1);
	}

	/* Дескрипты из .out совпадают с поиском окна — тот же контракт . */
	if (chk_slot != forma_window_find_widget(win, "chk_autostart"))
		return fail("find_widget(chk_autostart) != out");
	if (sl_slot != forma_window_find_widget(win, "sl_volume"))
		return fail("find_widget(sl_volume) != out");

	/* 1. Эхо декларации. */
	FormaCheckboxConfig cc = {0};
	FormaSwitchConfig sc = {0};
	FormaSliderConfig sl = {0};
	if (!forma_checkbox_get(chk_slot, &cc) || !cc.checked.set || cc.checked.value)
		return fail("forma_checkbox_get: checked != false");
	if (!forma_switch_get(sw_slot, &sc) || !sc.checked.set || !sc.checked.value)
		return fail("forma_switch_get: checked != true");
	if (!forma_slider_get(sl_slot, &sl) || sl.min.value != 0.0f || sl.max.value != 100.0f
		|| sl.value.value != 40.0f || sl.step.value != 5.0f)
		return fail("forma_slider_get: декларация прочитана не та");
	printf("[ok] декларация: checkbox=false switch=true slider=%g в [%g..%g] step=%g\n",
		sl.value.value, sl.min.value, sl.max.value, sl.step.value);

	/* 2. Чтение `*_get` — ЭФФЕКТИВНОЕ состояние, а не история записи: ядро
	 * проставляет set=true и резолвит цвета из темы (forma_box.c:913-914 для
	 * box-флагов, та же схема у slider-цветов). Метрики unset сохраняют
	 * set=false — см. проверку constraints.max_width рядом, а size-политика
	 * читается эхом декларации. */
	if (!sl.fill_color.set || !sl.hover_background.set)
		return fail("цвета резолвятся из темы, unset не читается unset'ом");
	if (sl.constraints.max_width.set)
		return fail("незаданная метрика обязана читаться set=false");
	if (!sl.size.width.set || sl.size.width.mode != FORMA_SIZE_FILL)
		return fail("декларативный Fill не читается эхом");
	if (!sl.min.set || !sl.max.set || !sl.value.set)
		return fail("заданные поля обязаны читаться с set");
	{
		FormaSliderConfig plain = {0};
		if (!forma_slider_get(im_sld, &plain) || plain.fill_color.r != sl.fill_color.r
			|| plain.fill_color.g != sl.fill_color.g || plain.fill_color.b != sl.fill_color.b)
			return fail("тема одна на окно — эффективный fill обязан совпасть");
	}
	printf("[ok] effective-чтение: fill_color/hover_background .set = 1 (тема), "
		"min/max/value .set = 1, constraints.max_width .set = 0, size.width = FILL\n");

	/* 3. Частичный set: меняется только выставленное поле. */
	if (!forma_slider_set(sl_slot, &(FormaSliderConfig){ .value = forma_float(75.0f) }))
		return fail("forma_slider_set");
	FormaSliderConfig after = {0};
	if (!forma_slider_get(sl_slot, &after) || after.value.value != 75.0f
		|| after.min.value != 0.0f || after.max.value != 100.0f || after.step.value != 5.0f)
		return fail("частичный set задел соседние поля");
	if (!forma_checkbox_set(chk_slot, &(FormaCheckboxConfig){ .checked = forma_bool(true) }))
		return fail("forma_checkbox_set");
	if (!forma_switch_set(sw_slot, &(FormaSwitchConfig){ .checked = forma_bool(false) }))
		return fail("forma_switch_set");
	if (!forma_slider_set(im_sld, &(FormaSliderConfig){ .value = forma_float(7.5f) }))
		return fail("forma_slider_set (императивный)");
	/* Значение проходит квантование по шагу: forma_slider_set → snap_values
	 * (forma_slider.c:230, реализация :109-133) — ближайший кратный шагу узел,
	 * при равных расстояниях нижний (:127 строгое `<`). step=1 → 7.5 читается 7. */
	FormaSliderConfig im_after = {0};
	if (!forma_slider_get(im_sld, &im_after) || im_after.value.value != 7.0f)
		return fail("forma_slider_get после set: ожидался нижний узел 7.0");
	if (!forma_slider_set(im_sld, &(FormaSliderConfig){ .value = forma_float(7.6f) })
		|| !forma_slider_get(im_sld, &im_after) || im_after.value.value != 8.0f)
		return fail("7.6 при step=1 обязан квантоваться в 8.0");
	forma_window_invalidate(win);
	forma_window_render(win);
	(void)forma_window_wait_event(win, 1);

	/* 4. Программный set не порождает событий. */
	if (g_chk_changes != 0 || g_sld_changes != 0) return fail("set породил on_change");
	if (!forma_checkbox_get(chk_slot, &cc) || !cc.checked.value) return fail("checkbox не обновился");
	if (!forma_switch_get(sw_slot, &sc) || sc.checked.value) return fail("switch не обновился");
	printf("[ok] set без событий: on_change = %d/%d, состояния прочитаны\n",
		g_chk_changes, g_sld_changes);

	/* 5a. Как шлёт безопасный слой: selected.index без selected.set -> выбор тот же. */
	if (!forma_spinner_set(sp_slot, &(FormaSpinnerConfig){ .selected = {.index = 2, .set = false} }))
		return fail("forma_spinner_set (selected без set) обязан пройти");
	FormaSpinnerConfig sp_cfg = {0};
	if (!forma_spinner_get(sp_slot, &sp_cfg) || sp_cfg.selected.index != FORMA_SPINNER_NO_SELECTION)
		return fail("лакуна не воспроизводится: выбор закрепился без selected.set");
	printf("[ok] 5a selected без .set: index = NO_SELECTION (гэп безопасного слоя)\n");

	/* 5b. Правильный вызов ядра: пункты + выбор в одном set. */
	static const char *items[3] = {"Comfort", "Coherent", "Compact"};
	if (!forma_spinner_set(sp_slot, &(FormaSpinnerConfig){
		.values = forma_spinner_values(items, 3),
		.selected = forma_spinner_selection(2) }))
		return fail("forma_spinner_set(values + selection)");
	sp_cfg = (FormaSpinnerConfig){0};
	if (!forma_spinner_get(sp_slot, &sp_cfg) || !sp_cfg.values.set || sp_cfg.values.count != 3
		|| sp_cfg.selected.index != 2
		|| strcmp(sp_cfg.values.items[2], "Compact") != 0)
		return fail("forma_spinner_get: значения/выбор прочитаны неверно");
	printf("[ok] 5b values+selection: count = %zu, index = %zu, item = %s\n",
		sp_cfg.values.count, sp_cfg.selected.index, sp_cfg.values.items[2]);
	if (sp_cfg.placeholder.value && strcmp(sp_cfg.placeholder.value, "Layout") != 0)
		return fail("placeholder потерян после set");

	/* 6. Подписка виджета: регистрация и возврат слота. */
	g_chk = chk_slot;
	FormaSubscription wsub = forma_widget_on(chk_slot, FORMA_EVENT_MOUSE_DOWN, on_widget_event, NULL);
	if (wsub == 0) return fail("forma_widget_on вернул 0");
	if (!forma_widget_off(chk_slot, wsub)) return fail("forma_widget_off");
	if (forma_widget_off(chk_slot, wsub)) return fail("повторное forma_widget_off не отказало");
	printf("[ok] forma_widget_on -> id %llu, off = true, повторный off = false\n",
		(unsigned long long)wsub);

	/* 7. Настоящая поставка: close-requested читает живую модель и.prevent. */
	FormaSubscription sat = forma_window_on(win, FORMA_EVENT_WINDOW_CLOSE_REQUESTED,
		on_close_requested, NULL);
	if (sat == 0) return fail("forma_window_on");

	forma_window_request_close(win);
	forma_window_render(win);
	if (g_close_deliveries != 1) return fail("WINDOW_CLOSE_REQUESTED не доставлен");
	if (g_close_saw_checked != 1) return fail("колбэк не увидел зафиксированную модель");
	if (!forma_window_is_open(win)) return fail("default_prevented не удержал окно");
	printf("[ok] close-requested: доставка = 1, модель в колбэке = checked true, окно живо\n");

	forma_window_request_close(win);
	forma_window_render(win);
	if (g_close_deliveries != 2) return fail("повторный запрос не доставлен");
	if (!forma_window_off(win, sat)) return fail("forma_window_off");
	if (forma_window_off(win, sat)) return fail("повторное forma_window_off не отказало");
	printf("[ok] повторный запрос доставлен (%d), подписка снята\n", g_close_deliveries);

	forma_window_request_close(win);
	forma_window_render(win);
	if (forma_window_is_open(win)) return fail("без подписки закрытие не произошло");

	/* Окно освобождает и свои шрифты (forma_font.c:493-513), поэтому
	 * forma_font_destroy обязан идти ДО forma_window_destroy. */
	if (font) forma_font_destroy(font);
	forma_window_destroy(win);
	printf("PASS twin_ex04_settings\n");
	return 0;
}
