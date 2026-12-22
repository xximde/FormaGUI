/*
 * Демо forma_demo_declarative — интерфейс приложения собирается одним
 * вызовом forma_ui_build из Fui-дескрипторов; императивного построения
 * дерева нет. Только публичный API (<forma/forma.h>).
 *
 * Показано: плоские поля узлов — те же имена, что у forma_*_config (у явных
 * нулей forma_metric(0)/forma_bool(false) set-флаги сохраняются), локальный
 * размер текста .font_size (карточки, без второго экземпляра шрифта),
 * подписки .events, доступ к виджетам через .out, компонент-
 * функции (FuiComponent) с доступом по имени через forma_window_find_widget,
 * декларативное содержимое popup (forma_ui_popup), RecyclerView (декларативный
 * узел + обычная регистрация шаблона), динамические forma_ui_add с обработкой
 * ошибок построения (диагностика FormaUIResult + откат), обычные setters.
 *
 * Popup создаётся/уничтожается после forma_window_render, а не из callback:
 * внутри кадра set_root-подобные операции недоступны. Тот же паттерн отложенного
 * применения — для forma_ui_add и демонстрации ошибки построения: структурные
 * добавления запрещены во время dispatch событий (семантика forma_widget_add),
 * callback-и лишь выставляют флаги, применяемые в main loop между кадрами.
 *
 * Тексты виджетов ASCII: fonts/sharetech.otf не содержит кириллицы.
 * Ассеты копируются рядом с exe CMake; при отсутствии шрифта демка
 * деградирует на default font.
 */
#include <forma/forma.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ---------- палитра ---------- */

#define C_WINDOW   forma_color_rgb(24, 26, 32)
#define C_DAY      forma_color_rgb(52, 56, 64)
#define C_PANEL    forma_color_rgb(36, 40, 50)
#define C_ACCENT   forma_color_rgb(72, 132, 224)
#define C_TEXT     forma_color_rgb(224, 228, 236)
#define C_MUT      forma_color_rgb(150, 156, 170)
#define C_ORANGE   forma_color_rgb(228, 150, 74)

/* ---------- состояние ---------- */

#define MAX_BLOCKS 32

typedef struct {
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget *status;
	FormaWidget *slider_value;
	FormaWidget *popup_button;
	FormaWidget *host;
	FormaWidget *blocks[MAX_BLOCKS];
	int block_count;
	unsigned frames;
	int input_changes;
	bool night;
	bool popup_open_requested;
	bool popup_close_requested;
	bool add_requested;
	bool error_requested;
	FormaPopup *popup;
	char status_buf[192];
	char slider_buf[32];
	char card_bufs[3][32];
	char block_bufs[MAX_BLOCKS][32];
	char popup_label_buf[64];
} App;

static App g_app;

static void set_status(const char *text) {
	snprintf(g_app.status_buf, sizeof g_app.status_buf, "%s", text);
	forma_label_set(g_app.status, forma_label_config(.text = forma_string(g_app.status_buf), .text_color = C_MUT));
}

/* ---------- компонент: статистическая карточка ---------- */

static const char *const g_card_titles[3] = {"Frames", "Blocks", "List items"};
static const char *const g_card_value_names[3] = {"card_value_frames", "card_value_blocks", "card_value_items"};

static FormaUIResult card_build(FormaWidget *parent, void *userdata) {
	int index = (int)(intptr_t)userdata;
	return forma_ui_add(parent, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(8.0f), .spacing = forma_spacing(2.0f),
			.background = C_PANEL, .rounding = forma_rounding(6.0f),
		FuiChildren(
			FuiLabel(.text = forma_string(g_card_titles[index]), .text_color = C_MUT,
				.font_size = forma_metric(13.0f)),
			FuiLabel(
				.text = forma_string("0"), .name = forma_string(g_card_value_names[index]), .text_color = C_TEXT))));
}

static const FormaUIComponent g_cards[3] = {
	{.build = card_build, .userdata = (void *)0},
	{.build = card_build, .userdata = (void *)1},
	{.build = card_build, .userdata = (void *)2}
};

/* ---------- RecyclerView: шаблон записи ---------- */

static FormaWidget *row_create(unsigned template_id, void *userdata) {
	(void)template_id;
	(void)userdata;
	return forma_label_create(g_app.window, forma_label_config(.text = forma_string("")));
}

static void row_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)userdata;
	static char buf[32];
	snprintf(buf, sizeof buf, "row %llu", (unsigned long long)index);
	forma_label_set(item, forma_label_config(.text = forma_string(buf)));
}

static const FormaRecyclerTemplate g_row_template = {
	.template_id = 1,
	.create = row_create,
	.bind = row_bind
};

/* ---------- реакции событий (обычные setters) ---------- */

static void on_checkbox_change(FormaWidget *widget, bool checked, void *userdata) {
	(void)widget;
	(void)userdata;
	set_status(checked ? "checkbox: on" : "checkbox: off");
}

static void on_switch_change(FormaWidget *widget, bool checked, void *userdata) {
	(void)widget;
	(void)userdata;
	g_app.night = checked;
	forma_box_set(g_app.root, forma_box_config(
		.background = checked ? C_WINDOW : C_DAY));
	set_status(checked ? "switch: night theme" : "switch: day theme");
}

static void on_input_change(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	static char buf[64];
	g_app.input_changes++;
	snprintf(buf, sizeof buf, "input: %d changes", g_app.input_changes);
	set_status(buf);
}

static void on_slider_change(FormaWidget *widget, float value, void *userdata) {
	(void)widget;
	(void)userdata;
	snprintf(g_app.slider_buf, sizeof g_app.slider_buf, "%.1f", (double)value);
	forma_label_set(g_app.slider_value, forma_label_config(.text = forma_string(g_app.slider_buf)));
}

/* Структурные добавления (forma_ui_add) недоступны во время dispatch: callback
 * только запрашивает добавление, применяет его main loop между кадрами. */
static void on_click_add_block(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	g_app.add_requested = true;
}

static void apply_add_block(void) {
	g_app.add_requested = false;
	if (g_app.block_count >= MAX_BLOCKS) {
		set_status("limit of 32 blocks reached");
		return;
	}
	int i = g_app.block_count;
	snprintf(g_app.block_bufs[i], sizeof g_app.block_bufs[i], "block %d", i);
	FormaUIResult r = forma_ui_add(g_app.host, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(26.0f),
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.padding = forma_padding(6.0f), .spacing = forma_spacing(0.0f),
			.background = C_ACCENT, .rounding = forma_rounding(4.0f),
		FuiChildren(
			FuiLabel(.text = forma_string(g_app.block_bufs[i]), .text_color = C_TEXT))));
	if (!forma_ui_ok(r)) {
		snprintf(g_app.status_buf, sizeof g_app.status_buf,
			"add failed: %s (kind=%d depth=%u index=%u)", forma_ui_error_name(r.error),
			(int)r.kind, r.depth, r.child_index);
		forma_label_set(g_app.status, forma_label_config(.text = forma_string(g_app.status_buf), .text_color = C_ORANGE));
		return;
	}
	g_app.blocks[g_app.block_count++] = r.root;
	set_status("forma_ui_add: block added");
}

static void on_click_remove_block(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	if (g_app.block_count == 0) {
		set_status("nothing to remove");
		return;
	}
	forma_widget_delete(g_app.blocks[--g_app.block_count]);
	set_status("forma_widget_delete: last block removed");
}

/* Ошибка построения: forma_ui_add отказывает и откатывается, приложение
 * продолжает работать; диагностика из FormaUIResult выводится в статус.
 * Вызов отложен до main loop — из callback-а он был бы отклонён как
 * попытка структурной мутации в кадре (FORMA_UI_ERR_ADD). */
static void on_click_force_error(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	g_app.error_requested = true;
}

static void apply_force_error(void) {
	g_app.error_requested = false;
	FormaUIResult r = forma_ui_add(g_app.host, FuiButton(
		.text = forma_string("never created"), .name = forma_string("Bad Name")));
	if (forma_ui_ok(r)) {
		set_status("unexpected: error not reproduced");
		return;
	}
	snprintf(g_app.status_buf, sizeof g_app.status_buf,
		"build error: %s (kind=%d depth=%u index=%u), rolled back",
		forma_ui_error_name(r.error), (int)r.kind, r.depth, r.child_index);
	forma_label_set(g_app.status, forma_label_config(.text = forma_string(g_app.status_buf), .text_color = C_ORANGE));
}

static void on_click_popup(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	g_app.popup_open_requested = true;
}

/* .events: подписки Event Core уровня виджета поверх конфигурационных
 * on_click/on_change — набор callback-ов с общим userdata. */
static void on_hover_enter(FormaEvent *event, void *userdata) {
	(void)event;
	(void)userdata;
	set_status("hover: enter");
}

static void on_hover_leave(FormaEvent *event, void *userdata) {
	(void)event;
	(void)userdata;
	set_status("hover: leave");
}

static void on_click_popup_close(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	g_app.popup_close_requested = true;
}

/* ---------- главная декларативная сборка ---------- */

static bool build_ui(void) {
	FormaUIResult r = forma_ui_build(g_app.window, FuiBox(
			.size.width = forma_size_fill(), .size.height = forma_size_fill(),
			.direction = FORMA_DIRECTION_VERTICAL,
			.padding = forma_padding(10.0f), .spacing = forma_spacing(8.0f),
			.background = C_WINDOW,
		.out = &g_app.root,
		FuiChildren(
			/* заголовок + статус */
			FuiBox(
					.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
					.direction = FORMA_DIRECTION_HORIZONTAL,
					.padding = forma_padding(0.0f), .spacing = forma_spacing(8.0f),
				FuiChildren(
					FuiLabel(
						.text = forma_string("FormaGUI - Declarative UI"), .text_color = C_TEXT),
					FuiLabel(
						.text = forma_string("ready"), .size.width = forma_size_fill(),
						.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_RIGHT, .text_color = C_MUT,
						.out = &g_app.status))),
			FuiSeparator(
				.size.height = forma_size_fixed(1.0f), .color = C_PANEL),
			/* карточки-компоненты */
			FuiBox(
					.size.width = forma_size_fill(), .size.height = forma_size_fixed(64.0f),
					.direction = FORMA_DIRECTION_HORIZONTAL,
					.padding = forma_padding(0.0f), .spacing = forma_spacing(8.0f),
				FuiChildren(
					FuiComponent(&g_cards[0]),
					FuiComponent(&g_cards[1]),
					FuiComponent(&g_cards[2]))),
			/* контролы: checkbox / switch / input / slider */
			FuiBox(
					.size.width = forma_size_fill(), .size.height = forma_size_fixed(26.0f),
					.direction = FORMA_DIRECTION_HORIZONTAL,
					.padding = forma_padding(0.0f), .spacing = forma_spacing(12.0f),
				FuiChildren(
					FuiCheckbox(
						.checked = forma_bool(true),
						.tooltip = forma_string("Demo checkbox: event updates the status line"),
						.on_change = on_checkbox_change),
					FuiSwitch(
						.tooltip = forma_string("Demo switch: same state API as checkbox"),
						.on_change = on_switch_change),
					FuiInput(
						.placeholder = forma_string("type here"),
						.size.width = forma_size_fixed(180.0f),
						.tooltip = forma_string("Echoes typed text into the status line"),
						.on_change = on_input_change),
					FuiSlider(
						.min = forma_float(0.0f), .max = forma_float(100.0f),
						.value = forma_float(50.0f), .size.width = forma_size_fill(),
						.on_change = on_slider_change),
					FuiLabel(
						.text = forma_string("50.0"), .size.width = forma_size_fixed(64.0f),
						.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_RIGHT, .text_color = C_TEXT,
						.out = &g_app.slider_value))),
			/* кнопки действий */
			FuiBox(
					.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
					.direction = FORMA_DIRECTION_HORIZONTAL,
					.padding = forma_padding(0.0f), .spacing = forma_spacing(8.0f),
				FuiChildren(
					FuiButton(
						.text = forma_string("Add block"), .size.width = forma_size_fill(),
						.background = C_ACCENT,
						.tooltip = forma_string("Appends one card block to the list"),
						.on_click = on_click_add_block),
					FuiButton(
						.text = forma_string("Remove last"), .size.width = forma_size_fill(),
						.tooltip = forma_string("Removes the last card block"),
						.on_click = on_click_remove_block),
					FuiButton(
						.text = forma_string("Force error"), .size.width = forma_size_fill(),
						.on_click = on_click_force_error),
					FuiButton(
						.text = forma_string("Popup"), .size.width = forma_size_fill(),
						.on_click = on_click_popup,
						FuiEvents(
							.on_enter = on_hover_enter, .on_leave = on_hover_leave),
						.out = &g_app.popup_button))),
			/* область динамических блоков */
			FuiBox(
					.size.width = forma_size_fill(), .size.height = forma_size_fixed(90.0f),
					.direction = FORMA_DIRECTION_VERTICAL,
					.padding = forma_padding(4.0f), .spacing = forma_spacing(4.0f),
					.background = C_PANEL, .rounding = forma_rounding(6.0f),
				.out = &g_app.host),
			/* RecyclerView: декларативный узел, шаблон регистрируется обычно */
			FuiRecycler(
				.name = forma_string("list"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(150.0f),
				.background = C_PANEL, .rounding = forma_rounding(6.0f)))));
	return forma_ui_ok(r);
}

/* ---------- popup (создаётся после кадра, содержимое декларативное) ------ */

static void open_popup(void) {
	FormaUIResult err;
	snprintf(g_app.popup_label_buf, sizeof g_app.popup_label_buf,
		"frames rendered: %u", g_app.frames);
	g_app.popup = forma_ui_popup(g_app.window, forma_popup_config(.close_on_outside_click = forma_bool(false)),
		FuiBox(
				.size.width = forma_size_fill(), .size.height = forma_size_fill(),
				.direction = FORMA_DIRECTION_VERTICAL,
				.padding = forma_padding(10.0f), .spacing = forma_spacing(8.0f),
			FuiChildren(
				FuiLabel(
					.text = forma_string(g_app.popup_label_buf), .text_color = C_TEXT),
				FuiButton(
					.text = forma_string("Close"), .on_click = on_click_popup_close))),
		&err);
	if (!forma_ui_ok(err)) {
		set_status("popup: build failed");
		return;
	}
	forma_popup_set_anchor(g_app.popup, g_app.popup_button);
	forma_popup_set_bounds(g_app.popup, 0.0f, 30.0f, 220.0f, 96.0f);
	if (!forma_popup_open(g_app.popup)) set_status("popup: open failed");
}

/* ---------- периодическое обновление карточек (доступ по имени) ---------- */

static void update_cards(void) {
	FormaWidget *w = forma_window_find_widget(g_app.window, g_card_value_names[0]);
	if (w) {
		snprintf(g_app.card_bufs[0], sizeof g_app.card_bufs[0], "%u", g_app.frames);
		forma_label_set(w, forma_label_config(.text = forma_string(g_app.card_bufs[0])));
	}
	w = forma_window_find_widget(g_app.window, g_card_value_names[1]);
	if (w) {
		snprintf(g_app.card_bufs[1], sizeof g_app.card_bufs[1], "%d", g_app.block_count);
		forma_label_set(w, forma_label_config(.text = forma_string(g_app.card_bufs[1])));
	}
	w = forma_window_find_widget(g_app.window, g_card_value_names[2]);
	if (w) forma_label_set(w, forma_label_config(.text = forma_string("80")));
}

/* PLAT-28: ассеты резолвятся относительно исполняемого файла, запуск не
 * зависит от CWD. */
static const char *demo_path(const char *rel, char *buf, size_t cap) {
	const char *base = forma_app_dir();
	if (!base) return rel;
	snprintf(buf, cap, "%s%s", base, rel);
	return buf;
}

int main(void) {
	g_app.window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI - Declarative UI demo"), .width = 800, .height = 600));
	if (!g_app.window) return 1;
	char font_path[1024];
	FormaFont *font = forma_font_load(g_app.window, demo_path("fonts/sharetech.otf", font_path, sizeof font_path), 18.0f);
	if (!font || !forma_window_set_font(g_app.window, font)) {
		forma_window_destroy(g_app.window);
		return 1;
	}

	if (!build_ui()) {
		fprintf(stderr, "declarative build failed\n");
		forma_window_destroy(g_app.window);
		return 1;
	}

	/* шаблон RecyclerView регистрируется обычным способом после построения */
	FormaWidget *recycler = forma_window_find_widget(g_app.window, "list");
	if (!recycler ||
		!forma_recycler_add_template(recycler, &g_row_template) ||
		!forma_recycler_set_count(recycler, 80)) {
		fprintf(stderr, "recycler setup failed\n");
		forma_window_destroy(g_app.window);
		return 1;
	}

	while (forma_window_is_open(g_app.window)) {
		if (g_app.popup_close_requested && g_app.popup) {
			forma_popup_destroy(g_app.popup);
			g_app.popup = NULL;
			g_app.popup_close_requested = false;
			set_status("popup closed");
		}
		if (g_app.popup_open_requested) {
			g_app.popup_open_requested = false;
			if (g_app.popup) {
				forma_popup_destroy(g_app.popup);
				g_app.popup = NULL;
			}
			open_popup();
		}
		if (g_app.add_requested) apply_add_block();
		if (g_app.error_requested) apply_force_error();
		forma_window_render(g_app.window);
		g_app.frames++;
		if (g_app.frames % 30 == 0) update_cards();
	}

	forma_window_destroy(g_app.window);
	return 0;
}
