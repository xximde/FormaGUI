#ifndef FORMA_FLOATWIN_H
#define FORMA_FLOATWIN_H

#include "forma_api.h"
#include "forma_widget.h"
#include "forma_window.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWidget FormaWidget;
typedef struct FormaWindow FormaWindow;

/*
 * FloatingWindow — нативная безрамочная дочерняя поверхность (SDL popup-класс,
 * CONSTRAIN_POPUP=false), привязанная к основному окну. Спутник является
 * полноценным FormaWindow: собственные дерево виджетов, подписки событий,
 * фокус, task-очередь, nk_context и GL-контекст в share group основного окна.
 * Рендер, ввод, содержимое, закрытие и уничтожение выполняются существующим
 * оконным API (forma_window_render, forma_window_set_root, forma_window_on,
 * forma_window_request_close, forma_window_destroy и т.д.) — ниже только
 * создание и получение владельца.
 *
 * Владение: единственный владелец спутников — основное окно. Уничтожение root
 * каскадно уничтожает спутников; прямое forma_window_destroy(спутник) допустимо
 * (отложенное уничтожение из callback/post — те же правила, что у root).
 * Спутник спутника запрещён. Спутники не имеют собственного runtime и не
 * управляют глобальной инициализацией/завершением SDL.
 *
 * Спутник создаётся скрытым: покажите forma_window_show(). Скрытие/сворачивание
 * основного окна скрывают спутников (эффективная видимость); восстановление
 * восстанавливает только спутников с запрошенной видимостью.
 *
 * Запрошенная и эффективная видимость различаются: forma_window_show/hide и
 * forma_window_is_hidden отражают запрошенную приложением видимость. Эффективная
 * видимость = запрошенная И anchor-виджет видим (если привязан; этап 7) И root
 * видим/не свёрнут. Временное скрытие (скрытый/свёрнутый root) не отражается в
 * forma_window_is_hidden и не изменяет запрошенное состояние.
 *
 * Логическое пространство координат (FormaRect, события) — per-поверхность:
 * масштаб отображения (DPI) спутника независим от root (этап 7).
 *
 * Применимость полей config.window к спутнику — см. таблицу в документации
 * (title/resizable не применяются; остальные применяются). Функции, неприменимые
 * к popup-классу, возвращают false с диагностикой: forma_window_set_title,
 * forma_window_set_custom_titlebar; не имеют видимого эффекта: set_icon,
 * flash, set_progress_*; отказывают платформенно: minimize/maximize/restore.
 *
 * Единый цикл главного окна охватывает группу: forma_window_render(root)
 * выполняет кадр root и каскадно кадры всех спутников (dirty rendering —
 * спутник без изменений кадр пропускает); forma_window_wait_event(root)
 * просыпается по вводу, задачам и tooltip-deadline любого окна группы.
 * Главный цикл приложения обслуживает ВСЕ спутники через render(root) —
 * отдельный цикл на спутник не нужен и не поддерживается.
 *
 * Контракт forma_window_render(спутник): это НЕ независимый рендеринг
 * спутника. В steady-state (кадр текущего цикла уже выполнен каскадом)
 * вызов — no-op; принудительный кадр всей группы выполняет только
 * forma_window_render(root). До первого render(root) прямой вызов
 * выполняет кадр upcoming-цикла (подготовительный рендер свежесозданного
 * спутника). Повторный dispatch событий и задач окна в пределах цикла
 * исключён (frame-epoch).
 */
typedef struct {
	/* D13 (SONUS): служебный член макроса forma_floatwin_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	/*
	 * Конфигурация window переносится в спутник как есть: размер,
	 * min/max (нативная клампа popup поддерживается) и root_color
	 * применяются; title и resizable не применяются (popup-класс не
	 * предоставляет заголовка и пользовательского изменения размера).
	 * Программное изменение размера — forma_floatwin_set_size (этап 7).
	 *
	 * Спутник безрамочный (popup-класс): rounding применим всегда при
	 * поддержке платформой; rounding > 0 автоматически запрашивает
	 * прозрачность. Публичный кастомный титлбар к спутнику неприменим.
	 */
	FormaWindowConfig window;

	/*
	 * Клавиатурная политика, фиксируется НА СОЗДАНИЕ (runtime-переключение
	 * не поддерживается, R-SDL-1). unset / true — спутник может принимать
	 * клавиатурный фокус; false — SDL_WINDOW_NOT_FOCUSABLE: спутник
	 * принимает мышь и остаётся полностью интерактивным, но не
	 * перехватывает клавиатурный фокус у root.
	 */
	FormaBool focusable;
} FormaFloatWinConfig;

#ifdef __cplusplus
#define forma_floatwin_config(...) (&static_cast<const FormaFloatWinConfig&>(FormaFloatWinConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaFloatWinConfig.forma_reserved): пустой
 * вызов forma_floatwin_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_floatwin_config(...) (&(FormaFloatWinConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

/*
 * Создаёт FloatingWindow, привязанный к основному окну owner. owner — только
 * живое root-окно активного runtime. Спутник наследует шрифты root (adopt) и
 * вступает в его GL share group; создаётся скрытым.
 *
 * Возвращает спутник или NULL при отказе (NULL owner/config, owner не root
 * либо уничтожается, чужой поток, невалидный config.window, OOM).
 * Диагностика — Diagnostic Journal. Отсутствие необязательных возможностей
 * (shaping и т.п.) созданию не препятствует.
 *
 * Ресурсы группы (шрифты, изображения) создаются через любое окно группы:
 * forma_font_load(спутник, ...) регистрирует шрифт в групповом реестре и
 * печёт атлас на producer-контексте root; forma_image_load(спутник, ...)
 * загружает текстуру в контексте спутника. Уничтожение ресурса снимает
 * ссылки по всем окнам группы.
 */
FORMA_API FormaWindow *forma_floatwin_create(FormaWindow *owner,
	const FormaFloatWinConfig *config);

/*
 * Возвращает основное окно живого спутника; для живого основного окна NULL.
 * Контракт времени жизни указателя — общий контракт FormaWindow: вызов с уже
 * уничтоженным указателем является нарушением контракта, как у любого
 * оконного API. Tombstone-реестры не вводятся.
 */
FORMA_API FormaWindow *forma_floatwin_get_owner(const FormaWindow *window);

/*
 * Этап 7: геометрия спутника. Координаты — логические px поверхности-
 * источника (клиентская область root либо bounds anchor-виджета); пересчёт
 * каждый кадр каскада render(root): move/resize/DPI root и движение
 * anchor-виджета — спутник следует без действий приложения. Конверсия в
 * native — масштабом root; выход за клиентскую область допустим там, где
 * позволяет платформа (Windows: без клампы; Wayland клампит WM).
 *
 * Функции строго для спутников: вызов с живым основным окном возвращает
 * false с диагностикой, состояние не изменяется. Также false: NULL,
 * уничтожаемое окно, чужой поток, невалидные аргументы.
 */

/*
 * Позиционирует спутник относительно клиентской области основного окна.
 * Режимы FormaPos: PX/PERCENT/OUTSET ставят начальный край спутника
 * (OUTSET — на value за концевым краем области: value > 0 — снаружи, отступ
 * сохраняется при любом размере спутника), CENTER — центр, END — концевой
 * край. Unset-ось (FormaPos{0}) сохраняет своё значение; вызов с обеими
 * осями unset — no-op. Установленный anchor снимается.
 */
FORMA_API bool forma_floatwin_set_position(FormaWindow *floatwin, FormaPos x, FormaPos y);

/*
 * Программный размер спутника в логических px его поверхности; клампится
 * min/max из config.window (нативная WM-клампа popup). width/height < 1 —
 * отказ. FORMA_EVENT_WINDOW_RESIZED доставляется после фактического
 * применения; совпадающий размер не переотправляется.
 */
FORMA_API bool forma_floatwin_set_size(FormaWindow *floatwin, int width, int height);

/*
 * Привязывает спутник к виджету основного окна: x/y разрешаются относительно
 * bounds anchor-виджета (те же режимы FormaPos; unset-ось сохраняет своё
 * значение) и пересчитываются каждый кадр. Скрытие anchor временно скрывает
 * спутник (forma_window_is_hidden не меняется); восстановление восстанавливает
 * запрошенную видимость; уничтожение anchor открепляет спутник с сохранением
 * последней эффективной позиции. anchor == NULL — явная отвязка (x/y не
 * применяются); anchor другого окна — отказ. Установленные позиционные hints
 * (set_position) снимаются.
 */
FORMA_API bool forma_floatwin_set_anchor(FormaWindow *floatwin, const FormaWidget *anchor,
	FormaPos x, FormaPos y);

FORMA_EXTERN_C_END

#endif
