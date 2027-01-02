#ifndef FORMA_POPUP_H
#define FORMA_POPUP_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

/*
 * Popup-компонент: плавающая панель поверх основного дерева (единый
 * механизм popup/модальности 0.9.3). Один тип FormaPopup покрывает три
 * сценария:
 *
 *   - Popup: немодальная панель с anchor-привязкой к виджету
 *     (forma_popup_set_anchor) или абсолютными координатами.
 *   - Context Menu: та же панель, открытая у курсора
 *     (forma_popup_open_at) с close_on_outside_click.
 *   - Dialog: modal = true — fullscreen-щит перехватывает весь указатель
 *     вне панели (click/hover/wheel), Tab-порядок ограничен содержимым.
 *
 * Контент — обычные Forma-виджеты. Popup создаёт внутренний корневой Box
 * (вертикальный, FILLxFILL): forma_popup_get_content возвращает его, дети
 * добавляются forma_widget_add. Popup владеет поддеревом контента и
 * уничтожает его в forma_popup_destroy; владение не передаётся.
 *
 * Панель закрывается автоматически, когда owner-виджет (корень контента)
 * удалён, отсоединён или скрыт. Позиция/размер задаются forma_popup_set_bounds
 * в координатах клиентской области окна; с anchor — как смещение от bounds
 * anchor-виджета.
 *
 * Область позиционирования (forma_popup_set_placement_area) включает умное
 * размещение: bounds заданного виджета — допустимая область панели.
 * Preferred origin (смещения anchor либо координаты) флипается у краёв
 * области, клампится внутрь и ужимается до её размеров; переполневший
 * контент остаётся доступным прокруткой (content host scrollable). Без
 * области панель позиционируется относительно окна как раньше. Результат
 * пересчитывается каждый кадр: resize окна, движение anchor/области и
 * повторное открытие дают актуальную позицию.
 */
typedef struct FormaPopup FormaPopup;

typedef struct {
	/* D13 (SONUS): служебный член макроса forma_popup_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	/* Модальный режим (Dialog): fullscreen-щит блокирует указатель и
	 * клавиатурный обход вне панели. Unset — false. */
	FormaBool modal;

	/* Закрытие по клику вне открытой панели (MOUSE_DOWN; built-in press
	 * под кликом отменяется). Unset — false. */
	FormaBool close_on_outside_click;

	/* Закрытие по KEY_DOWN Escape (SDLK_ESCAPE). Unset — false. */
	FormaBool close_on_escape;

	/* Фон панели и скругление углов (unset/0 — стиль окна по умолчанию). */
	FormaColor background;
	FormaRounding rounding;
} FormaPopupConfig;

#ifdef __cplusplus
#define forma_popup_config(...) (&static_cast<const FormaPopupConfig&>(FormaPopupConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaPopupConfig.forma_reserved): пустой
 * вызов forma_popup_config() раскрывается в непустой initializer и
 * остаётся строгим C17; trailing comma после него валиден. */
#define forma_popup_config(...) (&(FormaPopupConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

/*
 * Создаёт popup. Content host прикрепляется отдельным корнем дерева окна и
 * главным traversal не обходится; окно обязано существовать до закрытия
 * popup. Возвращает NULL при OOM/невалидных аргументах.
 */
FORMA_API FormaPopup *forma_popup_create(FormaWindow *window, const FormaPopupConfig *config);

/* Корневой Box контента: форма_widget_add(хост, child) наполняет панель. */
FORMA_API FormaWidget *forma_popup_get_content(const FormaPopup *popup);

/*
 * Позиция и размер панели. С заданным anchor (forma_popup_set_anchor)
 * x/y интерпретируются как смещение от bounds anchor-виджета, без — как
 * абсолютные координаты клиентской области. Панель открывается только
 * после первого успешного set_bounds.
 */
FORMA_API bool forma_popup_set_bounds(FormaPopup *popup, float x, float y, float width, float height);

/*
 * Привязывает панель к виджету (bounds берутся traversal текущего кадра;
 * невидимый/удалённый anchor закрывает панель). offset_x/offset_y из
 * последнего set_bounds. anchor = NULL отвязывает.
 */
FORMA_API bool forma_popup_set_anchor(FormaPopup *popup, const FormaWidget *anchor);
FORMA_API bool forma_popup_clear_anchor(FormaPopup *popup);

/*
 * Область позиционирования: bounds виджета задают допустимую область
 * панели (умное размещение — флип у краёв области, кламп внутрь, ужим
 * размера; preferred origin — смещения anchor либо координаты set_bounds/
 * open_at). Границы берутся traversal текущего кадра; невидимая/удалённая
 * область закрывает панель. area = NULL возвращает обычное поведение
 * (позиционирование относительно окна). Виджет из другого окна — false.
 */
FORMA_API bool forma_popup_set_placement_area(FormaPopup *popup, const FormaWidget *area);

/* Открывает панель с текущими bounds/anchor. Модальный popup сбрасывает
 * фокус, находящийся вне контента. Повторный open — no-op. */
FORMA_API bool forma_popup_open(FormaPopup *popup);

/*
 * Открывает панель с origin (x, y) и последними заданными размерами:
 * sugar для context menu у курсора. Требует предварительного set_bounds.
 * Origin клампится в границы окна: панель у края не вылезает за окно
 * (с областью позиционирования кламп не применяется — панель умещается
 * в bounds области-виджета).
 */
FORMA_API bool forma_popup_open_at(FormaPopup *popup, float x, float y);

FORMA_API bool forma_popup_close(FormaPopup *popup);
FORMA_API bool forma_popup_is_open(const FormaPopup *popup);

FORMA_API bool forma_popup_set_close_on_outside_click(FormaPopup *popup, bool value);
FORMA_API bool forma_popup_set_close_on_escape(FormaPopup *popup, bool value);

/*
 * Уничтожает popup: отписки окна, overlay и поддерево контента (deferred,
 * если вызов из callback traversal). Сама FormaWindow не уничтожается.
 */
FORMA_API bool forma_popup_destroy(FormaPopup *popup);

/*
 * Р-4: возвращает идентификатор панели (FormaObjectId) — ядерную
 * идентичность, общую для Window/Widget/Popup (см. forma_types.h).
 * Идентичность назначается при создании, не переиспользуется; открытие,
 * закрытие и перемещение панели её не меняют. NULL popup возвращает 0 —
 * нулевой идентификатор ядро не назначает ни одному объекту.
 */
FORMA_API FormaObjectId forma_popup_get_id(const FormaPopup *popup);

/*
 * Р-4: разрешает идентификатор панели в живую панель этого Window. Возвращает
 * NULL, если id равен 0, window равен NULL либо панель с таким
 * идентификатором не жива в этом окне: после forma_popup_destroy
 * идентификатор перестаёт разрешаться, а новая панель (даже по тому же
 * адресу памяти) получает собственный идентификатор. Панель из другого
 * окна не разрешается: реестр панелей per-window, как forma_widget_resolve.
 * Открытость проверяемой частью контракта не является: закрытая панель
 * разрешается, пока жива (проверка — forma_popup_is_open). Возвращаемый
 * указатель подчиняется обычным правилам времени жизни панели; разрешение
 * не выделяет память.
 */
FORMA_API FormaPopup *forma_popup_resolve(FormaWindow *window, FormaObjectId id);

FORMA_EXTERN_C_END

#endif
