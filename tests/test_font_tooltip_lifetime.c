/*
 * MEM-01: уничтожение шрифта обязано снять ссылку window->tooltip_style.font.
 *
 * forma_font_destroy зачищает все персистентные ссылки на шрифт (window->font,
 * widget->font владельца и спутников группы, measure-кэш, кэш вариантов), но
 * реестр tooltip не покрывался: стиль окна остаётся с висячим FormaFont*, а
 * следующий показ панели читает font->window и font->platform
 * (forma_tooltip_apply_label_style -> forma_widget_set_font).
 *
 * Проверяется: после публичного уничтожения шрифта `tooltip_style.font == NULL`,
 * остальные свойства стиля (цвета, радиус, padding, max_width, delay_ms,
 * font_size) сохранены как заданные, повторный показ тултипа безопасен и
 * использует шрифт окна по умолчанию; уничтожение второго шрифта не оставляет
 * новых ссылок в стиле.
 */
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/forma_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_font_tooltip_lifetime: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static void push_motion(float x, float y) {
	SDL_Event event;
	SDL_zero(event);
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.x = x;
	event.motion.y = y;
	SDL_PushEvent(&event);
}

int main(void) {
	setvbuf(stdout, NULL, _IONBF, 0);

	FormaWindow *window = forma_window_create(
		forma_window_config(.width = 640, .height = 400, .title = "font-tooltip-lifetime"));
	CHECK(window != NULL);

	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	FormaFont *fallback = forma_font_load(window, "fonts/sharetech.otf", 16.0f);
	CHECK(font != NULL && fallback != NULL);
	CHECK(forma_window_set_font(window, font));

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.width = forma_size_fill(), .height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	FormaWidget *button = forma_button_create(window, forma_button_config(
		.text = "hover me", .width = forma_size_fill(), .height = forma_size_fixed(60.0f)));
	CHECK(root != NULL && button != NULL);
	CHECK(forma_widget_add(root, button));
	CHECK(forma_window_set_root(window, root));
	CHECK(forma_widget_set_tooltip(button, "dangling font probe"));

	FormaTooltipStyle style;
	memset(&style, 0, sizeof(style));
	style.forma_reserved = false;
	style.font = font;
	style.font_size = forma_metric(22.0f);
	style.padding = forma_metric(9.0f);
	style.radius = forma_metric(4.0f);
	style.max_width = forma_metric(240.0f);
	style.delay_ms = forma_metric(0.0f);
	style.background = forma_rgb(11, 22, 33);
	style.text_color = forma_rgb(44, 55, 66);
	CHECK(forma_window_set_tooltip_style(window, &style));
	CHECK(window->tooltip_style.font == font);

	/* Кадр формирует hit-регионы, движение + кадры доводят панель до показа. */
	push_motion(100.0f, 30.0f);
	for (int i = 0; i < 10; i++) forma_window_render(window);

	/* Легальная публичная последовательность: шрифт стиля уничтожается. */
	CHECK(forma_font_destroy(font));

	/* Ссылка стиля снята... */
	CHECK(window->tooltip_style.font == NULL);
	/* ...остальные свойства не тронуты. */
	FormaTooltipStyle after;
	memset(&after, 0, sizeof(after));
	CHECK(forma_window_get_tooltip_style(window, &after));
	CHECK(after.font == NULL);
	CHECK(after.font_size.value == 22.0f && after.font_size.set);
	CHECK(after.padding.value == 9.0f && after.padding.set);
	CHECK(after.radius.value == 4.0f && after.radius.set);
	CHECK(after.max_width.value == 240.0f && after.max_width.set);
	CHECK(after.delay_ms.value == 0.0f && after.delay_ms.set);
	CHECK(after.background.r == 11 && after.background.g == 22 && after.background.b == 33);
	CHECK(after.text_color.r == 44 && after.text_color.g == 55 && after.text_color.b == 66);
	CHECK(window->font == NULL);

	/* Смена hover -> закрытие панели, повторное наведение -> показ уже без
	 * уничтоженного шрифта: здесь и происходил heap-use-after-free. */
	push_motion(500.0f, 350.0f);
	forma_window_render(window);
	push_motion(100.0f, 30.0f);
	for (int i = 0; i < 10; i++) forma_window_render(window);

	/* Второй шрифт (fallback окна) жив: показ после его уничтожения тоже
	 * безопасен и не оставляет ссылок в стиле. */
	CHECK(forma_font_destroy(fallback));
	CHECK(window->tooltip_style.font == NULL);
	push_motion(500.0f, 350.0f);
	forma_window_render(window);
	push_motion(100.0f, 30.0f);
	for (int i = 0; i < 6; i++) forma_window_render(window);

	forma_window_destroy(window);
	CHECK(!forma_runtime_is_active());
	printf("test_font_tooltip_lifetime: PASS\n");
	return 0;
}
