#ifndef FORMA_INTERNAL_H
#define FORMA_INTERNAL_H

#include <stdbool.h>

#include "core/object/forma_object_internal.h"

typedef struct FormaWindow FormaWindow;

bool forma_runtime_start(FormaWindow *window);
void forma_runtime_stop(void);

/* Thread affinity: до первого доступа к GUI-объектам публичный UI API
 * проверяет владельца через этот helper. Не обращается к Window/виджетам. */
bool forma_runtime_is_owner_thread(void);

/*
 * Отказ wrong-thread вызова публичного UI API. FORMA_THREAD_REJECT — почти
 * все входы (fast path в Release — одна атомная пара чтений + сравнение ID);
 * FORMA_THREAD_REJECT_VOID — void-входы (destroy/render/invalidate);
 * FORMA_THREAD_REPORT — Debug-диагностика с именем API для особых путей,
 * которым нужен собственный код возврата (forma_ui_popup).
 *
 * Debug-сборка: перед возвратом печатает имя API и ID потоков (лимит 32
 * сообщений на процесс — шторма нет). Release: только безопасный отказ,
 * диагностика скомпилирована.
 */
void forma_runtime_report_wrong_thread(const char *api_name);

#ifdef FORMA_THREAD_DIAG
#define FORMA_THREAD_REPORT() forma_runtime_report_wrong_thread(__func__)
#define FORMA_THREAD_REJECT(ret) \
	do { if (!forma_runtime_is_owner_thread()) { forma_runtime_report_wrong_thread(__func__); return (ret); } } while (0)
#define FORMA_THREAD_REJECT_VOID() \
	do { if (!forma_runtime_is_owner_thread()) { forma_runtime_report_wrong_thread(__func__); return; } } while (0)
#else
#define FORMA_THREAD_REPORT() ((void)0)
#define FORMA_THREAD_REJECT(ret) \
	do { if (!forma_runtime_is_owner_thread()) return (ret); } while (0)
#define FORMA_THREAD_REJECT_VOID() \
	do { if (!forma_runtime_is_owner_thread()) return; } while (0)
#endif

FormaObjectId forma_runtime_next_object_id(void);

#endif