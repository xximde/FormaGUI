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
bool forma_runtime_is_active(void);

/*
 * Отказ wrong-thread вызова публичного UI API. FORMA_THREAD_REJECT — почти
 * все входы (fast path в Release — одна атомная пара чтений + сравнение ID);
 * FORMA_THREAD_REJECT_VOID — void-входы (destroy/render/invalidate);
 * FORMA_THREAD_REPORT — именованный отказ для особых путей, которым нужен
 * собственный код возврата (forma_ui_popup).
 *
 * Отказ всегда пишет ERROR WRONG_THREAD в Diagnostic Journal (запись падает
 * в per-thread курсор ВЫЗЫВАЮЩЕГО потока; UI-поток чужой ошибки через свой
 * error_last не видит). FORMA_THREAD_DIAG дополнительно печатает имя API и
 * ID потоков в stderr (лимит 32 сообщений на процесс — шторма нет).
 */
void forma_runtime_report_wrong_thread(const char *api_name);

#define FORMA_THREAD_REPORT() forma_runtime_report_wrong_thread(__func__)
#define FORMA_THREAD_REJECT(ret) \
	do { if (!forma_runtime_is_owner_thread()) { forma_runtime_report_wrong_thread(__func__); return (ret); } } while (0)
#define FORMA_THREAD_REJECT_VOID() \
	do { if (!forma_runtime_is_owner_thread()) { forma_runtime_report_wrong_thread(__func__); return; } } while (0)

FormaObjectId forma_runtime_next_object_id(void);
/* FUI-04/R1: текущее значение счётчика без потребления id (watermark «создан
 * до» для верификации отката component-содержимого). */
FormaObjectId forma_runtime_peek_object_id(void);

#endif