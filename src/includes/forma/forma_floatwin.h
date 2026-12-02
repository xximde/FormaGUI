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
 * Прямой forma_window_render(спутник) остаётся допустимым и не приводит к
 * повторному dispatch: кадр окна выполняется не чаще одного раза на цикл
 * root-рендера (frame-epoch).
 */
typedef struct {
	/*
	 * Конфигурация window переносится в спутник как есть: размер,
	 * min/max (нативная клампа popup поддерживается) и root_color
	 * применяются; title и resizable не применяются (popup-класс не
	 * предоставляет заголовка и пользовательского изменения размера).
	 * Программное изменение размера — forma_floatwin_set_size (этап 7).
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

	/*
	 * «Click-through» (TOOLTIP-класс): окно не получает ни мышь, ни фокус —
	 * все события проходят под ним. Независимо от focusable; не смешивать
	 * с focusable.
	 *
	 * Ограничение этапа 3: SDL 3.4.20 не предоставляет API mouse-passthrough
	 * (ни property создания, ни SDL_SetWindowMousePassthrough; WS_EX_TRANSPARENT
	 * бэкендами не выставляется) — config.mouse_passthrough == true отклоняется
	 * forma_floatwin_create с диагностикой. Поддержка появляется вместе с
	 * соответствующим API SDL; платформенных вызовов в обход SDL3 нет.
	 */
	bool mouse_passthrough;
} FormaFloatWinConfig;

#ifdef __cplusplus
#define forma_floatwin_config(...) (&static_cast<const FormaFloatWinConfig&>(FormaFloatWinConfig{__VA_ARGS__}))
#else
#define forma_floatwin_config(...) (&(FormaFloatWinConfig){__VA_ARGS__})
#endif

/*
 * Создаёт FloatingWindow, привязанный к основному окну owner. owner — только
 * живое root-окно активного runtime. Спутник наследует шрифты root (adopt) и
 * вступает в его GL share group; создаётся скрытым.
 *
 * Возвращает спутник или NULL при отказе (NULL owner/config, owner не root
 * либо уничтожается, чужой поток, невалидный config.window,
 * config.mouse_passthrough == true — нет поддержки в SDL 3.4.20, OOM).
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

FORMA_EXTERN_C_END

#endif
