/* FORMA STUDIO — экран Workspace: Recycler-список, фильтры, детали, CRUD. */
#include "../app.h"

#include <stdio.h>
#include <string.h>

#define FS_MAX_SLOTS 128

typedef struct {
	FormaWidget *root;
	FormaWidget *check;
	FormaWidget *name, *caption;
	FormaWidget *chip;
	FormaWidget *bar;
	FormaWidget *menu;
} FsRowSlot;

static struct {
	FormaWidget *root;
	FormaWidget *recycler;
	FormaWidget *empty_label;
	FormaWidget *search;
	FormaWidget *cat_spinner, *status_spinner;
	FormaWidget *head_title, *count_caption;
	FormaWidget *list_card, *details_card;
	FormaWidget *det_name, *det_id;
	FormaWidget *det_chips[4];      /* status / category / region / load */
	FormaWidget *det_progress, *det_progress_label, *det_progress_cap;
	FormaWidget *det_hint;
	FormaWidget *det_actions[3];    /* edit / restart / remove */
	char count_buf[48];
	char det_id_buf[24];
	char det_progress_buf[16];
	int map[128];
	int map_count;
	FsRowSlot slots[FS_MAX_SLOTS];
} s;

static const char *const CAT_ITEMS[] = {
	"All categories", "Core", "Edge", "Storage", "Client"
};
static const char *const STATUS_ITEMS[] = {
	"All statuses", "HEALTHY", "DEGRADED", "OFFLINE", "SYNCING"
};

static const char *ascii_istrstr(const char *hay, const char *needle)
{
	if (!needle || !needle[0]) return hay;
	for (; *hay; hay++) {
		const char *h = hay, *n = needle;
		while (*h && *n && (*h | 32) == (*n | 32)) { h++; n++; }
		if (!*n) return hay;
	}
	return NULL;
}

static FsRecord *record_by_visible(uint64_t index)
{
	if (index >= (uint64_t)s.map_count) return NULL;
	return &g_app.ws.items[s.map[index]];
}

static FsRowSlot *slot_of_root(FormaWidget *root)
{
	for (int i = 0; i < FS_MAX_SLOTS; i++)
		if (s.slots[i].root == root) return &s.slots[i];
	return NULL;
}

static void update_details(void);

/* ────────────────────────── шаблон строки ────────────────────────── */

static void row_check_cb(FormaWidget *w, bool checked, void *ud)
{
	(void)w;
	uint32_t id = (uint32_t)(uintptr_t)ud;
	int idx = -1;
	for (int i = 0; i < g_app.ws.count; i++)
		if (g_app.ws.items[i].id == id) { idx = i; break; }
	if (idx < 0) return;
	FsRecord *r = &g_app.ws.items[idx];
	r->selected = checked;
	if (checked) {
		g_app.ws.has_selection = true;
		g_app.ws.selected_id = id;
	} else if (g_app.ws.selected_id == id) {
		g_app.ws.has_selection = false;
	}
	/* Полный refresh из внутристрочного колбэка рассинхронизирует hit-test
	 * экземпляров recycler на свежих процессах - строка обновляется точечно. */
	for (int v = 0; v < s.map_count; v++) {
		if (s.map[v] == idx) {
			forma_recycler_notify_changed(s.recycler, (uint64_t)v, 1);
			break;
		}
	}
	update_details();
	fs_shell_set_status("%s '%s'", checked ? "selected" : "deselected", r->name);
}

static void row_menu_cb(FormaWidget *w, void *ud)
{
	g_app.ctx_record_id = (uint32_t)(uintptr_t)ud;
	float x = 0.0f, y = 0.0f;
	FormaRect bounds;
	if (forma_widget_get_bounds(w, &bounds)) {
		x = bounds.x + bounds.width * 0.5f - 88.0f;
		y = bounds.y + bounds.height + 4.0f;
	}
	g_app.op_menu_x = x;
	g_app.op_menu_y = y;
	fs_queue(FS_OP_CTX_MENU, 0);
}

static FormaWidget *row_create(unsigned template_id, void *userdata)
{
	(void)template_id; (void)userdata;
	return forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.spacing = forma_spacing(10.0f),
		.padding = forma_padding(6.0f)));
}

static void row_fill(FormaWidget *root, unsigned template_id, void *userdata)
{
	(void)template_id; (void)userdata;
	FsRowSlot *slot = NULL;
	for (int i = 0; i < FS_MAX_SLOTS; i++) {
		if (!s.slots[i].root) { slot = &s.slots[i]; break; }
	}
	if (!slot) return;
	memset(slot, 0, sizeof(*slot));
	slot->root = root;

	slot->check = forma_checkbox_create(g_app.win, forma_checkbox_config(
		.size.width = forma_size_fixed(16.0f), .size.height = forma_size_fixed(16.0f),
		.on_change = row_check_cb));
	if (slot->check) {
		forma_widget_set_position(slot->check, forma_pos_px(0.0f), forma_pos_center(0.5f));
		forma_widget_add(root, slot->check);
	}

	FormaWidget *info = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.spacing = forma_spacing(1.0f)));
	if (info) {
		forma_widget_add(root, info);
		slot->name = forma_label_create(g_app.win, forma_label_config(
			.text = forma_string(""), .text_color = fs_theme()->text,
			.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		if (slot->name) forma_widget_add(info, slot->name);
		slot->caption = forma_label_create(g_app.win, forma_label_config(
			.text = forma_string(""), .text_color = fs_theme()->text_faint,
			.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		if (slot->caption) {
			forma_widget_set_font(slot->caption, g_app.font_body);
			forma_widget_add(info, slot->caption);
		}
	}

	fs_spacer(root);

	slot->chip = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("-"), .text_color = fs_theme()->text_dim,
		.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_CENTER,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER,
		.padding = forma_padding_xy(8.0f, 3.0f),
		.rounding = forma_rounding(6.0f)));
	if (slot->chip) {
		forma_widget_set_font(slot->chip, g_app.font_body);
		forma_widget_set_position(slot->chip, forma_pos_px(0.0f), forma_pos_center(0.5f));
		forma_widget_add(root, slot->chip);
	}

	slot->bar = forma_progress_create(g_app.win, forma_progress_config(
		.min = forma_float(0.0f), .max = forma_float(100.0f), .value = forma_float(0.0f),
		.track_height = forma_metric(5.0f), .rounding = forma_rounding(2.5f),
		.size.width = forma_size_fixed(90.0f), .size.height = forma_size_fixed(5.0f)));
	if (slot->bar) {
		forma_widget_set_position(slot->bar, forma_pos_px(0.0f), forma_pos_center(0.5f));
		forma_widget_add(root, slot->bar);
	}

	slot->menu = forma_button_create(g_app.win, forma_button_config(
		.text = forma_string("..."), .on_click = row_menu_cb,
		.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_CENTER,
		.background = forma_color_rgba(0, 0, 0, 0),
		.hover_background = fs_alpha(fs_theme()->text, 16),
		.text_color = fs_theme()->text_faint,
		.size.width = forma_size_fixed(30.0f), .size.height = forma_size_fixed(28.0f),
		.rounding = forma_rounding(6.0f)));
	if (slot->menu) {
		forma_widget_set_position(slot->menu, forma_pos_px(0.0f), forma_pos_center(0.5f));
		forma_widget_add(root, slot->menu);
	}
}

static void row_bind(FormaWidget *root, uint64_t index, void *userdata)
{
	(void)userdata;
	FsRowSlot *slot = slot_of_root(root);
	FsRecord *r = record_by_visible(index);
	if (!slot || !r) return;

	const FsTheme *t = fs_theme();
	FormaColor bg, fg;
	fs_status_colors(r->status, &bg, &fg);

	if (slot->check) {
		forma_checkbox_set(slot->check, forma_checkbox_config(
			.checked = forma_bool(r->selected),
			.background = t->input_bg,
			.checked_background = t->accent,
			.mark_color = t->on_accent,
			.hover_background = t->card_alt));
		/* forma_checkbox_set не переносит on_change/userdata - только
		 * выделенный сеттер перепривязывает callback к записи строки. */
		forma_checkbox_set_on_change(slot->check, row_check_cb, (void *)(uintptr_t)r->id);
	}
	if (slot->name)
		forma_label_set(slot->name, forma_label_config(.text = forma_string(r->name), .text_color = t->text));
	if (slot->caption) {
		char cap[64];
		snprintf(cap, sizeof cap, "%s - %s - #%u", FS_CATEGORY_NAMES[r->category],
			r->region, r->id);
		forma_label_set(slot->caption, forma_label_config(.text = forma_string(cap), .text_color = t->text_faint));
	}
	if (slot->chip)
		forma_label_set(slot->chip, forma_label_config(
			.text = forma_string(FS_STATUS_NAMES[r->status]), .text_color = fg, .background = bg));
	if (slot->bar)
		forma_progress_set(slot->bar, forma_progress_config(
			.value = forma_float((float)r->progress),
			.background = t->inset,
			.fill_color = r->status == WS_HEALTHY ? t->ok
				: r->status == WS_OFFLINE ? t->err
				: r->status == WS_SYNCING ? t->info : t->warn));
	if (slot->menu) {
		forma_button_set(slot->menu, forma_button_config(
			.hover_background = fs_alpha(t->text, 16),
			.text_color = t->text_faint));
		forma_button_set_on_click(slot->menu, row_menu_cb, (void *)(uintptr_t)r->id);
	}
	forma_box_set(root, forma_box_config(
		.background = r->selected ? t->selection : forma_color_rgba(0, 0, 0, 0)));
}

static void row_unbind(FormaWidget *root, uint64_t index, void *userdata)
{
	(void)root; (void)index; (void)userdata;
}

/* ────────────────────────── фильтры ────────────────────────── */

static void search_changed(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	FormaInputConfig cfg;
	if (!forma_input_get(s.search, &cfg)) return;
	snprintf(g_app.ws.search, sizeof g_app.ws.search, "%s", cfg.text.value ? cfg.text.value : "");
	fs_workspace_refresh();
}

static void cat_selected(FormaWidget *w, size_t index, const char *value, void *ud)
{
	(void)w; (void)value; (void)ud;
	g_app.ws.filter_category = index == 0 ? FS_CAT_COUNT : (FsCategory)(index - 1);
	fs_workspace_refresh();
	fs_shell_set_status("filter: %s", CAT_ITEMS[index]);
}

static void status_selected(FormaWidget *w, size_t index, const char *value, void *ud)
{
	(void)w; (void)value; (void)ud;
	g_app.ws.filter_status = index == 0 ? WS_STATUS_COUNT : (FsItemStatus)(index - 1);
	fs_workspace_refresh();
	fs_shell_set_status("filter: %s", STATUS_ITEMS[index]);
}

static void reset_filters(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	g_app.ws.filter_category = FS_CAT_COUNT;
	g_app.ws.filter_status = WS_STATUS_COUNT;
	g_app.ws.search[0] = '\0';
	forma_input_set(s.search, forma_input_config(.text = forma_string("")));
	forma_spinner_set(s.cat_spinner, forma_spinner_config(
		.selected = forma_spinner_selection(0)));
	forma_spinner_set(s.status_spinner, forma_spinner_config(
		.selected = forma_spinner_selection(0)));
	fs_workspace_refresh();
	fs_shell_set_status("filters reset");
}

/* ────────────────────────── детали ────────────────────────── */

static void det_edit(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	if (g_app.ws.has_selection) fs_open_dialog_edit(g_app.ws.selected_id);
}

static void add_record_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	fs_open_dialog_add();
}

static void det_restart(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	if (g_app.ws.has_selection) fs_queue(FS_OP_DIALOG_RESTART, g_app.ws.selected_id);
}

static void det_remove(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	if (g_app.ws.has_selection) fs_open_dialog_remove(g_app.ws.selected_id);
}

static void update_details(void)
{
	const FsTheme *t = fs_theme();
	FsRecord *r = NULL;
	if (g_app.ws.has_selection) {
		for (int i = 0; i < g_app.ws.count; i++)
			if (g_app.ws.items[i].id == g_app.ws.selected_id) { r = &g_app.ws.items[i]; break; }
	}
	if (!r) {
		forma_label_set(s.det_name, forma_label_config(.text = forma_string("No record selected")));
		forma_label_set(s.det_id, forma_label_config(.text = forma_string("-")));
		for (int i = 0; i < 4; i++)
			forma_label_set(s.det_chips[i], forma_label_config(
				.text = forma_string("-"), .text_color = t->text_faint, .background = t->inset));
		forma_label_set(s.det_progress_label, forma_label_config(.text = forma_string("-")));
		forma_progress_set(s.det_progress, forma_progress_config(.value = forma_float(0.0f)));
		if (forma_widget_is_detached(s.det_hint))
			forma_widget_attach(s.det_hint);
		for (int i = 0; i < 3; i++)
			forma_button_set(s.det_actions[i], forma_button_config(.disabled = forma_bool(true)));
		return;
	}

	if (!forma_widget_is_detached(s.det_hint))
		forma_widget_detach(s.det_hint);
	for (int i = 0; i < 3; i++)
		forma_button_set(s.det_actions[i], forma_button_config(.disabled = forma_bool(false)));

	forma_label_set(s.det_name, forma_label_config(.text = forma_string(r->name)));
	snprintf(s.det_id_buf, sizeof s.det_id_buf, "record #%u", r->id);
	forma_label_set(s.det_id, forma_label_config(.text = forma_string(s.det_id_buf)));

	FormaColor bg, fg;
	fs_status_colors(r->status, &bg, &fg);
	forma_label_set(s.det_chips[0], forma_label_config(
		.text = forma_string(FS_STATUS_NAMES[r->status]), .text_color = fg, .background = bg));
	forma_label_set(s.det_chips[1], forma_label_config(
		.text = forma_string(FS_CATEGORY_NAMES[r->category]), .text_color = t->text_dim, .background = t->inset));
	forma_label_set(s.det_chips[2], forma_label_config(
		.text = forma_string(r->region), .text_color = t->text_dim, .background = t->inset));
	snprintf(s.det_progress_buf, sizeof s.det_progress_buf, "load %d%%", r->load);
	forma_label_set(s.det_chips[3], forma_label_config(
		.text = forma_string(s.det_progress_buf), .text_color = t->info, .background = fs_alpha(t->info, 38)));

	snprintf(s.det_progress_buf, sizeof s.det_progress_buf, "%d%%", r->progress);
	forma_label_set(s.det_progress_label, forma_label_config(.text = forma_string(s.det_progress_buf)));
	forma_progress_set(s.det_progress, forma_progress_config(
		.value = forma_float((float)r->progress),
		.background = t->inset,
		.fill_color = r->status == WS_HEALTHY ? t->ok
			: r->status == WS_OFFLINE ? t->err
			: r->status == WS_SYNCING ? t->info : t->warn));
}

/* ────────────────────────── refresh ────────────────────────── */

void fs_workspace_refresh(void)
{
	if (!s.recycler) return;

	s.map_count = 0;
	for (int i = 0; i < g_app.ws.count; i++) {
		FsRecord *r = &g_app.ws.items[i];
		if (g_app.ws.filter_category != FS_CAT_COUNT && r->category != g_app.ws.filter_category)
			continue;
		if (g_app.ws.filter_status != WS_STATUS_COUNT && r->status != g_app.ws.filter_status)
			continue;
		if (g_app.ws.search[0] && !ascii_istrstr(r->name, g_app.ws.search))
			continue;
		s.map[s.map_count++] = i;
	}

	forma_recycler_set_count(s.recycler, (uint64_t)s.map_count);
	forma_recycler_refresh(s.recycler);

	if (s.map_count == 0) {
		if (forma_widget_is_detached(s.empty_label))
			forma_widget_attach(s.empty_label);
	} else {
		if (!forma_widget_is_detached(s.empty_label))
			forma_widget_detach(s.empty_label);
	}

	snprintf(s.count_buf, sizeof s.count_buf, "%d of %d records", s.map_count, g_app.ws.count);
	forma_label_set(s.count_caption, forma_label_config(.text = forma_string(s.count_buf)));

	update_details();
}

void fs_workspace_sync_step(void)
{
	bool changed[128] = {0};
	bool any = false;
	for (int i = 0; i < g_app.ws.count; i++) {
		FsRecord *r = &g_app.ws.items[i];
		if (r->status != WS_SYNCING) continue;
		r->progress += 4 + (int)(r->id % 3);
		if (r->progress >= 100) {
			r->progress = 100;
			r->status = WS_HEALTHY;
			fs_activity_push(&g_app.act, ACT_OK, "workspace", "sync completed '%s'", r->name);
			fs_shell_update_badge();
		}
		changed[i] = true;
		any = true;
	}
	if (!any || !s.recycler) return;

	/* точечные уведомления по видимым позициям */
	for (int v = 0; v < s.map_count; v++) {
		if (changed[s.map[v]])
			forma_recycler_notify_changed(s.recycler, (uint64_t)v, 1);
	}
	if (g_app.ws.has_selection) {
		for (int i = 0; i < g_app.ws.count; i++)
			if (g_app.ws.items[i].id == g_app.ws.selected_id) {
				if (changed[i]) update_details();
				break;
			}
	}
}

/* ────────────────────────── построение ────────────────────────── */

FormaWidget *fs_workspace_build(FormaWidget *host)
{
	memset(&s, 0, sizeof s);
	const FsTheme *t = fs_theme();

	s.root = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(16.0f), .spacing = forma_spacing(12.0f)));
	if (!s.root || !forma_widget_add(host, s.root)) return NULL;

	FormaWidget *head = fs_box(s.root, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	s.head_title = fs_heading(head, "Workspace");
	s.count_caption = fs_caption(head, "");
	fs_spacer(head);
	fs_button_accent(head, "Add record", add_record_cb, NULL);

	/* фильтры */
	FormaWidget *filters = fs_box(s.root, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	s.search = forma_input_create(g_app.win, forma_input_config(
		.placeholder = forma_string("search by name..."),
		.background = t->input_bg, .text_color = t->text,
		.placeholder_color = t->text_faint,
		.border.color = t->border_soft, .cursor_color = t->accent,
		.selection_color = t->selection,
		.rounding = forma_rounding(fs_corner()),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(32.0f),
		.padding = forma_padding_xy(10.0f, 0.0f),
		.on_change = search_changed));
	if (!s.search || !forma_widget_add(filters, s.search)) return NULL;
	fs_register_key_blocker(s.search);

	s.cat_spinner = forma_spinner_create(g_app.win, forma_spinner_config(
		.values = forma_spinner_values(CAT_ITEMS, 5),
		.selected = forma_spinner_selection(0),
		.background = t->input_bg, .text_color = t->text,
		.border.color = t->border_soft, .indicator_color = t->text_faint,
		.popup_background = t->card_alt, .popup_border.color = t->border,
		.item_text_color = t->text_dim,
		.item_hover_background = fs_alpha(t->text, 16),
		.item_hover_text_color = t->text,
		.selected_item_background = t->accent_deep,
		.selected_item_text_color = t->text_bright,
		.item_height = forma_metric(26.0f),
		.rounding = forma_rounding(fs_corner()),
		.size.width = forma_size_fixed(168.0f), .size.height = forma_size_fixed(32.0f),
		.padding = forma_padding_xy(10.0f, 0.0f),
		.on_select = cat_selected));
	if (!s.cat_spinner || !forma_widget_add(filters, s.cat_spinner)) return NULL;

	s.status_spinner = forma_spinner_create(g_app.win, forma_spinner_config(
		.values = forma_spinner_values(STATUS_ITEMS, 5),
		.selected = forma_spinner_selection(0),
		.background = t->input_bg, .text_color = t->text,
		.border.color = t->border_soft, .indicator_color = t->text_faint,
		.popup_background = t->card_alt, .popup_border.color = t->border,
		.item_text_color = t->text_dim,
		.item_hover_background = fs_alpha(t->text, 16),
		.item_hover_text_color = t->text,
		.selected_item_background = t->accent_deep,
		.selected_item_text_color = t->text_bright,
		.item_height = forma_metric(26.0f),
		.rounding = forma_rounding(fs_corner()),
		.size.width = forma_size_fixed(150.0f), .size.height = forma_size_fixed(32.0f),
		.padding = forma_padding_xy(10.0f, 0.0f),
		.on_select = status_selected));
	if (!s.status_spinner || !forma_widget_add(filters, s.status_spinner)) return NULL;

	fs_button(filters, "Reset", reset_filters, NULL);

	/* тело: список + детали; тянется на всю оставшуюся высоту экрана */
	FormaWidget *body = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_HORIZONTAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.spacing = forma_spacing(12.0f)));
	if (!body || !forma_widget_add(s.root, body)) return NULL;

	s.list_card = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.spacing = forma_spacing(8.0f)));
	if (!s.list_card || !forma_widget_add(body, s.list_card)) return NULL;
	forma_widget_set_weight(s.list_card, 3.0f);

	s.empty_label = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("Nothing matches the current filters"), .text_color = t->text_faint,
		.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_CENTER, .padding = forma_padding_xy(0.0f, 10.0f)));
	if (!s.empty_label || !forma_widget_add(s.list_card, s.empty_label)) return NULL;
	forma_widget_detach(s.empty_label);

	s.recycler = forma_recycler_create(g_app.win, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.default_item_height = forma_metric(52.0f),
		.background = t->panel, .rounding = forma_rounding(fs_corner() + 2.0f),
		.max_instances = forma_count(96)));
	if (!s.recycler || !forma_widget_add(s.list_card, s.recycler)) return NULL;

	FormaRecyclerTemplate tpl = {
		.template_id = 1,
		.create = row_create,
		.fill = row_fill,
		.bind = row_bind,
		.unbind = row_unbind,
	};
	if (!forma_recycler_add_template(s.recycler, &tpl)) return NULL;

	s.details_card = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(14.0f), .spacing = forma_spacing(10.0f),
		.background = t->card, .rounding = forma_rounding(fs_corner() + 2.0f)));
	if (!s.details_card || !forma_widget_add(body, s.details_card)) return NULL;
	forma_widget_set_weight(s.details_card, 2.0f);

	FormaWidget *det_head = fs_box(s.details_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.det_name = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("No record selected"), .text_color = t->text_bright,
		.size.width = forma_size_fill(),
		.overflow = FORMA_TEXT_OVERFLOW_ELLIPSIS));
	forma_widget_set_font(s.det_name, g_app.font_title);
	forma_widget_add(det_head, s.det_name);
	fs_spacer(det_head);
	s.det_id = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("-"), .text_color = t->text_faint,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_set_font(s.det_id, g_app.font_body);
	forma_widget_add(det_head, s.det_id);

	FormaWidget *chips = fs_box(s.details_card, FORMA_DIRECTION_HORIZONTAL, 6.0f);
	for (int i = 0; i < 4; i++)
		s.det_chips[i] = fs_chip(chips, "-", t->inset, t->text_dim);

	s.det_hint = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("Select a record checkbox to inspect it here."), .text_color = t->text_faint));
	forma_widget_add(s.details_card, s.det_hint);

	FormaWidget *prog_row = fs_box(s.details_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.det_progress_cap = fs_caption(prog_row, "progress");
	s.det_progress_label = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("-"), .text_color = t->text_dim,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_set_font(s.det_progress_label, g_app.font_mono);
	forma_widget_add(prog_row, s.det_progress_label);
	s.det_progress = forma_progress_create(g_app.win, forma_progress_config(
		.min = forma_float(0.0f), .max = forma_float(100.0f), .value = forma_float(0.0f),
		.background = t->inset, .fill_color = t->ok,
		.track_height = forma_metric(8.0f), .rounding = forma_rounding(4.0f),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(8.0f)));
	forma_widget_add(s.details_card, s.det_progress);

	fs_spacer(s.details_card);
	FormaWidget *actions = fs_box(s.details_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.det_actions[0] = fs_button(actions, "Edit", det_edit, NULL);
	s.det_actions[1] = fs_button(actions, "Restart", det_restart, NULL);
	s.det_actions[2] = fs_button_danger(actions, "Remove", det_remove, NULL);

	return s.root;
}

/* ────────────────────────── тема ────────────────────────── */

void fs_workspace_apply_theme(void)
{
	if (!s.root) return;
	const FsTheme *t = fs_theme();
	float r = fs_corner();

	forma_input_set(s.search, forma_input_config(
		.background = t->input_bg, .text_color = t->text,
		.placeholder_color = t->text_faint, .border.color = t->border_soft,
		.cursor_color = t->accent, .selection_color = t->selection,
		.rounding = forma_rounding(r)));
	for (int i = 0; i < 2; i++) {
		FormaWidget *sp = i == 0 ? s.cat_spinner : s.status_spinner;
		forma_spinner_set(sp, forma_spinner_config(
			.background = t->input_bg, .text_color = t->text,
			.border.color = t->border_soft, .indicator_color = t->text_faint,
			.popup_background = t->card_alt, .popup_border.color = t->border,
			.item_text_color = t->text_dim,
			.item_hover_background = fs_alpha(t->text, 16),
			.item_hover_text_color = t->text,
			.selected_item_background = t->accent_deep,
			.selected_item_text_color = t->text_bright));
	}
	forma_recycler_set(s.recycler, forma_recycler_config(
		.background = t->panel, .rounding = forma_rounding(r + 2.0f)));
	forma_box_set(s.details_card, forma_box_config(
		.background = t->card, .rounding = forma_rounding(r + 2.0f)));
	forma_label_set(s.det_name, forma_label_config(.text_color = t->text_bright));
	forma_label_set(s.head_title, forma_label_config(.text_color = t->text_bright));
	forma_label_set(s.det_id, forma_label_config(.text_color = t->text_faint));
	forma_label_set(s.det_hint, forma_label_config(.text_color = t->text_faint));
	forma_label_set(s.empty_label, forma_label_config(.text_color = t->text_faint));
	forma_label_set(s.count_caption, forma_label_config(.text_color = t->text_faint));
	forma_label_set(s.det_progress_cap, forma_label_config(.text_color = t->text_faint));
	forma_label_set(s.det_progress_label, forma_label_config(.text_color = t->text_dim));
	forma_progress_set(s.det_progress, forma_progress_config(
		.background = t->inset, .fill_color = t->ok));
	forma_button_set(s.det_actions[0], forma_button_config(
		.background = t->card_alt, .hover_background = t->border_soft,
		.active_background = t->border, .text_color = t->text));
	forma_button_set(s.det_actions[1], forma_button_config(
		.background = t->card_alt, .hover_background = t->border_soft,
		.active_background = t->border, .text_color = t->text));
	forma_button_set(s.det_actions[2], forma_button_config(
		.background = fs_alpha(t->err, 36), .hover_background = fs_alpha(t->err, 64),
		.active_background = t->err, .text_color = t->err,
		.hover_text_color = t->err, .active_text_color = t->on_accent));

	fs_workspace_refresh();
}
