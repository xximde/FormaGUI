#ifndef FORMA_TRAY_INTERNAL_H
#define FORMA_TRAY_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <forma/forma_tray.h>
#include <forma/forma_window.h>

#include "platform/platform.h"

/*
 * Протокол доставки кликов tray (forma_window_tray_create).
 *
 * refcount: 1 (владелец: список окна) + 1 на каждую ожидающую доставку
 * задачу. Все участники - поток-владелец (SDL tray callback срабатывает
 * внутри pump на потоке-владельце), поэтому lock не нужен.
 *   - SDL callback: heap-задача {tray, id, checked}, tray->refs++, post;
 *     отказ post - refs--, деградация: клик потерян.
 *   - задача доставки (flush): пользовательский callback под удержанием
 *     task-ref, затем refs--; reentrant forma_tray_destroy из callback
 *     снимает owner-ref, tray живёт до завершения задачи.
 *   - forma_tray_destroy: unlink + refs--; при нуле - SDL_DestroyTray и free.
 *     Новые SDL callback после destroy невозможны (объект SDL уничтожен).
 *   - forma_tray_window_cleanup: ПОСЛЕ tasks_drop - ожидающие задачи
 *     отброшены и не выполнятся, pump внутри cleanup отсутствует; обход
 *     списка: unlink + принудительное освобождение без refs. Task-refs
 *     сняты dtor-ом отброшенных задач (D07), для linked tray refs >= 1
 *     (owner-ref).
 */
typedef struct FormaTray {
	struct FormaTray *next;
	struct FormaTray *prev;
	FormaWindow *window;
	FormaPlatformTray *platform;
	/* Копии callback/userdata по entry_id (строки пунктов живут в platform). */
	FormaTrayEntryCallbackFn *callbacks;
	void **userdatas;
	size_t entry_count;
	int refs;
} FormaTray;

/* SDL/platform callback: постановка задачи доставки. */
void forma_tray_platform_callback(void *userdata, uint32_t entry_id, bool checked);

/* Из forma_window_cleanup: принудительное уничтожение всех tray окна. */
void forma_tray_window_cleanup(FormaWindow *window);

#endif
