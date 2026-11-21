/* A09: keyed-identity редактор при исчезновении из кадра оставлял активный
 * focus навсегда. Keyed-путь (nk_edit_focus_keyed / nk_edit_string_keyed)
 * не трогает seq/old, поэтому ordinal-условие сборки мусора для него
 * никогда не срабатывало. Исправление: незаявленный (unclaimed) keyed
 * активный редактор обнуляется в GC конца кадра.
 *
 * Кадр 1: keyed-редактор отрисован и заявил активность (claimed -
 * флаг кадра, GC nk_end его потребляет, поэтому проверяется до nk_end) -
 * GC сохраняет состояние.
 * Кадр 2: редактор исчез из кадра - GC обязан обнулить фокус.
 * Кадр 3: редактор вернулся и снова заявил ключ - фокус восстанавливается.
 *
 * usage: test_nuklear_a09_keyed_edit_gc
 * exit: 0 = pass, >0 = номер упавшей проверки
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <string.h>

static float stub_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

static struct nk_user_font stub_font;

#define EDIT_KEY ((nk_hash)0x12345678u)

int main(void) {
	struct nk_context ctx;
	struct nk_window *win;
	char buf[64];
	int len;
	nk_flags state;

	stub_font.width = stub_width;
	stub_font.height = 14.0f;

	if (!nk_init_default(&ctx, &stub_font)) return 10;
	nk_style_set_font(&ctx, &stub_font);

	/* кадр 1: keyed-редактор активен и заявляет идентичность ключом */
	nk_input_begin(&ctx);
	nk_input_end(&ctx);
	memset(buf, 0, sizeof(buf));
	memcpy(buf, "abc", 3);
	len = 3;
	if (!nk_begin(&ctx, "w", nk_rect(0, 0, 300, 200), 0)) return 11;
	nk_layout_row_dynamic(&ctx, 25.0f, 1);
	nk_edit_focus_keyed(&ctx, 0, EDIT_KEY);
	state = nk_edit_string_keyed(&ctx, NK_EDIT_FIELD, buf, &len, 64, NULL, EDIT_KEY);
	(void)state;
	win = nk_window_find(&ctx, "w");
	if (!win) return 12;
	if (!win->edit.claimed) {
		printf("a09: FAIL edit did not claim keyed identity in frame\n");
		return 13;
	}
	nk_end(&ctx);

	win = nk_window_find(&ctx, "w");
	if (!win) return 14;
	if (!win->edit.active) return 15;
	if (!win->edit.keyed) return 16;
	if (len != 3 || memcmp(buf, "abc", 3) != 0) return 17;
	nk_clear(&ctx);

	/* кадр 2: редактор исчез из кадра - GC обязан обнулить keyed-фокус */
	nk_input_begin(&ctx);
	nk_input_end(&ctx);
	if (!nk_begin(&ctx, "w", nk_rect(0, 0, 300, 200), 0)) return 18;
	nk_layout_row_dynamic(&ctx, 25.0f, 1);
	nk_label(&ctx, "no editor here", NK_TEXT_LEFT);
	nk_end(&ctx);

	win = nk_window_find(&ctx, "w");
	if (!win) return 19;
	if (win->edit.active) {
		printf("a09: FAIL focus of vanished keyed editor survived (active=%d)\n",
			(int)win->edit.active);
		return 20;
	}
	nk_clear(&ctx);

	/* кадр 3: редактор вернулся и снова заявил ключ - фокус жив */
	nk_input_begin(&ctx);
	nk_input_end(&ctx);
	memset(buf, 0, sizeof(buf));
	len = 0;
	if (!nk_begin(&ctx, "w", nk_rect(0, 0, 300, 200), 0)) return 21;
	nk_layout_row_dynamic(&ctx, 25.0f, 1);
	nk_edit_focus_keyed(&ctx, 0, EDIT_KEY);
	nk_edit_string_keyed(&ctx, NK_EDIT_FIELD, buf, &len, 64, NULL, EDIT_KEY);
	win = nk_window_find(&ctx, "w");
	if (!win) return 22;
	if (!win->edit.claimed) return 23;
	nk_end(&ctx);

	win = nk_window_find(&ctx, "w");
	if (!win) return 24;
	if (!win->edit.active) return 25;

	nk_free(&ctx);
	printf("test_nuklear_a09_keyed_edit_gc: PASS\n");
	return 0;
}
