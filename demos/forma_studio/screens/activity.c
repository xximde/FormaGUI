/* FORMA STUDIO — экран Activity: журнал событий с фильтром и генератором. */
#include "../app.h"

#include <stdio.h>
#include <string.h>

#define ACT_MAX_SLOTS 128

typedef struct {
	FormaWidget *root;
	FormaWidget *chip;
	FormaWidget *msg, *src, *ago;
} FsActSlot;

static struct {
	FormaWidget *root;
	FormaWidget *head_title;
	FormaWidget *filter_spinner, *count_cap, *empty_label;
	FormaWidget *list_card, *recycler;
	FormaWidget *sample_btn, *clear_btn;
	int map[256];
	int map_count;
	FsActSlot slots[ACT_MAX_SLOTS];
	unsigned rng;
	int sample_seq;
	char count_buf[64];
} s;

static const char *const SEV_ITEMS[] = {
	"All severities", "INFO", "OK", "WARN", "ERR"
};

static const char *const SAMPLE_SOURCES[] = {
	"workspace", "appearance", "components", "system", "recycler"
};

/* ────────────────────────── шаблон строки ────────────────────────── */

static FsActSlot *slot_of_root(FormaWidget *root)
{
	for (int i = 0; i < ACT_MAX_SLOTS; i++)
		if (s.slots[i].root == root) return &s.slots[i];
	return NULL;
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
	FsActSlot *slot = NULL;
	for (int i = 0; i < ACT_MAX_SLOTS; i++) {
		if (!s.slots[i].root) { slot = &s.slots[i]; break; }
	}
	if (!slot) return;
	memset(slot, 0, sizeof(*slot));
	slot->root = root;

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

	slot->msg = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string(""), .text_color = fs_theme()->text,
		.size.width = forma_size_fill(),
		.overflow = FORMA_TEXT_OVERFLOW_ELLIPSIS,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	if (slot->msg) forma_widget_add(root, slot->msg);

	slot->src = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string(""), .text_color = fs_theme()->text_faint,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	if (slot->src) {
		forma_widget_set_font(slot->src, g_app.font_body);
		forma_widget_add(root, slot->src);
	}

	slot->ago = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string(""), .text_color = fs_theme()->text_faint,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	if (slot->ago) {
		forma_widget_set_font(slot->ago, g_app.font_body);
		forma_widget_add(root, slot->ago);
	}
}

static void row_bind(FormaWidget *root, uint64_t index, void *userdata)
{
	(void)userdata;
	FsActSlot *slot = slot_of_root(root);
	if (!slot || index >= (uint64_t)s.map_count) return;
	const FsEntry *e = &g_app.act.entries[s.map[index]];
	const FsTheme *t = fs_theme();

	FormaColor bg, fg;
	fs_severity_colors(e->severity, &bg, &fg);
	if (slot->chip)
		forma_label_set(slot->chip, forma_label_config(
			.text = forma_string(FS_SEVERITY_NAMES[e->severity]), .text_color = fg, .background = bg));
	if (slot->msg)
		forma_label_set(slot->msg, forma_label_config(
			.text = forma_string(e->message), .text_color = t->text));
	if (slot->src)
		forma_label_set(slot->src, forma_label_config(
			.text = forma_string(e->source), .text_color = t->text_faint));
	if (slot->ago)
		forma_label_set(slot->ago, forma_label_config(
			.text = forma_string(fs_time_ago(e->at)), .text_color = t->text_faint));
}

static void row_unbind(FormaWidget *root, uint64_t index, void *userdata)
{
	(void)root; (void)index; (void)userdata;
}

/* ────────────────────────── колбэки ────────────────────────── */

static void sev_selected(FormaWidget *w, size_t index, const char *value, void *ud)
{
	(void)w; (void)value; (void)ud;
	g_app.act.filter_severity = index == 0 ? ACT_SEV_COUNT : (int)index - 1;
	fs_activity_refresh();
	fs_shell_set_status("activity filter: %s", SEV_ITEMS[index]);
}

static void clear_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	g_app.act.count = 0;
	g_app.act.head = 0;
	fs_shell_update_badge();
	fs_activity_refresh();
	fs_activity_push(&g_app.act, ACT_INFO, "activity", "journal cleared");
	fs_shell_update_badge();
	fs_activity_refresh();
	fs_shell_set_status("journal cleared");
}

static void sample_cb(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	s.rng = s.rng * 1664525u + 1013904223u;
	s.sample_seq++;
	static const FsSeverity sev_table[4] = { ACT_INFO, ACT_OK, ACT_WARN, ACT_ERR };
	/* чаще INFO/OK, реже WARN/ERR */
	FsSeverity sev = (s.rng % 10) < 6 ? (s.rng % 2 ? ACT_INFO : ACT_OK)
		: sev_table[2 + (s.rng % 2)];
	const char *source = SAMPLE_SOURCES[s.rng % 5];
	const char *message;
	switch (s.rng % 5) {
	case 0: message = "sync cycle finished without errors"; break;
	case 1: message = "record heartbeat latency nominal"; break;
	case 2: message = "retry policy tightened for edge nodes"; break;
	case 3: message = "snapshot rendered, frame budget met"; break;
	default: message = "template pool reused without re-fill"; break;
	}
	fs_activity_push(&g_app.act, sev, source, "%s (sample #%d)", message, s.sample_seq);
	fs_shell_update_badge();
	fs_activity_refresh();
	fs_shell_set_status("sample event: %s", FS_SEVERITY_NAMES[sev]);
}

/* ────────────────────────── обновление ────────────────────────── */

void fs_activity_refresh(void)
{
	if (!s.recycler) return;
	FsActivity *act = &g_app.act;
	s.map_count = 0;
	for (int i = 0; i < act->count && s.map_count < 256; i++) {
		int slot = (act->head - act->count + i + 512) % 256;
		if (act->filter_severity < ACT_SEV_COUNT &&
			act->entries[slot].severity != (FsSeverity)act->filter_severity) continue;
		s.map[s.map_count++] = slot;
	}
	forma_recycler_set_count(s.recycler, (uint64_t)s.map_count);
	forma_recycler_refresh(s.recycler);

	snprintf(s.count_buf, sizeof s.count_buf, "entries: %d of %d",
		s.map_count, act->count);
	forma_label_set(s.count_cap, forma_label_config(.text = forma_string(s.count_buf)));
	if (s.map_count == 0) {
		if (forma_widget_is_detached(s.empty_label))
			forma_widget_attach(s.empty_label);
	} else if (!forma_widget_is_detached(s.empty_label)) {
		forma_widget_detach(s.empty_label);
	}
}

/* ────────────────────────── построение ────────────────────────── */

FormaWidget *fs_activity_build(FormaWidget *host)
{
	memset(&s, 0, sizeof s);
	s.rng = 0xAC71FEEDu;
	const FsTheme *t = fs_theme();
	float r = fs_corner();

	s.root = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(16.0f), .spacing = forma_spacing(12.0f)));
	if (!s.root || !forma_widget_add(host, s.root)) return NULL;

	FormaWidget *head = fs_box(s.root, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	s.head_title = fs_heading(head, "Activity");
	s.count_cap = fs_caption(head, "");
	fs_spacer(head);
	s.filter_spinner = forma_spinner_create(g_app.win, forma_spinner_config(
		.values = forma_spinner_values(SEV_ITEMS, 5),
		.selected = forma_spinner_selection(0),
		.background = t->input_bg, .text_color = t->text,
		.border.color = t->border_soft, .indicator_color = t->text_faint,
		.popup_background = t->card_alt, .popup_border.color = t->border,
		.item_text_color = t->text_dim,
		.item_hover_background = fs_alpha(t->text, 16),
		.item_hover_text_color = t->text,
		.selected_item_background = t->accent_deep,
		.selected_item_text_color = t->text_bright,
		.item_height = forma_metric(26.0f), .max_visible_items = forma_count(5),
		.rounding = forma_rounding(r), .size.width = forma_size_fixed(180.0f),
		.size.height = forma_size_fixed(32.0f), .padding = forma_padding_xy(10.0f, 0.0f),
		.on_select = sev_selected));
	if (!s.filter_spinner || !forma_widget_add(head, s.filter_spinner)) return NULL;
	s.sample_btn = fs_button(head, "Sample event", sample_cb, NULL);
	s.clear_btn = fs_button_danger(head, "Clear journal", clear_cb, NULL);

	/* список */
	s.list_card = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.spacing = forma_spacing(8.0f)));
	if (!s.list_card || !forma_widget_add(s.root, s.list_card)) return NULL;

	s.empty_label = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("Journal is empty - generate a sample event or interact with screens"),
		.text_color = t->text_faint,
		.horizontal_alignment = FORMA_HORIZONTAL_ALIGN_CENTER, .padding = forma_padding_xy(0.0f, 10.0f)));
	if (!s.empty_label || !forma_widget_add(s.list_card, s.empty_label)) return NULL;

	s.recycler = forma_recycler_create(g_app.win, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.default_item_height = forma_metric(48.0f),
		.background = t->panel, .rounding = forma_rounding(r + 2.0f),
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

	fs_activity_refresh();
	return s.root;
}

/* ────────────────────────── тема ────────────────────────── */

void fs_activity_apply_theme(void)
{
	if (!s.root) return;
	const FsTheme *t = fs_theme();
	float r = fs_corner();

	forma_box_set(s.root, forma_box_config(.padding = forma_padding(16.0f)));
	forma_label_set(s.head_title, forma_label_config(.text_color = t->text_bright));
	forma_recycler_set(s.recycler, forma_recycler_config(
		.background = t->panel, .rounding = forma_rounding(r + 2.0f)));
	forma_label_set(s.empty_label, forma_label_config(.text_color = t->text_faint));
	forma_label_set(s.count_cap, forma_label_config(.text_color = t->text_faint));
	forma_spinner_set(s.filter_spinner, forma_spinner_config(
		.background = t->input_bg, .text_color = t->text,
		.border.color = t->border_soft, .indicator_color = t->text_faint,
		.popup_background = t->card_alt, .popup_border.color = t->border,
		.item_text_color = t->text_dim,
		.item_hover_background = fs_alpha(t->text, 16),
		.item_hover_text_color = t->text,
		.selected_item_background = t->accent_deep,
		.selected_item_text_color = t->text_bright));
	forma_button_set(s.sample_btn, forma_button_config(
		.background = t->card_alt, .hover_background = t->border_soft,
		.active_background = t->border, .text_color = t->text));
	forma_button_set(s.clear_btn, forma_button_config(
		.background = fs_alpha(t->err, 36), .hover_background = fs_alpha(t->err, 64),
		.active_background = t->err, .text_color = t->err,
		.hover_text_color = t->err, .active_text_color = t->on_accent));

	fs_activity_refresh();
}
