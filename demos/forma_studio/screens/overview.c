/* FORMA STUDIO — экран Overview: hero, живые метрики, статус, quick actions. */
#include "../app.h"

#include <stdio.h>
#include <string.h>

typedef struct {
	FormaWidget *card;
	FormaWidget *name;
	FormaWidget *value;
	FormaWidget *delta;
	FormaWidget *bar;
	int base_load;
} FsMetricCard;

static struct {
	FormaWidget *root;
	FormaWidget *scroll;
	FormaWidget *head_title, *head_sub, *journal_cap, *health_cap;
	FormaWidget *hero, *hero_image, *hero_title, *hero_sub, *hero_actions_row;
	FormaWidget *btn_new, *btn_sync, *btn_theme, *btn_effect;
	FsMetricCard metrics[4];
	FormaWidget *act_card, *act_title;
	FormaWidget *act_rows[5];      /* HBox: chip + message + spacer + ago */
	FormaWidget *act_chips[5];
	FormaWidget *act_msgs[5];
	FormaWidget *act_agos[5];
	FormaWidget *ws_card, *ws_title;
	FormaWidget *ws_counts[WS_STATUS_COUNT];
	FormaWidget *ws_count_labels[WS_STATUS_COUNT];
	FormaWidget *ws_progress, *ws_progress_label;
	FormaWidget *btn_open_ws;
	char value_bufs[4][16];
	char delta_bufs[4][16];
	char count_bufs[WS_STATUS_COUNT][8];
	char overall_buf[16];
	float loads[4];
} s;

/* ────────────────────────── действия ────────────────────────── */

static void act_open_ws(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	fs_navigate(FS_SCREEN_WORKSPACE);
}

static void act_new_record(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	fs_open_dialog_add();
}

static void act_sync_all(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	int n = 0;
	for (int i = 0; i < g_app.ws.count; i++) {
		FsRecord *r = &g_app.ws.items[i];
		if (r->status != WS_SYNCING) {
			r->status = WS_SYNCING;
			r->progress = 0;
			n++;
		}
	}
	fs_workspace_refresh();
	fs_activity_push(&g_app.act, ACT_WARN, "workspace", "sync cycle requested for %d records", n);
	fs_shell_update_badge();
	fs_shell_set_status("sync cycle: %d records", n);
}

static void act_next_theme(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	FsThemeId next = (FsThemeId)((fs_theme_id() + 1) % FS_THEME_COUNT);
	fs_set_theme(next);
	fs_apply_theme_all();
	fs_workspace_refresh();
	fs_activity_refresh();
	fs_activity_push(&g_app.act, ACT_INFO, "appearance", "theme switched to %s", FS_THEME_NAMES[next]);
	fs_shell_update_badge();
	fs_shell_set_status("theme: %s", FS_THEME_NAMES[next]);
}

static void act_toggle_effects(FormaWidget *w, void *ud)
{
	(void)w; (void)ud;
	fs_set_effects_enabled(!fs_effects_enabled());
	fs_overview_apply_theme();
	fs_shell_set_status("effects: %s", fs_effects_enabled() ? "on" : "off");
}

/* ────────────────────────── построение ────────────────────────── */

static void build_metric_card(FormaWidget *parent, int idx, const char *name, int base)
{
	FsMetricCard *m = &s.metrics[idx];
	m->base_load = base;
	m->card = fs_card(parent, 14.0f, fs_corner() + 2.0f);
	forma_widget_set_dimensions(m->card, (FormaDimensions){
		.width = forma_size_fill(), .height = forma_size_auto()});
	forma_widget_set_weight(m->card, 1.0f);

	FormaWidget *row = fs_box(m->card, FORMA_DIRECTION_HORIZONTAL, 6.0f);
	m->name = fs_caption(row, name);
	fs_spacer(row);
	m->delta = fs_chip(row, "+0%", forma_color_rgba(0, 0, 0, 0), fs_theme()->ok);

	m->value = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("0"), .text_color = fs_theme()->text_bright));
	forma_widget_set_font(m->value, g_app.font_hero);
	forma_widget_add(m->card, m->value);

	FormaWidget *bar_row = fs_box(m->card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	m->bar = forma_progress_create(g_app.win, forma_progress_config(
		.min = forma_float(0.0f), .max = forma_float(100.0f),
		.value = forma_float((float)base),
		.background = fs_theme()->inset, .fill_color = fs_theme()->accent,
		.track_height = forma_metric(6.0f), .rounding = forma_rounding(3.0f),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(6.0f)));
	forma_widget_add(bar_row, m->bar);

	s.loads[idx] = (float)base;	snprintf(s.value_bufs[idx], sizeof s.value_bufs[idx], "%d", base);
	forma_label_set(m->value, forma_label_config(.text = forma_string(s.value_bufs[idx])));
}

FormaWidget *fs_overview_build(FormaWidget *host)
{
	memset(&s, 0, sizeof s);

	s.root = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(16.0f), .spacing = forma_spacing(14.0f)));
	if (!s.root || !forma_widget_add(host, s.root)) return NULL;

	/* заголовок + quick actions */
	FormaWidget *head = fs_box(s.root, FORMA_DIRECTION_HORIZONTAL, 10.0f);
	s.head_title = fs_heading(head, "Overview");
	FormaWidget *head_col = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_auto(), .size.height = forma_size_auto(),
		.spacing = forma_spacing(1.0f)));
	forma_widget_add(head, head_col);
	s.head_sub = fs_caption(head_col, "live snapshot of the synthetic estate");
	fs_spacer(head);
	s.btn_new = fs_button_accent(head, "New record", act_new_record, NULL);
	s.btn_sync = fs_button(head, "Sync all", act_sync_all, NULL);
	s.btn_theme = fs_button(head, "Next theme", act_next_theme, NULL);
	s.btn_effect = fs_button(head, "Toggle effects", act_toggle_effects, NULL);

	/* hero: баннер-изображение + строка действий */
	s.hero = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.spacing = forma_spacing(0.0f),
		.background = fs_theme()->card, .rounding = forma_rounding(fs_corner() + 4.0f),
		.effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(18.0f)))));
	if (!s.hero || !forma_widget_add(s.root, s.hero)) return NULL;

	char hero_path[1024];
	s.hero_image = forma_image_create(g_app.win, forma_image_config(
		.source = forma_image_load(g_app.win, fs_asset_path("forma_studio/assets/hero_nebula.png", hero_path, sizeof hero_path)),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(168.0f),
		.fit = FORMA_IMAGE_FIT_COVER));
	if (s.hero_image) forma_widget_add(s.hero, s.hero_image);

	FormaWidget *hero_body = forma_box_create(g_app.win, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_auto(),
		.padding = forma_padding(16.0f), .spacing = forma_spacing(6.0f)));
	forma_widget_add(s.hero, hero_body);

	s.hero_title = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("Synthetic control center"), .text_color = fs_theme()->text_bright));
	forma_widget_set_font(s.hero_title, g_app.font_title);
	forma_widget_add(hero_body, s.hero_title);
	s.hero_sub = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("96 managed records across 4 regions - all state is local and in-memory"),
		.text_color = fs_theme()->text_dim));
	forma_widget_add(hero_body, s.hero_sub);
	s.hero_actions_row = fs_box(hero_body, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.btn_open_ws = fs_button(s.hero_actions_row, "Open workspace", act_open_ws, NULL);

	/* метрики */
	FormaWidget *metrics = fs_box(s.root, FORMA_DIRECTION_HORIZONTAL, 12.0f);
	build_metric_card(metrics, 0, "SERVICES ONLINE", 92);
	build_metric_card(metrics, 1, "MEAN LOAD", 47);
	build_metric_card(metrics, 2, "SYNC QUEUE", 8);
	build_metric_card(metrics, 3, "UPTIME, DAYS", 213);

	/* нижний ряд: activity + workspace status */
	FormaWidget *bottom = fs_box(s.root, FORMA_DIRECTION_HORIZONTAL, 12.0f);

	s.act_card = fs_card(bottom, 14.0f, fs_corner() + 2.0f);
	forma_widget_set_weight(s.act_card, 2.0f);
	FormaWidget *act_head = fs_box(s.act_card, FORMA_DIRECTION_HORIZONTAL, 6.0f);
	s.act_title = fs_label(act_head, "Recent activity", fs_theme()->text);
	fs_spacer(act_head);
	s.journal_cap = fs_caption(act_head, "journal");
	for (int i = 0; i < 5; i++) {
		FormaWidget *row = fs_box(s.act_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
		s.act_rows[i] = row;
		s.act_chips[i] = fs_chip(row, "-", forma_color_rgba(0, 0, 0, 0), fs_theme()->text_dim);
		s.act_msgs[i] = forma_label_create(g_app.win, forma_label_config(
			.text = forma_string("-"), .text_color = fs_theme()->text_dim,
			.size.width = forma_size_fill(),
			.overflow = FORMA_TEXT_OVERFLOW_ELLIPSIS,
			.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_add(row, s.act_msgs[i]);
		s.act_agos[i] = forma_label_create(g_app.win, forma_label_config(
			.text = forma_string("-"), .text_color = fs_theme()->text_faint,
			.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
		forma_widget_set_font(s.act_agos[i], g_app.font_body);
		forma_widget_add(row, s.act_agos[i]);
	}

	s.ws_card = fs_card(bottom, 14.0f, fs_corner() + 2.0f);
	forma_widget_set_weight(s.ws_card, 1.0f);
	FormaWidget *ws_head = fs_box(s.ws_card, FORMA_DIRECTION_HORIZONTAL, 6.0f);
	s.ws_title = fs_label(ws_head, "Estate status", fs_theme()->text);
	fs_spacer(ws_head);
	for (int i = 0; i < WS_STATUS_COUNT; i++) {
		FormaWidget *row = fs_box(s.ws_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
		FormaColor bg, fg;
		fs_status_colors((FsItemStatus)i, &bg, &fg);
		s.ws_counts[i] = fs_chip(row, FS_STATUS_NAMES[i], bg, fg);
		s.ws_count_labels[i] = forma_label_create(g_app.win, forma_label_config(
			.text = forma_string("0"), .text_color = fs_theme()->text));
		forma_widget_set_font(s.ws_count_labels[i], g_app.font_mono);
		forma_widget_add(row, s.ws_count_labels[i]);
	}
	fs_fixed_spacer(s.ws_card, false, 4.0f);
	FormaWidget *overall_row = fs_box(s.ws_card, FORMA_DIRECTION_HORIZONTAL, 8.0f);
	s.health_cap = fs_caption(overall_row, "health");
	s.ws_progress_label = forma_label_create(g_app.win, forma_label_config(
		.text = forma_string("0%"), .text_color = fs_theme()->text_dim,
		.vertical_alignment = FORMA_VERTICAL_ALIGN_CENTER));
	forma_widget_set_font(s.ws_progress_label, g_app.font_mono);
	forma_widget_add(overall_row, s.ws_progress_label);
	s.ws_progress = forma_progress_create(g_app.win, forma_progress_config(
		.min = forma_float(0.0f), .max = forma_float(100.0f), .value = forma_float(0.0f),
		.background = fs_theme()->inset, .fill_color = fs_theme()->ok,
		.track_height = forma_metric(8.0f), .rounding = forma_rounding(4.0f),
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(8.0f)));
	forma_widget_add(s.ws_card, s.ws_progress);

	fs_overview_tick();
	return s.root;
}

/* ────────────────────────── живые данные ────────────────────────── */

void fs_overview_tick(void)
{
	if (!s.root) return;

	/* метрики дрейфуют вокруг базовых значений */
	for (int i = 0; i < 4; i++) {
		FsMetricCard *m = &s.metrics[i];
		float wave = (i % 2 == 0 ? 1.0f : -1.0f) * g_app.hero_pulse * 6.0f;
		float load = (float)m->base_load + wave + (float)((i * 37 + (int)(g_app.hero_pulse * 40)) % 7) - 3.0f;
		s.loads[i] = load;
		snprintf(s.value_bufs[i], sizeof s.value_bufs[i], "%.0f", load);
		forma_label_set(m->value, forma_label_config(.text = forma_string(s.value_bufs[i])));
		snprintf(s.delta_bufs[i], sizeof s.delta_bufs[i], "%+.0f%%", load - (float)m->base_load);
		forma_label_set(m->delta, forma_label_config(
			.text = forma_string(s.delta_bufs[i]),
			.text_color = load >= (float)m->base_load ? fs_theme()->ok : fs_theme()->warn));
		forma_progress_set(m->bar, forma_progress_config(.value = forma_float(load)));
	}

	/* последние 5 событий журнала */
	const FsActivity *act = &g_app.act;
	for (int i = 0; i < 5; i++) {
		/* journal хранится кольцом: последние записи - с конца */
		int slot = (act->head - 1 - i + 512) % 256;
		bool visible = i < act->count;
		if (!visible) {
			if (!forma_widget_is_detached(s.act_rows[i]))
				forma_widget_detach(s.act_rows[i]);
			continue;
		}
		if (forma_widget_is_detached(s.act_rows[i]))
			forma_widget_attach(s.act_rows[i]);
		const FsEntry *e = &act->entries[slot];
		FormaColor bg, fg;
		fs_severity_colors(e->severity, &bg, &fg);
		forma_label_set(s.act_chips[i], forma_label_config(
			.text = forma_string(FS_SEVERITY_NAMES[e->severity]), .text_color = fg, .background = bg));
		forma_label_set(s.act_msgs[i], forma_label_config(.text = forma_string(e->message)));
		forma_label_set(s.act_agos[i], forma_label_config(.text = forma_string(fs_time_ago(e->at))));
	}

	/* статус estate */
	int counts[WS_STATUS_COUNT] = {0};
	for (int i = 0; i < g_app.ws.count; i++)
		counts[g_app.ws.items[i].status]++;
	int healthy = counts[WS_HEALTHY];
	for (int i = 0; i < WS_STATUS_COUNT; i++) {
		snprintf(s.count_bufs[i], sizeof s.count_bufs[i], "%d", counts[i]);
		forma_label_set(s.ws_count_labels[i], forma_label_config(.text = forma_string(s.count_bufs[i])));
	}
	float health = g_app.ws.count
		? 100.0f * (float)(healthy + counts[WS_SYNCING]) / (float)g_app.ws.count
		: 0.0f;
	snprintf(s.overall_buf, sizeof s.overall_buf, "%.0f%%", health);
	forma_label_set(s.ws_progress_label, forma_label_config(.text = forma_string(s.overall_buf)));
	forma_progress_set(s.ws_progress, forma_progress_config(.value = forma_float(health)));
}

/* ────────────────────────── тема ────────────────────────── */

void fs_overview_apply_theme(void)
{
	if (!s.root) return;
	const FsTheme *t = fs_theme();
	float r = fs_corner();

	forma_box_set(s.root, forma_box_config(.padding = forma_padding(16.0f)));
	forma_box_set(s.hero, forma_box_config(
		.background = t->card, .rounding = forma_rounding(r + 4.0f),
		.effects = fs_effects_enabled()
			? forma_effects(forma_effect_gauss_backdrop(forma_metric(18.0f)))
			: forma_effects_clear()));
	forma_label_set(s.hero_title, forma_label_config(.text_color = t->text_bright));
	forma_label_set(s.head_title, forma_label_config(.text_color = t->text_bright));
	forma_label_set(s.hero_sub, forma_label_config(.text_color = t->text_dim));

	forma_button_set(s.btn_new, forma_button_config(
		.background = t->accent, .hover_background = t->accent_dim,
		.active_background = t->accent_deep, .text_color = t->on_accent));
	forma_button_set(s.btn_sync, forma_button_config(
		.background = t->card_alt, .hover_background = t->border_soft,
		.active_background = t->border, .text_color = t->text));
	forma_button_set(s.btn_theme, forma_button_config(
		.background = t->card_alt, .hover_background = t->border_soft,
		.active_background = t->border, .text_color = t->text));
	forma_button_set(s.btn_effect, forma_button_config(
		.background = t->card_alt, .hover_background = t->border_soft,
		.active_background = t->border, .text_color = t->text));
	forma_button_set(s.btn_open_ws, forma_button_config(
		.background = t->accent_deep, .hover_background = t->accent_dim,
		.active_background = t->accent, .text_color = t->text_bright));

	for (int i = 0; i < 4; i++) {
		FsMetricCard *m = &s.metrics[i];
		forma_box_set(m->card, forma_box_config(
			.background = t->card, .rounding = forma_rounding(r + 2.0f)));
		forma_label_set(m->name, forma_label_config(.text_color = t->text_faint));
		forma_label_set(m->value, forma_label_config(.text_color = t->text_bright));
		forma_progress_set(m->bar, forma_progress_config(
			.background = t->inset, .fill_color = t->accent));
	}

	forma_box_set(s.act_card, forma_box_config(.background = t->card, .rounding = forma_rounding(r + 2.0f)));
	forma_label_set(s.act_title, forma_label_config(.text_color = t->text));
	forma_label_set(s.head_sub, forma_label_config(.text_color = t->text_faint));
	forma_label_set(s.journal_cap, forma_label_config(.text_color = t->text_faint));
	forma_label_set(s.health_cap, forma_label_config(.text_color = t->text_faint));
	for (int i = 0; i < 5; i++) {
		forma_label_set(s.act_msgs[i], forma_label_config(.text_color = t->text_dim));
		forma_label_set(s.act_agos[i], forma_label_config(.text_color = t->text_faint));
	}
	forma_box_set(s.ws_card, forma_box_config(.background = t->card, .rounding = forma_rounding(r + 2.0f)));
	forma_label_set(s.ws_title, forma_label_config(.text_color = t->text));
	for (int i = 0; i < WS_STATUS_COUNT; i++) {
		FormaColor bg, fg;
		fs_status_colors((FsItemStatus)i, &bg, &fg);
		forma_label_set(s.ws_counts[i], forma_label_config(.text_color = fg, .background = bg));
		forma_label_set(s.ws_count_labels[i], forma_label_config(.text_color = t->text));
	}
	forma_label_set(s.ws_progress_label, forma_label_config(.text_color = t->text_dim));
	forma_progress_set(s.ws_progress, forma_progress_config(
		.background = t->inset, .fill_color = t->ok));

	fs_overview_tick();
}
