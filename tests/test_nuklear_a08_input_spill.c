/* A08: ввод сверх NK_INPUT_MAX (text) кладётся в spill и вычитывается
 * редактором тем же кадром в том же порядке; недочитанный остаток прошлого
 * кадра не смешивается с новым (spill сбрасывается, когда новый ввод
 * начинается с пустого text); отказ роста spill не теряет уже принятый
 * текст (spill_loss); spill живёт вне арены контекста и освобождается
 * nk_free тем же аллокатором, которым рос.
 *
 * Считающий аллокатор: outstanding должен вернуться в 0 после nk_free -
 * утечка spill ловится автоматически.
 *
 * usage: test_nuklear_a08_input_spill
 * exit: 0 = pass, >0 = номер упавшей проверки
 */
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct counting_alloc {
	int outstanding;
	int fail_next_growth;
};

static void *ca_alloc(nk_handle handle, void *old, nk_size size) {
	struct counting_alloc *a = (struct counting_alloc *)handle.ptr;
	void *p;
	if (old && a->fail_next_growth) {
		a->fail_next_growth = 0;
		return NULL;
	}
	p = malloc(size);
	if (p) a->outstanding++;
	return p;
}

static void ca_free(nk_handle handle, void *ptr) {
	struct counting_alloc *a = (struct counting_alloc *)handle.ptr;
	if (ptr) a->outstanding--;
	free(ptr);
}

static float stub_width(nk_handle handle, float height, const char *text, int len) {
	(void)handle; (void)text;
	return (float)len * height * 0.5f;
}

static struct nk_user_font stub_font;

#define EDIT_KEY ((nk_hash)0xABCD1234u)

static char typed(int i) {
	return (char)('a' + (i % 26));
}

/* K1/WP3: каркас кадра — собственный носитель скоупа вместо nk_begin. Предмет
 * теста — spill ввода и nk_edit_*_keyed (живые механизмы), состояние редактора
 * и так снимается кадровым GC в nk_panel_end, а не реестром имён. Носитель
 * тестовый: со списка кадра его снимает nk_scope_unlink перед nk_free. */
static struct nk_window carrier;      /* нули статической эпохи — calloc-эквивалент */

static nk_bool frame_begin(struct nk_context *ctx, struct nk_rect bounds, nk_flags flags) {
	nk_clear(ctx);                     /* новый кадр: ctx->seq++ и освобождение арены */
	nk_scope_publish(ctx, &carrier);   /* порядок списка = порядок открытий = z-порядок */
	nk_scope_set_active(ctx, &carrier);/* зеркало ctx->active — решение вызывающей стороны */
	return nk_scope_open(ctx, &carrier, bounds, flags);
}

static void frame_end(struct nk_context *ctx) {
	nk_scope_close(ctx);
}

int main(void) {
	struct nk_context ctx;
	struct counting_alloc ca = { 0, 0 };
	struct nk_allocator alloc;
	char buf[256];
	int len;
	int i;

	alloc.alloc = ca_alloc;
	alloc.free = ca_free;
	alloc.userdata = nk_handle_ptr(&ca);

	stub_font.width = stub_width;
	stub_font.height = 14.0f;

	if (!nk_init(&ctx, &alloc, &stub_font)) return 10;
	nk_style_set_font(&ctx, &stub_font);

	/* --- 1: переполнение text вычитывается редактором тем же кадром ---- */
	nk_input_begin(&ctx);
	for (i = 0; i < 35; i++) nk_input_char(&ctx, typed(i));
	nk_input_end(&ctx);
	memset(buf, 0, sizeof(buf));
	len = 0;
	if (!frame_begin(&ctx, nk_rect(0, 0, 300, 200), 0)) return 11;
	nk_layout_row_dynamic(&ctx, 25.0f, 1);
	nk_edit_focus_keyed(&ctx, 0, EDIT_KEY);
	nk_edit_string_keyed(&ctx, NK_EDIT_FIELD, buf, &len, 128, NULL, EDIT_KEY);
	frame_end(&ctx);

	if (ctx.input.keyboard.text_len != 0) return 12;
	if (ctx.input.keyboard.spill_len != 0) return 13;
	if (ctx.input.keyboard.spill_loss != 0) return 14;
	if (len != 35) {
		printf("a08 drain: FAIL len=%d expected 35\n", len);
		return 15;
	}
	for (i = 0; i < 35; i++)
		if (buf[i] != typed(i)) return 16;
	nk_clear(&ctx);

	/* --- 2: недочитанный остаток прошлого кадра не смешивается с новым -- */
	nk_input_begin(&ctx);
	for (i = 0; i < 35; i++) nk_input_char(&ctx, typed(i));
	nk_input_end(&ctx);
	if (!frame_begin(&ctx, nk_rect(0, 0, 300, 200), 0)) return 17;
	nk_layout_row_dynamic(&ctx, 25.0f, 1);
	nk_label(&ctx, "no editor", NK_TEXT_LEFT); /* никто не вычитывает */
	frame_end(&ctx);
	if (ctx.input.keyboard.text_len != 15) return 18;
	if (ctx.input.keyboard.spill_len != 20) return 19;
	nk_clear(&ctx);

	/* новый кадр: один глиф 'z' - старый spill обязан быть сброшен */
	nk_input_begin(&ctx);
	nk_input_char(&ctx, 'z');
	nk_input_end(&ctx);
	memset(buf, 0, sizeof(buf));
	len = 0;
	if (!frame_begin(&ctx, nk_rect(0, 0, 300, 200), 0)) return 20;
	nk_layout_row_dynamic(&ctx, 25.0f, 1);
	nk_edit_focus_keyed(&ctx, 0, EDIT_KEY);
	nk_edit_string_keyed(&ctx, NK_EDIT_FIELD, buf, &len, 128, NULL, EDIT_KEY);
	frame_end(&ctx);
	if (len != 1 || buf[0] != 'z') {
		printf("a08 frame-separation: FAIL len=%d buf[0]='%c'\n", len, buf[0]);
		return 21;
	}
	if (ctx.input.keyboard.spill_len != 0) return 22;
	nk_clear(&ctx);

	/* --- 3: отказ роста spill -> spill_loss, принятый текст не теряется -- */
	nk_input_begin(&ctx);
	for (i = 0; i < 15; i++) nk_input_char(&ctx, typed(i)); /* полный text */
	for (i = 0; i < 64; i++) nk_input_char(&ctx, typed(15 + i)); /* spill 64 байт */
	ca.fail_next_growth = 1;
	nk_input_char(&ctx, typed(79)); /* рост spill -> отказ */
	ca.fail_next_growth = 0;
	nk_input_end(&ctx);
	if (ctx.input.keyboard.spill_len != 64) return 23;
	if (ctx.input.keyboard.spill_loss != 1) return 24;

	memset(buf, 0, sizeof(buf));
	len = 0;
	if (!frame_begin(&ctx, nk_rect(0, 0, 300, 200), 0)) return 25;
	nk_layout_row_dynamic(&ctx, 25.0f, 1);
	nk_edit_focus_keyed(&ctx, 0, EDIT_KEY);
	nk_edit_string_keyed(&ctx, NK_EDIT_FIELD, buf, &len, 128, NULL, EDIT_KEY);
	frame_end(&ctx);
	/* 15 text + 64 spill = 79 байт, порядок ввода сохранён */
	if (len != 79) {
		printf("a08 spill-loss: FAIL len=%d expected 79\n", len);
		return 26;
	}
	for (i = 0; i < 79; i++)
		if (buf[i] != typed(i)) return 27;
	if (ctx.input.keyboard.spill_len != 0) return 28;
	if (ctx.input.keyboard.spill_loss != 0) return 29;
	nk_clear(&ctx);

	/* --- 4: nk_free освобождает spill тем же аллокатором --------------- */
	/* spill-блок был выделен в шаге 3 и обнулён редактором; один свежий
	 * переполняющий ввод гарантирует живой указатель перед nk_free */
	nk_input_begin(&ctx);
	for (i = 0; i < 35; i++) nk_input_char(&ctx, typed(i));
	nk_input_end(&ctx);
	/* K1/WP3: носитель — память теста: со списка кадра снимается самим тестом. */
	nk_scope_unlink(&ctx, &carrier);
	nk_free(&ctx);

	if (ca.outstanding != 0) {
		printf("a08 leak: FAIL outstanding=%d\n", ca.outstanding);
		return 30;
	}

	printf("test_nuklear_a08_input_spill: PASS\n");
	return 0;
}
