/* FORMA STUDIO — общие конструкторы виджетов (ui kit). */
#include "app.h"

FormaWidget *fs_box(FormaWidget *parent, FormaBoxDirection dir, float spacing)
{
	FormaWidget *b = forma_box_create(g_app.win, forma_box_config(
		.direction = forma_box_direction(dir),
		.width = forma_size_fill(), .height = forma_size_auto(),
		.spacing = forma_spacing(spacing)));
	if (b) forma_widget_add(parent, b);
	return b;
}

FormaWidget *fs_box_ex(FormaWidget *parent, FormaBoxDirection dir, float spacing, float padding)
{
	FormaWidget *b = forma_box_create(g_app.win, forma_box_config(
		.direction = forma_box_direction(dir),
		.width = forma_size_fill(), .height = forma_size_auto(),
		.spacing = forma_spacing(spacing), .padding = forma_padding(padding)));
	if (b) forma_widget_add(parent, b);
	return b;
}

/* Карточка: вертикальный Box с фоном и скруглением; тянется на всю ширину
 * колонки, в горизонтальном ряду делит ширину по weight. */
FormaWidget *fs_card(FormaWidget *parent, float padding, float radius)
{
	FormaWidget *b = forma_box_create(g_app.win, forma_box_config(
		.direction = forma_box_direction(FORMA_BOX_VERTICAL),
		.width = forma_size_fill(), .height = forma_size_auto(),
		.spacing = forma_spacing(8.0f), .padding = forma_padding(padding),
		.background = fs_theme()->card, .radius = forma_metric(radius)));
	if (b) forma_widget_add(parent, b);
	return b;
}

FormaWidget *fs_spacer(FormaWidget *parent)
{
	FormaWidget *b = forma_box_create(g_app.win, forma_box_config(
		.direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
		.width = forma_size_fill(), .height = forma_size_fill()));
	if (b) forma_widget_add(parent, b);
	return b;
}

FormaWidget *fs_fixed_spacer(FormaWidget *parent, bool horizontal, float size)
{
	FormaWidget *b = forma_box_create(g_app.win, forma_box_config(
		.direction = forma_box_direction(FORMA_BOX_HORIZONTAL),
		.width = horizontal ? forma_size_fixed(size) : forma_size_auto(),
		.height = horizontal ? forma_size_auto() : forma_size_fixed(size)));
	if (b) forma_widget_add(parent, b);
	return b;
}

FormaWidget *fs_label(FormaWidget *parent, const char *text, FormaColor color)
{
	FormaWidget *l = forma_label_create(g_app.win, forma_label_config(
		.text = text, .text_color = color));
	if (l) forma_widget_add(parent, l);
	return l;
}

FormaWidget *fs_caption(FormaWidget *parent, const char *text)
{
	FormaWidget *l = forma_label_create(g_app.win, forma_label_config(
		.text = text, .text_color = fs_theme()->text_faint));
	if (l) {
		forma_widget_set_font(l, g_app.font_body);
		forma_widget_add(parent, l);
	}
	return l;
}

FormaWidget *fs_heading(FormaWidget *parent, const char *text)
{
	FormaWidget *l = forma_label_create(g_app.win, forma_label_config(
		.text = text, .text_color = fs_theme()->text_bright));
	if (l) {
		forma_widget_set_font(l, g_app.font_title);
		forma_widget_add(parent, l);
	}
	return l;
}

FormaWidget *fs_metric_label(FormaWidget *parent, const char *text)
{
	FormaWidget *l = forma_label_create(g_app.win, forma_label_config(
		.text = text, .text_color = fs_theme()->text_bright));
	if (l) {
		forma_widget_set_font(l, g_app.font_hero);
		forma_widget_add(parent, l);
	}
	return l;
}

FormaWidget *fs_button(FormaWidget *parent, const char *text, FormaButtonClickFn cb, void *ud)
{
	const FsTheme *t = fs_theme();
	FormaWidget *b = forma_button_create(g_app.win, forma_button_config(
		.text = text, .on_click = cb, .userdata = ud,
		.background = t->card_alt, .hover_background = t->border_soft,
		.active_background = t->border,
		.text_color = t->text,
		.height = forma_size_fixed(30.0f),
		.padding_x = forma_metric(14.0f), .padding_y = forma_metric(6.0f),
		.radius = forma_metric(fs_corner())));
	if (b) forma_widget_add(parent, b);
	return b;
}

FormaWidget *fs_button_accent(FormaWidget *parent, const char *text, FormaButtonClickFn cb, void *ud)
{
	const FsTheme *t = fs_theme();
	FormaWidget *b = forma_button_create(g_app.win, forma_button_config(
		.text = text, .on_click = cb, .userdata = ud,
		.background = t->accent, .hover_background = t->accent_dim,
		.active_background = t->accent_deep,
		.text_color = t->on_accent,
		.height = forma_size_fixed(30.0f),
		.padding_x = forma_metric(14.0f), .padding_y = forma_metric(6.0f),
		.radius = forma_metric(fs_corner())));
	if (b) forma_widget_add(parent, b);
	return b;
}

FormaWidget *fs_button_danger(FormaWidget *parent, const char *text, FormaButtonClickFn cb, void *ud)
{
	const FsTheme *t = fs_theme();
	FormaWidget *b = forma_button_create(g_app.win, forma_button_config(
		.text = text, .on_click = cb, .userdata = ud,
		.background = fs_alpha(t->err, 36), .hover_background = fs_alpha(t->err, 64),
		.active_background = t->err,
		.hover_text_color = t->err, .active_text_color = t->on_accent,
		.text_color = t->err,
		.height = forma_size_fixed(30.0f),
		.padding_x = forma_metric(14.0f), .padding_y = forma_metric(6.0f),
		.radius = forma_metric(fs_corner())));
	if (b) forma_widget_add(parent, b);
	return b;
}

FormaWidget *fs_chip(FormaWidget *parent, const char *text, FormaColor bg, FormaColor fg)
{
	FormaWidget *l = forma_label_create(g_app.win, forma_label_config(
		.text = text, .text_color = fg, .background = bg,
		.alignment = FORMA_TEXT_ALIGN_CENTER,
		.vertical_alignment = FORMA_TEXT_VERTICAL_ALIGN_MIDDLE,
		.padding_x = forma_metric(8.0f), .padding_y = forma_metric(3.0f),
		.radius = forma_metric(fs_corner())));
	if (l) {
		forma_widget_set_font(l, g_app.font_body);
		forma_widget_add(parent, l);
	}
	return l;
}
