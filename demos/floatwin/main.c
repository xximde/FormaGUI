/*
 * Демо forma_demo_floatwin — FloatingWindow на публичном API (<forma/forma.h>).
 *
 * Показано:
 *  - императивный спутник: forma_floatwin_create + FormaFloatWinConfig
 *    (rounding > 0 — скругление с автопрозрачностью popup-класса,
 *    focusable = forma_bool(false) — мышь-интерактивность без захвата
 *    клавиатуры у root);
 *  - позиционирование forma_floatwin_set_position: forma_pos_outset у
 *    правого края root (спутник частично за клиентской областью) +
 *    forma_pos_px по вертикали; координаты пересчитываются каждый кадр —
 *    move/resize root двигают спутника сами;
 *  - привязка forma_floatwin_set_anchor к кнопке root: detach/attach
 *    anchor-виджета временно скрывает/возвращает спутника (запрошенная
 *    видимость forma_window_is_hidden не меняется), set_anchor(NULL)
 *    отвязывает, уничтожение anchor открепляет с последней позицией;
 *  - программный размер forma_floatwin_set_size (логические px спутника);
 *  - декларативный спутник: forma_ui_floatwin с Fui-содержимым, созданный
 *    скрытым и показанный forma_window_show;
 *  - групповые ресурсы: шрифт грузится через root, спутники наследуют его
 *    и обслуживаются общим циклом forma_window_render(root).
 *
 * Структурные и оконные мутации применяются между кадрами по флагам из
 * callback-ов (внутри dispatch они отклоняются). Тексты ASCII:
 * fonts/sharetech.otf не содержит кириллицы.
 */
#include <forma/forma.h>

#include <stdio.h>

/* ---------- палитра ---------- */

#define C_ROOT    forma_color_rgb(24, 26, 32)
#define C_PANEL   forma_color_rgb(34, 38, 48)
#define C_ACCENT  forma_color_rgb(72, 132, 224)
#define C_TEXT    forma_color_rgb(224, 228, 236)
#define C_MUT     forma_color_rgb(150, 156, 170)
#define C_ORANGE  forma_color_rgb(228, 150, 74)

/* ---------- состояние ---------- */

typedef struct {
	FormaWindow *root;
	FormaWidget *root_box;
	FormaWidget *status;
	FormaWidget *anchor_button;
	FormaWindow *panel;      /* спутник 1: императивный, OUTSET у края root */
	FormaWindow *anchored;   /* спутник 2: декларативный, привязан к кнопке */
	bool anchor_detached;
	bool hide_panel;
	bool show_panel;
	bool hide_anchored;
	bool show_anchored;
	bool detach_anchor;
	bool attach_anchor;
	bool resize_requested;
	int resize_step;
	unsigned frames;
	char status_buf[160];
} App;

static App g_app;

static const int g_panel_sizes[3][2] = {
	{280, 180},
	{340, 220},
	{240, 140}
};

static void set_status(const char *text) {
	snprintf(g_app.status_buf, sizeof g_app.status_buf, "%s", text);
	forma_label_set(g_app.status,
		forma_label_config(.text = forma_string(g_app.status_buf), .text_color = C_MUT));
}

/* ---------- callback-и: только флаги, применение между кадрами ---------- */

static void on_toggle_panel(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	if (forma_window_is_hidden(g_app.panel)) g_app.show_panel = true;
	else g_app.hide_panel = true;
}

static void on_toggle_anchored(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	if (forma_window_is_hidden(g_app.anchored)) g_app.show_anchored = true;
	else g_app.hide_anchored = true;
}

static void on_toggle_anchor(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	if (g_app.anchor_detached) g_app.attach_anchor = true;
	else g_app.detach_anchor = true;
}

static void on_resize_panel(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	g_app.resize_requested = true;
}

static void on_panel_close(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	g_app.hide_panel = true;
}

static void on_anchored_close(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	g_app.hide_anchored = true;
}

/* ---------- применение флагов (между кадрами) ---------- */

static void apply_actions(void) {
	if (g_app.hide_panel) {
		g_app.hide_panel = false;
		forma_window_hide(g_app.panel);
		set_status("panel: forma_window_hide");
	}
	if (g_app.show_panel) {
		g_app.show_panel = false;
		forma_window_show(g_app.panel);
		set_status("panel: forma_window_show");
	}
	if (g_app.hide_anchored) {
		g_app.hide_anchored = false;
		forma_window_hide(g_app.anchored);
		set_status("anchored: forma_window_hide");
	}
	if (g_app.show_anchored) {
		g_app.show_anchored = false;
		forma_window_show(g_app.anchored);
		set_status("anchored: forma_window_show");
	}
	if (g_app.detach_anchor) {
		g_app.detach_anchor = false;
		g_app.anchor_detached = true;
		forma_widget_detach(g_app.anchor_button);
		set_status("anchor detached: satellite temp-hidden, is_hidden unchanged");
	}
	if (g_app.attach_anchor) {
		g_app.attach_anchor = false;
		g_app.anchor_detached = false;
		forma_widget_attach(g_app.anchor_button);
		set_status("anchor attached: satellite restored");
	}
	if (g_app.resize_requested) {
		g_app.resize_requested = false;
		g_app.resize_step = (g_app.resize_step + 1) % 3;
		const int *size = g_panel_sizes[g_app.resize_step];
		if (forma_floatwin_set_size(g_app.panel, size[0], size[1]))
			snprintf(g_app.status_buf, sizeof g_app.status_buf,
				"panel: forma_floatwin_set_size %dx%d", size[0], size[1]);
		else
			snprintf(g_app.status_buf, sizeof g_app.status_buf,
				"panel: forma_floatwin_set_size rejected");
		set_status(g_app.status_buf);
	}
}

/* ---------- root: колонка кнопок управления ---------- */

static bool build_root(void) {
	g_app.root_box = forma_box_create(g_app.root, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(12.0f), .spacing = forma_spacing(10.0f),
		.background = C_ROOT));
	if (!g_app.root_box) return false;

	FormaWidget *title = forma_label_create(g_app.root, forma_label_config(
		.text = forma_string("FloatingWindow demo"), .text_color = C_TEXT));
	FormaWidget *hint = forma_label_create(g_app.root, forma_label_config(
		.text = forma_string("one render loop, two satellite surfaces"), .text_color = C_MUT));
	g_app.status = forma_label_create(g_app.root, forma_label_config(
		.text = forma_string("ready"), .text_color = C_MUT));
	FormaWidget *b_panel = forma_button_create(g_app.root, forma_button_config(
		.text = forma_string("Toggle panel (OUTSET at root edge)"), .on_click = on_toggle_panel,
		.background = C_ACCENT));
	FormaWidget *b_anchored = forma_button_create(g_app.root, forma_button_config(
		.text = forma_string("Toggle anchored floatwin"), .on_click = on_toggle_anchored));
	g_app.anchor_button = forma_button_create(g_app.root, forma_button_config(
		.text = forma_string("Toggle anchor visibility (detach/attach)"),
		.on_click = on_toggle_anchor));
	FormaWidget *b_resize = forma_button_create(g_app.root, forma_button_config(
		.text = forma_string("Cycle panel size"), .on_click = on_resize_panel));

	FormaWidget *widgets[] = {title, hint, g_app.status, b_panel, b_anchored,
		g_app.anchor_button, b_resize};
	for (unsigned i = 0; i < sizeof widgets / sizeof widgets[0]; i++) {
		if (!widgets[i] || !forma_widget_add(g_app.root_box, widgets[i])) return false;
	}
	return forma_window_set_root(g_app.root, g_app.root_box);
}

/* ---------- спутник 1: императивный, OUTSET у правого края root ---------- */

static bool build_panel(void) {
	g_app.panel = forma_floatwin_create(g_app.root, forma_floatwin_config(
		.window = {
			.width = 280, .height = 180,
			.root_color = C_PANEL, .rounding = forma_rounding(10.0f)
		},
		.focusable = forma_bool(false)));
	if (!g_app.panel) return false;

	FormaWidget *box = forma_box_create(g_app.panel, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(10.0f), .spacing = forma_spacing(8.0f),
		.background = C_PANEL));
	if (!box) return false;

	FormaWidget *title = forma_label_create(g_app.panel, forma_label_config(
		.text = forma_string("Floating panel"), .text_color = C_TEXT));
	FormaWidget *hint = forma_label_create(g_app.panel, forma_label_config(
		.text = forma_string("OUTSET right, PX top, unfocusable"), .text_color = C_MUT));
	FormaWidget *close = forma_button_create(g_app.panel, forma_button_config(
		.text = forma_string("Hide me"), .on_click = on_panel_close));
	if (!title || !hint || !close ||
		!forma_widget_add(box, title) ||
		!forma_widget_add(box, hint) ||
		!forma_widget_add(box, close) ||
		!forma_window_set_root(g_app.panel, box)) return false;

	if (!forma_floatwin_set_position(g_app.panel,
			forma_pos_outset(8.0f), forma_pos_px(64.0f))) return false;
	forma_window_show(g_app.panel);
	return true;
}

/* ---------- спутник 2: декларативный, привязан к кнопке root ---------- */

static bool build_anchored(void) {
	FormaUIResult err;
	g_app.anchored = forma_ui_floatwin(g_app.root, forma_floatwin_config(
			.window = {
				.width = 240, .height = 150,
				.root_color = C_PANEL, .rounding = forma_rounding(8.0f)
			},
			.focusable = forma_bool(false)),
		FuiBox(
				.size.width = forma_size_fill(), .size.height = forma_size_fill(),
				.direction = FORMA_DIRECTION_VERTICAL,
				.padding = forma_padding(10.0f), .spacing = forma_spacing(8.0f),
				.background = C_PANEL,
			FuiChildren(
				FuiLabel(
					.text = forma_string("Anchored floatwin"), .text_color = C_TEXT),
				FuiLabel(
					.text = forma_string("follows the anchor button"), .text_color = C_MUT),
				FuiButton(
					.text = forma_string("Hide me"), .on_click = on_anchored_close))),
		&err);
	if (!forma_ui_ok(err)) return false;

	if (!forma_floatwin_set_anchor(g_app.anchored, g_app.anchor_button,
			forma_pos_end(0.0f), forma_pos_outset(6.0f))) return false;
	forma_window_show(g_app.anchored);
	return true;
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
	g_app.root = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI - FloatingWindow demo"), .width = 720, .height = 420));
	if (!g_app.root) return 1;

	char font_path[1024];
	FormaFont *font = forma_font_load(g_app.root, demo_path("fonts/sharetech.otf", font_path, sizeof font_path), 18.0f);
	if (!font || !forma_window_set_font(g_app.root, font)) {
		fprintf(stderr, "font setup failed\n");
		forma_window_destroy(g_app.root);
		return 1;
	}
	if (!build_root()) {
		fprintf(stderr, "root build failed\n");
		forma_window_destroy(g_app.root);
		return 1;
	}

	/* спутники создаются после шрифта root: adopt копирует актуальные
	 * конфигурации и печёт приватные наборы в масштабе спутника */
	if (!build_panel()) {
		fprintf(stderr, "panel floatwin failed\n");
		forma_window_destroy(g_app.root);
		return 1;
	}
	if (!build_anchored()) {
		fprintf(stderr, "anchored floatwin failed\n");
		forma_window_destroy(g_app.root);
		return 1;
	}
	if (forma_floatwin_get_owner(g_app.panel) != g_app.root) {
		fprintf(stderr, "forma_floatwin_get_owner mismatch\n");
		forma_window_destroy(g_app.root);
		return 1;
	}

	while (forma_window_is_open(g_app.root)) {
		apply_actions();
		forma_window_render(g_app.root);
		g_app.frames++;
	}

	forma_window_destroy(g_app.root);
	return 0;
}
