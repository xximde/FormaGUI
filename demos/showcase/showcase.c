/*
 * Демо forma_demo_showcase — интерактивная витрина FormaGUI 0.9.2/0.9.3
 * на публичном API (<forma/forma.h>, без приватных заголовков и Nuklear).
 *
 * Каркас: root Box VERTICAL = title bar / content (sidebar + экраны) / status
 * bar. Экраны pre-created и переключаются attach/detach. Только Box и
 * FloatLayout; мутации дерева из UI идут через op-queue, применяемую после
 * forma_window_render (reorder запрещён во время кадра, add/delete/reparent —
 * deferred, очередь единообразна и безопасна).
 *
 * Ассеты: fonts/sharetech.otf и demos/assets/studio_image.png копируются
 * рядом с exe CMake; при их отсутствии демка деградирует (default font,
 * текстовая заглушка вместо Image).
 */
#include <forma/forma.h>

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- палитра ---------- */

#define C_WINDOW   forma_color_rgb(24, 26, 32)
#define C_PANEL    forma_color_rgb(36, 40, 50)
#define C_PANEL2   forma_color_rgb(46, 51, 63)
#define C_SIDEBAR  forma_color_rgb(30, 33, 41)
#define C_ACCENT   forma_color_rgb(72, 132, 224)
#define C_ACCENT_D forma_color_rgb(48, 96, 168)
#define C_TEXT     forma_color_rgb(224, 228, 236)
#define C_MUT      forma_color_rgb(150, 156, 170)
#define C_GREEN    forma_color_rgb(88, 178, 116)
#define C_ORANGE   forma_color_rgb(228, 150, 74)
#define C_PURPLE   forma_color_rgb(150, 110, 222)
#define C_TEAL     forma_color_rgb(64, 172, 168)

/* ---------- глобальное состояние ---------- */

static FormaWindow *g_win;
static FormaFont *g_font14, *g_font18;
static FormaImage *g_img;

static char g_status_buf[256];
static FormaWidget *g_status;
static char g_size_buf[32];
static FormaWidget *g_size_label;
static FormaWidget *g_title_screen;

enum { SCREEN_LAYOUT, SCREEN_WIDGETS, SCREEN_RECYCLER, SCREEN_POPUP, SCREEN_TREE, SCREEN_COUNT };
static const char *const SCREEN_NAMES[SCREEN_COUNT] = {
	"Layout Playground", "Widgets", "RecyclerView", "Popup & Dialog", "Dynamic Tree"
};
static FormaWidget *g_screens[SCREEN_COUNT];
static FormaWidget *g_nav[SCREEN_COUNT];
static FormaWidget *g_host;
static int g_current = -1;

static void statusf(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(g_status_buf, sizeof g_status_buf, fmt, ap);
	va_end(ap);
	if (g_status)
		forma_label_set(g_status, forma_label_config(.text = forma_string(g_status_buf)));
}

/* ---------- pending-очередь мутаций (применяется после render) ---------- */

enum {
	TOP_NONE = 0,
	TOP_ADD_A,
	TOP_ADD_B,
	TOP_DELETE,
	TOP_TOGGLE,
	TOP_REPARENT
};
static int g_tree_op = TOP_NONE;
static FormaWidget *g_reorder_w;
static FormaWidgetReorder g_reorder_order;
static bool g_reorder_pending;

static void apply_pending(void);

/* ---------- UI-хелперы ---------- */

static FormaWidget *ui_label(FormaWidget *parent, const char *text, FormaColor color)
{
	FormaWidget *l = forma_label_create(g_win, forma_label_config(
		.text = forma_string(text), .text_color = color));
	forma_widget_add(parent, l);
	return l;
}

static FormaWidget *ui_button(FormaWidget *parent, const char *text,
	FormaButtonClickFn cb, void *ud)
{
	FormaWidget *b = forma_button_create(g_win, forma_button_config(
		.text = forma_string(text), .on_click = cb, .userdata = ud,
		.background = C_PANEL2, .text_color = C_TEXT,
		.size.height = forma_size_fixed(30.0f),
		.padding = forma_padding_xy(12.0f, 0.0f),
		.rounding = forma_rounding(4.0f)));
	forma_widget_add(parent, b);
	return b;
}

static FormaWidget *ui_box(FormaWidget *parent, FormaDirection dir, float spacing)
{
	FormaWidget *b = forma_box_create(g_win, forma_box_config(
		.direction = dir,
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.spacing = forma_spacing(spacing)));
	forma_widget_add(parent, b);
	return b;
}

static void ui_spacer(FormaWidget *parent)
{
	FormaWidget *s = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill()));
	forma_widget_add(parent, s);
}

/* ---------- переключение экранов ---------- */

static void switch_screen(int id)
{
	if (id < 0 || id >= SCREEN_COUNT || !g_screens[id])
		return;
	if (g_current >= 0 && g_current != id && g_screens[g_current])
		forma_widget_detach(g_screens[g_current]);
	forma_widget_attach(g_screens[id]);
	g_current = id;
	for (int i = 0; i < SCREEN_COUNT; i++)
		forma_button_set(g_nav[i], forma_button_config(
			.background = (i == id) ? C_ACCENT_D : forma_color_rgba(0, 0, 0, 0)));
	forma_label_set(g_title_screen, forma_label_config(.text = forma_string(SCREEN_NAMES[id])));
	statusf("%s", SCREEN_NAMES[id]);
}

static void nav_cb(FormaWidget *w, void *ud)
{
	(void)w;
	switch_screen((int)(intptr_t)ud);
}

/* Экран — панель Box VERTICAL FILLxFILL; после добавления в host отсоединяется. */
static FormaWidget *new_screen(bool scrollable)
{
	FormaWidget *p = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(12.0f), .spacing = forma_spacing(10.0f),
		.scrollable = forma_bool(scrollable)));
	forma_widget_add(g_host, p);
	forma_widget_detach(p);
	return p;
}

/* ==================================================================
 * Экран 1: Layout Playground
 * ================================================================== */

static FormaWidget *g_stage;
static FormaWidget *g_stage_c2;
static bool g_weights21 = true;
static bool g_dir_vertical = true;
static FormaWidget *g_dir_btn;
static char g_dir_buf[32];
static char g_sp_buf[32], g_pd_buf[32];
static FormaWidget *g_sp_lbl, *g_pd_lbl;
static FormaWidget *g_float_stage;

typedef struct {
	FormaWidget *w;
	float x, y;
	FormaColor base;
	const char *name;
} FPanel;
static FPanel g_fp[3];
static int g_fp_sel = -1;

static const char *const JUSTIFY_NAMES[5] = {
	"START", "CENTER", "END", "BETWEEN", "EVENLY"
};

static void justify_cb(FormaWidget *w, void *ud)
{
	(void)w;
	int j = (int)(intptr_t)ud;
	forma_box_set(g_stage, forma_box_config(
		.justify = (FormaJustify)j));
	statusf("stage justify = %s", JUSTIFY_NAMES[j]);
}

static void dir_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	g_dir_vertical = !g_dir_vertical;
	forma_box_set(g_stage, forma_box_config(.direction = g_dir_vertical ? FORMA_DIRECTION_VERTICAL : FORMA_DIRECTION_HORIZONTAL));
	snprintf(g_dir_buf, sizeof g_dir_buf, "direction: %s",
		g_dir_vertical ? "VERTICAL" : "HORIZONTAL");
	forma_button_set(g_dir_btn, forma_button_config(.text = forma_string(g_dir_buf)));
	statusf("stage %s", g_dir_buf);
}

static void weights_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	g_weights21 = !g_weights21;
	forma_widget_set_weight(g_stage_c2, g_weights21 ? 2.0f : 1.0f);
	statusf("FILL weights: %s", g_weights21 ? "green 2 : teal 1" : "green 1 : teal 1");
}

static void spacing_cb(FormaWidget *w, float v, void *ud)
{
	(void)w; (void)ud;
	forma_box_set(g_stage, forma_box_config(.spacing = forma_spacing(v)));
	snprintf(g_sp_buf, sizeof g_sp_buf, "spacing: %.0f", v);
	forma_label_set(g_sp_lbl, forma_label_config(.text = forma_string(g_sp_buf)));
}

static void padding_cb(FormaWidget *w, float v, void *ud)
{
	(void)w; (void)ud;
	forma_box_set(g_stage, forma_box_config(.padding = forma_padding(v)));
	snprintf(g_pd_buf, sizeof g_pd_buf, "padding: %.0f", v);
	forma_label_set(g_pd_lbl, forma_label_config(.text = forma_string(g_pd_buf)));
}

static void fp_select(int i)
{
	if (g_fp_sel >= 0)
		forma_widget_set_background(g_fp[g_fp_sel].w, g_fp[g_fp_sel].base);
	g_fp_sel = i;
	forma_widget_set_background(g_fp[i].w, forma_color_rgb(120, 164, 240));
	statusf("float panel '%s' selected — drag it, click = to front", g_fp[i].name);
}

static void fp_down_cb(FormaEvent *ev, void *ud)
{
	(void)ev;
	int i = (int)(intptr_t)ud;
	fp_select(i);
	/* reorder запрещён внутри кадра — уводим в pending-очередь */
	g_reorder_w = g_fp[i].w;
	g_reorder_order = FORMA_WIDGET_REORDER_TO_FRONT;
	g_reorder_pending = true;
}

static void fp_drag_move(FormaEvent *ev, void *ud)
{
	int i = (int)(intptr_t)ud;
	g_fp[i].x += ev->as.drag.last_dx;
	g_fp[i].y += ev->as.drag.last_dy;
	FormaRect rb;
	if (forma_widget_get_bounds(g_float_stage, &rb)) {
		if (g_fp[i].x < 0.0f) g_fp[i].x = 0.0f;
		if (g_fp[i].y < 0.0f) g_fp[i].y = 0.0f;
		if (g_fp[i].x > rb.width - 126.0f) g_fp[i].x = rb.width - 126.0f;
		if (g_fp[i].y > rb.height - 70.0f) g_fp[i].y = rb.height - 70.0f;
	}
	forma_widget_set_position(g_fp[i].w,
		forma_pos_px(g_fp[i].x), forma_pos_px(g_fp[i].y));
}

static void fp_reorder_cb(FormaWidget *w, void *ud)
{
	(void)w;
	if (g_fp_sel < 0) {
		statusf("select a float panel first");
		return;
	}
	g_reorder_w = g_fp[g_fp_sel].w;
	g_reorder_order = (FormaWidgetReorder)(intptr_t)ud;
	g_reorder_pending = true;
}

static void build_layout_screen(void)
{
	FormaWidget *p = new_screen(false);
	g_screens[SCREEN_LAYOUT] = p;

	ui_label(p, "Box: direction, justify, FILL weights, spacing/padding, percent size", C_MUT);

	/* строка управления 1: направление + justify */
	FormaWidget *row1 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 6.0f);
	forma_widget_set_dimensions(row1, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(32.0f)});
	snprintf(g_dir_buf, sizeof g_dir_buf, "direction: VERTICAL");
	g_dir_btn = ui_button(row1, g_dir_buf, dir_cb, NULL);
	for (int j = 0; j < 5; j++)
		ui_button(row1, JUSTIFY_NAMES[j], justify_cb, (void *)(intptr_t)j);

	/* строка управления 2: spacing/padding слайдеры + weights */
	FormaWidget *row2 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	forma_widget_set_dimensions(row2, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(32.0f)});
	ui_label(row2, "spacing", C_MUT);
	FormaWidget *s1 = forma_slider_create(g_win, forma_slider_config(
		.min = forma_float(0.0f), .max = forma_float(24.0f),
		.value = forma_float(8.0f), .step = forma_float(1.0f),
		.size.width = forma_size_fixed(130.0f), .size.height = forma_size_fixed(26.0f),
		.on_change = spacing_cb));
	forma_widget_add(row2, s1);
	snprintf(g_sp_buf, sizeof g_sp_buf, "spacing: %.0f", 8.0f);
	g_sp_lbl = ui_label(row2, g_sp_buf, C_TEXT);
	ui_label(row2, "padding", C_MUT);
	FormaWidget *s2 = forma_slider_create(g_win, forma_slider_config(
		.min = forma_float(0.0f), .max = forma_float(24.0f),
		.value = forma_float(10.0f), .step = forma_float(1.0f),
		.size.width = forma_size_fixed(130.0f), .size.height = forma_size_fixed(26.0f),
		.on_change = padding_cb));
	forma_widget_add(row2, s2);
	snprintf(g_pd_buf, sizeof g_pd_buf, "padding: %.0f", 10.0f);
	g_pd_lbl = ui_label(row2, g_pd_buf, C_TEXT);
	ui_button(row2, "weights 2:1 / 1:1", weights_cb, NULL);

	/* сцена Box: дети FIXED / FILL(+weight) / FIXED во вложенном Box (внешний
	 * отступ) / PERCENT */
	g_stage = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(180.0f),
		.spacing = forma_spacing(8.0f), .padding = forma_padding(10.0f),
		.background = C_PANEL, .rounding = forma_rounding(6.0f)));
	forma_widget_add(p, g_stage);

	FormaWidget *c1 = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fixed(70.0f), .size.height = forma_size_fixed(26.0f),
		.background = C_ACCENT, .rounding = forma_rounding(4.0f)));
	forma_widget_add(g_stage, c1);

	g_stage_c2 = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(26.0f),
		.background = C_GREEN, .rounding = forma_rounding(4.0f)));
	forma_widget_add(g_stage, g_stage_c2);
	forma_widget_set_weight(g_stage_c2, 2.0f);

	FormaWidget *c3 = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(26.0f),
		.background = C_TEAL, .rounding = forma_rounding(4.0f)));
	forma_widget_add(g_stage, c3);

	/* Внешний отступ — вложенный Box с padding. */
	FormaWidget *c4wrap = forma_box_create(g_win, forma_box_config(
		.padding = forma_padding(8.0f)));
	forma_widget_add(g_stage, c4wrap);
	FormaWidget *c4 = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fixed(90.0f), .size.height = forma_size_fixed(26.0f),
		.background = C_ORANGE, .rounding = forma_rounding(4.0f)));
	forma_widget_add(c4wrap, c4);

	FormaWidget *c5 = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_percent(0.4f), .size.height = forma_size_fixed(26.0f),
		.background = C_PURPLE, .rounding = forma_rounding(4.0f)));
	forma_widget_add(g_stage, c5);

	/* FloatLayout: draggable-панели + z-order */
	ui_label(p, "FloatLayout: px anchors, drag, z-order (click panel = to front)", C_MUT);
	g_float_stage = forma_float_create(g_win, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(160.0f),
		.padding = forma_padding(8.0f),
		.background = C_PANEL, .rounding = forma_rounding(6.0f)));
	forma_widget_add(p, g_float_stage);

	const FPanel defs[3] = {
		{ NULL, 12.0f, 14.0f, C_TEAL, "teal" },
		{ NULL, 170.0f, 60.0f, C_PURPLE, "purple" },
		{ NULL, 330.0f, 24.0f, C_ORANGE, "orange" }
	};
	for (int i = 0; i < 3; i++) {
		g_fp[i] = defs[i];
		FormaWidget *panel = forma_box_create(g_win, forma_box_config(
			.direction = FORMA_DIRECTION_VERTICAL,
			.size.width = forma_size_fixed(120.0f), .size.height = forma_size_fixed(62.0f),
			.background = g_fp[i].base, .rounding = forma_rounding(8.0f)));
		FormaWidget *lbl = forma_label_create(g_win, forma_label_config(
			.text = forma_string(g_fp[i].name), .size.width = forma_size_fill(),
			.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_CENTER,
			.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_add(panel, lbl);
		forma_widget_add(g_float_stage, panel);
		forma_widget_set_position(panel, forma_pos_px(g_fp[i].x), forma_pos_px(g_fp[i].y));
		forma_widget_set_draggable(panel, true);
		forma_widget_on(panel, FORMA_EVENT_MOUSE_DOWN, fp_down_cb, (void *)(intptr_t)i);
		forma_widget_on(panel, FORMA_EVENT_DRAG_MOVE, fp_drag_move, (void *)(intptr_t)i);
		g_fp[i].w = panel;
	}

	FormaWidget *zrow = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 6.0f);
	forma_widget_set_dimensions(zrow, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(32.0f)});
	ui_label(zrow, "z-order:", C_MUT);
	ui_button(zrow, "to front", fp_reorder_cb, (void *)(intptr_t)FORMA_WIDGET_REORDER_TO_FRONT);
	ui_button(zrow, "to back", fp_reorder_cb, (void *)(intptr_t)FORMA_WIDGET_REORDER_TO_BACK);
	ui_button(zrow, "forward", fp_reorder_cb, (void *)(intptr_t)FORMA_WIDGET_REORDER_FORWARD);
	ui_button(zrow, "backward", fp_reorder_cb, (void *)(intptr_t)FORMA_WIDGET_REORDER_BACKWARD);

	/* вложенные контейнеры + clipping + scroll */
	ui_label(p, "Nested containers, clipping and scroll (wheel over the left list)", C_MUT);
	FormaWidget *nrow = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	forma_widget_set_dimensions(nrow, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(150.0f)});

	FormaWidget *sc = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(8.0f), .spacing = forma_spacing(6.0f),
		.scrollable = forma_bool(true),
		.background = forma_color_rgb(28, 31, 39), .rounding = forma_rounding(6.0f)));
	forma_widget_add(nrow, sc);
	for (int i = 0; i < 14; i++) {
		char buf[48];
		snprintf(buf, sizeof buf, "scroll row %d", i);
		FormaWidget *l = forma_label_create(g_win, forma_label_config(
			.text = forma_string(buf), .size.width = forma_size_fill(),
			.size.height = forma_size_fixed(22.0f),
			.background = (i & 1) ? C_PANEL2 : C_PANEL,
			.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
			.padding = forma_padding_xy(8.0f, 0.0f)));
		forma_widget_add(sc, l);
	}

	FormaWidget *nest = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(320.0f), .size.height = forma_size_fill(),
		.padding = forma_padding(8.0f), .spacing = forma_spacing(6.0f),
		.background = C_PANEL, .rounding = forma_rounding(6.0f)));
	forma_widget_add(nrow, nest);
	ui_label(nest, "3 levels deep", C_MUT);
	FormaWidget *n1 = ui_box(nest, FORMA_DIRECTION_HORIZONTAL, 6.0f);
	forma_widget_set_dimensions(n1, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(36.0f)});
	FormaWidget *n1a = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = C_ACCENT_D, .rounding = forma_rounding(4.0f)));
	forma_widget_add(n1, n1a);
	FormaWidget *n1b = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = C_GREEN, .rounding = forma_rounding(4.0f)));
	forma_widget_add(n1, n1b);
	FormaWidget *n2 = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.justify = FORMA_JUSTIFY_SPACE_EVENLY,
		.background = C_PANEL2, .rounding = forma_rounding(4.0f)));
	forma_widget_add(nest, n2);
	for (int i = 0; i < 3; i++) {
		char buf[32];
		snprintf(buf, sizeof buf, "evenly %d", i);
		FormaWidget *l = forma_label_create(g_win, forma_label_config(
			.text = forma_string(buf), .horizontal_alignment = FORMA_HORIZONTAL_ALIGN_CENTER));
		forma_widget_add(n2, l);
	}
}

/* ==================================================================
 * Экран 2: Widgets
 * ================================================================== */

static int g_btn_clicks;
static char g_w_btn_buf[64];
static FormaWidget *g_w_btn_lbl;
static char g_w_in_buf[192];
static FormaWidget *g_w_in_lbl;
static char g_w_ml_buf[80];
static FormaWidget *g_w_ml_lbl;
static FormaWidget *g_w_in, *g_w_ml;
static char g_w_caret_buf[64];
static FormaWidget *g_w_caret_lbl;
static const char *const g_w_ml_prefill =
	"multiline input — its scrollbar is the same hover-reveal bar as "
	"containers use (transparent track, thin light thumb on the right edge).\n"
	"Wheel scrolls the text only while the pointer is over the input, so the "
	"event is not double-routed into the surrounding screen scroller.\n"
	"Enter = newline, Tab = tab. The caret style (LINE/BLOCK) does not "
	"affect editing semantics — see the toggle above.\n"
	"line 05\nline 06\nline 07\nline 08\nline 09\nline 10\n"
	"line 11\nline 12\nline 13\nline 14";
static char g_w_cb_buf[32], g_w_sw_buf[32], g_w_sl_buf[32], g_w_spn_buf[64];
static FormaWidget *g_w_cb_lbl, *g_w_sw_lbl, *g_w_sl_lbl, *g_w_spn_lbl;
static FormaWidget *g_w_progress;

static const char *const SPIN_ITEMS[] = { "Alpha", "Beta", "Gamma", "Delta" };

static void w_btn_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	g_btn_clicks++;
	snprintf(g_w_btn_buf, sizeof g_w_btn_buf, "button clicked %d time(s)", g_btn_clicks);
	forma_label_set(g_w_btn_lbl, forma_label_config(.text = forma_string(g_w_btn_buf)));
}

static void w_in_change(FormaWidget *w, void *ud)
{
	(void)ud;
	FormaInputConfig cfg;
	if (!forma_input_get(w, &cfg) || !cfg.text.value)
		return;
	snprintf(g_w_in_buf, sizeof g_w_in_buf, "single-line: '%.80s' (%zu bytes)",
		cfg.text.value, strlen(cfg.text.value));
	forma_label_set(g_w_in_lbl, forma_label_config(.text = forma_string(g_w_in_buf)));
}

static void w_in_submit(FormaWidget *w, void *ud)
{
	(void)ud;
	FormaInputConfig cfg;
	if (forma_input_get(w, &cfg) && cfg.text.value)
		statusf("on_submit: '%.80s'", cfg.text.value);
}

static void w_ml_change(FormaWidget *w, void *ud)
{
	(void)ud;
	FormaInputConfig cfg;
	if (!forma_input_get(w, &cfg) || !cfg.text.value)
		return;
	size_t lines = 1;
	for (const char *s = cfg.text.value; *s; s++)
		if (*s == '\n')
			lines++;
	snprintf(g_w_ml_buf, sizeof g_w_ml_buf, "multiline: %zu bytes, %zu line(s)",
		strlen(cfg.text.value), lines);
	forma_label_set(g_w_ml_lbl, forma_label_config(.text = forma_string(g_w_ml_buf)));
}

static void w_cb_change(FormaWidget *w, bool checked, void *ud)
{
	(void)w; (void)ud;
	snprintf(g_w_cb_buf, sizeof g_w_cb_buf, "checkbox: %s", checked ? "on" : "off");
	forma_label_set(g_w_cb_lbl, forma_label_config(.text = forma_string(g_w_cb_buf)));
}

static void w_sw_change(FormaWidget *w, bool checked, void *ud)
{
	(void)w; (void)ud;
	snprintf(g_w_sw_buf, sizeof g_w_sw_buf, "switch: %s", checked ? "on" : "off");
	forma_label_set(g_w_sw_lbl, forma_label_config(.text = forma_string(g_w_sw_buf)));
}

static void w_sl_change(FormaWidget *w, float v, void *ud)
{
	(void)w; (void)ud;
	snprintf(g_w_sl_buf, sizeof g_w_sl_buf, "slider: %.0f", v);
	forma_label_set(g_w_sl_lbl, forma_label_config(.text = forma_string(g_w_sl_buf)));
	forma_progress_set(g_w_progress, forma_progress_config(.value = forma_float(v)));
}

static void w_spn_cb(FormaWidget *w, size_t index, const char *value, void *ud)
{
	(void)w; (void)ud;
	snprintf(g_w_spn_buf, sizeof g_w_spn_buf, "spinner: %s (index %zu)",
		value ? value : "?", index);
	forma_label_set(g_w_spn_lbl, forma_label_config(.text = forma_string(g_w_spn_buf)));
}

static void w_caret_cb(FormaWidget *w, void *ud)
{
	(void)w;
	FormaInputCaret caret = (intptr_t)ud ? FORMA_INPUT_CARET_BLOCK
	                                     : FORMA_INPUT_CARET_LINE;
	const char *name = (intptr_t)ud ? "BLOCK" : "LINE";
	if (!forma_input_set(g_w_in, forma_input_config(.caret = caret)) ||
	    !forma_input_set(g_w_ml, forma_input_config(.caret = caret)))
		return;
	snprintf(g_w_caret_buf, sizeof g_w_caret_buf,
		"caret: %s (applies to both inputs)", name);
	forma_label_set(g_w_caret_lbl, forma_label_config(.text = forma_string(g_w_caret_buf)));
	statusf("caret style: %s — click into an input to see the cursor", name);
}

static void build_widgets_screen(void)
{
	FormaWidget *p = new_screen(true);
	g_screens[SCREEN_WIDGETS] = p;

	/* Button */
	FormaWidget *r1 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	ui_button(r1, "click me", w_btn_cb, NULL);
	snprintf(g_w_btn_buf, sizeof g_w_btn_buf, "button clicked 0 time(s)");
	g_w_btn_lbl = ui_label(r1, g_w_btn_buf, C_MUT);

	/* Label WRAP */
	FormaWidget *wrap = forma_label_create(g_win, forma_label_config(
		.text = forma_string("Label with FORMA_TEXT_OVERFLOW_WRAP: long text flows onto the "
			"next line instead of being clipped. The quick brown fox jumps over "
			"the lazy dog, again and again, to demonstrate multi-line wrapping."),
		.size.width = forma_size_fixed(620.0f),
		.overflow = FORMA_TEXT_OVERFLOW_WRAP,
		.background = C_PANEL,
		.padding = forma_padding_xy(8.0f, 8.0f)));
	forma_widget_add(p, wrap);

	/* Caret style toggle: LINE — тонкая вертикальная линия (по умолчанию),
	 * BLOCK — полноширинный курсор. Меняет только визуал; редактирование
	 * одинаково в обоих режимах. */
	FormaWidget *r2 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	ui_label(r2, "caret style:", C_MUT);
	ui_button(r2, "LINE", w_caret_cb, (void *)(intptr_t)0);
	ui_button(r2, "BLOCK", w_caret_cb, (void *)(intptr_t)1);
	snprintf(g_w_caret_buf, sizeof g_w_caret_buf,
		"caret: LINE (applies to both inputs)");
	g_w_caret_lbl = ui_label(r2, g_w_caret_buf, C_TEXT);

	/* Input single-line */
	FormaWidget *r3 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	FormaWidget *in = forma_input_create(g_win, forma_input_config(
		.placeholder = forma_string("type here, Enter submits"),
		.size.width = forma_size_fixed(280.0f), .size.height = forma_size_fixed(30.0f),
		.on_change = w_in_change, .on_submit = w_in_submit));
	forma_widget_add(r3, in);
	g_w_in = in;
	snprintf(g_w_in_buf, sizeof g_w_in_buf, "single-line: (empty)");
	g_w_in_lbl = ui_label(r3, g_w_in_buf, C_MUT);

	/* Input multiline — prefilled above the visible height, so the unified
	 * vertical scrollbar (hover the right edge) is visible immediately. */
	FormaWidget *ml = forma_input_create(g_win, forma_input_config(
		.text = forma_string(g_w_ml_prefill),
		.size.width = forma_size_fixed(620.0f), .size.height = forma_size_fixed(90.0f),
		.multiline = forma_bool(true), .on_change = w_ml_change));
	forma_widget_add(p, ml);
	g_w_ml = ml;
	g_w_ml_lbl = ui_label(p, "", C_MUT);
	w_ml_change(ml, NULL);

	/* Checkbox + Switch */
	FormaWidget *r5 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 16.0f);
	FormaWidget *cb = forma_checkbox_create(g_win, forma_checkbox_config(
		.checked = forma_bool(true), .on_change = w_cb_change));
	forma_widget_add(r5, cb);
	snprintf(g_w_cb_buf, sizeof g_w_cb_buf, "checkbox: on");
	g_w_cb_lbl = ui_label(r5, g_w_cb_buf, C_TEXT);
	FormaWidget *sw = forma_switch_create(g_win, forma_switch_config(
		.on_change = w_sw_change));
	forma_widget_add(r5, sw);
	snprintf(g_w_sw_buf, sizeof g_w_sw_buf, "switch: off");
	g_w_sw_lbl = ui_label(r5, g_w_sw_buf, C_TEXT);

	/* Slider + ProgressBar */
	FormaWidget *r6 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	FormaWidget *sl = forma_slider_create(g_win, forma_slider_config(
		.min = forma_float(0.0f), .max = forma_float(100.0f),
		.value = forma_float(25.0f), .step = forma_float(1.0f),
		.size.width = forma_size_fixed(260.0f), .size.height = forma_size_fixed(28.0f),
		.on_change = w_sl_change));
	forma_widget_add(r6, sl);
	snprintf(g_w_sl_buf, sizeof g_w_sl_buf, "slider: 25");
	g_w_sl_lbl = ui_label(r6, g_w_sl_buf, C_TEXT);
	g_w_progress = forma_progress_create(g_win, forma_progress_config(
		.min = forma_float(0.0f), .max = forma_float(100.0f),
		.value = forma_float(25.0f),
		.size.width = forma_size_fixed(220.0f), .size.height = forma_size_fixed(14.0f),
		.track_height = forma_metric(10.0f), .rounding = forma_rounding(4.0f)));
	forma_widget_add(r6, g_w_progress);
	ui_label(r6, "progress follows the slider", C_MUT);

	/* Spinner */
	FormaWidget *r7 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	FormaWidget *spn = forma_spinner_create(g_win, forma_spinner_config(
		.values = forma_spinner_values(SPIN_ITEMS, 4),
		.selected = forma_spinner_selection(0),
		.size.width = forma_size_fixed(200.0f), .size.height = forma_size_fixed(30.0f),
		.on_select = w_spn_cb));
	forma_widget_add(r7, spn);
	snprintf(g_w_spn_buf, sizeof g_w_spn_buf, "spinner: Alpha (index 0)");
	g_w_spn_lbl = ui_label(r7, g_w_spn_buf, C_MUT);

	/* Image */
	if (g_img) {
		FormaWidget *r8 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 12.0f);
		FormaWidget *im = forma_image_create(g_win, forma_image_config(
			.source = g_img, .size.width = forma_size_fixed(180.0f),
			.size.height = forma_size_fixed(120.0f), .fit = FORMA_IMAGE_FIT_CONTAIN));
		forma_widget_set_background(im, C_PANEL);
		forma_widget_set_rounding(im, 6.0f);
		forma_widget_add(r8, im);
		char buf[96];
		snprintf(buf, sizeof buf, "demos/assets/studio_image.png (%d x %d px, FIT_CONTAIN)",
			forma_image_get_width(g_img), forma_image_get_height(g_img));
		ui_label(r8, buf, C_MUT);
	} else {
		ui_label(p, "image resource not found: demos/assets/studio_image.png (run from build/bin)",
			C_MUT);
	}
}

/* ==================================================================
 * Экран 3: RecyclerView (100 000 логических записей)
 * ================================================================== */

#define REC_START 100000ull
#define REC_CAP   100500ull

typedef struct {
	uint64_t id;
	unsigned variant; /* 1..3 = template id */
} Rec;
static Rec *g_recs;
static uint64_t g_rec_count;
static uint64_t g_rec_next_id;
static FormaWidget *g_recycler;

/* Счётчики публичных callback'ов: create/bind/unbind. */
static uint64_t g_st_creates, g_st_binds, g_st_unbinds;
static char g_rm_buf1[160], g_rm_buf2[160];
static FormaWidget *g_rm1, *g_rm2;

/* Карта экземпляров: root -> внутренние виджеты составных шаблонов. */
typedef struct {
	FormaWidget *root, *a, *b;
} TplSlot;
static TplSlot g_tpls[256];
static int g_tpl_n;
static char g_bind_buf[96];

static unsigned variant_for(uint64_t id)
{
	if (id % 10 == 0) return 3;
	if (id % 3 == 0) return 2;
	return 1;
}

static FormaWidget *rec_create(unsigned tid, void *ud)
{
	(void)ud;
	g_st_creates++;
	FormaWidget *root = NULL, *a = NULL, *b = NULL;
	if (tid == 1) {
		root = forma_label_create(g_win, forma_label_config(
			.text = forma_string(""), .padding = forma_padding_xy(10.0f, 0.0f),
			.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	} else if (tid == 2) {
		root = forma_box_create(g_win, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.padding = forma_padding(5.0f), .spacing = forma_spacing(8.0f)));
		a = forma_label_create(g_win, forma_label_config(
			.text = forma_string(""), .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_add(root, a);
		forma_widget_set_dimensions(a, (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fill()});
		b = forma_button_create(g_win, forma_button_config(
			.text = forma_string("action"), .background = C_ACCENT_D, .text_color = C_TEXT,
			.size.height = forma_size_fixed(22.0f), .padding = forma_padding_xy(10.0f, 0.0f),
			.rounding = forma_rounding(4.0f)));
		forma_widget_add(root, b);
	} else if (tid == 3) {
		root = forma_box_create(g_win, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.padding = forma_padding(8.0f), .spacing = forma_spacing(10.0f),
			.background = C_ACCENT_D));
		a = forma_label_create(g_win, forma_label_config(
			.text = forma_string(""), .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_set_font(a, g_font18);
		forma_widget_add(root, a);
		forma_widget_set_dimensions(a, (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fill()});
		b = forma_box_create(g_win, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fixed(60.0f), .size.height = forma_size_fixed(5.0f),
			.background = C_ACCENT, .rounding = forma_rounding(2.0f)));
		forma_widget_add(root, b);
	}
	if (!root)
		return NULL;
	if (g_tpl_n < (int)(sizeof g_tpls / sizeof g_tpls[0]))
		g_tpls[g_tpl_n++] = (TplSlot){ root, a, b };
	return root;
}

static TplSlot *tpl_lookup(FormaWidget *root)
{
	for (int i = 0; i < g_tpl_n; i++)
		if (g_tpls[i].root == root)
			return &g_tpls[i];
	return NULL;
}

static void rec_action_cb(FormaWidget *w, void *ud)
{
	(void)w;
	statusf("recycler: 'action' on record index %zu", (size_t)(uintptr_t)ud);
}

static void rec_bind(FormaWidget *item, uint64_t index, void *ud)
{
	(void)ud;
	g_st_binds++;
	if (index >= g_rec_count)
		return;
	const Rec *r = &g_recs[index];
	if (r->variant == 1) {
		snprintf(g_bind_buf, sizeof g_bind_buf, "row #%llu   (id %llu)",
			(unsigned long long)index, (unsigned long long)r->id);
		forma_label_set(item, forma_label_config(
			.text = forma_string(g_bind_buf), .text_color = C_TEXT,
			.background = (index & 1) ? C_PANEL : C_PANEL2));
	} else if (r->variant == 2) {
		TplSlot *s = tpl_lookup(item);
		if (!s) return;
		snprintf(g_bind_buf, sizeof g_bind_buf, "row #%llu · composite (id %llu)",
			(unsigned long long)index, (unsigned long long)r->id);
		forma_label_set(s->a, forma_label_config(
			.text = forma_string(g_bind_buf), .text_color = C_TEXT));
		forma_box_set(item, forma_box_config(
			.background = (index & 1) ? C_PANEL : C_PANEL2));
		/* индекс записи передаётся кнопке при каждом bind */
		forma_button_set_on_click(s->b, rec_action_cb, (void *)(uintptr_t)index);
	} else {
		TplSlot *s = tpl_lookup(item);
		if (!s) return;
		snprintf(g_bind_buf, sizeof g_bind_buf, "SECTION %llu", (unsigned long long)r->id);
		forma_label_set(s->a, forma_label_config(
			.text = forma_string(g_bind_buf), .text_color = C_TEXT));
		forma_box_set(item, forma_box_config(.background = C_ACCENT_D));
	}
}

static void rec_unbind(FormaWidget *item, uint64_t index, void *ud)
{
	(void)item; (void)index; (void)ud;
	g_st_unbinds++;
}

static float rec_height(uint64_t index, void *ud)
{
	(void)ud;
	if (index >= g_rec_count)
		return 24.0f;
	switch (g_recs[index].variant) {
	case 3: return 48.0f;
	case 2: return 36.0f;
	default: return 24.0f;
	}
}

static unsigned rec_template(uint64_t index, void *ud)
{
	(void)ud;
	return index < g_rec_count ? g_recs[index].variant : 1;
}

static void rec_insert(uint64_t k)
{
	if (!g_recs || g_rec_count >= REC_CAP) {
		statusf("recycler: capacity reached");
		return;
	}
	if (k > g_rec_count)
		k = g_rec_count;
	memmove(&g_recs[k + 1], &g_recs[k], (g_rec_count - k) * sizeof(Rec));
	g_recs[k].id = ++g_rec_next_id;
	g_recs[k].variant = variant_for(g_recs[k].id);
	g_rec_count++;
	forma_recycler_notify_inserted(g_recycler, k, 1);
	statusf("recycler: inserted at %llu (count %llu)",
		(unsigned long long)k, (unsigned long long)g_rec_count);
}

static void rec_remove(uint64_t k)
{
	if (!g_recs || g_rec_count == 0)
		return;
	if (k >= g_rec_count)
		k = g_rec_count - 1;
	memmove(&g_recs[k], &g_recs[k + 1], (g_rec_count - k - 1) * sizeof(Rec));
	g_rec_count--;
	forma_recycler_notify_removed(g_recycler, k, 1);
	statusf("recycler: removed index %llu (count %llu)",
		(unsigned long long)k, (unsigned long long)g_rec_count);
}

static void rec_mutate(uint64_t k, uint64_t n)
{
	if (!g_recs || g_rec_count == 0)
		return;
	if (k >= g_rec_count)
		k = g_rec_count - 1;
	if (k + n > g_rec_count)
		n = g_rec_count - k;
	for (uint64_t i = 0; i < n; i++) {
		g_recs[k + i].id += 7;      /* меняет и variant, и высоту записи */
		g_recs[k + i].variant = variant_for(g_recs[k + i].id);
	}
	forma_recycler_notify_changed(g_recycler, k, n);
	statusf("recycler: changed %llu record(s) at %llu (heights/templates updated)",
		(unsigned long long)n, (unsigned long long)k);
}

static void rec_jump_cb(FormaWidget *w, void *ud)
{
	(void)w;
	int where = (int)(intptr_t)ud;
	uint64_t target = 0;
	if (where == 1) target = g_rec_count / 2;
	if (where == 2) target = g_rec_count > 0 ? g_rec_count - 1 : 0;
	forma_recycler_scroll_to(g_recycler, target);
	statusf("recycler: scroll_to(%llu)", (unsigned long long)target);
}

static void rec_edit_cb(FormaWidget *w, void *ud)
{
	(void)w;
	switch ((int)(intptr_t)ud) {
	case 0: rec_insert(0); break;
	case 1: rec_insert(g_rec_count / 2); break;
	case 2: rec_remove(0); break;
	case 3: rec_remove(g_rec_count / 2); break;
	case 4: rec_mutate(g_rec_count / 2, 50); break;
	default: break;
	}
}

static void update_rec_metrics(void)
{
	if (!g_rm1 || !g_rm2)
		return;
	snprintf(g_rm_buf1, sizeof g_rm_buf1,
		"logical records: %llu   ·   physical instances created (total): %llu",
		(unsigned long long)forma_recycler_get_count(g_recycler),
		(unsigned long long)g_st_creates);
	forma_label_set(g_rm1, forma_label_config(.text = forma_string(g_rm_buf1), .text_color = C_TEXT));
	snprintf(g_rm_buf2, sizeof g_rm_buf2,
		"binds last frame: %llu   ·   unbinds last frame: %llu   —   rebinds without new creates = reuse",
		(unsigned long long)g_st_binds, (unsigned long long)g_st_unbinds);
	forma_label_set(g_rm2, forma_label_config(.text = forma_string(g_rm_buf2), .text_color = C_MUT));
}

static void build_recycler_screen(void)
{
	FormaWidget *p = new_screen(false);
	g_screens[SCREEN_RECYCLER] = p;

	g_rm1 = ui_label(p, "logical records: -", C_TEXT);
	g_rm2 = ui_label(p, "binds last frame: -", C_MUT);
	ui_label(p, "metrics come from public create/bind/unbind callbacks; the visible "
		"range is not exposed by the public API — watch binds/unbinds while scrolling", C_MUT);

	FormaWidget *r1 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 6.0f);
	forma_widget_set_dimensions(r1, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(32.0f)});
	ui_button(r1, "to top", rec_jump_cb, (void *)(intptr_t)0);
	ui_button(r1, "to middle", rec_jump_cb, (void *)(intptr_t)1);
	ui_button(r1, "to end", rec_jump_cb, (void *)(intptr_t)2);
	ui_label(r1, "|", C_MUT);
	ui_button(r1, "insert @ 0", rec_edit_cb, (void *)(intptr_t)0);
	ui_button(r1, "insert @ mid", rec_edit_cb, (void *)(intptr_t)1);

	FormaWidget *r2 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 6.0f);
	forma_widget_set_dimensions(r2, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(32.0f)});
	ui_button(r2, "remove @ 0", rec_edit_cb, (void *)(intptr_t)2);
	ui_button(r2, "remove @ mid", rec_edit_cb, (void *)(intptr_t)3);
	ui_button(r2, "mutate 50 @ mid", rec_edit_cb, (void *)(intptr_t)4);
	ui_label(r2, "| wheel = fast scroll; the scrollbar on the right edge is "
		"hover-reveal and draggable", C_MUT);

	g_recycler = forma_recycler_create(g_win, &(FormaRecyclerConfig){
		.name = forma_string("recycler"),
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.height_fn = rec_height,
		.template_fn = rec_template,
		.max_instances = forma_count(64),
		.background = forma_color_rgb(28, 31, 39), .rounding = forma_rounding(6.0f)});
	forma_widget_add(p, g_recycler);

	static const FormaRecyclerTemplate tpl[3] = {
		{ 1, rec_create, rec_bind, rec_unbind, NULL },
		{ 2, rec_create, rec_bind, rec_unbind, NULL },
		{ 3, rec_create, rec_bind, rec_unbind, NULL }
	};
	for (int i = 0; i < 3; i++)
		forma_recycler_add_template(g_recycler, &tpl[i]);
}

static void recycler_seed(void)
{
	g_recs = malloc((size_t)REC_CAP * sizeof(Rec));
	if (!g_recs) {
		fprintf(stderr, "showcase: recycler data allocation failed\n");
		g_rec_count = 0;
		return;
	}
	for (uint64_t i = 0; i < REC_START; i++) {
		g_recs[i].id = ++g_rec_next_id;
		g_recs[i].variant = variant_for(g_recs[i].id);
	}
	g_rec_count = REC_START;
	forma_recycler_set_count(g_recycler, g_rec_count);
}

/* ==================================================================
 * Экран 4: Popup & Dialog
 * ================================================================== */

static FormaPopup *g_pp_simple, *g_pp_anchored, *g_pp_modal, *g_pp_menu;
static FormaWidget *g_pp_anchor_btn;

static void pp_close_btn_cb(FormaWidget *w, void *ud)
{
	(void)w;
	forma_popup_close((FormaPopup *)ud);
	statusf("popup closed by button");
}

static void pp_dialog_btn_cb(FormaWidget *w, void *ud)
{
	(void)w;
	forma_popup_close(g_pp_modal);
	statusf("dialog result: %s", ud ? "OK" : "Cancel");
}

static void pp_menu_item_cb(FormaWidget *w, void *ud)
{
	(void)w;
	forma_popup_close(g_pp_menu);
	statusf("context menu action: %s", (const char *)ud);
}

static void pp_open_simple_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	forma_popup_clear_anchor(g_pp_simple);
	forma_popup_set_bounds(g_pp_simple, 140.0f, 120.0f, 300.0f, 150.0f);
	forma_popup_open(g_pp_simple);
	statusf("simple popup opened — close: outside click / Escape");
}

static void pp_open_anchored_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	forma_popup_set_anchor(g_pp_anchored, g_pp_anchor_btn);
	forma_popup_set_bounds(g_pp_anchored, 0.0f, 36.0f, 320.0f, 140.0f);
	forma_popup_open(g_pp_anchored);
	statusf("anchored popup opened below its opener button");
}

static void pp_open_modal_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	forma_popup_set_bounds(g_pp_modal, 380.0f, 280.0f, 440.0f, 190.0f);
	forma_popup_open(g_pp_modal);
	statusf("modal dialog open — background input is blocked");
}

static void pp_canvas_down(FormaEvent *ev, void *ud)
{
	(void)ud;
	if (ev->as.mouse_button.button == FORMA_EVENT_MOUSE_BUTTON_RIGHT) {
		forma_popup_open_at(g_pp_menu, ev->as.mouse_button.x, ev->as.mouse_button.y);
		statusf("context menu at %.0f, %.0f",
			ev->as.mouse_button.x, ev->as.mouse_button.y);
	} else {
		statusf("canvas: left click (right click opens the context menu)");
	}
}

static void build_popup_screen(void)
{
	FormaWidget *p = new_screen(true);
	g_screens[SCREEN_POPUP] = p;

	ui_label(p, "One popup mechanism covers panels, anchored popups, modal dialogs and context menus", C_MUT);

	FormaWidget *r1 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	forma_widget_set_dimensions(r1, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(34.0f)});
	ui_button(r1, "simple popup", pp_open_simple_cb, NULL);
	g_pp_anchor_btn = ui_button(r1, "anchored popup", pp_open_anchored_cb, NULL);
	ui_button(r1, "modal dialog", pp_open_modal_cb, NULL);

	ui_label(p, "modal: while the dialog is open the sidebar and status bar do not react to input (fullscreen shield)", C_MUT);

	ui_label(p, "context menu canvas", C_MUT);
	FormaWidget *canvas = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(260.0f),
		.background = forma_color_rgb(28, 31, 39), .rounding = forma_rounding(8.0f)));
	forma_widget_add(p, canvas);
	FormaWidget *cl = forma_label_create(g_win, forma_label_config(
		.text = forma_string("right-click here — the menu stays inside this canvas (try all four corners)"),
		.size.width = forma_size_fill(),
		.size.height = forma_size_fill(), .horizontal_alignment = FORMA_HORIZONTAL_ALIGN_CENTER,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
		.text_color = C_MUT));
	forma_widget_add(canvas, cl);
	/* Label FILLxFILL накрывает весь canvas и регистрирует свой hit-регион
	 * позже родителя: target клика — label, подписки canvas не доставляются
	 * (Event Core шлёт событие только target, без bubbling). Дублируем
	 * подписку на label, иначе ПКМ по canvas не работает нигде. */
	forma_widget_on(canvas, FORMA_EVENT_MOUSE_DOWN, pp_canvas_down, NULL);
	forma_widget_on(cl, FORMA_EVENT_MOUSE_DOWN, pp_canvas_down, NULL);
	/* Умное позиционирование: canvas — область позиционирования контекстного
	 * меню. ПКМ у правого/нижнего края флипает панель влево/вверх, клик у
	 * любого угла canvas не даёт меню вылезти за его границы. */
	forma_popup_set_placement_area(g_pp_menu, canvas);
}

static void build_popups(void)
{
	g_pp_simple = forma_popup_create(g_win, forma_popup_config(
		.close_on_outside_click = forma_bool(true), .close_on_escape = forma_bool(true),
		.background = forma_color_rgb(40, 44, 54), .rounding = forma_rounding(8.0f)));
	if (g_pp_simple) {
		FormaWidget *c = forma_popup_get_content(g_pp_simple);
		FormaWidget *l = forma_label_create(g_win, forma_label_config(
			.text = forma_string("Simple popup. Close: outside click, Escape or the button."),
			.padding = forma_padding_xy(12.0f, 10.0f),
			.text_color = C_TEXT));
		forma_widget_add(c, l);
		FormaWidget *b = forma_button_create(g_win, forma_button_config(
			.text = forma_string("close"), .background = C_PANEL2, .text_color = C_TEXT,
			.rounding = forma_rounding(4.0f),
			.on_click = pp_close_btn_cb, .userdata = g_pp_simple));
		/* Внешний отступ — вложенный Box с padding. */
		FormaWidget *wrap = forma_box_create(g_win, forma_box_config(
			.padding = forma_padding(10.0f)));
		forma_widget_add(c, wrap);
		forma_widget_set_dimensions(wrap, (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fixed(50.0f)});
		forma_widget_set_dimensions(b, (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fixed(30.0f)});
		forma_widget_add(wrap, b);
	}

	g_pp_anchored = forma_popup_create(g_win, forma_popup_config(
		.close_on_outside_click = forma_bool(true), .close_on_escape = forma_bool(true),
		.background = forma_color_rgb(40, 44, 54), .rounding = forma_rounding(8.0f)));
	if (g_pp_anchored) {
		FormaWidget *c = forma_popup_get_content(g_pp_anchored);
		FormaWidget *l = forma_label_create(g_win, forma_label_config(
			.text = forma_string("Anchored popup: x/y offsets are measured from the opener "
				"button bounds; the panel follows it on resize."),
			.padding = forma_padding_xy(12.0f, 10.0f),
			.overflow = FORMA_TEXT_OVERFLOW_WRAP, .text_color = C_TEXT));
		forma_widget_add(c, l);
		FormaWidget *b = forma_button_create(g_win, forma_button_config(
			.text = forma_string("close"), .background = C_PANEL2, .text_color = C_TEXT,
			.rounding = forma_rounding(4.0f),
			.on_click = pp_close_btn_cb, .userdata = g_pp_anchored));
		FormaWidget *wrap = forma_box_create(g_win, forma_box_config(
			.padding = forma_padding(10.0f)));
		forma_widget_add(c, wrap);
		forma_widget_set_dimensions(wrap, (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fixed(50.0f)});
		forma_widget_set_dimensions(b, (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fixed(30.0f)});
		forma_widget_add(wrap, b);
	}

	g_pp_modal = forma_popup_create(g_win, forma_popup_config(
		.modal = forma_bool(true), .close_on_escape = forma_bool(true),
		.background = forma_color_rgb(42, 47, 58), .rounding = forma_rounding(10.0f)));
	if (g_pp_modal) {
		FormaWidget *c = forma_popup_get_content(g_pp_modal);
		FormaWidget *t = forma_label_create(g_win, forma_label_config(
			.text = forma_string("Modal dialog"), .padding = forma_padding_xy(12.0f, 8.0f), .text_color = C_TEXT));
		forma_widget_set_font(t, g_font18);
		forma_widget_add(c, t);
		FormaWidget *l = forma_label_create(g_win, forma_label_config(
			.text = forma_string("Pointer and keyboard input outside this panel is blocked "
				"while the dialog is open. Try clicking the sidebar."),
			.padding = forma_padding_xy(12.0f, 4.0f),
			.overflow = FORMA_TEXT_OVERFLOW_WRAP, .text_color = C_MUT));
		forma_widget_add(c, l);
		FormaWidget *row = forma_box_create(g_win, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.spacing = forma_spacing(8.0f)));
		forma_widget_add(c, row);
		forma_widget_set_dimensions(row, (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fixed(34.0f)});
		FormaWidget *ok = forma_button_create(g_win, forma_button_config(
			.text = forma_string("OK"), .background = C_ACCENT_D, .text_color = C_TEXT,
			.rounding = forma_rounding(4.0f),
			.on_click = pp_dialog_btn_cb, .userdata = (void *)1));
		FormaWidget *okwrap = forma_box_create(g_win, forma_box_config(
			.padding = forma_padding(10.0f)));
		forma_widget_add(row, okwrap);
		forma_widget_set_dimensions(okwrap, (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fill()});
		forma_widget_set_dimensions(ok, (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fill()});
		forma_widget_add(okwrap, ok);
		FormaWidget *cancel = forma_button_create(g_win, forma_button_config(
			.text = forma_string("Cancel"), .background = C_PANEL2, .text_color = C_TEXT,
			.rounding = forma_rounding(4.0f),
			.on_click = pp_dialog_btn_cb, .userdata = NULL));
		FormaWidget *cancelwrap = forma_box_create(g_win, forma_box_config(
			.padding = forma_padding(10.0f)));
		forma_widget_add(row, cancelwrap);
		forma_widget_set_dimensions(cancelwrap, (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fill()});
		forma_widget_set_dimensions(cancel, (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fill()});
		forma_widget_add(cancelwrap, cancel);
	}

	g_pp_menu = forma_popup_create(g_win, forma_popup_config(
		.close_on_outside_click = forma_bool(true), .close_on_escape = forma_bool(true),
		.background = forma_color_rgb(40, 44, 54), .rounding = forma_rounding(6.0f)));
	if (g_pp_menu) {
		/* open_at требует предварительных bounds (размер меню); x/y задаёт
		 * сам open_at по курсору. */
		(void)forma_popup_set_bounds(g_pp_menu, 0.0f, 0.0f, 160.0f, 110.0f);
		FormaWidget *c = forma_popup_get_content(g_pp_menu);
		static const char *const items[] = { "open", "duplicate", "delete" };
		for (int i = 0; i < 3; i++) {
			FormaWidget *b = forma_button_create(g_win, forma_button_config(
				.text = forma_string(items[i]), .background = forma_color_rgba(0, 0, 0, 0),
				.text_color = C_TEXT, .horizontal_alignment = FORMA_HORIZONTAL_ALIGN_LEFT,
				.size.height = forma_size_fixed(30.0f),
				.padding = forma_padding_xy(14.0f, 0.0f),
				.on_click = pp_menu_item_cb, .userdata = (void *)items[i]));
			FormaWidget *wrap = forma_box_create(g_win, forma_box_config(
				.padding = forma_padding(3.0f)));
			forma_widget_add(c, wrap);
			forma_widget_set_dimensions(wrap, (FormaDimensions){
				.width = forma_size_fill(), .height = forma_size_fixed(36.0f)});
			forma_widget_set_dimensions(b, (FormaDimensions){
				.width = forma_size_fill(), .height = forma_size_fixed(30.0f)});
			forma_widget_add(wrap, b);
		}
	}
}

/* ==================================================================
 * Экран 5: Dynamic Tree
 * ================================================================== */

#define TREE_SLOTS 64

typedef struct {
	FormaWidget *w;
	bool in_use;
	bool visible;
	int box;    /* 0 = Box A, 1 = Box B */
	int clicks;
	int seq;
} TItem;
static TItem g_ti[TREE_SLOTS];
static int g_ti_sel = -1;
static int g_ti_seq;
static char g_ti_buf[160];
static FormaWidget *g_ti_info;
static FormaWidget *g_box_a, *g_box_b;

static void ti_update_info(void);

static void ti_click_cb(FormaWidget *w, void *ud)
{
	(void)w;
	int slot = (int)(intptr_t)ud;
	if (!g_ti[slot].in_use)
		return;
	g_ti[slot].clicks++;
	if (g_ti_sel >= 0 && g_ti[g_ti_sel].in_use)
		forma_widget_set_background(g_ti[g_ti_sel].w, C_PANEL2);
	g_ti_sel = slot;
	forma_widget_set_background(g_ti[slot].w, C_ACCENT_D);
	ti_update_info();
}

static void ti_update_info(void)
{
	if (!g_ti_info)
		return;
	if (g_ti_sel < 0 || !g_ti[g_ti_sel].in_use) {
		forma_label_set(g_ti_info, forma_label_config(
			.text = forma_string("no selection — click an item")));
		return;
	}
	TItem *t = &g_ti[g_ti_sel];

	/* Ранг среди живых siblings того же Box по bounds.y (layout-snapshot,
	 * публичный API). Скрытые items bounds не имеют и не считаются. */
	float my_y = -1.0f;
	FormaRect r;
	if (forma_widget_get_bounds(t->w, &r))
		my_y = r.y;
	int total = 0, before = 0;
	if (my_y >= 0.0f) {
		for (int i = 0; i < TREE_SLOTS; i++) {
			if (!g_ti[i].in_use || g_ti[i].box != t->box || i == g_ti_sel)
				continue;
			FormaRect ri;
			if (!forma_widget_get_bounds(g_ti[i].w, &ri))
				continue;
			total++;
			if (ri.y < my_y - 0.5f)
				before++;
		}
		total++;
	}

	if (my_y < 0.0f)
		snprintf(g_ti_buf, sizeof g_ti_buf,
			"item %d · parent: Box %s · position -/- (no layout yet) · clicks %d · %s",
			t->seq, t->box == 0 ? "A" : "B", t->clicks,
			t->visible ? "visible" : "hidden");
	else
		snprintf(g_ti_buf, sizeof g_ti_buf,
			"item %d · parent: Box %s · position %d/%d · clicks %d · %s",
			t->seq, t->box == 0 ? "A" : "B", before + 1, total, t->clicks,
			t->visible ? "visible" : "hidden");
	forma_label_set(g_ti_info, forma_label_config(.text = forma_string(g_ti_buf)));
}

static void ti_op_cb(FormaWidget *w, void *ud)
{
	(void)w;
	g_tree_op = (int)(intptr_t)ud;
}

static void ti_reorder_cb(FormaWidget *w, void *ud)
{
	(void)w;
	if (g_ti_sel < 0 || !g_ti[g_ti_sel].in_use) {
		statusf("tree: select an item first");
		return;
	}
	g_reorder_w = g_ti[g_ti_sel].w;
	g_reorder_order = (FormaWidgetReorder)(intptr_t)ud;
	g_reorder_pending = true;
}

static int ti_alloc(void)
{
	for (int i = 0; i < TREE_SLOTS; i++)
		if (!g_ti[i].in_use)
			return i;
	return -1;
}

static void tree_add(int box)
{
	int slot = ti_alloc();
	if (slot < 0) {
		statusf("tree: no free slots");
		return;
	}
	TItem *t = &g_ti[slot];
	char buf[32];
	snprintf(buf, sizeof buf, "item %d", ++g_ti_seq);
	FormaWidget *b = forma_button_create(g_win, forma_button_config(
		.text = forma_string(buf), .background = C_PANEL2, .text_color = C_TEXT,
		.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_LEFT, .padding = forma_padding_xy(10.0f, 0.0f),
		.rounding = forma_rounding(4.0f),
		.on_click = ti_click_cb, .userdata = (void *)(intptr_t)slot));
	if (g_ti_sel >= 0 && g_ti[g_ti_sel].in_use)
		forma_widget_set_background(g_ti[g_ti_sel].w, C_PANEL2);
	t->w = b;
	t->in_use = true;
	t->visible = true;
	t->box = box;
	t->clicks = 0;
	t->seq = g_ti_seq;
	forma_widget_add(box == 0 ? g_box_a : g_box_b, b);
	g_ti_sel = slot;
	forma_widget_set_background(b, C_ACCENT_D);
	statusf("tree: added %s to Box %s", buf, box == 0 ? "A" : "B");
}

static void tree_op_apply(void)
{
	bool changed = false;
	switch (g_tree_op) {
	case TOP_ADD_A:
		tree_add(0);
		changed = true;
		break;
	case TOP_ADD_B:
		tree_add(1);
		changed = true;
		break;
	case TOP_DELETE:
		if (g_ti_sel >= 0 && g_ti[g_ti_sel].in_use) {
			forma_widget_delete(g_ti[g_ti_sel].w);
			g_ti[g_ti_sel].in_use = false;
			statusf("tree: deleted item %d", g_ti[g_ti_sel].seq);
			g_ti_sel = -1;
			changed = true;
		}
		break;
	case TOP_TOGGLE:
		if (g_ti_sel >= 0 && g_ti[g_ti_sel].in_use) {
			TItem *t = &g_ti[g_ti_sel];
			t->visible = !t->visible;
			if (t->visible)
				forma_widget_attach(t->w);
			else
				forma_widget_detach(t->w);
			statusf("tree: item %d is now %s", t->seq,
				t->visible ? "visible" : "hidden");
			changed = true;
		}
		break;
	case TOP_REPARENT:
		if (g_ti_sel >= 0 && g_ti[g_ti_sel].in_use) {
			TItem *t = &g_ti[g_ti_sel];
			FormaWidget *dst = (t->box == 0) ? g_box_b : g_box_a;
			if (forma_widget_reparent(t->w, dst)) {
				t->box = 1 - t->box;
				statusf("tree: reparented item %d to Box %s — click items to "
					"verify events still route", t->seq,
					t->box == 0 ? "A" : "B");
			} else {
				statusf("tree: reparent rejected");
			}
			changed = true;
		}
		break;
	default:
		break;
	}
	g_tree_op = TOP_NONE;

	if (g_reorder_pending) {
		if (forma_widget_reorder(g_reorder_w, g_reorder_order)) {
			statusf("tree: reordered");
		}
		g_reorder_pending = false;
		changed = true;
	}
	if (changed)
		ti_update_info();
}

static void build_tree_screen(void)
{
	FormaWidget *p = new_screen(false);
	g_screens[SCREEN_TREE] = p;

	ui_label(p, "Dynamic composition: add/delete/reparent/reorder/hide — mutations apply after the frame (op queue)", C_MUT);

	FormaWidget *r1 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 6.0f);
	forma_widget_set_dimensions(r1, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(32.0f)});
	ui_button(r1, "+ Box A", ti_op_cb, (void *)(intptr_t)TOP_ADD_A);
	ui_button(r1, "+ Box B", ti_op_cb, (void *)(intptr_t)TOP_ADD_B);
	ui_button(r1, "delete", ti_op_cb, (void *)(intptr_t)TOP_DELETE);
	ui_button(r1, "show/hide", ti_op_cb, (void *)(intptr_t)TOP_TOGGLE);
	ui_button(r1, "reparent", ti_op_cb, (void *)(intptr_t)TOP_REPARENT);

	FormaWidget *r2 = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 6.0f);
	forma_widget_set_dimensions(r2, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fixed(32.0f)});
	ui_button(r2, "to front", ti_reorder_cb, (void *)(intptr_t)FORMA_WIDGET_REORDER_TO_FRONT);
	ui_button(r2, "to back", ti_reorder_cb, (void *)(intptr_t)FORMA_WIDGET_REORDER_TO_BACK);
	ui_button(r2, "forward", ti_reorder_cb, (void *)(intptr_t)FORMA_WIDGET_REORDER_FORWARD);
	ui_button(r2, "backward", ti_reorder_cb, (void *)(intptr_t)FORMA_WIDGET_REORDER_BACKWARD);

	g_ti_info = forma_label_create(g_win, forma_label_config(
		.text = forma_string("no selection — click an item"), .size.width = forma_size_fill(),
		.text_color = C_MUT, .background = C_PANEL,
		.padding = forma_padding_xy(8.0f, 6.0f),
		.rounding = forma_rounding(4.0f)));
	forma_widget_add(p, g_ti_info);

	FormaWidget *row = ui_box(p, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	forma_widget_set_dimensions(row, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_fill()});

	g_box_a = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(8.0f), .spacing = forma_spacing(6.0f),
		.background = C_PANEL, .rounding = forma_rounding(6.0f)));
	forma_widget_add(row, g_box_a);
	ui_label(g_box_a, "Box A", C_ACCENT);

	g_box_b = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(8.0f), .spacing = forma_spacing(6.0f),
		.background = forma_color_rgb(32, 36, 45), .rounding = forma_rounding(6.0f)));
	forma_widget_add(row, g_box_b);
	ui_label(g_box_b, "Box B", C_ORANGE);

	for (int i = 0; i < 3; i++)
		tree_add(0);
	for (int i = 0; i < 2; i++)
		tree_add(1);
}

/* ==================================================================
 * Каркас и main
 * ================================================================== */

static void win_resized_cb(FormaEvent *ev, void *ud)
{
	(void)ud;
	snprintf(g_size_buf, sizeof g_size_buf, "%d x %d",
		(int)ev->as.window_resized.width, (int)ev->as.window_resized.height);
	forma_label_set(g_size_label, forma_label_config(.text = forma_string(g_size_buf)));
}

static void build_shell(void)
{
	FormaWidget *root = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = C_WINDOW));
	forma_window_set_root(g_win, root);

	/* title bar */
	FormaWidget *title = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(46.0f),
		.padding = forma_padding(10.0f), .spacing = forma_spacing(10.0f),
		.background = C_SIDEBAR));
	forma_widget_add(root, title);
	FormaWidget *t1 = forma_label_create(g_win, forma_label_config(
		.text = forma_string("FormaGUI Showcase"), .text_color = C_TEXT,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_set_font(t1, g_font18);
	forma_widget_add(title, t1);
	FormaWidget *t2 = forma_label_create(g_win, forma_label_config(
		.text = forma_string("0.9.2 layout · 0.9.3 widgets & recycler"),
		.text_color = C_MUT,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_add(title, t2);
	ui_spacer(title);
	g_title_screen = forma_label_create(g_win, forma_label_config(
		.text = forma_string(""), .text_color = C_ACCENT,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_set_font(g_title_screen, g_font18);
	forma_widget_add(title, g_title_screen);

	/* content: sidebar + экраны */
	FormaWidget *content = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	forma_widget_add(root, content);

	FormaWidget *side = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(190.0f), .size.height = forma_size_fill(),
		.padding = forma_padding(10.0f), .spacing = forma_spacing(6.0f),
		.background = C_SIDEBAR));
	forma_widget_add(content, side);
	ui_label(side, "SCREENS", C_MUT);
	for (int i = 0; i < SCREEN_COUNT; i++) {
		g_nav[i] = ui_button(side, SCREEN_NAMES[i], nav_cb, (void *)(intptr_t)i);
		forma_widget_set_dimensions(g_nav[i], (FormaDimensions){
			.width = forma_size_fill(), .height = forma_size_fixed(34.0f)});
	}

	g_host = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	forma_widget_add(content, g_host);

	/* status bar */
	FormaWidget *sb = forma_box_create(g_win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(28.0f),
		.padding = forma_padding(6.0f), .spacing = forma_spacing(12.0f),
		.background = C_SIDEBAR));
	forma_widget_add(root, sb);
	g_status = forma_label_create(g_win, forma_label_config(
		.text = forma_string("ready"), .size.width = forma_size_fill(), .text_color = C_MUT,
		.overflow = FORMA_TEXT_OVERFLOW_ELLIPSIS,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_add(sb, g_status);
	g_size_label = forma_label_create(g_win, forma_label_config(
		.text = forma_string(""), .text_color = C_MUT,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_add(sb, g_size_label);
}

/* PLAT-28: ассеты резолвятся относительно исполняемого файла, запуск не
 * зависит от CWD. */
static const char *demo_path(const char *rel, char *buf, size_t cap) {
	const char *base = forma_app_dir();
	if (!base) return rel;
	snprintf(buf, cap, "%s%s", base, rel);
	return buf;
}

int main(void)
{
	g_win = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI Showcase — 0.9.2 / 0.9.3"),
		.width = 1200, .height = 780,
		.min_width = 960, .min_height = 620,
		.resizable = forma_bool(true), .root_color = C_WINDOW));
	if (!g_win)
		return 1;

	char font_path[1024], image_path[1024];
	g_font14 = forma_font_load(g_win, demo_path("fonts/sharetech.otf", font_path, sizeof font_path), 14.0f);
	if (g_font14)
		forma_window_set_font(g_win, g_font14);
	g_font18 = forma_font_load(g_win, demo_path("fonts/sharetech.otf", font_path, sizeof font_path), 18.0f);
	g_img = forma_image_load(g_win, demo_path("demos/assets/studio_image.png", image_path, sizeof image_path));

	build_popups();
	build_shell();
	build_layout_screen();
	build_widgets_screen();
	build_recycler_screen();
	build_popup_screen();
	build_tree_screen();
	recycler_seed();

	forma_window_on(g_win, FORMA_EVENT_WINDOW_RESIZED, win_resized_cb, NULL);

	/* FORMA_SHOWCASE_SCREEN=<index> открывает конкретный экран сразу:
	 * 0 Layout, 1 Widgets, 2 RecyclerView, 3 Popup, 4 Tree. */
	int initial = SCREEN_LAYOUT;
	const char *env_screen = getenv("FORMA_SHOWCASE_SCREEN");
	if (env_screen && *env_screen) {
		int id = atoi(env_screen);
		if (id >= 0 && id < SCREEN_COUNT)
			initial = id;
	}
	switch_screen(initial);
	statusf("ready — pick a screen on the left");

	while (forma_window_is_open(g_win)) {
		g_st_binds = 0;
		g_st_unbinds = 0;
		forma_window_render(g_win);
		apply_pending();
		update_rec_metrics();
	}

	forma_popup_destroy(g_pp_simple);
	forma_popup_destroy(g_pp_anchored);
	forma_popup_destroy(g_pp_modal);
	forma_popup_destroy(g_pp_menu);
	if (g_font14)
		forma_font_destroy(g_font14);
	if (g_font18)
		forma_font_destroy(g_font18);
	if (g_img)
		forma_image_destroy(g_img);
	free(g_recs);
	forma_window_destroy(g_win);
	return 0;
}

static void apply_pending(void)
{
	tree_op_apply();
}
