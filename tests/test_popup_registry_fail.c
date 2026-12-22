#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma.h>

#include "core/forma_idmap.h"
#include "core/layouts/forma_box_internal.h"
#include "core/components/popup/forma_popup_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"

/*
 * LIFETIME-1: согласованность popup-реестра окна на failure-путях
 * forma_popup_create.
 *
 * Реестр window->popups_head линкуется до первого действия, которое может
 * отказаться (forma_box_create, forma_tree_attach, подписки). Отказ на любом
 * из путей обязан либо довести unlink, либо отвергнуть создание БЕЗ
 * изменения реестра: висячая запись в popups_head — UAF при следующем
 * обходе (forma_popup_focus_scope_allows, forma_popup_destroy).
 *
 * Инъекция отказа: forma_box_alloc_hook (calloc контент-хоста) и
 * forma_idmap_alloc_hook (forma_tree_attach контента). Проверяется
 * фактическое состояние реестра, а не только return value.
 */

static void *test_calloc_fail(size_t size) {
	(void)size;
	return NULL;
}

static void *test_realloc_fail(void *ptr, size_t size) {
	(void)ptr;
	(void)size;
	return NULL;
}

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

static FormaWindow *test_window(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("popup registry"), .width = 400, .height = 300
	));
	return window;
}

static size_t registry_length(const FormaWindow *window) {
	size_t count = 0;
	for (const FormaPopup *p = window->popups_head; p; p = p->next_popup) count++;
	return count;
}

/* Отказ forma_box_create (calloc контент-хоста): реестр не содержит записи,
 * последующие обходы и повторное создание работают. */
static int test_box_create_failure_unlinks(void) {
	FormaWindow *window = test_window();
	CHECK(window, 1, "window create");

	forma_box_alloc_hook = test_calloc_fail;
	FormaPopup *popup = forma_popup_create(window, NULL);
	forma_box_alloc_hook = NULL;
	CHECK(popup == NULL, 2, "create must fail");
	CHECK(window->popups_head == NULL, 3, "dangling registry entry after box create failure");
	CHECK(registry_length(window) == 0, 4, "registry not empty");

	/* Обход реестра на живой операции: висячая запись здесь UAF. */
	FormaPopup *ok = forma_popup_create(window, NULL);
	CHECK(ok != NULL, 5, "create after failure");
	CHECK(registry_length(window) == 1, 6, "registry length after recovery");
	CHECK(forma_popup_destroy(ok) == true, 7, "destroy");
	CHECK(window->popups_head == NULL, 8, "registry not empty after destroy");

	forma_window_destroy(window);
	printf("OK popup box-create failure unlinks registry\n");
	return 0;
}

/* Отказ forma_tree_attach контента (idmap reserve): forma_widget_destroy_
 * unchecked контента не трогает popup-реестр — unlink обязан выполниться
 * явно до free(popup). */
static int test_attach_failure_unlinks(void) {
	FormaWindow *window = test_window();
	CHECK(window, 1, "window create");

	forma_idmap_alloc_hook = test_realloc_fail;
	FormaPopup *popup = forma_popup_create(window, NULL);
	forma_idmap_alloc_hook = NULL;
	CHECK(popup == NULL, 2, "create must fail on attach");
	CHECK(window->popups_head == NULL, 3, "dangling registry entry after attach failure");
	CHECK(registry_length(window) == 0, 4, "registry not empty");

	FormaPopup *ok = forma_popup_create(window, NULL);
	CHECK(ok != NULL, 5, "create after failure");
	CHECK(forma_popup_destroy(ok) == true, 6, "destroy");
	CHECK(window->popups_head == NULL, 7, "registry not empty after destroy");

	forma_window_destroy(window);
	printf("OK popup attach failure unlinks registry\n");
	return 0;
}

/* Отказ подписок (observer/key_sub): forma_popup_destroy unlink'ит и чистит
 * content; реестр пуст, контент-хост удалён из дерева. */
static int test_subscription_failure_rolls_back(void) {
	FormaWindow *window = test_window();
	CHECK(window, 1, "window create");

	/* forma_window_on -> forma_event_window_on -> realloc подписок окна:
	 * отказ allocation на key_sub откатывает создание через forma_popup_destroy. */
	forma_widget_subscription_alloc_hook = test_realloc_fail;
	FormaPopup *popup = forma_popup_create(window, NULL);
	forma_widget_subscription_alloc_hook = NULL;
	CHECK(popup == NULL, 2, "create must fail on subscription");
	CHECK(window->popups_head == NULL, 3, "dangling registry entry after subscription failure");

	FormaPopup *ok = forma_popup_create(window, NULL);
	CHECK(ok != NULL, 4, "create after failure");
	CHECK(forma_popup_destroy(ok) == true, 5, "destroy");
	CHECK(window->popups_head == NULL, 6, "registry not empty after destroy");

	forma_window_destroy(window);
	printf("OK popup subscription failure rolls back\n");
	return 0;
}

/* Повторная очистка: destroy уже unlink'нутого popup идемпотентна по реестру. */
static int test_destroy_idempotent_registry(void) {
	FormaWindow *window = test_window();
	CHECK(window, 1, "window create");

	FormaPopup *a = forma_popup_create(window, NULL);
	FormaPopup *b = forma_popup_create(window, NULL);
	CHECK(a && b, 2, "create two");
	CHECK(registry_length(window) == 2, 3, "registry length before destroys");

	CHECK(forma_popup_destroy(a) == true, 4, "destroy a");
	CHECK(registry_length(window) == 1, 5, "registry length after destroy a");
	CHECK(forma_popup_destroy(b) == true, 6, "destroy b");
	CHECK(window->popups_head == NULL, 7, "registry not empty after destroys");

	forma_window_destroy(window);
	printf("OK popup destroy registry idempotent\n");
	return 0;
}

int forma_test_entry_test_popup_registry_fail(int argc, char **argv) {
    (void)argc; (void)argv;
	int code;
	if ((code = test_box_create_failure_unlinks())) return code;
	if ((code = test_attach_failure_unlinks())) return code;
	if ((code = test_subscription_failure_rolls_back())) return code;
	if ((code = test_destroy_idempotent_registry())) return code;
	printf("test_popup_registry_fail: OK\n");
	return 0;
}
