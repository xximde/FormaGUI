#include <stdio.h>
#include <string.h>

#include <forma/forma.h>
#include <forma/forma_diag.h>

/*
 * 2.0.1: внешний C17-потребитель диагностического API через реальную
 * линковку (DLL/статическая библиотека - один исходник, два таргета).
 * Только публичные заголовки: проверяется экспорт/ABI diag.h у
 * FormaGUI.dll (dllimport-транспортиры) и FormaGUIStatic (FORMA_STATIC).
 *
 * Сценарий: runtime через окно -> journal жив -> реальный отказ публичного
 * API -> error_last/error_describe на потребителе -> op_report по op
 * создания окна -> forma_diag_print в файл -> shutdown -> курсор переживает
 * -> restart.
 *
 * exit: 0 = pass, >=20 = assertion failure code
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static int run_consumer(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);

	/* Runtime ещё не запущен: кольца нет, но уровень читается. */
	CHECK(forma_diag_get_level() == FORMA_DIAG_FULL, 20, "level");

	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("diag consumer"), .width = 320, .height = 240
	));
	CHECK(window != NULL, 21, "window create");

	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()
	));
	CHECK(root != NULL && forma_window_set_root(window, root), 22, "root setup");

	/* Кольцо живо: STEP-запись начала создания окна присутствует. */
	FormaDiagRecord recs[64];
	size_t n = forma_diag_journal_snapshot(recs, 64);
	CHECK(n > 0, 23, "journal snapshot empty in consumer");

	uint64_t create_op = 0;
	for (size_t i = 0; i < n; i++) {
		if (recs[i].reason == FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN && recs[i].op_id) {
			create_op = recs[i].op_id;
			break;
		}
	}
	CHECK(create_op != 0, 24, "WINDOW_CREATE_BEGIN op missing");

	char report[2048];
	size_t r = forma_diag_op_report(create_op, report, sizeof report);
	CHECK(r > 0 && r < sizeof report, 25, "op_report failed in consumer");
	CHECK(strstr(report, "WINDOW_CREATE_BEGIN") != NULL, 26, "report content");

	/* Реальный отказ публичного API: курсор потребителя. */
	CHECK(forma_widget_add(root, NULL) == false, 27, "NULL add accepted");
	FormaDiagError err;
	CHECK(forma_diag_error_last(&err), 28, "error_last failed in consumer");
	CHECK(err.record.reason == FORMA_DIAG_REASON_WIDGET_ADD_FAILED, 29, "reason");
	CHECK(err.record.value == FORMA_DIAG_CAUSE_INVALID_ARGS, 30, "cause code");
	CHECK(err.detail_available, 31, "detail lost in consumer");

	char buf[512];
	CHECK(forma_diag_error_describe(buf, sizeof buf) > 0, 32, "describe failed");
	CHECK(strstr(buf, "cause=INVALID_ARGS") != NULL, 33, "cause name missing");

	/* forma_diag_print: единственное heap-выделение API, печатает в поток. */
	FILE *out = fopen("test_diag_dll_consumer.tmp", "w");
	CHECK(out != NULL, 34, "tmp file");
	forma_diag_print(out);
	fclose(out);
	out = fopen("test_diag_dll_consumer.tmp", "r");
	CHECK(out != NULL, 35, "tmp file reopen");
	char line[256];
	CHECK(fgets(line, sizeof line, out) != NULL, 36, "print output empty");
	CHECK(strstr(line, "FormaGUI Diagnostic Journal") != NULL, 37, "print header missing");
	fclose(out);
	remove("test_diag_dll_consumer.tmp");

	/* Shutdown: курсор переживает stop, кольцо закрывается. */
	forma_window_destroy(window);
	window = NULL;

	CHECK(forma_diag_error_last(&err), 38, "cursor lost after shutdown");
	CHECK(err.record.reason == FORMA_DIAG_REASON_WIDGET_ADD_FAILED, 381, "cursor reason");
	CHECK(!err.detail_available, 382, "detail must be false post-shutdown");
	CHECK(forma_diag_error_describe(buf, sizeof buf) > 0 && strstr(buf, "NO_DETAIL"), 383, "describe post-shutdown");
	CHECK(forma_diag_journal_snapshot(recs, 64) == 0, 39, "snapshot without ring");

	/* Restart: новое окно - новое поколение журнала; курсор сохраняется. */
	window = forma_window_create(forma_window_config(
		.title = forma_string("diag consumer 2"), .width = 320, .height = 240
	));
	CHECK(window != NULL, 40, "restart window create");
	n = forma_diag_journal_snapshot(recs, 64);
	CHECK(n > 0, 41, "journal dead after restart");
	CHECK(forma_diag_error_last(&err) && err.record.reason == FORMA_DIAG_REASON_WIDGET_ADD_FAILED, 42, "cursor lost across restart");

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_diag_dll_consumer(int argc, char **argv) {
    (void)argc; (void)argv;
	int code = run_consumer();
	if (code) {
		fprintf(stderr, "test_diag_dll_consumer: FAIL %d\n", code);
		return code;
	}
	printf("test_diag_dll_consumer: OK\n");
	return 0;
}
