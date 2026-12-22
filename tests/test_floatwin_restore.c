/* FloatWin: реальный minimize/restore основного окна (запрос через
 * forma_window_minimize/restore с SDL-ack, доставка событий, sync-переходы
 * эффективной видимости спутников) в связке с created-hidden контрактом.
 * Проверяется: минимум root синхронизирует спутников (эффективная видимость
 * false при запрошенной visible); restore возвращает видимость ровно одним
 * sync-переходом (needs_render-марка -> один кадр спутника, без повторных);
 * нефокусируемый спутник (NOT_FOCUSABLE) ведёт себя идентично фокусируемому;
 * спутник, явно скрытый приложением, остаётся скрытым через весь цикл;
 * show/hide спутника под свёрнутым root не делают поверхность видимой и
 * применяются при восстановлении; после стабилизации лишних кадров нет
 * (layout_frame спутников стоит на чистых итерациях, needs_render сброшен). */
#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>

#include <forma/forma.h>

#include "core/window/forma_window_internal.h"
#include "core/forma_internal.h"

#define CHECK(cond) do { if (!(cond)) { \
	printf("test_floatwin_restore: FAIL %s (line %d)\n", #cond, __LINE__); \
	return __LINE__; \
} } while (0)

static FormaWidget *panel(FormaWindow *window, const char *text) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
	if (!box || !forma_window_set_root(window, box)) return NULL;
	FormaWidget *label = forma_label_create(window, forma_label_config(
		.text = forma_string(text), .size.width = forma_size_auto(), .size.height = forma_size_auto()));
	if (!label || !forma_widget_add(box, label)) return NULL;
	return box;
}

/* Дождаться состояния root живыми SDL-флагами (forma_window_get_state читает
 * их без кэша). SDL ставит флаг состояния в самом запросе (до доставки
 * события), поэтому после первого наблюдения flip'а нужен ЕЩЁ ОДИН
 * wait+render: sync-переходы спутников исполняются рендером, следующим за
 * доставкой события перехода. */
static bool settle_state(FormaWindow *root, FormaWindowState want, int max_iters) {
	for (int i = 0; i < max_iters; i++) {
		forma_window_wait_event(root, 50);
		forma_window_render(root);
		if (forma_window_get_state(root) != want) continue;
		forma_window_wait_event(root, 50);
		forma_window_render(root);
		break;
	}
	return forma_window_get_state(root) == want;
}

int forma_test_entry_test_floatwin_restore(int argc, char **argv) {
    (void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);

	FormaWindow *root = forma_window_create(
		forma_window_config(.width = 320, .height = 240, .title = forma_string("restore-root")));
	CHECK(root != NULL);
	/* Instrumented build создаёт SDL-поверхность скрытой при видимом ledger —
	 * канонический переход hide→show приводит нативный флаг в соответствие
	 * (иначе WIN-06-сверка каскада каждую рамку видит рассогласование). */
	forma_window_hide(root);
	forma_window_show(root);

	/* A - фокусируемый (по умолчанию), B - нефокусируемый, C - явно скрытый
	 * приложением после показа. Все спутники created-hidden: show выполняет
	 * переход видимости, каскад открывает первые кадры. */
	FormaWindow *sat_a = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 120, .height = 80}));
	CHECK(sat_a != NULL);
	CHECK(forma_window_is_hidden(sat_a));          /* created-hidden контракт */
	CHECK(!sat_a->floatwin_effective_visible);
	FormaWindow *sat_b = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 120, .height = 80},
			.focusable = forma_bool(false)));
	CHECK(sat_b != NULL);
	FormaWindow *sat_c = forma_floatwin_create(root,
		forma_floatwin_config(.window = {.width = 120, .height = 80}));
	CHECK(sat_c != NULL);
	CHECK(panel(root, "R") != NULL);
	CHECK(panel(sat_a, "A") != NULL);
	CHECK(panel(sat_b, "B") != NULL);
	CHECK(panel(sat_c, "C") != NULL);
	forma_window_show(sat_a);
	forma_window_show(sat_b);
	forma_window_show(sat_c);
	/* show() сам выполняет переход: hidden снят, sync выставил effective. */
	CHECK(!forma_window_is_hidden(sat_a));
	CHECK(sat_a->floatwin_effective_visible);
	forma_window_render(root);
	CHECK(sat_a->floatwin_effective_visible);
	CHECK(sat_b->floatwin_effective_visible);
	CHECK(sat_c->floatwin_effective_visible);
	forma_window_hide(sat_c);
	CHECK(forma_window_is_hidden(sat_c));
	CHECK(!sat_c->floatwin_effective_visible);
	forma_window_render(root);                     /* кадр sync-перехода C */

	/* --- минимум root: спутники синхронизируются, запросы не меняются ------- */
	/* WM-less стек (Xvfb): минимизацию подтверждать некому, состояние
	 * остаётся NORMAL - вся WM-зависимая часть честно пропускается; контракт
	 * created-hidden/sync выше уже проверен на любой платформе. */
	if (!forma_window_minimize(root) ||
		!settle_state(root, FORMA_WINDOW_STATE_MINIMIZED, 32)) {
		printf("test_floatwin_restore: SKIP: платформа не подтверждает MINIMIZED "
			"(WM-less стек) - WM-часть пропущена\n");
	} else {
	CHECK(forma_window_get_state(root) == FORMA_WINDOW_STATE_MINIMIZED);
	CHECK(!sat_a->floatwin_effective_visible);
	CHECK(!sat_b->floatwin_effective_visible);
	CHECK(!sat_c->floatwin_effective_visible);
	CHECK(!forma_window_is_hidden(sat_a));         /* запрошенная видимость жива */
	CHECK(!forma_window_is_hidden(sat_b));
	CHECK(forma_window_is_hidden(sat_c));

	/* show/hide спутника под свёрнутым root: поверхность не показывается,
	 * запрошенная видимость применяется при восстановлении. */
	forma_window_show(sat_c);
	CHECK(!forma_window_is_hidden(sat_c));
	CHECK(!sat_c->floatwin_effective_visible);
	forma_window_hide(sat_c);
	CHECK(forma_window_is_hidden(sat_c));
	CHECK(!sat_c->floatwin_effective_visible);
	forma_window_render(root);

	uint64_t a_pre = sat_a->layout_frame;
	uint64_t b_pre = sat_b->layout_frame;

	/* --- restore: ровно один sync-переход на видимый спутник ---------------- */
	CHECK(forma_window_restore(root));
	settle_state(root, FORMA_WINDOW_STATE_NORMAL, 32);
	CHECK(forma_window_get_state(root) == FORMA_WINDOW_STATE_NORMAL);
	forma_window_render(root);                     /* кадр sync-переходов */
	CHECK(sat_a->floatwin_effective_visible);
	CHECK(sat_b->floatwin_effective_visible);
	CHECK(!sat_c->floatwin_effective_visible);     /* явно скрытый остаётся скрыт */
	CHECK(forma_window_is_hidden(sat_c));
	/* Переход false->true открывает кадр каждого видимого спутника; нативный
	 * re-show popup'а при restore может легитимно добавить событие SHOWN
	 * (P12-марка) - точное число кадров не фиксируем, отсутствие ЛИШНИХ
	 * кадров проверяет стабилизация ниже. */
	CHECK(sat_a->layout_frame >= a_pre + 1);
	CHECK(sat_b->layout_frame >= b_pre + 1);

	/* --- стабилизация: лишних кадров нет ------------------------------------ */
	uint64_t a_settled = sat_a->layout_frame;
	uint64_t b_settled = sat_b->layout_frame;
	for (int i = 0; i < 5; i++) {
		forma_window_wait_event(root, 30);
		forma_window_render(root);
		CHECK(sat_a->layout_frame == a_settled);
		CHECK(sat_b->layout_frame == b_settled);
		CHECK(!sat_a->needs_render);
		CHECK(!sat_b->needs_render);
		CHECK(!sat_c->needs_render);
	}

	/* --- повторный цикл: идемпотентность ------------------------------------ */
	CHECK(forma_window_minimize(root));
	settle_state(root, FORMA_WINDOW_STATE_MINIMIZED, 32);
	CHECK(forma_window_get_state(root) == FORMA_WINDOW_STATE_MINIMIZED);
	CHECK(!sat_a->floatwin_effective_visible);
	CHECK(!sat_b->floatwin_effective_visible);
	CHECK(forma_window_restore(root));
	settle_state(root, FORMA_WINDOW_STATE_NORMAL, 32);
	CHECK(forma_window_get_state(root) == FORMA_WINDOW_STATE_NORMAL);
	forma_window_render(root);
	CHECK(sat_a->floatwin_effective_visible);
	CHECK(sat_b->floatwin_effective_visible);
	CHECK(!sat_c->floatwin_effective_visible);
	} /* WM-зависимая часть */

	forma_window_destroy(sat_c);
	forma_window_destroy(sat_b);
	forma_window_destroy(sat_a);
	forma_window_destroy(root);
	printf("test_floatwin_restore: PASS\n");
	return 0;
}
