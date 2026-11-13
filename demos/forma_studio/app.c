/* FORMA STUDIO — модальные диалоги, контекстное меню, очередь операций. */
#include "app.h"

#include <stdio.h>
#include <string.h>

/* ────────────────────────── состояние диалогов ────────────────────────── */

static struct {
	FormaWidget *name_input, *region_input;
	FormaWidget *category_spinner, *status_spinner;
	FormaWidget *progress_slider, *progress_value;
	FormaWidget *confirm_text;
	FormaWidget *confirm_btn;
	char progress_buf[16];
	bool confirm_danger;   /* remove: true, restart: false */
} dlg;

static FsRecord *find_record(uint32_t id)
{
	for (int i = 0; i < g_app.ws.count; i++)
		if (g_app.ws.items[i].id == id) return &g_app.ws.items[i];
	return NULL;
}

/* ────────────────────────── очередью операций ────────────────────────── */

void fs_queue(int op, uint32_t record_id)
{
	g_app.op = op;
	g_app.op_record_id = record_id;
}

/* ────────────────────────── edit dialog ────────────────────────── */

static void progress_cb(FormaWidget *w, float value, void *ud)
{
	(void)w; (void)ud;
	snprintf(dlg.progress_buf, sizeof dlg.progress_buf, "%d%%", (int)(value + 0.5f));
	if (dlg.progress_value)
		forma_label_set(dlg.progress_value, forma_label_config(.text = dlg.progress_buf));
}

static void save_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;

	FormaInputConfig name_cfg, region_cfg;
	FormaSpinnerConfig cat_cfg, st_cfg;
	FormaSliderConfig prog_cfg;
	if (!dlg.name_input || !forma_input_get(dlg.name_input, &name_cfg) ||
		!dlg.region_input || !forma_input_get(dlg.region_input, &region_cfg) ||
		!dlg.category_spinner || !forma_spinner_get(dlg.category_spinner, &cat_cfg) ||
		!dlg.status_spinner || !forma_spinner_get(dlg.status_spinner, &st_cfg) ||
		!dlg.progress_slider || !forma_slider_get(dlg.progress_slider, &prog_cfg)) {
		fs_close_dialog();
		return;
	}

	if (!name_cfg.text || !name_cfg.text[0]) {
		snprintf(g_app.dialog.error_buf, sizeof g_app.dialog.error_buf, "name must not be empty");
		if (g_app.dialog.error_label)
			forma_label_set(g_app.dialog.error_label, forma_label_config(
				.text = g_app.dialog.error_buf, .text_color = fs_theme()->err));
		return;
	}

	FsRecord *r;
	bool inserted = false;
	if (g_app.dialog.record_id) {
		r = find_record(g_app.dialog.record_id);
		if (!r) { fs_close_dialog(); return; }
	} else {
		if (g_app.ws.count >= 128) {
			snprintf(g_app.dialog.error_buf, sizeof g_app.dialog.error_buf, "workspace is full (128)");
			if (g_app.dialog.error_label)
				forma_label_set(g_app.dialog.error_label, forma_label_config(
					.text = g_app.dialog.error_buf, .text_color = fs_theme()->err));
			return;
		}
		r = &g_app.ws.items[g_app.ws.count++];
		r->id = g_app.ws.next_id++;
		r->selected = false;
		inserted = true;
	}

	snprintf(r->name, sizeof r->name, "%s", name_cfg.text);
	snprintf(r->region, sizeof r->region, "%s",
		region_cfg.text && region_cfg.text[0] ? region_cfg.text : "eu-1");
	r->category = (FsCategory)cat_cfg.selected.index;
	r->status = (FsItemStatus)st_cfg.selected.index;
	r->progress = (int)(prog_cfg.value.value + 0.5f);
	if (r->status == WS_SYNCING && r->progress >= 100) r->progress = 0;
	if (r->status != WS_SYNCING) r->progress = 100;
	r->load = r->load ? r->load : 40;

	bool was_new = inserted;
	fs_close_dialog();
	fs_workspace_refresh();
	fs_activity_push(&g_app.act, ACT_OK, "workspace", "%s record '%s'",
		was_new ? "created" : "updated", r->name);
	fs_shell_update_badge();
	fs_shell_set_status("%s '%s'", was_new ? "created" : "updated", r->name);
}

static void cancel_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	fs_close_dialog();
	fs_shell_set_status("dialog cancelled");
}

static void confirm_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	uint32_t id = g_app.dialog.record_id;
	FsRecord *r = find_record(id);
	bool danger = dlg.confirm_danger;
	fs_close_dialog();
	if (!r) return;

	if (danger) {
		fs_activity_push(&g_app.act, ACT_WARN, "workspace", "removed record '%s'", r->name);
		fs_shell_set_status("removed '%s'", r->name);
		int idx = (int)(r - g_app.ws.items);
		memmove(&g_app.ws.items[idx], &g_app.ws.items[idx + 1],
			sizeof(FsRecord) * (size_t)(g_app.ws.count - idx - 1));
		g_app.ws.count--;
		if (g_app.ws.has_selection && g_app.ws.selected_id == id) {
			g_app.ws.has_selection = false;
			g_app.ws.selected_id = 0;
		}
		fs_workspace_refresh();
	} else {
		r->status = WS_SYNCING;
		r->progress = 0;
		fs_activity_push(&g_app.act, ACT_INFO, "workspace", "sync requested for '%s'", r->name);
		fs_shell_set_status("sync '%s'", r->name);
		fs_workspace_refresh();
	}
	fs_shell_update_badge();
}

/* Тема попапов применяется в момент создания; popup-стиль берётся из темы. */
static const FormaPopupConfig *dialog_popup_config(void)
{
	static FormaPopupConfig cfg;
	const FsTheme *t = fs_theme();
	cfg = (FormaPopupConfig){
		.modal = true,
		.close_on_escape = true,
		.background = t->card_alt,
		.radius = forma_metric(fs_corner() + 4.0f),
	};
	return &cfg;
}

static bool build_edit_dialog(FsRecord *r)
{
	const FsTheme *t = fs_theme();
	static const char *const STATUS_ITEMS[WS_STATUS_COUNT] = {
		"HEALTHY", "DEGRADED", "OFFLINE", "SYNCING"
	};

	g_app.dialog.error_buf[0] = '\0';
	snprintf(dlg.progress_buf, sizeof dlg.progress_buf, "%d%%", r ? r->progress : 50);

	/* Поддеревья собираются в переменные блока: каждое описание не глубже
	 * двух уровней, а compound literals живут до конца блока. */

	const FormaUINode *name_field = FUI_BOX(
		.box = forma_box_config(
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.width = forma_size_fill(), .spacing = forma_metric(4.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(
				.text = "NAME", .text_color = t->text_faint)),
			FUI_INPUT(.input = forma_input_config(
					.text = r ? r->name : "",
					.placeholder = "service name",
					.background = t->input_bg, .text_color = t->text,
					.placeholder_color = t->text_faint,
					.border_color = t->border_soft,
					.cursor_color = t->accent,
					.selection_color = t->selection,
					.radius = forma_metric(fs_corner()),
					.width = forma_size_fill(),
					.height = forma_size_fixed(32.0f),
					.padding_x = forma_metric(10.0f)),
				.out = &dlg.name_input)));

	const FormaUINode *category_field = FUI_BOX(
		.box = forma_box_config(
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.width = forma_size_fill(), .spacing = forma_metric(4.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(
				.text = "CATEGORY", .text_color = t->text_faint)),
			FUI_SPINNER(.spinner = forma_spinner_config(
					.values = forma_spinner_values(FS_CATEGORY_NAMES, FS_CAT_COUNT),
					.selected = forma_spinner_selection(r ? r->category : 0),
					.background = t->input_bg, .text_color = t->text,
					.border_color = t->border_soft,
					.indicator_color = t->text_faint,
					.popup_background = t->card_alt,
					.popup_border_color = t->border,
					.item_text_color = t->text_dim,
					.item_hover_background = fs_alpha(t->text, 16),
					.item_hover_text_color = t->text,
					.selected_item_background = t->accent_deep,
					.selected_item_text_color = t->text_bright,
					.item_height = forma_metric(26.0f),
					.max_visible_items = 4,
					.radius = forma_metric(fs_corner()),
					.width = forma_size_fill(),
					.height = forma_size_fixed(32.0f),
					.padding_x = forma_metric(10.0f)),
				.out = &dlg.category_spinner)));

	const FormaUINode *region_field = FUI_BOX(
		.box = forma_box_config(
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.width = forma_size_fill(), .spacing = forma_metric(4.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(
				.text = "REGION", .text_color = t->text_faint)),
			FUI_INPUT(.input = forma_input_config(
					.text = r ? r->region : "eu-1",
					.background = t->input_bg, .text_color = t->text,
					.placeholder_color = t->text_faint,
					.border_color = t->border_soft,
					.cursor_color = t->accent,
					.radius = forma_metric(fs_corner()),
					.width = forma_size_fill(),
					.height = forma_size_fixed(32.0f),
					.padding_x = forma_metric(10.0f)),
				.out = &dlg.region_input)));

	const FormaUINode *cat_region_row = FUI_BOX(
		.box = forma_box_config(
			.direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
			.width = forma_size_fill(), .spacing = forma_metric(12.0f)),
		.children = FUI_CHILDREN(category_field, region_field));

	const FormaUINode *status_field = FUI_BOX(
		.box = forma_box_config(
			.direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
			.width = forma_size_fill(), .spacing = forma_metric(8.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(
				.text = "STATUS", .text_color = t->text_faint)),
			FUI_SPINNER(.spinner = forma_spinner_config(
					.values = forma_spinner_values(STATUS_ITEMS, WS_STATUS_COUNT),
					.selected = forma_spinner_selection(r ? r->status : 0),
					.background = t->input_bg, .text_color = t->text,
					.border_color = t->border_soft,
					.indicator_color = t->text_faint,
					.popup_background = t->card_alt,
					.popup_border_color = t->border,
					.item_text_color = t->text_dim,
					.item_hover_background = fs_alpha(t->text, 16),
					.item_hover_text_color = t->text,
					.selected_item_background = t->accent_deep,
					.selected_item_text_color = t->text_bright,
					.item_height = forma_metric(26.0f),
					.max_visible_items = 4,
					.radius = forma_metric(fs_corner()),
					.width = forma_size_fill(),
					.height = forma_size_fixed(32.0f),
					.padding_x = forma_metric(10.0f)),
				.out = &dlg.status_spinner)));

	const FormaUINode *progress_row = FUI_BOX(
		.box = forma_box_config(
			.direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
			.width = forma_size_fill(), .spacing = forma_metric(8.0f)),
		.children = FUI_CHILDREN(
			FUI_LABEL(.label = forma_label_config(
				.text = "PROGRESS", .text_color = t->text_faint,
				.width = forma_size_fixed(76.0f),
				.vertical_alignment = FORMA_TEXT_VERTICAL_ALIGN_MIDDLE)),
			FUI_SLIDER(.slider = forma_slider_config(
					.min = forma_float(0.0f), .max = forma_float(100.0f),
					.value = forma_float(r ? (float)r->progress : 50.0f),
					.step = forma_float(5.0f),
					.background = t->inset, .fill_color = t->accent,
					.thumb_color = t->text_bright, .thumb_radius = forma_metric(7.0f),
					.thumb_width = forma_metric(14.0f), .thumb_height = forma_metric(14.0f),
					.track_height = forma_metric(6.0f),
					.radius = forma_metric(3.0f),
					.width = forma_size_fill(), .height = forma_size_fixed(24.0f),
					.on_change = progress_cb),
				.out = &dlg.progress_slider),
			FUI_LABEL(.label = forma_label_config(
					.text = dlg.progress_buf, .text_color = t->text_dim,
					.width = forma_size_fixed(44.0f),
					.alignment = FORMA_TEXT_ALIGN_RIGHT,
					.vertical_alignment = FORMA_TEXT_VERTICAL_ALIGN_MIDDLE),
				.out = &dlg.progress_value)));

	const FormaUINode *status_progress_box = FUI_BOX(
		.box = forma_box_config(
			.direction = forma_box_direction(FORMA_BOX_VERTICAL),
			.width = forma_size_fill(), .spacing = forma_metric(4.0f)),
		.children = FUI_CHILDREN(status_field, progress_row));

	const FormaUINode *dialog_buttons = FUI_BOX(
		.box = forma_box_config(
			.direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
			.width = forma_size_fill(), .spacing = forma_metric(8.0f),
			.justify = forma_box_justify(FORMA_BOX_JUSTIFY_END)),
		.children = FUI_CHILDREN(
			FUI_BUTTON(.button = forma_button_config(
				.text = "Cancel", .on_click = cancel_cb,
				.background = t->card, .hover_background = t->border_soft,
				.text_color = t->text_dim,
				.height = forma_size_fixed(32.0f),
				.padding_x = forma_metric(16.0f),
				.radius = forma_metric(fs_corner()))),
			FUI_BUTTON(.button = forma_button_config(
				.text = "Save", .on_click = save_cb,
				.background = t->accent, .hover_background = t->accent_dim,
				.active_background = t->accent_deep,
				.text_color = t->on_accent,
				.height = forma_size_fixed(32.0f),
				.padding_x = forma_metric(16.0f),
				.radius = forma_metric(fs_corner())),
				.out = &g_app.dialog.save_btn)));

	FormaUIResult err;
	g_app.dialog.popup = forma_ui_popup(g_app.win, dialog_popup_config(),
		FUI_BOX(
			.box = forma_box_config(
				.width = forma_size_fill(), .height = forma_size_fill(),
				.direction = forma_box_direction(FORMA_BOX_VERTICAL),
				.padding = forma_metric(18.0f), .spacing = forma_metric(12.0f)),
			.children = FUI_CHILDREN(
				FUI_LABEL(.label = forma_label_config(
						.text = r ? "Edit record" : "New record",
						.text_color = t->text_bright),
					.out = &g_app.dialog.title_label),
				FUI_LABEL(.label = forma_label_config(
						.text = "", .text_color = t->err),
					.out = &g_app.dialog.error_label),
				name_field,
				cat_region_row,
				status_progress_box,
				dialog_buttons)),
		&err);
	if (!forma_ui_ok(err)) return false;

	fs_register_key_blocker(dlg.name_input);
	fs_register_key_blocker(dlg.region_input);
	return true;
}

static bool build_confirm_dialog(const char *title, const char *message, bool danger)
{
	const FsTheme *t = fs_theme();
	dlg.confirm_danger = danger;

	const FormaUINode *message_label = FUI_LABEL(.label = forma_label_config(
		.text = message, .text_color = t->text_dim,
		.overflow = FORMA_TEXT_OVERFLOW_WRAP),
		.out = &dlg.confirm_text);

	const FormaUINode *cancel_button = FUI_BUTTON(.button = forma_button_config(
		.text = "Cancel", .on_click = cancel_cb,
		.background = t->card, .hover_background = t->border_soft,
		.text_color = t->text_dim,
		.height = forma_size_fixed(32.0f),
		.padding_x = forma_metric(16.0f),
		.radius = forma_metric(fs_corner())));

	const FormaUINode *confirm_button = FUI_BUTTON(.button = forma_button_config(
		.text = danger ? "Remove" : "Restart",
		.on_click = confirm_cb,
		.background = danger ? fs_alpha(t->err, 60) : t->accent,
		.hover_background = danger ? t->err : t->accent_dim,
		.active_background = danger ? t->err : t->accent_deep,
		.text_color = t->on_accent,
		.height = forma_size_fixed(32.0f),
		.padding_x = forma_metric(16.0f),
		.radius = forma_metric(fs_corner())),
		.out = &dlg.confirm_btn);

	const FormaUINode *dialog_buttons = FUI_BOX(
		.box = forma_box_config(
			.direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
			.width = forma_size_fill(), .spacing = forma_metric(8.0f),
			.justify = forma_box_justify(FORMA_BOX_JUSTIFY_END)),
		.children = FUI_CHILDREN(cancel_button, confirm_button));

	FormaUIResult err;
	g_app.dialog.popup = forma_ui_popup(g_app.win, dialog_popup_config(),
		FUI_BOX(
			.box = forma_box_config(
				.width = forma_size_fill(), .height = forma_size_fill(),
				.direction = forma_box_direction(FORMA_BOX_VERTICAL),
				.padding = forma_metric(18.0f), .spacing = forma_metric(12.0f)),
			.children = FUI_CHILDREN(
				FUI_LABEL(.label = forma_label_config(
					.text = title, .text_color = t->text_bright)),
				message_label,
				dialog_buttons)),
		&err);
	return forma_ui_ok(err);
}

/* ────────────────────────── контекстное меню ────────────────────────── */

static void ctx_edit_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	if (g_app.ctx_menu) forma_popup_close(g_app.ctx_menu);
	fs_queue(FS_OP_DIALOG_EDIT, g_app.ctx_record_id);
}

static void ctx_restart_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	if (g_app.ctx_menu) forma_popup_close(g_app.ctx_menu);
	fs_queue(FS_OP_DIALOG_RESTART, g_app.ctx_record_id);
}

static void ctx_remove_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	if (g_app.ctx_menu) forma_popup_close(g_app.ctx_menu);
	fs_queue(FS_OP_DIALOG_REMOVE, g_app.ctx_record_id);
}



static void menu_item(FormaWidget *parent, const char *text, FormaButtonClickFn cb, bool danger)
{
	const FsTheme *t = fs_theme();
	FormaWidget *b = forma_button_create(g_app.win, forma_button_config(
		.text = text, .on_click = cb,
		.alignment = FORMA_BUTTON_ALIGN_LEFT,
		.background = forma_rgba(0, 0, 0, 0),
		.hover_background = fs_alpha(danger ? t->err : t->text, 18),
		.active_background = fs_alpha(danger ? t->err : t->text, 30),
		.text_color = danger ? t->err : t->text_dim,
		.hover_text_color = danger ? t->err : t->text,
		.width = forma_size_fill(), .height = forma_size_fixed(30.0f),
		.padding_x = forma_metric(12.0f),
		.radius = forma_metric(6.0f)));
	if (b) forma_widget_add(parent, b);
}

void fs_open_ctx_menu(float x, float y)
{
	if (g_app.ctx_menu) {
		forma_popup_destroy(g_app.ctx_menu);
		g_app.ctx_menu = NULL;
	}
	const FsTheme *t = fs_theme();

	g_app.ctx_menu = forma_popup_create(g_app.win, &(FormaPopupConfig){
		.modal = false, .close_on_outside_click = true, .close_on_escape = true,
		.background = t->card_alt, .radius = forma_metric(fs_corner() + 2.0f)});
	if (!g_app.ctx_menu) return;

	FormaWidget *content = forma_popup_get_content(g_app.ctx_menu);
	FormaWidget *col = forma_box_create(g_app.win, forma_box_config(
		.direction = forma_box_direction(FORMA_BOX_VERTICAL),
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_metric(6.0f), .spacing = forma_metric(2.0f)));
	if (!col || !forma_widget_add(content, col)) {
		forma_popup_destroy(g_app.ctx_menu);
		g_app.ctx_menu = NULL;
		return;
	}

	menu_item(col, "Edit...", ctx_edit_cb, false);
	menu_item(col, "Restart sync", ctx_restart_cb, false);
	menu_item(col, "Remove...", ctx_remove_cb, true);

	forma_popup_set_bounds(g_app.ctx_menu, x, y, 176.0f, 106.0f);
	forma_popup_open_at(g_app.ctx_menu, x, y);
}

/* ────────────────────────── публичное API диалогов ────────────────────────── */

void fs_open_dialog_add(void) { fs_queue(FS_OP_DIALOG_ADD, 0); }

void fs_open_dialog_edit(uint32_t record_id) { fs_queue(FS_OP_DIALOG_EDIT, record_id); }

void fs_open_dialog_remove(uint32_t record_id) { fs_queue(FS_OP_DIALOG_REMOVE, record_id); }

void fs_close_dialog(void)
{
	if (g_app.dialog.popup) {
		forma_popup_destroy(g_app.dialog.popup);
		g_app.dialog.popup = NULL;
	}
	if (dlg.name_input) { fs_unregister_key_blocker(dlg.name_input); dlg.name_input = NULL; }
	if (dlg.region_input) { fs_unregister_key_blocker(dlg.region_input); dlg.region_input = NULL; }
	dlg.category_spinner = dlg.status_spinner = NULL;
	dlg.progress_slider = dlg.progress_value = NULL;
	dlg.confirm_text = dlg.confirm_btn = NULL;
	g_app.dialog.open = false;
	g_app.dialog.record_id = 0;
}

/* ────────────────────────── применение очереди (после render) ─────── */

static void open_edit_dialog(uint32_t id)
{
	FsRecord *r = id ? find_record(id) : NULL;
	if (id && !r) return;

	g_app.dialog.open = true;
	g_app.dialog.record_id = id;
	g_app.dialog.title_label = g_app.dialog.error_label = NULL;
	g_app.dialog.save_btn = NULL;

	if (!build_edit_dialog(r)) {
		fs_close_dialog();
		return;
	}
	float w = 440.0f, h = 380.0f;
	forma_popup_set_bounds(g_app.dialog.popup,
		(g_app.win_w - w) * 0.5f, (g_app.win_h - h) * 0.5f, w, h);
	forma_popup_open(g_app.dialog.popup);
}

static void open_confirm_dialog(uint32_t id, bool danger)
{
	FsRecord *r = find_record(id);
	if (!r) return;

	char message[160];
	snprintf(message, sizeof message, danger
		? "Remove '%s' from the workspace? This cannot be undone."
		: "Restart sync cycle for '%s'?", r->name);

	g_app.dialog.open = true;
	g_app.dialog.record_id = id;
	if (!build_confirm_dialog(danger ? "Remove record" : "Restart sync", message, danger)) {
		fs_close_dialog();
		return;
	}
	float w = 420.0f, h = 190.0f;
	forma_popup_set_bounds(g_app.dialog.popup,
		(g_app.win_w - w) * 0.5f, (g_app.win_h - h) * 0.5f, w, h);
	forma_popup_open(g_app.dialog.popup);
}

bool fs_apply_pending(void)
{
	int op = g_app.op;
	g_app.op = FS_OP_NONE;
	switch (op) {
	case FS_OP_DIALOG_ADD: open_edit_dialog(0); break;
	case FS_OP_DIALOG_EDIT: open_edit_dialog(g_app.op_record_id); break;
	case FS_OP_DIALOG_REMOVE: open_confirm_dialog(g_app.op_record_id, true); break;
	case FS_OP_DIALOG_RESTART: open_confirm_dialog(g_app.op_record_id, false); break;
	case FS_OP_CLOSE_DIALOG: fs_close_dialog(); break;
	case FS_OP_CTX_MENU: fs_open_ctx_menu(g_app.op_menu_x, g_app.op_menu_y); break;
	case FS_OP_REORDER_FRONT:
		if (g_app.op_reorder_widget)
			forma_widget_reorder(g_app.op_reorder_widget, FORMA_WIDGET_REORDER_TO_FRONT);
		g_app.op_reorder_widget = NULL;
		break;
	case FS_OP_QUIT:
		if (g_app.win) {
			forma_window_destroy(g_app.win);
			g_app.win = NULL;
		}
		break;
	default: return false;
	}
	return true;
}
