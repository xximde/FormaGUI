#ifndef FORMA_TRAY_H
#define FORMA_TRAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaTray FormaTray;

/*
 * System Tray (область уведомлений Windows, индикатор Linux).
 *
 * Иконка и меню принадлежат Window: уничтожаются вместе с окном
 * (forma_window_cleanup), явное forma_tray_destroy() разрешено в любой
 * момент. Клик по пункту доставляется НЕ синхронно: SDL callback переводится
 * в задачу и выполняется в UI-потоке в начале очереди задач следующего
 * forma_window_render (как forma_window_post) - внутри callback разрешено
 * менять дерево UI и сам tray. Диалог переживает скрытие окна.
 *
 * Риск отказа: если forma_window_post не смог поставить задачу (OOM),
 * доставка клика теряется без уведомления.
 */

typedef enum {
	FORMA_TRAY_BUTTON = 0,     /* обычный пункт меню */
	FORMA_TRAY_CHECKBOX,       /* пункт с отметкой */
	FORMA_TRAY_SEPARATOR       /* разделитель; label игнорируется */
} FormaTrayEntryType;

/*
 * Клик по пункту. entry_id - индекс пункта в массиве конфигурации;
 * checked - актуальное состояние отметки (только checkbox; для BUTTON false).
 * Вызывается в UI-потоке.
 */
typedef void (*FormaTrayEntryCallbackFn)(FormaTray *tray, uint32_t entry_id,
	bool checked, void *userdata);

/* Пункт меню. Для BUTTON/CHECKBOX label обязателен (непустая строка; unset
 * либо forma_string(NULL) — отказ create); callback и userdata применяются
 * к BUTTON/CHECKBOX (callback == NULL допустим - пункт без действия).
 * Для SEPARATOR остальные поля игнорируются. */
typedef struct {
	FormaTrayEntryType type;
	FormaString label;
	FormaBool checked;         /* начальное состояние CHECKBOX; unset — false */
	FormaBool disabled;        /* пункт неактивен; unset — false */
	FormaTrayEntryCallbackFn callback;
	void *userdata;
} FormaTrayEntryConfig;

/*
 * Конфигурация tray. icon_path - PNG/иное растровое изображение (unset -
 * платформенная иконка по умолчанию); tooltip - текст при наведении (unset -
 * без tooltip; не поддерживается частью платформ). entry_count игнорируется
 * при entries == NULL. Все строки читаются только во время вызова
 * forma_window_tray_create (SDL копирует label/tooltip); config может быть
 * разрушен сразу после возврата.
 */
typedef struct {
	/* D13 (SONUS): служебный член макроса forma_tray_config - см.
	 * FormaPopupConfig.forma_reserved в forma_popup.h: макрос всегда
	 * инициализирует его первым, пустой вызов остаётся строгим C17.
	 * Не предназначен для прямого использования. */
	bool forma_reserved;

	FormaString icon_path;
	FormaString tooltip;
	const FormaTrayEntryConfig *entries;
	size_t entry_count;
} FormaTrayConfig;

#ifdef __cplusplus
#define forma_tray_config(...) (&static_cast<const FormaTrayConfig&>(FormaTrayConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaTrayConfig.forma_reserved): пустой
 * вызов forma_tray_config() раскрывается в непустой initializer и
 * остаётся строгим C17. */
#define forma_tray_config(...) (&(FormaTrayConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

/*
 * Создаёт tray, привязанный к Window (плоский список пунктов; подменю -
 * расширение на будущее). Возвращает NULL при отказе: NULL window/config,
 * окно уничтожается, во время render/callback, неизвестный type пункта,
 * пустой label у BUTTON/CHECKBOX, OOM, отсутствие tray-поддержки платформы.
 *
 * Поток: только поток-владелец runtime.
 */
FORMA_API FormaTray *forma_window_tray_create(FormaWindow *window, const FormaTrayConfig *config);

/*
 * Уничтожает tray немедленно (SDL-иконка снимается). Ожидающие доставки
 * клики: выполненные задачи с этим tray завершаются, не начатые - отбрасываются.
 * NULL безопасно; после уничтожения указатель невалиден (контракт free).
 * Поток: только поток-владелец runtime.
 */
FORMA_API void forma_tray_destroy(FormaTray *tray);

/*
 * Меняет состояние отметки checkbox (index в конфигурации). false - неверный
 * entry_id или пункт не checkbox. Поток: только поток-владелец runtime.
 */
FORMA_API bool forma_tray_entry_set_checked(FormaTray *tray, uint32_t entry_id, bool checked);

/*
 * Меняет активность пункта. false - неверный entry_id или separator.
 * Поток: только поток-владелец runtime.
 */
FORMA_API bool forma_tray_entry_set_enabled(FormaTray *tray, uint32_t entry_id, bool enabled);

FORMA_EXTERN_C_END

#endif
