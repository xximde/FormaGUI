#ifndef FORMA_DIALOG_INTERNAL_H
#define FORMA_DIALOG_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>

#include <forma/forma_dialog.h>
#include <forma/forma_window.h>

#include "platform/platform.h"

/* MEM-08: жёсткий предел числа фильтров file dialog — bounds guard
 * единственной аллокации массива (см. forma_dialog_show); свыше — отказ
 * с journal-записью DIALOG_FILTER_LIMIT. */
#define FORMA_DIALOG_FILTER_MAX 64

/*
 * Контекст одного запущенного диалога (forma_window_show_file_dialog).
 *
 * Протокол владения: refcount = dialog-ref + pending-ref.
 *   dialog-ref - "SDL вызовет callback" (ровно один вызов, контракт SDL);
 *   pending-ref - окна: от show до доставки либо cleanup.
 * Каждый владелец завершает работу под ctx->lock и отпускает свой ref;
 * последний освободивший уничтожает контекст. Уничтожение окна: под
 * ctx->lock ставится destroyed (после этого callback не доставляет и не
 * постит - сериализация поста и cleanup одним мьютексом), затем pending-ref
 * отпускается; dialog-ref отпускает сам SDL callback в любой момент и на
 * любом потоке.
 *
 * Задача доставки заимствует ctx (без собственных ссылок): она выполняется
 * только пока окно живо; drop очереди при destroy снимает доставку, а
 * pending-ref в этом случае отпускает cleanup. Отказ forma_window_post
 * (OOM/destroy_pending) либо OOM копии filelist - контекст доживает до
 * cleanup с pending-ref: деградация ограничена памятью конфигурации,
 * висячих указателей нет.
 */
typedef struct FormaDialogContext {
	struct FormaDialogContext *next;
	struct FormaDialogContext *prev;
	FormaPlatformLock *lock;
	int refs;
	bool destroyed;
	FormaWindow *window;
	FormaFileDialogCallbackFn callback;
	void *userdata;
	/* Копия конфигурации: живёт до dialog-ref (SDL читает строки отсюда). */
	char *title;
	char *accept;
	char *cancel;
	char *location;
	FormaFileDialogFilter *filters;
	size_t filter_count;
	/* Копия filelist для доставки (NULL - ошибка диалога); заполняется
	 * SDL callback под lock, освобождается задачей доставки либо cleanup. */
	char **files;
} FormaDialogContext;

/* Show - поток-владелец; cleanup - из forma_window_cleanup (UI-поток);
 * SDL callback - любой поток (протокол выше). */
bool forma_dialog_show(FormaWindow *window, const FormaFileDialogConfig *config);
void forma_dialog_window_cleanup(FormaWindow *window);

/* Тестовый хук отказа выделения (NULL) и подсчёта аллокаций show-этапа:
 * маршрутизирует строковые копии и массив фильтров. */
extern void *(*forma_dialog_alloc_hook)(size_t size);

#endif
