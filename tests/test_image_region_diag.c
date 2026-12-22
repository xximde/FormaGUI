/* AL-15: image-region вне 0..1 отклонялся тихим NULL — ошибка входа не
 * видна при разработке.
 *
 * Исправление: отказ forma_image_region_valid в create/set проходит через
 * канал диагностики (forma_diag_record, ERROR, INVALID_ARG; в set несёт
 * object_id виджета). Валидные create/set диагонику не трогают.
 *
 * Тест опирается на per-thread курсор ошибки (forma_diag_error_last):
 * уровень по умолчанию FORMA_DIAG_ERRORS, ERROR-записи проходят и без
 * runtime-хранилища (cursor-only путь).
 *
 * usage: test_image_region_diag
 * exit: 0 = pass, >0 = число упавших проверок
 */
#include <stdio.h>

#include <forma/forma.h>
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

static int failures;

static void check(bool ok, const char *tag) {
	if (!ok) {
		printf("image-region-diag: FAIL %s\n", tag);
		failures++;
	}
}

static bool error_is_invalid_arg(FormaObjectId want_object) {
	FormaDiagError err;
	if (!forma_diag_error_last(&err)) return false;
	if (err.record.reason != FORMA_DIAG_REASON_INVALID_ARG) return false;
	if (err.record.value != (uint32_t)FORMA_DIAG_CAUSE_INVALID_ARGS) return false;
	if (want_object && err.record.object_id != want_object) return false;
	return true;
}

static FormaWindow *test_window(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI image region diag AL-15"), .width = 200, .height = 200
	));
	if (!window) return NULL;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	if (!root || !forma_window_set_root(window, root)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

int forma_test_entry_test_image_region_diag(int argc, char **argv) {
    (void)argc; (void)argv;
	FormaWindow *window = test_window();
	if (!window) {
		printf("image-region-diag: FAIL window create\n");
		return 1;
	}

	/* create: region.x + width > 1 -> NULL + diag INVALID_ARG. */
	forma_diag_error_clear();
	FormaWidget *bad = forma_image_create(window, forma_image_config(
		.region = forma_image_region(0.5f, 0.0f, 0.7f, 1.0f)
	));
	check(bad == NULL, "create region overflow must reject");
	check(error_is_invalid_arg(0), "create rejection must emit diag INVALID_ARG");

	/* create: отрицательный region -> NULL + diag. */
	forma_diag_error_clear();
	bad = forma_image_create(window, forma_image_config(
		.region = forma_image_region(-0.1f, 0.0f, 0.5f, 0.5f)
	));
	check(bad == NULL, "create negative region must reject");
	check(error_is_invalid_arg(0), "create negative region must emit diag");

	/* create: валидный region -> успех, diag-канал чист. */
	forma_diag_error_clear();
	FormaWidget *good = forma_image_create(window, forma_image_config(
		.region = forma_image_region(0.25f, 0.25f, 0.5f, 0.5f)
	));
	check(good != NULL, "create valid region must succeed");
	{
		FormaDiagError err;
		check(!forma_diag_error_last(&err), "valid create must not emit diag");
	}

	/* set: region вне 0..1 -> false + diag с object_id виджета. */
	if (good) {
		forma_diag_error_clear();
		bool ok = forma_image_set(good, forma_image_config(
			.region = forma_image_region(0.0f, 0.0f, 1.2f, 0.5f)
		));
		check(!ok, "set region overflow must reject");
		check(error_is_invalid_arg(forma_object_id(&good->object)),
			"set rejection must emit diag with widget object_id");

		/* set: валидный region -> успех без diag. */
		forma_diag_error_clear();
		ok = forma_image_set(good, forma_image_config(
			.region = forma_image_region(0.0f, 0.0f, 1.0f, 1.0f)
		));
		check(ok, "set valid region must succeed");
		{
			FormaDiagError err;
			check(!forma_diag_error_last(&err), "valid set must not emit diag");
		}
	}

	forma_window_destroy(window);
	forma_diag_error_clear();

	if (failures == 0) printf("test_image_region_diag: PASS\n");
	else printf("test_image_region_diag: %d FAIL(s)\n", failures);
	return failures;
}
