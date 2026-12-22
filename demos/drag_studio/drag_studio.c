/*
 * Drag Studio — интерактивное демо универсальной системы событий FormaGUI.
 *
 * Построено исключительно на публичном API (forma.h). Компонент «Box» на
 * canvas — настоящий FormaBox: его дочерние элементы являются реальными
 * детьми Box в дереве FormaGUI, а координаты/размеры им назначает сам
 * layout-движок (main-axis поток, cross-axis центрирование/hint,
 * AUTO/FILL/FIXED, padding, spacing, scrollable). FloatLayout используется
 * только для самого canvas и свободно размещённых объектов.
 *
 * Модель редактора хранит только входы layout (size hints, свободные x/y,
 * параметры Box). Фактическая геометрия живых виджетов читается через
 * forma_widget_get_bounds (снимки последнего завершённого кадра); модельная
 * оценка KIND_W/H остаётся только для preview ещё не созданных объектов
 * (палитра и ghost).
 *
 * Дерево не модифицируется во время traversal: forma_widget_add запрещён
 * внутри render, поэтому структурные добавления применяются между кадрами
 * через очередь операций (apply_ops).
 *
 * Запускать из корня репозитория (относительные пути fonts/ и
 * demos/assets/).
 */
#include <forma/forma.h>

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- Размеры макета (окно фиксировано: публичного запроса
 * размера окна в API нет, поэтому геометрия canvas — константы) ---------- */

#define WIN_W 1280
#define WIN_H 800
#define PALETTE_W 180.0f
#define INSP_W 240.0f
#define STATUS_H 28.0f
#define CANVAS_X PALETTE_W
#define CANVAS_Y 0.0f
#define CANVAS_W (WIN_W - PALETTE_W - INSP_W)
#define CANVAS_H (WIN_H - STATUS_H)

#define MIN_OBJ_W 32.0f
#define MIN_OBJ_H 24.0f
#define IND_T 3.0f

#define MAX_OBJS 128
#define MAX_SEL 16
#define OPS_CAP 256

/* Фактический rect canvas (window-client logical px): снимок последнего
 * завершённого кадра через forma_widget_get_bounds; до первого кадра —
 * константы макета (интерактив до него не доходит). */
static FormaRect g_canvas_rect = {CANVAS_X, CANVAS_Y, CANVAS_W, CANVAS_H};

typedef enum {
	OBJ_BUTTON,
	OBJ_LABEL,
	OBJ_BOX, /* настоящий FormaBox: дети — реальные дети в дереве */
	OBJ_IMAGE,
	OBJ_CHECKBOX,
	OBJ_SWITCH,
	OBJ_SLIDER,
	OBJ_PROGRESS,
	OBJ_SPINNER,
	OBJ_KIND_COUNT
} ObjKind;

static const char *KIND_TITLE[OBJ_KIND_COUNT] = {
	"Button", "Label", "Box", "Image", "Checkbox", "Switch", "Slider", "Progress", "Spinner"
};
/* FIXED-размер при создании; для AUTO-контролов — оценка intrinsic.
 * Используется только как начальный hint и preview ещё не созданных
 * объектов (палитра/ghost): фактические размеры читаются get_bounds. */
static const float KIND_W[OBJ_KIND_COUNT] = {120, 110, 180, 96, 150, 70, 150, 150, 130};
static const float KIND_H[OBJ_KIND_COUNT] = {36, 30, 130, 96, 28, 28, 30, 22, 30};

static FormaColor col(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
	return forma_color_rgba(r, g, b, a);
}

/* Канон R03 — RGBA32F linear: файл-скоуп константы цвета инициализируются
 * один раз при старте (u8 sRGB-входы декодируются forma_color_rgb). */
static FormaColor C_WINDOW;
static FormaColor C_PANEL;
static FormaColor C_CANVAS;
static FormaColor C_STATUS;
static FormaColor C_TEXT;
static FormaColor C_DIM;
static FormaColor C_ACCENT;
static FormaColor C_HANDLE;
static FormaColor C_BAND;
static FormaColor C_GHOST;
static FormaColor C_INSERT;
static FormaColor C_BTN_OFF;

static void drag_colors_init(void) {
	C_WINDOW = forma_color_rgb(24, 26, 32);
	C_PANEL = forma_color_rgb(30, 33, 42);
	C_CANVAS = forma_color_rgb(17, 19, 25);
	C_STATUS = forma_color_rgb(21, 23, 29);
	C_TEXT = forma_color_rgb(225, 230, 240);
	C_DIM = forma_color_rgb(148, 155, 170);
	C_ACCENT = forma_color_rgb(96, 176, 255);
	C_HANDLE = forma_color_rgb(235, 242, 255);
	C_BAND = forma_color_rgba(96, 176, 255, 46);
	C_GHOST = forma_color_rgba(120, 180, 255, 130);
	C_INSERT = forma_color_rgba(255, 170, 60, 235);
	C_BTN_OFF = forma_color_rgb(58, 64, 80);
}

static FormaColor kind_color(ObjKind kind, uint8_t a) {
	static const uint8_t k[OBJ_KIND_COUNT][3] = {
		{52, 110, 190}, {56, 62, 78}, {40, 48, 64}, {78, 66, 122},
		{46, 100, 124}, {62, 112, 92}, {92, 82, 132}, {116, 94, 54}, {126, 74, 74}
	};
	return col(k[kind][0], k[kind][1], k[kind][2], a);
}

/* ---------- Прямые объявления (callbacks используются до определения) ---------- */

static void obj_down_cb(FormaEvent *event, void *userdata);
static void obj_up_cb(FormaEvent *event, void *userdata);
static void obj_move_cb(FormaEvent *event, void *userdata);
static void obj_dclick_cb(FormaEvent *event, void *userdata);
static void obj_wheel_cb(FormaEvent *event, void *userdata);
static void obj_drag_start_cb(FormaEvent *event, void *userdata);
static void obj_drag_move_cb(FormaEvent *event, void *userdata);
static void obj_drag_end_cb(FormaEvent *event, void *userdata);
static void update_inspector(void);
static void update_inspector_live(void);
static void status_count(void);

/* ---------- Модель ----------
 *
 * parent: OBJ_BOX-контейнер либо NULL (свободный canvas). Для объектов
 * внутри Box координаты назначает движок Box (main-axis поток, cross-axis
 * hint); модель хранит size hints width/height — входы layout. Фактические
 * rect'ы читаются из ядра через forma_widget_get_bounds.
 */

typedef struct Obj {
	ObjKind kind;
	bool used;
	FormaWidget *widget;    /* корневой виджет объекта */
	struct Obj *parent;     /* контейнер-объект либо NULL (canvas) */
	unsigned id;

	FormaSize width, height; /* size hints: AUTO / FILL / FIXED */
	FormaPos cross_pos;      /* hint поперечной оси (дети Box) */

	/* Параметры OBJ_BOX. */
	FormaDirection dir;
	float padding, spacing;
	bool scrollable;

	/* Свободная позиция — только для объектов canvas (parent == NULL). */
	float x, y;
} Obj;

static Obj g_objs[MAX_OBJS];
static unsigned g_next_id = 1;

static Obj *g_sel[MAX_SEL];
static int g_sel_count;

static void obj_apply_cross_hint(Obj *o);
static void extract_drag_start(const FormaEvent *event, Obj *obj);
static void extract_drag_move(const FormaEvent *event, const Obj *obj);
static void extract_drag_end(const FormaEvent *event, Obj *obj);

static FormaWindow *g_window;
static FormaWidget *g_canvas;
static FormaFont *g_font;
static FormaImage *g_image;

/* Статус-бар */
static FormaWidget *g_lbl_cursor, *g_lbl_drag, *g_lbl_capture, *g_lbl_count;
/* Inspector */
static FormaWidget *g_insp;
static FormaWidget *g_in_type, *g_in_name, *g_in_parent, *g_in_selinfo, *g_in_children, *g_in_live;
static FormaWidget *g_sec_box, *g_sec_child, *g_sec_xy, *g_sec_wh;
static FormaWidget *g_in_dir[2];               /* V / H */
static FormaWidget *g_in_pad, *g_in_spc, *g_in_scroll;
static FormaWidget *g_in_wmode[3], *g_in_hmode[3]; /* AUTO / FILL / FIXED */
static FormaWidget *g_in_wfixed, *g_in_hfixed, *g_in_cross, *g_in_cross_c;
static FormaWidget *g_in_x, *g_in_y, *g_in_w, *g_in_h;

/* ---------- Очередь структурных операций ---------- */

typedef enum { OP_ADD, OP_SPAWN } OpKind;

typedef struct {
	OpKind kind;
	FormaWidget *child; /* OP_ADD */
	FormaWidget *parent;
	Obj *obj; /* OP_SPAWN */
} Op;

static Op g_ops[OPS_CAP];
static int g_op_count;

static void op_push(Op op) {
	if (g_op_count < OPS_CAP) g_ops[g_op_count++] = op;
}

static void queue_add_visual(FormaWidget *child, FormaWidget *parent) {
	if (!child || !parent) return;
	Op op = {.kind = OP_ADD, .child = child, .parent = parent};
	op_push(op);
}

/* Виджет уничтожен до применения add: вычеркнуть из очереди, чтобы
 * apply не держал висячий указатель. */
static void queue_drop_child(const FormaWidget *child) {
	for (int i = 0; i < g_op_count; i++) {
		if (g_ops[i].kind == OP_ADD && g_ops[i].child == child) g_ops[i].child = NULL;
	}
}

static float clampf(float v, float lo, float hi) {
	if (v < lo) return lo;
	if (v > hi) return hi;
	return v;
}

/* clamp в пределы canvas по оси (размер не больше canvas). */
static float clamp_span(float v, float size, float span) {
	float hi = span - size;
	if (hi < 0.0f) hi = 0.0f;
	return clampf(v, 0.0f, hi);
}

/* ---------- Строки статуса: label копирует текст, буфер на стеке
 * безопасен ---------- */

static void set_lbl(FormaWidget *label, const char *fmt, ...) {
	char buf[192];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	forma_label_set(label, forma_label_config(.text = forma_string(buf)));
}

static void status_cursor(float x, float y) {
	set_lbl(g_lbl_cursor, "cursor %.0f, %.0f", x, y);
}

static void status_count(void) {
	int used = 0;
	for (int i = 0; i < MAX_OBJS; i++)
		if (g_objs[i].used) used++;
	set_lbl(g_lbl_count, "objects: %d, selected: %d", used, g_sel_count);
}

/* ---------- Координаты (canvas-local) ---------- */

/* Фактический rect объекта в canvas-local координатах: forma_widget_get_bounds
 * (window-client) минус origin canvas. false — виджет ещё не создан
 * (deferred spawn), detached либо layout ещё не выполнялся. */
static bool obj_rect(const Obj *obj, FormaRect *r) {
	if (!obj || !obj->widget || !forma_widget_get_bounds(obj->widget, r)) return false;
	r->x -= g_canvas_rect.x;
	r->y -= g_canvas_rect.y;
	return true;
}

static bool point_in(float px, float py, float x, float y, float w, float h) {
	return px >= x && py >= y && px < x + w && py < y + h;
}

static bool obj_is_descendant(const Obj *obj, const Obj *ancestor) {
	for (const Obj *p = obj->parent; p; p = p->parent) {
		if (p == ancestor) return true;
	}
	return false;
}

/* Дети объекта в порядке добавления (id). */
static int obj_child_list(const Obj *parent, Obj **out) {
	int n = 0;
	for (int i = 0; i < MAX_OBJS; i++) {
		if (!g_objs[i].used || g_objs[i].parent != parent) continue;
		int j = n++;
		while (j > 0 && out[j - 1]->id > g_objs[i].id) {
			out[j] = out[j - 1];
			j--;
		}
		out[j] = &g_objs[i];
	}
	return n;
}

/* Верхний по z (порядок создания) контейнер, содержащий точку. */
static Obj *container_at(float cx, float cy, const Obj *exclude) {
	Obj *best = NULL;
	unsigned best_z = 0;
	for (int i = 0; i < MAX_OBJS; i++) {
		Obj *o = &g_objs[i];
		if (!o->used || o->kind != OBJ_BOX || o == exclude || obj_is_descendant(o, exclude)) continue;
		FormaRect r;
		if (!obj_rect(o, &r)) continue;
		if (point_in(cx, cy, r.x, r.y, r.width, r.height) && o->id >= best_z) {
			best = o;
			best_z = o->id;
		}
	}
	return best;
}

/* ---------- Выделение ---------- */

static bool sel_contains(const Obj *obj) {
	for (int i = 0; i < g_sel_count; i++)
		if (g_sel[i] == obj) return true;
	return false;
}

static Obj *sel_primary(void) {
	return g_sel_count ? g_sel[g_sel_count - 1] : NULL;
}


/* Позиция gap-индикатора append: после последнего ребёнка Box. Размеры
 * детей — фактические (get_bounds); дети без живого layout пропускаются. */
static void box_append_gap(const Obj *box, float *gx, float *gy, float *gw, float *gh) {
	FormaRect br;
	if (!obj_rect(box, &br)) {
		*gx = *gy = *gw = *gh = 0.0f;
		return;
	}
	bool vert = box->dir == FORMA_DIRECTION_VERTICAL;
	Obj *kids[MAX_OBJS];
	int n = obj_child_list(box, kids);
	float main = 0.0f;
	for (int i = 0; i < n; i++) {
		FormaRect kr;
		if (!obj_rect(kids[i], &kr)) continue;
		main += vert ? kr.height : kr.width;
	}
	if (n > 0) main += box->spacing;
	float pad = box->padding;
	float cross_area = (vert ? br.width : br.height) - pad * 2.0f;
	if (cross_area < 0.0f) cross_area = 0.0f;
	if (vert) {
		*gx = br.x + pad;
		*gy = br.y + pad + main;
		*gw = cross_area;
		*gh = IND_T;
	} else {
		*gx = br.x + pad + main;
		*gy = br.y + pad;
		*gw = IND_T;
		*gh = cross_area;
	}
}

/* Индекс вставки по позиции курсора вдоль main axis (для статуса:
 * фактическая вставка всегда append). */
static int box_insert_index(const Obj *box, float cursor_main) {
	FormaRect br;
	if (!obj_rect(box, &br)) return 0;
	bool vert = box->dir == FORMA_DIRECTION_VERTICAL;
	float local = (vert ? cursor_main - br.y : cursor_main - br.x) - box->padding;
	Obj *kids[MAX_OBJS];
	int n = obj_child_list(box, kids);
	int idx = 0;
	float acc = 0.0f;
	for (int i = 0; i < n; i++) {
		FormaRect kr;
		if (!obj_rect(kids[i], &kr)) continue;
		float m = vert ? kr.height : kr.width;
		if (local > acc + m * 0.5f) idx++;
		acc += m + box->spacing;
	}
	return idx;
}

static void destroy_visual(FormaWidget *w) {
	if (!w) return;
	queue_drop_child(w);
	if (!forma_widget_delete(w)) forma_widget_destroy(w);
}

/* ---------- Создание объектов ---------- */

static const char *const SPIN_ITEMS[] = {"alpha", "beta", "gamma"};

static void obj_click_cb(FormaWidget *widget, void *userdata);
static void obj_check_cb(FormaWidget *widget, bool checked, void *userdata);
static void obj_slider_cb(FormaWidget *widget, float value, void *userdata);
static void obj_spin_cb(FormaWidget *widget, size_t index, const char *value, void *userdata);

static Obj *alloc_obj(ObjKind kind) {
	for (int i = 0; i < MAX_OBJS; i++) {
		Obj *o = &g_objs[i];
		if (o->used) continue;
		memset(o, 0, sizeof(*o));
		o->kind = kind;
		o->used = true;
		o->id = g_next_id++;
		o->width = forma_size_fixed(KIND_W[kind]);
		o->height = forma_size_fixed(KIND_H[kind]);
		if (kind == OBJ_BOX) {
			o->dir = FORMA_DIRECTION_VERTICAL;
			o->padding = 10.0f;
			o->spacing = 8.0f;
			o->scrollable = false;
		}
		return o;
	}
	return NULL;
}

/* Создаёт виджет объекта (без добавления в дерево). Размеры задаются
 * size hints — Box раскладывает детей сам. Вызывается только между
 * кадрами либо до первого render. */
static FormaWidget *make_object_widget(Obj *obj) {
	FormaWidget *widget = NULL;
	switch (obj->kind) {
	case OBJ_BUTTON:
		widget = forma_button_create(g_window, forma_button_config(
			.text = forma_string("Button"), .size.width = obj->width, .size.height = obj->height,
			.background = kind_color(obj->kind, 255), .text_color = C_TEXT,
			.on_click = obj_click_cb, .userdata = obj));
		break;
	case OBJ_LABEL:
		widget = forma_label_create(g_window, forma_label_config(
			.text = forma_string("Label"), .size.width = obj->width, .size.height = obj->height,
			.background = kind_color(obj->kind, 255), .text_color = C_TEXT,
			.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_LEFT, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
			.padding = forma_padding_xy(8.0f, 0.0f), .overflow = FORMA_TEXT_OVERFLOW_CLIP));
		break;
	case OBJ_BOX:
		widget = forma_box_create(g_window, forma_box_config(
			.direction = obj->dir,
			.size.width = obj->width, .size.height = obj->height,
			.padding = forma_padding(obj->padding), .spacing = forma_spacing(obj->spacing),
			.scrollable = forma_bool(obj->scrollable),
			.background = kind_color(obj->kind, 255)));
		break;
	case OBJ_IMAGE:
		widget = forma_image_create(g_window, forma_image_config(
			.source = g_image, .size.width = obj->width, .size.height = obj->height,
			.fit = FORMA_IMAGE_FIT_CONTAIN));
		if (widget && !g_image) forma_widget_set_background(widget, kind_color(obj->kind, 255));
		break;
	case OBJ_CHECKBOX:
		widget = forma_checkbox_create(g_window, forma_checkbox_config(
			.checked = forma_bool(true), .size.width = obj->width, .size.height = obj->height,
			.background = kind_color(obj->kind, 255), .mark_color = C_TEXT,
			.on_change = obj_check_cb, .userdata = obj));
		break;
	case OBJ_SWITCH:
		widget = forma_switch_create(g_window, forma_switch_config(
			.checked = forma_bool(true), .size.width = obj->width, .size.height = obj->height,
			.background = kind_color(obj->kind, 255), .thumb_color = C_TEXT,
			.on_change = obj_check_cb, .userdata = obj));
		break;
	case OBJ_SLIDER:
		widget = forma_slider_create(g_window, forma_slider_config(
			.min = forma_float(0.0f), .max = forma_float(100.0f), .value = forma_float(50.0f),
			.size.width = obj->width, .size.height = obj->height,
			.background = kind_color(obj->kind, 255), .fill_color = C_ACCENT,
			.thumb_color = C_HANDLE, .on_change = obj_slider_cb, .userdata = obj));
		break;
	case OBJ_PROGRESS:
		widget = forma_progress_create(g_window, forma_progress_config(
			.value = forma_float(60.0f), .size.width = obj->width, .size.height = obj->height,
			.background = kind_color(obj->kind, 255), .fill_color = C_ACCENT));
		break;
	case OBJ_SPINNER:
		widget = forma_spinner_create(g_window, forma_spinner_config(
			.values = forma_spinner_values(SPIN_ITEMS, 3), .selected = forma_spinner_selection(0),
			.size.width = obj->width, .size.height = obj->height,
			.background = kind_color(obj->kind, 255), .text_color = C_TEXT,
			.on_select = obj_spin_cb, .userdata = obj));
		break;
	default:
		break;
	}
	return widget;
}

static void hook_obj(Obj *obj) {
	if (!obj->widget) return;
	forma_widget_on(obj->widget, FORMA_EVENT_MOUSE_DOWN, obj_down_cb, obj);
	forma_widget_on(obj->widget, FORMA_EVENT_MOUSE_UP, obj_up_cb, obj);
	forma_widget_on(obj->widget, FORMA_EVENT_MOUSE_MOVE, obj_move_cb, obj);
	forma_widget_on(obj->widget, FORMA_EVENT_MOUSE_DOUBLE_CLICK, obj_dclick_cb, obj);
	forma_widget_on(obj->widget, FORMA_EVENT_MOUSE_WHEEL, obj_wheel_cb, obj);
	forma_widget_on(obj->widget, FORMA_EVENT_DRAG_START, obj_drag_start_cb, obj);
	forma_widget_on(obj->widget, FORMA_EVENT_DRAG_MOVE, obj_drag_move_cb, obj);
	forma_widget_on(obj->widget, FORMA_EVENT_DRAG_END, obj_drag_end_cb, obj);
}

/* Хинт поперечной оси: применяется по оси, определяемой direction
 * родительского Box (другая ось сбрасывается в unset — Box её не
 * использует). */
static void obj_apply_cross_hint(Obj *o) {
	if (!o->widget || !o->parent) return;
	FormaPos none = {0};
	if (!o->cross_pos.set) {
		forma_widget_set_position(o->widget, none, none);
		return;
	}
	if (o->parent->dir == FORMA_DIRECTION_VERTICAL) forma_widget_set_position(o->widget, o->cross_pos, none);
	else forma_widget_set_position(o->widget, none, o->cross_pos);
}

static void obj_sync_widget_layout(Obj *o) {
	if (!o->widget) return;
	forma_widget_set_dimensions(o->widget, (FormaDimensions){.width = o->width, .height = o->height});
}

static void obj_sync_widget_pos(Obj *o) {
	if (!o->widget || o->parent) return;
	forma_widget_set_position(o->widget, forma_pos_px(o->x), forma_pos_px(o->y));
}

/* Модель объекта без виджета: виджет создаст apply_ops между кадрами. */
static Obj *create_object_deferred(ObjKind kind, Obj *parent, float x, float y) {
	Obj *obj = alloc_obj(kind);
	if (!obj) return NULL;
	obj->parent = parent;
	obj->x = x;
	obj->y = y;
	Op op = {.kind = OP_SPAWN, .obj = obj};
	op_push(op);
	return obj;
}

/* Пересоздание поддерева (re-parent невозможен публично): pre-order по
 * id гарантирует, что родитель создан до детей. */
static void spawn_subtree_ops(Obj *o) {
	Op op = {.kind = OP_SPAWN, .obj = o};
	op_push(op);
	Obj *kids[MAX_OBJS];
	int n = obj_child_list(o, kids);
	for (int i = 0; i < n; i++) spawn_subtree_ops(kids[i]);
}

static void clear_widget_refs(Obj *o) {
	Obj *kids[MAX_OBJS];
	int n = obj_child_list(o, kids);
	for (int i = 0; i < n; i++) clear_widget_refs(kids[i]);
	o->widget = NULL;
}

/* ---------- Обработчики объектов ---------- */

static void obj_down_cb(FormaEvent *event, void *userdata) {
	Obj *obj = userdata;
	status_cursor(event->as.mouse_button.x, event->as.mouse_button.y);
	set_lbl(g_lbl_capture, "captured: obj_%u (btn %d)", obj->id, event->as.mouse_button.button);
	if (event->as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) return;
	if (!sel_contains(obj)) {
		g_sel_count = 0;
		g_sel[g_sel_count++] = obj;
		update_inspector();
		status_count();
	}
}

static void obj_up_cb(FormaEvent *event, void *userdata) {
	Obj *obj = userdata;
	(void)event;
	set_lbl(g_lbl_capture, "released obj_%u", obj->id);
}

static void obj_move_cb(FormaEvent *event, void *userdata) {
	(void)userdata;
	status_cursor(event->as.mouse_move.x, event->as.mouse_move.y);
}

static void obj_dclick_cb(FormaEvent *event, void *userdata) {
	Obj *obj = userdata;
	set_lbl(g_lbl_drag, "double-click obj_%u (clicks %u)", obj->id, event->as.mouse_button.clicks);
}

static void obj_wheel_cb(FormaEvent *event, void *userdata) {
	Obj *obj = userdata;
	set_lbl(g_lbl_drag, "wheel over obj_%u: dy=%.0f%s", obj->id, event->as.wheel.y,
		event->as.wheel.flipped ? " flipped" : "");
}

static void obj_click_cb(FormaWidget *widget, void *userdata) {
	Obj *obj = userdata;
	(void)widget;
	set_lbl(g_lbl_drag, "on_click obj_%u", obj->id);
}

static void obj_check_cb(FormaWidget *widget, bool checked, void *userdata) {
	Obj *obj = userdata;
	(void)widget;
	set_lbl(g_lbl_drag, "on_change obj_%u: %s", obj->id, checked ? "on" : "off");
}

static void obj_slider_cb(FormaWidget *widget, float value, void *userdata) {
	Obj *obj = userdata;
	(void)widget;
	set_lbl(g_lbl_drag, "on_change obj_%u: %.1f", obj->id, value);
}

static void obj_spin_cb(FormaWidget *widget, size_t index, const char *value, void *userdata) {
	Obj *obj = userdata;
	(void)widget;
	(void)index;
	set_lbl(g_lbl_drag, "on_select obj_%u: %s", obj->id, value ? value : "?");
}

/* ---------- Перенос объектов ---------- */

typedef struct {
	bool active;
	int count;
	Obj *group[MAX_SEL];
	float start_x[MAX_SEL], start_y[MAX_SEL];
} MoveState;

static MoveState g_mov;

/* Свободное перемещение допустимо только для объектов canvas; дети Box
 * раскладываются движком (main-axis порядок публично не переупорядочить). */
static void obj_drag_start_cb(FormaEvent *event, void *userdata) {
	Obj *obj = userdata;
	if (event->as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) {
		set_lbl(g_lbl_drag, "drag btn %d ignored (obj_%u)", event->as.drag.button, obj->id);
		return;
	}
	if (obj->parent) {
		extract_drag_start(event, obj);
		return;
	}
	if (!sel_contains(obj)) {
		g_sel_count = 0;
		g_sel[g_sel_count++] = obj;
		update_inspector();
	}
	g_mov.active = true;
	g_mov.count = 0;
	for (int i = 0; i < g_sel_count; i++) {
		if (!g_sel[i]->used || g_sel[i]->parent) continue;
		g_mov.group[g_mov.count] = g_sel[i];
		g_mov.start_x[g_mov.count] = g_sel[i]->x;
		g_mov.start_y[g_mov.count] = g_sel[i]->y;
		g_mov.count++;
	}
	set_lbl(g_lbl_drag, "move start: %d object(s)", g_mov.count);
}

static void obj_drag_move_cb(FormaEvent *event, void *userdata) {
	Obj *obj = userdata;
	if (event->as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) return;
	if (obj->parent) {
		extract_drag_move(event, obj);
		return;
	}
	if (!g_mov.active) return;
	float dx = event->as.drag.dx, dy = event->as.drag.dy;
	for (int i = 0; i < g_mov.count; i++) {
		Obj *o = g_mov.group[i];
		if (!o->used || o->parent) continue;
		FormaRect r;
		float w = KIND_W[o->kind], h = KIND_H[o->kind];
		if (obj_rect(o, &r)) {
			w = r.width;
			h = r.height;
		}
		float nx = clamp_span(g_mov.start_x[i] + dx, w, g_canvas_rect.width);
		float ny = clamp_span(g_mov.start_y[i] + dy, h, g_canvas_rect.height);
		o->x = nx;
		o->y = ny;
		obj_sync_widget_pos(o);
	}
	update_inspector_live();
	if (g_mov.count == 1) set_lbl(g_lbl_drag, "move obj_%u dx=%.0f dy=%.0f", obj->id, dx, dy);
	else set_lbl(g_lbl_drag, "move %d objects dx=%.0f dy=%.0f", g_mov.count, dx, dy);
}

static void obj_drag_end_cb(FormaEvent *event, void *userdata) {
	Obj *obj = userdata;
	if (event->as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) return;
	if (obj->parent) {
		extract_drag_end(event, obj);
		return;
	}
	g_mov.active = false;
	float dcx = event->as.drag.x - g_canvas_rect.x;
	float dcy = event->as.drag.y - g_canvas_rect.y;
	Obj *target = NULL;
	if (g_mov.count == 1 && point_in(dcx, dcy, 0.0f, 0.0f, g_canvas_rect.width, g_canvas_rect.height))
		target = container_at(dcx, dcy, obj);
	if (target) {
		/* Обратный ввод: re-parent публично недоступен, поэтому тот же
		 * механизм, что у выноса, — delete + пересоздание через OP_SPAWN. */
		bool del_ok = forma_widget_delete(obj->widget);
		clear_widget_refs(obj);
		obj->parent = target;
		spawn_subtree_ops(obj);
		if (del_ok) set_lbl(g_lbl_drag, "dropped obj_%u into box (append-only)", obj->id);
		else set_lbl(g_lbl_drag, "obj_%u: old widget delete failed (hidden leftover)", obj->id);
		return;
	}
	if (g_mov.count == 1) set_lbl(g_lbl_drag, "move done obj_%u", obj->id);
	else if (g_mov.count > 1) set_lbl(g_lbl_drag, "move done: %d objects", g_mov.count);
}

/* ---------- Вынос объекта из Box (drag ребёнка) ----------
 *
 * Порядок children Box публично не переупорядочивается, поэтому drag
 * ребёнка — это вынос: ghost следует за курсором, оригинал остаётся
 * видимым на месте (скрытие инвалидирует владельца захвата и обрывает
 * DRAG_*), drop в canvas/Box пересоздаёт объект (для Box — всё поддерево)
 * через delete + OP_SPAWN; отмена просто оставляет оригинал. ---------- */

typedef struct {
	bool active;
	bool extract;
	Obj *source; /* extract: выносимый объект */
	ObjKind kind;
	FormaWidget *ghost;
	FormaWidget *ghost_label;
	FormaWidget *indicator; /* полоса позиции вставки (append) */
	float gw, gh;
} CarryState;

static CarryState g_carry;

static void ghost_cleanup(void) {
	destroy_visual(g_carry.ghost_label);
	destroy_visual(g_carry.ghost);
	destroy_visual(g_carry.indicator);
	g_carry.ghost = NULL;
	g_carry.ghost_label = NULL;
	g_carry.indicator = NULL;
	g_carry.active = false;
	g_carry.extract = false;
	g_carry.source = NULL;
}

static void carry_visuals_start(void) {
	g_carry.ghost = forma_float_create(g_window, forma_float_config(
		.size.width = forma_size_fixed(g_carry.gw), .size.height = forma_size_fixed(g_carry.gh),
		.background = C_GHOST, .rounding = forma_rounding(4.0f)));
	g_carry.ghost_label = forma_label_create(g_window, forma_label_config(
		.text = forma_string(KIND_TITLE[g_carry.kind]), .text_color = C_TEXT,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_set_position(g_carry.ghost_label, forma_pos_px(8.0f), forma_pos_px(0.0f));
	forma_widget_set_dimensions(g_carry.ghost_label, (FormaDimensions){.width = forma_size_fill(), .height = forma_size_fixed(g_carry.gh)});
	g_carry.indicator = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fixed(IND_T), .size.height = forma_size_fixed(IND_T),
		.background = C_INSERT));
	queue_add_visual(g_carry.ghost_label, g_carry.ghost);
	queue_add_visual(g_carry.ghost, g_canvas);
	queue_add_visual(g_carry.indicator, g_canvas);
}

static void carry_ghost_move(float cx, float cy) {
	if (!g_carry.ghost) return;
	float gx = clamp_span(cx - g_carry.gw / 2.0f, g_carry.gw, g_canvas_rect.width);
	float gy = clamp_span(cy - g_carry.gh / 2.0f, g_carry.gh, g_canvas_rect.height);
	forma_widget_set_position(g_carry.ghost, forma_pos_px(gx), forma_pos_px(gy));
}

static void carry_indicator_update(float cx, float cy, const Obj *exclude) {
	if (!g_carry.indicator) return;
	Obj *target = container_at(cx, cy, exclude);
	if (!target) {
		forma_widget_detach(g_carry.indicator);
		return;
	}
	float gx, gy, gw, gh;
	box_append_gap(target, &gx, &gy, &gw, &gh);
	forma_widget_attach(g_carry.indicator);
	forma_widget_set_position(g_carry.indicator, forma_pos_px(gx), forma_pos_px(gy));
	forma_widget_set_dimensions(g_carry.indicator, (FormaDimensions){.width = forma_size_fixed(gw), .height = forma_size_fixed(gh)});
}

static void extract_drag_start(const FormaEvent *event, Obj *obj) {
	ghost_cleanup();
	if (!sel_contains(obj)) {
		g_sel_count = 0;
		g_sel[g_sel_count++] = obj;
		update_inspector();
	}
	g_carry.active = true;
	g_carry.extract = true;
	g_carry.source = obj;
	g_carry.kind = obj->kind;
	FormaRect src_rect;
	if (obj_rect(obj, &src_rect)) {
		g_carry.gw = src_rect.width;
		g_carry.gh = src_rect.height;
	} else {
		g_carry.gw = KIND_W[obj->kind];
		g_carry.gh = KIND_H[obj->kind];
	}
	carry_visuals_start();
	/* Оригинал НЕ скрывается: forma_widget_detach инвалидирует владельца
	 * захвата, и event core молча обрывает поставку DRAG_MOVE/DRAG_END
	 * (forma_event.c: forma_event_drag_step). Ghost двигается вместе с
	 * курсором, оригинал остаётся на месте до завершения жеста. */
	float cx = event->as.drag.x - g_canvas_rect.x;
	float cy = event->as.drag.y - g_canvas_rect.y;
	carry_ghost_move(cx, cy);
	carry_indicator_update(cx, cy, g_carry.source);
	set_lbl(g_lbl_drag, "extract obj_%u from box", obj->id);
}

static void extract_drag_move(const FormaEvent *event, const Obj *obj) {
	(void)obj;
	if (!g_carry.active || !g_carry.extract) return;
	float cx = event->as.drag.x - g_canvas_rect.x;
	float cy = event->as.drag.y - g_canvas_rect.y;
	carry_ghost_move(cx, cy);
	carry_indicator_update(cx, cy, g_carry.source);
}

static void extract_drag_end(const FormaEvent *event, Obj *obj) {
	if (!g_carry.active || !g_carry.extract) return;
	float dcx = event->as.drag.x - g_canvas_rect.x;
	float dcy = event->as.drag.y - g_canvas_rect.y;
	ghost_cleanup();
	if (!point_in(dcx, dcy, 0.0f, 0.0f, g_canvas_rect.width, g_canvas_rect.height)) {
		/* Отмена: оригинал остаётся в Box (detach при старте не делался). */
		set_lbl(g_lbl_drag, "extract cancelled (obj_%u kept in box)", obj->id);
		return;
	}
	Obj *target = container_at(dcx, dcy, obj);
	FormaRect drop_rect;
	float dw = KIND_W[obj->kind], dh = KIND_H[obj->kind];
	if (obj_rect(obj, &drop_rect)) {
		dw = drop_rect.width;
		dh = drop_rect.height;
	}
	bool del_ok = forma_widget_delete(obj->widget);
	clear_widget_refs(obj);
	obj->parent = target;
	if (!target) {
		obj->x = clamp_span(dcx - dw / 2.0f, dw, g_canvas_rect.width);
		obj->y = clamp_span(dcy - dh / 2.0f, dh, g_canvas_rect.height);
	}
	spawn_subtree_ops(obj);
	if (del_ok) set_lbl(g_lbl_drag, "dropped obj_%u into %s (recreated)", obj->id,
		target ? "box (append-only)" : "canvas");
	else set_lbl(g_lbl_drag, "obj_%u: old widget delete failed (hidden leftover in box)", obj->id);
}

/* ---------- Canvas: выделение кликом и рамкой ---------- */

typedef struct {
	bool active;
	float cx, cy; /* старт в canvas-local */
	FormaWidget *band;
	float bx, by, bw, bh;
} BandState;

static BandState g_band;

static void cleanup_stale_band(void) {
	if (!g_band.band) return;
	destroy_visual(g_band.band);
	g_band.band = NULL;
	g_band.active = false;
}

static void canvas_down_cb(FormaEvent *event, void *userdata) {
	(void)userdata;
	status_cursor(event->as.mouse_button.x, event->as.mouse_button.y);
	set_lbl(g_lbl_capture, "captured: canvas (btn %d)", event->as.mouse_button.button);
	if (event->as.mouse_button.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) return;
	if (g_sel_count) {
		g_sel_count = 0;
		update_inspector();
		status_count();
	}
}

static void canvas_move_cb(FormaEvent *event, void *userdata) {
	(void)userdata;
	status_cursor(event->as.mouse_move.x, event->as.mouse_move.y);
}

static void canvas_wheel_cb(FormaEvent *event, void *userdata) {
	(void)userdata;
	set_lbl(g_lbl_drag, "wheel over canvas: dy=%.0f%s", event->as.wheel.y,
		event->as.wheel.flipped ? " flipped" : "");
}

static void canvas_drag_start(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (event->as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) return;
	cleanup_stale_band();
	g_band.active = true;
	g_band.cx = event->as.drag.start_x - g_canvas_rect.x;
	g_band.cy = event->as.drag.start_y - g_canvas_rect.y;
	g_band.bx = g_band.cx;
	g_band.by = g_band.cy;
	g_band.bw = 1.0f;
	g_band.bh = 1.0f;
	g_band.band = forma_box_create(g_window, forma_box_config(
		.size.width = forma_size_fixed(1.0f), .size.height = forma_size_fixed(1.0f),
		.background = C_BAND, .rounding = forma_rounding(2.0f)));
	queue_add_visual(g_band.band, g_canvas);
}

static void canvas_drag_move(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (!g_band.active || event->as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT || !g_band.band) return;
	float cx = event->as.drag.x - g_canvas_rect.x;
	float cy = event->as.drag.y - g_canvas_rect.y;
	float x0 = g_band.cx < cx ? g_band.cx : cx;
	float y0 = g_band.cy < cy ? g_band.cy : cy;
	float x1 = g_band.cx < cx ? cx : g_band.cx;
	float y1 = g_band.cy < cy ? cy : g_band.cy;
	g_band.bx = x0;
	g_band.by = y0;
	g_band.bw = x1 - x0;
	g_band.bh = y1 - y0;
	forma_widget_set_position(g_band.band, forma_pos_px(g_band.bx), forma_pos_px(g_band.by));
	forma_widget_set_dimensions(g_band.band, (FormaDimensions){.width = forma_size_fixed(g_band.bw), .height = forma_size_fixed(g_band.bh)});
}

static void canvas_drag_end(FormaEvent *event, void *userdata) {
	(void)event;
	(void)userdata;
	if (!g_band.active) return;
	g_band.active = false;
	if (g_band.band) {
		destroy_visual(g_band.band);
		g_band.band = NULL;
	}
	g_sel_count = 0;
	for (int i = MAX_OBJS - 1; i >= 0 && g_sel_count < MAX_SEL; i--) {
		Obj *o = &g_objs[i];
		if (!o->used) continue;
		bool covered = false;
		for (int s = 0; s < g_sel_count; s++)
			if (obj_is_descendant(o, g_sel[s])) covered = true;
		if (covered) continue;
		FormaRect r;
		if (!obj_rect(o, &r)) continue;
		if (r.x < g_band.bx + g_band.bw && r.y < g_band.by + g_band.bh &&
			r.x + r.width > g_band.bx && r.y + r.height > g_band.by)
			g_sel[g_sel_count++] = o;
	}
	update_inspector();
	status_count();
	set_lbl(g_lbl_drag, "band select: %d object(s)", g_sel_count);
}

/* ---------- Палитра: drag компонента на canvas/в Box ---------- */

static void pal_down_cb(FormaEvent *event, void *userdata) {
	set_lbl(g_lbl_capture, "captured: palette/%s (btn %d)",
		KIND_TITLE[(int)(intptr_t)userdata], event->as.mouse_button.button);
}

static void pal_move_cb(FormaEvent *event, void *userdata) {
	(void)userdata;
	status_cursor(event->as.mouse_move.x, event->as.mouse_move.y);
}

static void pal_drag_start(FormaEvent *event, void *userdata) {
	if (event->as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) return;
	ghost_cleanup();
	g_carry.active = true;
	g_carry.extract = false;
	g_carry.source = NULL;
	g_carry.kind = (ObjKind)(intptr_t)userdata;
	g_carry.gw = KIND_W[g_carry.kind];
	g_carry.gh = KIND_H[g_carry.kind];
	carry_visuals_start();
	set_lbl(g_lbl_drag, "palette drag: %s", KIND_TITLE[g_carry.kind]);
}

static void pal_drag_move(FormaEvent *event, void *userdata) {
	(void)userdata;
	if (!g_carry.active || g_carry.extract || event->as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) return;
	float cx = event->as.drag.x - g_canvas_rect.x;
	float cy = event->as.drag.y - g_canvas_rect.y;
	carry_ghost_move(cx, cy);
	carry_indicator_update(cx, cy, NULL);
	set_lbl(g_lbl_drag, "palette %s at %.0f,%.0f", KIND_TITLE[g_carry.kind], cx, cy);
}

static void pal_drag_end(FormaEvent *event, void *userdata) {
	ObjKind kind = (ObjKind)(intptr_t)userdata;
	if (!g_carry.active || g_carry.extract || event->as.drag.button != FORMA_EVENT_MOUSE_BUTTON_LEFT) return;
	float dcx = event->as.drag.x - g_canvas_rect.x;
	float dcy = event->as.drag.y - g_canvas_rect.y;
	ghost_cleanup();
	if (!point_in(dcx, dcy, 0.0f, 0.0f, g_canvas_rect.width, g_canvas_rect.height)) {
		set_lbl(g_lbl_drag, "drop cancelled (outside canvas)");
		return;
	}
	Obj *parent = container_at(dcx, dcy, NULL);
	Obj *obj;
	if (parent) {
		int idx = box_insert_index(parent, parent->dir == FORMA_DIRECTION_VERTICAL ? dcy : dcx);
		obj = create_object_deferred(kind, parent, 0.0f, 0.0f);
		if (obj) set_lbl(g_lbl_drag, "appended %s into box (index %d, append-only)",
			KIND_TITLE[kind], idx);
	} else {
		float px = clamp_span(dcx - KIND_W[kind] / 2.0f, KIND_W[kind], g_canvas_rect.width);
		float py = clamp_span(dcy - KIND_H[kind] / 2.0f, KIND_H[kind], g_canvas_rect.height);
		obj = create_object_deferred(kind, NULL, px, py);
		if (obj) set_lbl(g_lbl_drag, "dropped %s into canvas", KIND_TITLE[kind]);
	}
	if (obj) status_count();
}

static void pal_click_cb(FormaWidget *widget, void *userdata) {
	(void)widget;
	set_lbl(g_lbl_drag, "%s: drag me to the canvas", KIND_TITLE[(int)(intptr_t)userdata]);
}

/* ---------- Inspector ---------- */

static float input_float(FormaWidget *input, float fallback) {
	FormaInputConfig cfg;
	if (!forma_input_get(input, &cfg) || !cfg.text.value) return fallback;
	char *end = NULL;
	float v = strtof(cfg.text.value, &end);
	if (end == cfg.text.value) return fallback;
	return v;
}

static void paint_mode_btn(FormaWidget *btn, bool active) {
	if (btn) forma_widget_set_background(btn, active ? C_ACCENT : C_BTN_OFF);
}

static void set_section_visible(FormaWidget *section, bool visible) {
	if (!section) return;
	if (visible) {
		if (forma_widget_is_detached(section)) forma_widget_attach(section);
	} else {
		if (!forma_widget_is_detached(section)) forma_widget_detach(section);
	}
}

/* Фактический размер выделенного объекта по оси (get_bounds), с fallback
 * на preview-оценку пока layout ещё не выполнен. */
static float obj_actual_size(const Obj *o, int axis) {
	FormaRect r;
	if (obj_rect(o, &r)) return axis == 0 ? r.width : r.height;
	return axis == 0 ? KIND_W[o->kind] : KIND_H[o->kind];
}

/* Смена size hint объекта: применяется движком в следующем кадре. */
static void insp_apply_size(Obj *o) {
	obj_sync_widget_layout(o);
	update_inspector();
	update_inspector_live();
}

static void insp_mode_click(FormaWidget *widget, void *userdata) {
	(void)widget;
	Obj *o = sel_primary();
	if (!o || !o->used) return;
	int code = (int)(intptr_t)userdata;
	int axis = code >> 2;
	int mode = code & 3;
	FormaSize *size = axis == 0 ? &o->width : &o->height;
	float fixed_value = obj_actual_size(o, axis);
	float min_value = axis == 0 ? MIN_OBJ_W : MIN_OBJ_H;
	if (mode == 0) *size = forma_size_auto();
	else if (mode == 1) *size = forma_size_fill();
	else *size = forma_size_fixed(fixed_value >= min_value ? fixed_value : min_value);
	insp_apply_size(o);
	set_lbl(g_lbl_drag, "inspector: obj_%u %c -> %s", o->id, axis == 0 ? 'w' : 'h',
		mode == 0 ? "AUTO" : mode == 1 ? "FILL" : "FIXED");
}

static void insp_fixed_submit(FormaWidget *widget, void *userdata) {
	(void)widget;
	Obj *o = sel_primary();
	if (!o || !o->used) return;
	int axis = (int)(intptr_t)userdata;
	float v = input_float(axis == 0 ? g_in_wfixed : g_in_hfixed, obj_actual_size(o, axis));
	if (v < (axis == 0 ? MIN_OBJ_W : MIN_OBJ_H)) v = axis == 0 ? MIN_OBJ_W : MIN_OBJ_H;
	if (axis == 0) o->width = forma_size_fixed(v);
	else o->height = forma_size_fixed(v);
	insp_apply_size(o);
	set_lbl(g_lbl_drag, "inspector: obj_%u %c fixed %.0f", o->id, axis == 0 ? 'w' : 'h', v);
}

static void insp_cross_submit(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	Obj *o = sel_primary();
	if (!o || !o->used || !o->parent) return;
	o->cross_pos = forma_pos_px(input_float(g_in_cross, 0.0f));
	obj_apply_cross_hint(o);
	update_inspector_live();
	set_lbl(g_lbl_drag, "inspector: obj_%u cross = px %.0f", o->id, o->cross_pos.value);
}

static void insp_cross_center(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	Obj *o = sel_primary();
	if (!o || !o->used || !o->parent) return;
	o->cross_pos = forma_pos_center(0.5f);
	obj_apply_cross_hint(o);
	update_inspector_live();
	set_lbl(g_lbl_drag, "inspector: obj_%u cross = center", o->id);
}

static void insp_dir_click(FormaWidget *widget, void *userdata) {
	(void)widget;
	Obj *o = sel_primary();
	if (!o || !o->used || o->kind != OBJ_BOX) return;
	o->dir = (int)(intptr_t)userdata == 0 ? FORMA_DIRECTION_VERTICAL : FORMA_DIRECTION_HORIZONTAL;
	if (!forma_box_set(o->widget, forma_box_config(.direction = o->dir))) {
		set_lbl(g_lbl_drag, "inspector: direction change failed");
		return;
	}
	/* Хинты поперечной оси детей привязаны к direction родителя. */
	Obj *kids[MAX_OBJS];
	int n = obj_child_list(o, kids);
	for (int i = 0; i < n; i++) obj_apply_cross_hint(kids[i]);
	update_inspector();
	update_inspector_live();
	set_lbl(g_lbl_drag, "inspector: box direction -> %s", o->dir == FORMA_DIRECTION_VERTICAL ? "VERTICAL" : "HORIZONTAL");
}

static void insp_pad_submit(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	Obj *o = sel_primary();
	if (!o || !o->used || o->kind != OBJ_BOX) return;
	float v = input_float(g_in_pad, o->padding);
	if (v < 0.0f) v = 0.0f;
	o->padding = v;
	forma_box_set(o->widget, forma_box_config(.padding = forma_padding(v)));
	update_inspector_live();
	set_lbl(g_lbl_drag, "inspector: box padding = %.0f", v);
}

static void insp_spc_submit(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	Obj *o = sel_primary();
	if (!o || !o->used || o->kind != OBJ_BOX) return;
	float v = input_float(g_in_spc, o->spacing);
	if (v < 0.0f) v = 0.0f;
	o->spacing = v;
	forma_box_set(o->widget, forma_box_config(.spacing = forma_spacing(v)));
	update_inspector_live();
	set_lbl(g_lbl_drag, "inspector: box spacing = %.0f", v);
}

static void insp_scroll_change(FormaWidget *widget, bool checked, void *userdata) {
	(void)widget;
	(void)userdata;
	Obj *o = sel_primary();
	if (!o || !o->used || o->kind != OBJ_BOX) return;
	o->scrollable = checked;
	forma_box_set(o->widget, forma_box_config(.scrollable = forma_bool(checked)));
	set_lbl(g_lbl_drag, "inspector: box scrollable = %s", checked ? "on" : "off");
}

static void insp_pos_submit(FormaWidget *widget, void *userdata) {
	(void)widget;
	Obj *o = sel_primary();
	if (!o || !o->used || o->parent) return;
	int axis = (int)(intptr_t)userdata;
	float v;
	FormaRect r;
	float w = KIND_W[o->kind], h = KIND_H[o->kind];
	if (obj_rect(o, &r)) {
		w = r.width;
		h = r.height;
	}
	if (axis == 0) {
		v = input_float(g_in_x, o->x);
		o->x = clamp_span(v, w, g_canvas_rect.width);
	} else {
		v = input_float(g_in_y, o->y);
		o->y = clamp_span(v, h, g_canvas_rect.height);
	}
	obj_sync_widget_pos(o);
	update_inspector_live();
	set_lbl(g_lbl_drag, "inspector: obj_%u %c = %.0f", o->id, axis == 0 ? 'x' : 'y', v);
}

static void insp_wh_submit(FormaWidget *widget, void *userdata) {
	(void)widget;
	Obj *o = sel_primary();
	if (!o || !o->used || o->parent || o->kind == OBJ_BOX) return;
	int axis = (int)(intptr_t)userdata;
	float v = input_float(axis == 0 ? g_in_w : g_in_h, obj_actual_size(o, axis));
	if (axis == 0) {
		if (v < MIN_OBJ_W) v = MIN_OBJ_W;
		o->width = forma_size_fixed(v);
	} else {
		if (v < MIN_OBJ_H) v = MIN_OBJ_H;
		o->height = forma_size_fixed(v);
	}
	obj_sync_widget_layout(o);
	update_inspector_live();
	set_lbl(g_lbl_drag, "inspector: obj_%u %c = %.0f", o->id, axis == 0 ? 'w' : 'h', v);
}

/* Рекурсивная пометка поддерева удалённой (виджеты subtree умирают
 * вместе с Box через forma_widget_delete). */
static void obj_mark_deleted(Obj *o) {
	Obj *kids[MAX_OBJS];
	int n = obj_child_list(o, kids);
	for (int i = 0; i < n; i++) obj_mark_deleted(kids[i]);
	o->widget = NULL;
	o->used = false;
}

static void delete_selected(void) {
	if (!g_sel_count) return;
	g_mov.active = false;
	for (int i = 0; i < g_sel_count; i++) {
		Obj *o = g_sel[i];
		if (!o->used) continue;
		if (o->kind == OBJ_BOX) {
			Obj *kids[MAX_OBJS];
			int n = obj_child_list(o, kids);
			for (int k = 0; k < n; k++) obj_mark_deleted(kids[k]);
		}
		if (o->widget) forma_widget_delete(o->widget);
		o->widget = NULL;
		o->used = false;
	}
	g_sel_count = 0;
	update_inspector();
	status_count();
	set_lbl(g_lbl_drag, "deleted selected object(s)");
}

static void insp_delete_click(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	delete_selected();
}

static void insp_deselect_click(FormaWidget *widget, void *userdata) {
	(void)widget;
	(void)userdata;
	if (g_sel_count) {
		g_sel_count = 0;
		update_inspector();
		status_count();
	}
}

static void update_inspector_live(void) {
	Obj *o = sel_primary();
	if (!o || !o->used) return;
	FormaRect r;
	if (!obj_rect(o, &r)) {
		set_lbl(g_in_live, "no layout yet");
		return;
	}
	/* x/y — фактические (canvas-local), не модельные входы: после render
	 * они совпадают, до render читатель видит истину последнего кадра. */
	set_lbl(g_in_live, "x=%.0f y=%.0f w=%.0f h=%.0f", r.x, r.y, r.width, r.height);
}

static void update_inspector(void) {
	Obj *o = sel_primary();
	bool has_box = o && o->used && o->kind == OBJ_BOX;
	bool has_child = o && o->used && o->parent != NULL;
	bool has_free = o && o->used && !o->parent;

	set_section_visible(g_sec_box, has_box);
	set_section_visible(g_sec_child, has_child);
	set_section_visible(g_sec_xy, has_free);
	set_section_visible(g_sec_wh, has_free && !has_box);

	if (!o || !o->used) {
		set_lbl(g_in_type, "-");
		set_lbl(g_in_name, "-");
		set_lbl(g_in_parent, "-");
		set_lbl(g_in_selinfo, "0");
		set_lbl(g_in_children, "-");
		set_lbl(g_in_live, "-");
		return;
	}

	set_lbl(g_in_type, "%s", KIND_TITLE[o->kind]);
	set_lbl(g_in_name, "obj_%u", o->id);
	if (o->parent) set_lbl(g_in_parent, "obj_%u", o->parent->id);
	else set_lbl(g_in_parent, "canvas");
	set_lbl(g_in_selinfo, "%d", g_sel_count);

	if (has_box) {
		Obj *kids[MAX_OBJS];
		int n = obj_child_list(o, kids);
		set_lbl(g_in_children, "%d", n);
		paint_mode_btn(g_in_dir[0], o->dir == FORMA_DIRECTION_VERTICAL);
		paint_mode_btn(g_in_dir[1], o->dir == FORMA_DIRECTION_HORIZONTAL);
		char buf[32];
		snprintf(buf, sizeof(buf), "%.0f", o->padding);
		forma_input_set(g_in_pad, forma_input_config(.text = forma_string(buf)));
		snprintf(buf, sizeof(buf), "%.0f", o->spacing);
		forma_input_set(g_in_spc, forma_input_config(.text = forma_string(buf)));
		forma_switch_set(g_in_scroll, forma_switch_config(.checked = forma_bool(o->scrollable)));
	}
	if (has_child) {
		const FormaSize sizes[2] = {o->width, o->height};
		for (int axis = 0; axis < 2; axis++) {
			for (int m = 0; m < 3; m++)
				paint_mode_btn(axis == 0 ? g_in_wmode[m] : g_in_hmode[m], sizes[axis].mode == (FormaSizeMode)m);
			char buf[32];
			if (sizes[axis].mode == FORMA_SIZE_FIXED) snprintf(buf, sizeof(buf), "%.0f", sizes[axis].value);
			else buf[0] = '\0';
			forma_input_set(axis == 0 ? g_in_wfixed : g_in_hfixed, forma_input_config(.text = forma_string(buf)));
		}
		char buf[32];
		if (o->cross_pos.set && o->cross_pos.mode == FORMA_POS_PX) snprintf(buf, sizeof(buf), "%.0f", o->cross_pos.value);
		else buf[0] = '\0';
		forma_input_set(g_in_cross, forma_input_config(.text = forma_string(buf)));
	}
	if (has_free) {
		char buf[32];
		snprintf(buf, sizeof(buf), "%.0f", o->x);
		forma_input_set(g_in_x, forma_input_config(.text = forma_string(buf)));
		snprintf(buf, sizeof(buf), "%.0f", o->y);
		forma_input_set(g_in_y, forma_input_config(.text = forma_string(buf)));
	}
	if (has_free && !has_box) {
		FormaRect r;
		float w = KIND_W[o->kind], h = KIND_H[o->kind];
		if (obj_rect(o, &r)) {
			w = r.width;
			h = r.height;
		}
		char buf[32];
		snprintf(buf, sizeof(buf), "%.0f", w);
		forma_input_set(g_in_w, forma_input_config(.text = forma_string(buf)));
		snprintf(buf, sizeof(buf), "%.0f", h);
		forma_input_set(g_in_h, forma_input_config(.text = forma_string(buf)));
	}
	update_inspector_live();
}

/* ---------- Применение очереди операций (между кадрами) ---------- */

static void apply_ops(void) {
	while (g_op_count > 0) {
		int n = g_op_count;
		g_op_count = 0;
		for (int i = 0; i < n; i++) {
			/* Локальная копия: обработка может пушить новые операции,
			 * затирая слоты с начала массива. */
			Op op = g_ops[i];
			if (op.kind == OP_ADD) {
				if (!op.child || !op.parent) continue;
				/* При отказе add виджет остаётся в limbo: владелец
				 * (g_carry/g_band) освободит его ровно один раз
				 * через destroy_visual, поэтому destroy здесь дал бы
				 * висячий указатель. */
				forma_widget_add(op.parent, op.child);
			} else if (op.kind == OP_SPAWN) {
				Obj *o = op.obj;
				if (!o || !o->used) continue;
				FormaWidget *parent_widget = o->parent ? o->parent->widget : g_canvas;
				if (!parent_widget) continue;
				o->widget = make_object_widget(o);
				if (!o->widget) continue;
				char name[32];
				snprintf(name, sizeof(name), "obj_%u", o->id);
				forma_widget_set_name(o->widget, name);
				if (!forma_widget_add(parent_widget, o->widget)) {
					forma_widget_destroy(o->widget);
					o->widget = NULL;
					o->used = false;
					continue;
				}
				if (o->parent) obj_apply_cross_hint(o);
				else forma_widget_set_position(o->widget, forma_pos_px(o->x), forma_pos_px(o->y));
				hook_obj(o);
				status_count();
			}
		}
	}
	/* Фактическая геометрия canvas (origin/размер) — снимок последнего
	 * завершённого кадра; до первого кадра остаются константы макета. */
	if (g_canvas) {
		FormaRect cr;
		if (forma_widget_get_bounds(g_canvas, &cr)) g_canvas_rect = cr;
	}
	update_inspector();
	update_inspector_live();
	status_count();
}

/* ---------- Построение UI ---------- */

static void hook_cursor(FormaWidget *w) {
	forma_widget_on(w, FORMA_EVENT_MOUSE_MOVE, pal_move_cb, NULL);
}

static FormaWidget *insp_row(const char *caption, float row_h) {
	FormaWidget *row = forma_box_create(g_window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(row_h),
		.spacing = forma_spacing(4.0f)));
	forma_widget_add(g_insp, row);
	FormaWidget *cap = forma_label_create(g_window, forma_label_config(
		.text = forma_string(caption), .size.width = forma_size_fixed(40.0f), .size.height = forma_size_fill(),
		.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_add(row, cap);
	hook_cursor(row);
	hook_cursor(cap);
	return row;
}

static FormaWidget *make_value_label(FormaWidget *row) {
	FormaWidget *value = forma_label_create(g_window, forma_label_config(
		.text = forma_string("-"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.text_color = C_TEXT, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
		.overflow = FORMA_TEXT_OVERFLOW_CLIP));
	forma_widget_add(row, value);
	hook_cursor(value);
	return value;
}

static FormaWidget *insp_mode_btn(FormaWidget *row, const char *txt, int code, FormaButtonClickFn cb) {
	FormaWidget *b = forma_button_create(g_window, forma_button_config(
		.text = forma_string(txt), .size.width = forma_size_fixed(26.0f), .size.height = forma_size_fill(),
		.background = C_BTN_OFF, .text_color = C_TEXT, .on_click = cb,
		.userdata = (void *)(intptr_t)code));
	forma_widget_add(row, b);
	hook_cursor(b);
	return b;
}

static FormaWidget *insp_input(FormaWidget *row, FormaInputSubmitFn cb, int code) {
	FormaWidget *inp = forma_input_create(g_window, forma_input_config(
		.text = forma_string(""), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.filter = FORMA_INPUT_FILTER_DECIMAL, .on_submit = cb, .userdata = (void *)(intptr_t)code));
	forma_widget_add(row, inp);
	hook_cursor(inp);
	return inp;
}

/* Секция Inspector: показывается/скрывается forma_widget_detach/attach
 * в зависимости от типа выделенного объекта. */
static FormaWidget *insp_section(void) {
	FormaWidget *section = forma_box_create(g_window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.spacing = forma_spacing(6.0f)));
	forma_widget_add(g_insp, section);
	forma_widget_detach(section);
	hook_cursor(section);
	return section;
}

static void build_ui(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = C_WINDOW));
	forma_window_set_root(window, root);
	hook_cursor(root);

	/* Левая панель — Components */
	FormaWidget *palette = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(PALETTE_W), .size.height = forma_size_fill(),
		.padding = forma_padding(10.0f), .spacing = forma_spacing(6.0f),
		.background = C_PANEL, .scrollable = forma_bool(true), .name = forma_string("palette")));
	forma_widget_add(root, palette);
	hook_cursor(palette);

	FormaWidget *pal_title = forma_label_create(window, forma_label_config(
		.text = forma_string("COMPONENTS"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(24.0f),
		.text_color = C_ACCENT, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_add(palette, pal_title);
	hook_cursor(pal_title);

	for (int k = 0; k < OBJ_KIND_COUNT; k++) {
		FormaWidget *item = forma_button_create(window, forma_button_config(
			.text = forma_string(KIND_TITLE[k]), .size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
			.background = kind_color((ObjKind)k, 255), .text_color = C_TEXT,
			.on_click = pal_click_cb, .userdata = (void *)(intptr_t)k));
		forma_widget_add(palette, item);
		hook_cursor(item);
		forma_widget_on(item, FORMA_EVENT_MOUSE_DOWN, pal_down_cb, (void *)(intptr_t)k);
		forma_widget_on(item, FORMA_EVENT_DRAG_START, pal_drag_start, (void *)(intptr_t)k);
		forma_widget_on(item, FORMA_EVENT_DRAG_MOVE, pal_drag_move, (void *)(intptr_t)k);
		forma_widget_on(item, FORMA_EVENT_DRAG_END, pal_drag_end, (void *)(intptr_t)k);
	}

	FormaWidget *pal_hint = forma_label_create(window, forma_label_config(
		.text = forma_string("drag to canvas/box"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
		.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_add(palette, pal_hint);
	hook_cursor(pal_hint);

	/* Правая колонка: work row + статус */
	FormaWidget *main_column = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	forma_widget_add(root, main_column);
	hook_cursor(main_column);

	FormaWidget *work_row = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	forma_widget_add(main_column, work_row);
	hook_cursor(work_row);

	/* Центральная область — Canvas (FloatLayout: свободные объекты и
	 * корневые Box'ы) */
	g_canvas = forma_float_create(window, forma_float_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = C_CANVAS, .name = forma_string("canvas")));
	forma_widget_add(work_row, g_canvas);
	hook_cursor(g_canvas);
	forma_widget_on(g_canvas, FORMA_EVENT_MOUSE_DOWN, canvas_down_cb, NULL);
	forma_widget_on(g_canvas, FORMA_EVENT_MOUSE_MOVE, canvas_move_cb, NULL);
	forma_widget_on(g_canvas, FORMA_EVENT_MOUSE_WHEEL, canvas_wheel_cb, NULL);
	forma_widget_on(g_canvas, FORMA_EVENT_DRAG_START, canvas_drag_start, NULL);
	forma_widget_on(g_canvas, FORMA_EVENT_DRAG_MOVE, canvas_drag_move, NULL);
	forma_widget_on(g_canvas, FORMA_EVENT_DRAG_END, canvas_drag_end, NULL);

	/* Правая панель — Inspector */
	g_insp = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fixed(INSP_W), .size.height = forma_size_fill(),
		.padding = forma_padding(10.0f), .spacing = forma_spacing(6.0f),
		.background = C_PANEL, .name = forma_string("inspector")));
	forma_widget_add(work_row, g_insp);
	hook_cursor(g_insp);

	FormaWidget *insp_title = forma_label_create(window, forma_label_config(
		.text = forma_string("INSPECTOR"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(24.0f),
		.text_color = C_ACCENT, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_add(g_insp, insp_title);
	hook_cursor(insp_title);

	FormaWidget *row_type = insp_row("type", 20.0f);
	g_in_type = make_value_label(row_type);
	FormaWidget *row_name = insp_row("name", 20.0f);
	g_in_name = make_value_label(row_name);
	FormaWidget *row_parent = insp_row("parent", 20.0f);
	g_in_parent = make_value_label(row_parent);
	FormaWidget *row_sel = insp_row("sel", 20.0f);
	g_in_selinfo = make_value_label(row_sel);
	FormaWidget *row_children = insp_row("children", 20.0f);
	g_in_children = make_value_label(row_children);

	/* Секция Box: direction / padding / spacing / scrollable */
	g_sec_box = insp_section();
	FormaWidget *row_dir = forma_box_create(g_window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(22.0f),
		.spacing = forma_spacing(4.0f)));
	forma_widget_add(g_sec_box, row_dir);
	hook_cursor(row_dir);
	{
		FormaWidget *cap = forma_label_create(g_window, forma_label_config(
			.text = forma_string("dir"), .size.width = forma_size_fixed(40.0f), .size.height = forma_size_fill(),
			.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_add(row_dir, cap);
		hook_cursor(cap);
		g_in_dir[0] = insp_mode_btn(row_dir, "V", 0, insp_dir_click);
		g_in_dir[1] = insp_mode_btn(row_dir, "H", 1, insp_dir_click);
	}

	/* Секция Child size: width/height mode + fixed + cross */
	g_sec_child = insp_section();

	/* Секции xy/wh */
	g_sec_xy = insp_section();
	g_sec_wh = insp_section();

	/* Прямые строки секций (без insp_row, чтобы попадать в секцию). */
	/* Box: pad + spc + scroll */
	{
		FormaWidget *row = forma_box_create(g_window, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(22.0f),
			.spacing = forma_spacing(4.0f)));
		forma_widget_add(g_sec_box, row);
		hook_cursor(row);
		FormaWidget *cap = forma_label_create(g_window, forma_label_config(
			.text = forma_string("pad"), .size.width = forma_size_fixed(40.0f), .size.height = forma_size_fill(),
			.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_add(row, cap);
		hook_cursor(cap);
		g_in_pad = insp_input(row, insp_pad_submit, 0);
	}
	{
		FormaWidget *row = forma_box_create(g_window, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(22.0f),
			.spacing = forma_spacing(4.0f)));
		forma_widget_add(g_sec_box, row);
		hook_cursor(row);
		FormaWidget *cap = forma_label_create(g_window, forma_label_config(
			.text = forma_string("spc"), .size.width = forma_size_fixed(40.0f), .size.height = forma_size_fill(),
			.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_add(row, cap);
		hook_cursor(cap);
		g_in_spc = insp_input(row, insp_spc_submit, 0);
	}
	{
		FormaWidget *row = forma_box_create(g_window, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(22.0f),
			.spacing = forma_spacing(4.0f)));
		forma_widget_add(g_sec_box, row);
		hook_cursor(row);
		FormaWidget *cap = forma_label_create(g_window, forma_label_config(
			.text = forma_string("scroll"), .size.width = forma_size_fixed(40.0f), .size.height = forma_size_fill(),
			.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_add(row, cap);
		hook_cursor(cap);
		g_in_scroll = forma_switch_create(g_window, forma_switch_config(
			.size.width = forma_size_fixed(36.0f), .size.height = forma_size_fixed(18.0f),
			.checked = forma_bool(false), .thumb_color = C_TEXT,
			.on_change = insp_scroll_change, .userdata = NULL));
		forma_widget_add(row, g_in_scroll);
		hook_cursor(g_in_scroll);
	}

	/* Child: w mode row, h mode row, cross row */
	for (int axis = 0; axis < 2; axis++) {
		FormaWidget *row = forma_box_create(g_window, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(22.0f),
			.spacing = forma_spacing(4.0f)));
		forma_widget_add(g_sec_child, row);
		hook_cursor(row);
		FormaWidget *cap = forma_label_create(g_window, forma_label_config(
			.text = forma_string(axis == 0 ? "w" : "h"), .size.width = forma_size_fixed(40.0f), .size.height = forma_size_fill(),
			.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_add(row, cap);
		hook_cursor(cap);
		for (int m = 0; m < 3; m++) {
			FormaWidget *b = insp_mode_btn(row, m == 0 ? "A" : m == 1 ? "F" : "X",
				(axis << 2) | m, insp_mode_click);
			if (axis == 0) g_in_wmode[m] = b;
			else g_in_hmode[m] = b;
		}
		if (axis == 0) g_in_wfixed = insp_input(row, insp_fixed_submit, 0);
		else g_in_hfixed = insp_input(row, insp_fixed_submit, 1);
	}
	{
		FormaWidget *row = forma_box_create(g_window, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(22.0f),
			.spacing = forma_spacing(4.0f)));
		forma_widget_add(g_sec_child, row);
		hook_cursor(row);
		FormaWidget *cap = forma_label_create(g_window, forma_label_config(
			.text = forma_string("cross"), .size.width = forma_size_fixed(40.0f), .size.height = forma_size_fill(),
			.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_add(row, cap);
		hook_cursor(cap);
		g_in_cross_c = insp_mode_btn(row, "C", 0, insp_cross_center);
		g_in_cross = insp_input(row, insp_cross_submit, 0);
	}

	/* Free geometry: x/y */
	for (int axis = 0; axis < 2; axis++) {
		FormaWidget *row = forma_box_create(g_window, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(22.0f),
			.spacing = forma_spacing(4.0f)));
		forma_widget_add(g_sec_xy, row);
		hook_cursor(row);
		FormaWidget *cap = forma_label_create(g_window, forma_label_config(
			.text = forma_string(axis == 0 ? "x" : "y"), .size.width = forma_size_fixed(40.0f), .size.height = forma_size_fill(),
			.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_add(row, cap);
		hook_cursor(cap);
		if (axis == 0) g_in_x = insp_input(row, insp_pos_submit, 0);
		else g_in_y = insp_input(row, insp_pos_submit, 1);
	}

	/* Free geometry: w/h (только не-Box объекты) */
	for (int axis = 0; axis < 2; axis++) {
		FormaWidget *row = forma_box_create(g_window, forma_box_config(
			.direction = FORMA_DIRECTION_HORIZONTAL,
			.size.width = forma_size_fill(), .size.height = forma_size_fixed(22.0f),
			.spacing = forma_spacing(4.0f)));
		forma_widget_add(g_sec_wh, row);
		hook_cursor(row);
		FormaWidget *cap = forma_label_create(g_window, forma_label_config(
			.text = forma_string(axis == 0 ? "w" : "h"), .size.width = forma_size_fixed(40.0f), .size.height = forma_size_fill(),
			.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_add(row, cap);
		hook_cursor(cap);
		if (axis == 0) g_in_w = insp_input(row, insp_wh_submit, 0);
		else g_in_h = insp_input(row, insp_wh_submit, 1);
	}

	g_in_live = forma_label_create(window, forma_label_config(
		.text = forma_string("-"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
		.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
		.overflow = FORMA_TEXT_OVERFLOW_CLIP));
	forma_widget_add(g_insp, g_in_live);
	hook_cursor(g_in_live);

	FormaWidget *btn_row = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(30.0f),
		.spacing = forma_spacing(6.0f)));
	forma_widget_add(g_insp, btn_row);
	hook_cursor(btn_row);
	FormaWidget *btn_del = forma_button_create(window, forma_button_config(
		.text = forma_string("Delete"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = col(128, 54, 54, 255), .text_color = C_TEXT,
		.on_click = insp_delete_click, .userdata = NULL));
	forma_widget_add(btn_row, btn_del);
	hook_cursor(btn_del);
	FormaWidget *btn_desel = forma_button_create(window, forma_button_config(
		.text = forma_string("Deselect"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.background = col(58, 64, 80, 255), .text_color = C_TEXT,
		.on_click = insp_deselect_click, .userdata = NULL));
	forma_widget_add(btn_row, btn_desel);
	hook_cursor(btn_desel);

	FormaWidget *insp_hint = forma_label_create(window, forma_label_config(
		.text = forma_string("A=AUTO F=FILL X=FIXED C=center"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(20.0f),
		.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
		.overflow = FORMA_TEXT_OVERFLOW_CLIP));
	forma_widget_add(g_insp, insp_hint);
	hook_cursor(insp_hint);

	/* Нижняя строка статуса */
	FormaWidget *status = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(STATUS_H),
		.padding = forma_padding(5.0f), .spacing = forma_spacing(10.0f),
		.background = C_STATUS, .name = forma_string("status")));
	forma_widget_add(main_column, status);
	hook_cursor(status);

	g_lbl_cursor = forma_label_create(window, forma_label_config(
		.text = forma_string("cursor -, -"), .size.width = forma_size_fixed(180.0f), .size.height = forma_size_fill(),
		.text_color = C_TEXT, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
		.overflow = FORMA_TEXT_OVERFLOW_CLIP));
	forma_widget_add(status, g_lbl_cursor);
	hook_cursor(g_lbl_cursor);
	g_lbl_drag = forma_label_create(window, forma_label_config(
		.text = forma_string("idle"), .size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.text_color = C_ACCENT, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
		.overflow = FORMA_TEXT_OVERFLOW_CLIP));
	forma_widget_add(status, g_lbl_drag);
	hook_cursor(g_lbl_drag);
	g_lbl_capture = forma_label_create(window, forma_label_config(
		.text = forma_string("captured: none"), .size.width = forma_size_fixed(250.0f), .size.height = forma_size_fill(),
		.text_color = C_TEXT, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
		.overflow = FORMA_TEXT_OVERFLOW_CLIP));
	forma_widget_add(status, g_lbl_capture);
	hook_cursor(g_lbl_capture);
	g_lbl_count = forma_label_create(window, forma_label_config(
		.text = forma_string("objects: 0, selected: 0"), .size.width = forma_size_fixed(190.0f), .size.height = forma_size_fill(),
		.text_color = C_DIM, .vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
		.overflow = FORMA_TEXT_OVERFLOW_CLIP));
	forma_widget_add(status, g_lbl_count);
	hook_cursor(g_lbl_count);
}

/* ---------- Стартовое содержимое ---------- */

static void seed_content(void) {
	Obj *box = create_object_deferred(OBJ_BOX, NULL, 60.0f, 60.0f);
	if (box) {
		box->width = forma_size_fixed(220.0f);
		box->height = forma_size_fixed(160.0f);
		create_object_deferred(OBJ_BUTTON, box, 0.0f, 0.0f);
		create_object_deferred(OBJ_BUTTON, box, 0.0f, 0.0f);
		create_object_deferred(OBJ_BUTTON, box, 0.0f, 0.0f);
	}
	create_object_deferred(OBJ_SLIDER, NULL, 330.0f, 80.0f);
	create_object_deferred(OBJ_LABEL, NULL, 330.0f, 150.0f);
}

/* ---------- main ---------- */

/* PLAT-28: ассеты резолвятся относительно исполняемого файла, запуск не
 * зависит от CWD. */
static const char *demo_path(const char *rel, char *buf, size_t cap) {
	const char *base = forma_app_dir();
	if (!base) return rel;
	snprintf(buf, cap, "%s%s", base, rel);
	return buf;
}

int main(void) {
	drag_colors_init();
	g_window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI Drag Studio"),
		.width = WIN_W, .height = WIN_H,
		.min_width = WIN_W, .min_height = WIN_H,
		.max_width = WIN_W, .max_height = WIN_H,
		.resizable = forma_bool(false),
		.root_color = C_WINDOW));
	if (!g_window) return 1;

	char font_path[1024], image_path[1024];
	g_font = forma_font_load(g_window, demo_path("fonts/sharetech.otf", font_path, sizeof font_path), 14.0f);
	if (g_font) forma_window_set_font(g_window, g_font);
	g_image = forma_image_load(g_window, demo_path("demos/assets/studio_image.png", image_path, sizeof image_path));

	build_ui(g_window);
	seed_content();
	apply_ops();
	update_inspector();
	status_count();

	while (forma_window_is_open(g_window)) {
		forma_window_render(g_window);
		apply_ops();
	}

	forma_window_destroy(g_window);
	return 0;
}
