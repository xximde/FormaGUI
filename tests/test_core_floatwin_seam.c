/* Этап 3 (FloatWin): шов ядра через публичный API forma_floatwin_create -
 * владение root→спутники, guards, get_owner, общие ресурсы группы, каскад.
 * Проверяется: отказ создания без owner/config, с владельцем-спутником
 * (false + диагностика); гейты set_title/set_custom_titlebar на спутнике
 * (false + диагностика); forma_floatwin_get_owner; связность интрузивного
 * списка владения; share group через platform-окна ядра; рендер root и
 * спутников тем же публичным путём (каскад root + frame-epoch no-op прямых
 * вызовов); шрифт root на спутнике (window- и widget-уровень) и свип ссылок
 * при forma_font_destroy; image root в спутнике и image спутника в root
 * (adopt в кадре потребителя) и свип ссылок при destroy в обоих направлениях;
 * прямое уничтожение спутника обновляет список владельца; hide/show
 * спутника; каскадное уничтожение root удаляет все нативные окна и
 * останавливает runtime; повторный runtime после shutdown. */
#include <SDL3/SDL.h>
#include <stdio.h>

#include <forma/forma.h>

#include "core/forma_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

#define CHECK(cond) do { if (!(cond)) return __LINE__; } while (0)

static FormaWidget *text_panel(FormaWindow *window, FormaWidget **out_button) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)));
	if (!box || !forma_window_set_root(window, box)) return NULL;
	FormaWidget *btn = forma_button_create(window, forma_button_config(
		.text = forma_string("S"), .size.width = forma_size_fixed(80.0f), .size.height = forma_size_fixed(24.0f)));
	if (!btn || !forma_widget_add(box, btn)) return NULL;
	if (out_button) *out_button = btn;
	return box;
}

int forma_test_entry_test_core_floatwin_seam(int argc, char **argv) {
    (void)argc; (void)argv;
	/* --- 1: guard без runtime ---------------------------------------------- */
	CHECK(forma_floatwin_create(NULL,
		forma_floatwin_config(.window = {.width = 100, .height = 80, .title = forma_string("g")})) == NULL);

	/* --- 2: root + 2 спутника; guards; владение; get_owner; гейты ---------- */
	FormaWindow *root = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("seam-root")));
	CHECK(root != NULL);
	CHECK(forma_floatwin_create(root, NULL) == NULL);
	FormaWindow *sat1 = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("seam-a")}));
	CHECK(sat1 != NULL);
	FormaWindow *sat2 = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("seam-b")}));
	CHECK(sat2 != NULL);
	CHECK(forma_floatwin_create(root, NULL) == NULL);
	CHECK(forma_floatwin_create(sat1,
		forma_floatwin_config(.window = {.width = 100, .height = 80, .title = forma_string("g")})) == NULL);
	FormaDiagError diag;
	CHECK(forma_diag_error_last(&diag));
	CHECK(diag.record.reason == FORMA_DIAG_REASON_INVALID_ARG &&
		diag.record.category == FORMA_DIAG_CAT_LIFECYCLE);
	forma_diag_error_clear();

	CHECK(forma_floatwin_get_owner(root) == NULL);
	CHECK(forma_floatwin_get_owner(sat1) == root && forma_floatwin_get_owner(sat2) == root);
	CHECK(forma_floatwin_get_owner(NULL) == NULL);

	/* popup-гейты: false + диагностика; на root работают штатно */
	CHECK(forma_window_set_title(sat1, "x") == false);
	CHECK(forma_diag_error_last(&diag));
	CHECK(diag.record.reason == FORMA_DIAG_REASON_INVALID_ARG &&
		diag.record.category == FORMA_DIAG_CAT_LIFECYCLE);
	forma_diag_error_clear();
	CHECK(forma_window_set_custom_titlebar(sat1, NULL) == false);
	CHECK(forma_diag_error_last(&diag));
	CHECK(diag.record.reason == FORMA_DIAG_REASON_INVALID_ARG &&
		diag.record.category == FORMA_DIAG_CAT_LIFECYCLE);
	forma_diag_error_clear();
	CHECK(forma_window_set_title(root, "seam-root-2"));

	CHECK(root->floatwin_owner == NULL);
	CHECK(root->floatwins_head == sat1);
	CHECK(root->floatwins_tail == sat2);
	CHECK(sat1->floatwin_owner == root && sat1->floatwin_next == sat2);
	CHECK(sat2->floatwin_owner == root && sat2->floatwin_next == NULL);
	CHECK(forma_window_is_open(root) && forma_window_is_open(sat1) &&
	      forma_window_is_open(sat2));
	CHECK(forma_platform_same_share_group(root->platform, sat1->platform));
	CHECK(forma_platform_same_share_group(sat1->platform, sat2->platform));
	/* Created-hidden контракт: show() выполняет переход видимости; далее
	 * рендеры идут по видимому пути, hide/show в секции 9 реальны. */
	forma_window_show(sat1);
	forma_window_show(sat2);

	/* --- 3: деревья и рендер тем же публичным путём ------------------------ */
	FormaWidget *root_box = text_panel(root, NULL);
	FormaWidget *sat1_btn = NULL;
	FormaWidget *sat1_box = text_panel(sat1, &sat1_btn);
	FormaWidget *sat2_box = text_panel(sat2, NULL);
	CHECK(root_box != NULL && sat1_box != NULL && sat2_box != NULL);
	for (int f = 0; f < 3; f++) {
		forma_window_render(root);
		forma_window_render(sat1);
		forma_window_render(sat2);
	}

	/* --- 4: шрифт root на спутнике (window- и widget-уровень) -------------- */
	FormaFont *font = forma_font_load(root, "fonts/cascadia.ttf", 13.0f);
	CHECK(font != NULL);
	CHECK(forma_window_set_font(root, font));
	CHECK(forma_window_set_font(sat1, font));
	CHECK(forma_window_set_font(sat2, font));
	CHECK(forma_widget_set_font(sat1_btn, font));
	forma_window_render(root);
	forma_window_render(sat1);
	forma_window_render(sat2);

	/* --- 5: destroy шрифта root: ссылки спутников сняты --------------------- */
	CHECK(forma_font_destroy(font));
	CHECK(root->font == NULL && sat1->font == NULL && sat2->font == NULL);
	CHECK(sat1_btn->font == NULL);
	forma_window_render(root);
	forma_window_render(sat1);
	forma_window_render(sat2);

	/* --- 6: image root в спутнике; image спутника в root -------------------- */
	FormaImage *root_img = forma_image_load(root, "demos/assets/studio_image.png");
	CHECK(root_img != NULL);
	FormaImage *sat_img = forma_image_load(sat2, "demos/assets/studio_image.png");
	CHECK(sat_img != NULL);
	FormaWidget *sat1_imgw = forma_image_create(sat1,
		forma_image_config(.source = root_img));
	CHECK(sat1_imgw != NULL);
	CHECK(forma_widget_add(sat1_box, sat1_imgw));
	FormaWidget *root_imgw = forma_image_create(root,
		forma_image_config(.source = sat_img));
	CHECK(root_imgw != NULL);
	CHECK(forma_widget_add(root_box, root_imgw));
	for (int f = 0; f < 2; f++) {
		forma_window_render(root);
		forma_window_render(sat1);
		forma_window_render(sat2);
	}

	/* --- 7: destroy image обоих направлений: свип группы ------------------- */
	CHECK(forma_image_destroy(root_img));   /* owner root, ссылка в спутнике */
	forma_window_render(sat1);
	forma_window_render(root);
	CHECK(forma_image_destroy(sat_img));    /* owner спутник, ссылка в root */
	forma_window_render(root);
	forma_window_render(sat2);

	/* --- 8: прямое уничтожение спутника; список владельца ------------------ */
	{
		int count = 0;
		SDL_Window **wins = SDL_GetWindows(&count);
		SDL_free(wins);
		CHECK(count == 3);   /* NULL (нет видео) ⇒ count == 0; при нуле окон массив выделен */
	}
	forma_window_destroy(sat2);
	{
		int count = 0;
		SDL_Window **wins = SDL_GetWindows(&count);
		SDL_free(wins);
		CHECK(count == 2);
	}
	CHECK(root->floatwins_head == sat1 && root->floatwins_tail == sat1);
	CHECK(sat1->floatwin_next == NULL);
	forma_window_render(root);
	forma_window_render(sat1);

	/* --- 9: hide/show спутника ---------------------------------------------- */
	forma_window_hide(sat1);
	CHECK(forma_window_is_hidden(sat1));
	forma_window_render(sat1);
	forma_window_render(root);
	forma_window_show(sat1);
	CHECK(!forma_window_is_hidden(sat1));
	forma_window_render(sat1);

	/* --- 10: каскад root удаляет все нативные окна, останавливает runtime -- */
	forma_window_destroy(root);
	{
		int count = 0;
		SDL_Window **wins = SDL_GetWindows(&count);
		/* Массив выделяется и при нуле окон — освобождать обязательно. */
		SDL_free(wins);
		CHECK(count == 0);
	}
	CHECK(!forma_runtime_is_active());

	/* --- 11: повторный runtime после shutdown ------------------------------- */
	FormaWindow *root2 = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("seam-root2")));
	CHECK(root2 != NULL);
	FormaWindow *sat3 = forma_floatwin_create(root2,
		forma_floatwin_config(.window = {.width = 160, .height = 120, .title = forma_string("seam-c")}));
	CHECK(sat3 != NULL);
	CHECK(text_panel(root2, NULL) != NULL);
	CHECK(text_panel(sat3, NULL) != NULL);
	forma_window_render(root2);
	forma_window_render(sat3);
	forma_window_destroy(root2);
	{
		int count = 0;
		SDL_Window **wins = SDL_GetWindows(&count);
		SDL_free(wins);
		CHECK(count == 0);
	}

	printf("test_core_floatwin_seam: PASS\n");
	return 0;
}
