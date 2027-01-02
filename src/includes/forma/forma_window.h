#ifndef FORMA_WINDOW_H
#define FORMA_WINDOW_H

#include <stdbool.h>
#include <stdint.h>

#include "forma_api.h"
#include "forma_event.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;
typedef struct FormaFont FormaFont;

/*
 * Конфигурация создаваемого Window.
 *
 * min_width/min_height и max_width/max_height задают ограничения размера
 * client area в window coordinates. 0 означает отсутствие ограничения
 * по соответствующей оси. Размеры окна — int-граница оконного менеджера
 * и семантически отличаются от layout-домена виджетов (FormaSize, logical
 * px): режимы AUTO/FILL/PERCENT на окна не переносятся.
 *
 * root_color задаёт цвет фона корневого GUI window.
 *
 * Если root_color не задан (set == false), используется стандартный
 * background Window.
 *
 * transparent запрашивает прозрачное окно (per-pixel alpha): пиксели с
 * нулевой альфой не отображаются композитором платформы. unset — false.
 * Если платформа не поддерживает прозрачность, окно создаётся
 * прямоугольным; отказ записывается в Diagnostic Journal (INFO, один раз
 * на окно, при создании).
 *
 * rounding задаёт радиус скругления всех четырёх углов окна в логических
 * пикселях; unset/0 — без скругления. Скругление применимо только безрамочным
 * окнам: спутникам FloatingWindow (popup-класс безрамочный всегда, при
 * поддержке платформой) и основному окну с активным кастомным титлбаром
 * (forma_window_set_custom_titlebar). У основного окна с системным титлбаром
 * rounding игнорируется: создание и работа окна не затрагиваются, в
 * Diagnostic Journal пишется INFO один раз на окно. Скругляется вся
 * поверхность окна, включая содержимое. Прозрачность из-за rounding
 * автоматически запрашивается только когда скругление применимо (спутник);
 * у основного окна прозрачность включается только при создании, поэтому для
 * скругления при позднем включении кастомного титлбара задайте transparent
 * явно. Явный transparent обрабатывается независимо от rounding. Скругление
 * выполняется механикой SDL_SetWindowShape при её фактической поддержке
 * платформы; при недоступности shaping визуальное скругление сохраняется
 * через прозрачность; если недоступна и прозрачность, окно остаётся
 * прямоугольным (тот же INFO в Diagnostic Journal). Включение кастомного
 * титлбара после создания пере-применяет скругление при доступной
 * прозрачности; отключение возвращает прямоугольную форму. Невалидный
 * rounding (отрицательный либо не-конечный) отвергает всю конфигурацию.
 */
typedef struct {
	/* D13 (SONUS): служебный член макроса forma_window_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	/* Заголовок окна; unset — пустой заголовок; forma_string(NULL) —
	 * явно пустой заголовок. */
	FormaString title;
	int width, height;
	int min_width, min_height;
	int max_width, max_height;
	/* unset — false (окно без пользовательского изменения размера). */
	FormaBool resizable;
	FormaColor root_color;
	/* unset — false (непрозрачное окно). */
	FormaBool transparent;
	FormaRounding rounding;
} FormaWindowConfig;

#ifdef __cplusplus
#define forma_window_config(...) (&static_cast<const FormaWindowConfig&>(FormaWindowConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaWindowConfig.forma_reserved): пустой
 * вызов forma_window_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_window_config(...) (&(FormaWindowConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

/*
 * Window принадлежит вызывающему коду.
 *
 * forma_window_destroy() вне render, mutation scope и исполнения
 * posted-задач освобождает Window и все принадлежащие ему ресурсы.
 *
 * Вызов из callback во время render или из posted-задачи
 * (forma_window_post) только устанавливает destroy_pending и закрывает
 * Window для следующих кадров. Фактическое освобождение выполняется
 * повторным вызовом forma_window_destroy() после возврата из render.
 *
 * forma_window_render() никогда не освобождает Window.
 * После фактического уничтожения указатель недействителен.
 *
 * API2-04: config обязателен (NULL отклоняется) — в отличие от
 * forma_*_create(widget), где NULL означает штатные значения по умолчанию.
 * У окна нет безопасного умолчания для первичных атрибутов, поэтому
 * намеренная асимметрия закреплена контрактом.
 */

FORMA_API FormaWindow *forma_window_create(const FormaWindowConfig *config);
FORMA_API void forma_window_destroy(FormaWindow *window);
FORMA_API bool forma_window_is_open(const FormaWindow *window);
FORMA_API void forma_window_render(FormaWindow *window);

/*
 * Р-4: возвращает идентификатор окна (FormaObjectId) — ядерную идентичность,
 * общую для Window/Widget/Popup (см. forma_types.h). Идентичность назначается
 * при создании, не переиспользуется и не меняется при show/hide и работе UI.
 * NULL window возвращает 0 — нулевой идентификатор ядро не назначает ни
 * одному объекту.
 */
FORMA_API FormaObjectId forma_window_get_id(const FormaWindow *window);

/*
 * Р-4: разрешает идентификатор окна в живое окно процесса. Возвращает NULL,
 * если id равен 0 либо окно с таким идентификатором не живо. После
 * forma_window_destroy идентификатор уничтоженного окна перестаёт
 * разрешаться, а новое окно получает собственный идентификатор —
 * переиспользования нет даже при переиспользовании памяти (адреса).
 * Реестр охватывает root-окна и спутников FloatingWindow. Возвращаемый
 * указатель подчиняется обычным правилам времени жизни окна; разрешение
 * не выделяет память.
 */
FORMA_API FormaWindow *forma_window_resolve(FormaObjectId id);

/*
 * P12: помечает форму изменённой: следующий forma_window_wait_event()
 * завершится немедленно и кадр будет отрисован при следующем render.
 *
 * Обязательна после любых вызовов FormaGUI между кадрами, изменяющих
 * видимое состояние (свойства виджетов, перестроения declarative-слоя,
 * пересборка fonts, экраны), если основной цикл использует
 * forma_window_wait_event(). Изменения внутри render (колбэки) и ввод
 * помечают кадр нужным автоматически.
 */
FORMA_API void forma_window_invalidate(FormaWindow *window);

/*
 * P12: блокирует поток до появления события окна либо до отметки
 * invalidate. События не доставляются и не потребляются: их обработает
 * следующий forma_window_render().
 *
 * Возвращает true, если рендер сейчас нужен: есть событие в очереди SDL
 * либо форма помечена изменённой (invalidate, ввод или колбэки прошлого
 * кадра). false - истёк timeout_ms без событий: приложение может
 * пропустить forma_window_render() и подождать снова.
 *
 * timeout_ms == FORMA_WINDOW_WAIT_FOREVER ждёт неограниченно долго,
 * timeout_ms == 0 проверяет состояние без ожидания. Ожидание блокирующее
 * (E1): возврат по появлению события в очереди, wakeup из
 * forma_window_post() либо invalidate в этом же потоке; регулярных
 * просыпающихся и опроса нет. Приложения с самыми низкими
 * требованиями к задержке ввода могут по-прежнему рендерить каждый кадр.
 *
 * API-55: сентинель лежит внутри домена uint32, поэтому легитимный
 * таймаут ровно 0xFFFFFFFF мс (~49.7 дней) неотличим от бесконечного
 * ожидания и трактуется как сентинель; разведение домена (например
 * int64 с -1 = forever) меняет публичную сигнатуру и отложено на
 * owner-решение.
 *
 * Ожидание и рендер независимы: возврат false не изменяет состояние
 * Window. Дежурный цикл: while (open) { if (wait(...)) render(); }.
 */
#define FORMA_WINDOW_WAIT_FOREVER 0xFFFFFFFFu
FORMA_API bool forma_window_wait_event(FormaWindow *window, uint32_t timeout_ms);

/*
 * Потоковая модель FormaGUI: Window и всё его содержимое принадлежат
 * одному UI-потоку — тому, который вызывает forma_window_render().
 * Прямые вызовы любого другого API Window из другого потока не
 * поддерживаются (результат не определён, включая разрушение объекта).
 * Единственный потокобезопасный вход — forma_window_post().
 *
 * T1/T3: ставит задачу в потокобезопасную очередь Window из любого потока.
 * Задача выполняется в UI-потоке в начале следующего forma_window_render(),
 * до открытия кадра - pump ввода, dispatch событий и traversal ещё не
 * начались: render_depth == 0 и mutation_scope не активен. Задачам доступны
 * структурные мутации (forma_widget_add/delete/reparent, forma_ui_add/build,
 * forma_window_set_root) и все обычные API; древовидные правки применяются
 * немедленно, как между кадрами, и видны dispatch/traversal того же кадра.
 * Очередь FIFO; порядок постов сохраняется, включая задачи, поставленные
 * из других posted-задач. Выполнение задач помечает кадр нужным. За один
 * render исполняется одна партия: задача, поставленная во время исполнения
 * других задач, уходит на следующий кадр - непрерывный поток постов не
 * превращает render в бесконечный drain.
 *
 * Ограничения: (1) задача не должна уничтожать Window синхронно -
 * forma_window_destroy() из задачи откладывается штатным образом
 * (destroy_pending): оставшиеся задачи партии пропускаются, кадр не
 * открывается, фактическое освобождение выполняет повторный вызов
 * forma_window_destroy(); (2) владелец
 * приложения обязан завершить (join) все worker-потоки до вызова
 * forma_window_destroy() - пост в уже уничтоженное окно не определён;
 * (3) задача не может отменить своё выполнение: очередь не очищается
 * API пользователя.
 *
 * Возвращает true при постановке; false — NULL window/task, окно
 * уничтожается, OOM узла очереди (задача не выполняется ни в каком кадре).
 *
 * Владение userdata: у forma_window_post деструктора нет - userdata весь
 * срок остаётся собственностью вызывающего кода (и при отказе постановки
 * тоже).
 */
typedef void (*FormaWindowTaskFn)(FormaWindow *window, void *userdata);
FORMA_API bool forma_window_post(FormaWindow *window, FormaWindowTaskFn task, void *userdata);

/*
 * Вариант постановки с деструктором userdata. Контракт владения:
 *
 * - при успешной постановке (true) владение userdata передаётся FormaGUI;
 *   деструктор вызывается ровно один раз - после выполнения тела задачи
 *   либо при уничтожении очереди с невыполненной задачей (отмена при
 *   destroy_pending и снятие очереди при destroy окна);
 * - при отказе (false) деструктор не вызывается: владение userdata
 *   остаётся у вызывающего кода.
 *
 * Поток выполнения деструктора - поток-владелец Window (UI-поток): в
 * drain-фазе forma_window_render сразу после тела задачи либо при снятии
 * очереди в destroy окна (включая каскад группы). Узел очереди
 * освобождается сразу после вызова деструктора.
 *
 * Внутри деструктора допускается освобождение userdata и его ресурсов.
 * Вызовы Forma API недопустимы: при снятии очереди в destroy деструктор
 * исполняется с удерживаемой блокировкой очереди (повторный post -
 * гарантированная блокировка), а на отменённом пути окно уже помечено
 * уничтожаемым. Деструктор получает только userdata, окно не передаётся.
 *
 * Семантика постановки (очередь, FIFO, отказные случаи) совпадает с
 * forma_window_post(); forma_window_post эквивалентен post_with_dtor с
 * dtor == NULL.
 */
typedef void (*FormaWindowTaskDtorFn)(void *userdata);
FORMA_API bool forma_window_post_with_dtor(FormaWindow *window, FormaWindowTaskFn task,
	FormaWindowTaskDtorFn dtor, void *userdata);

/*
 * Назначает единственный корневой layout-контейнер Window.
 *
 * Root должен принадлежать этому Window, поддерживать
 * FORMA_WIDGET_CAP_LAYOUT_ROOT и ещё не находиться в дереве.
 * В текущей реализации допустимы FormaBox и FormaFloat.
 *
 * Window предоставляет root всю логическую клиентскую область.
 * Собственные width/height root при этом не изменяются, но
 * не определяют размер его корневого layout slot.
 *
 * При успешной замене предыдущий root уничтожается вместе
 * со всеми дочерними виджетами.
 *
 * Повторное назначение того же root возвращает true.
 * Передача NULL уничтожает текущий root и оставляет Window
 * без пользовательского содержимого.
 *
 * При ошибке текущий root сохраняется; каждый отказ журналируется
 * WINDOW_SET_ROOT_REFUSED с соответствующим FormaDiagCause.
 * Во время render или уничтожения Window вызов запрещён.
 *
 * Возвращает true при успехе, иначе false.
 */
FORMA_API bool forma_window_set_root(FormaWindow *window, FormaWidget *root);

/*
 * Возвращает текущий корневой контейнер Window.
 *
 * NULL означает отсутствие root, его ожидающееся удаление
 * либо уничтожение Window.
 *
 * Возвращаемый указатель принадлежит Window.
 * Он становится недействительным после удаления или замены root.
 */
FORMA_API FormaWidget *forma_window_get_root(const FormaWindow *window);

/*
 * Ищет виджет по имени в пределах Window.
 *
 * Имя задаётся через config-поле name конкретного виджета либо
 * forma_widget_set_name(). Имена уникальны в пределах Window. Функция
 * находит и attached, и detached виджет: имя существует до фактического
 * уничтожения виджета. Виджет в состоянии отложенного удаления (коммит
 * ещё не выполнен) не возвращается — имя формально занято, но объект
 * уже не переживёт коммит; за результатом обращаются после выхода из
 * mutation scope (forma_window_get_root ведётся так же).
 *
 * Поиск не выделяет памяти. NULL window, NULL, пустая строка либо
 * неизвестное имя возвращают NULL.
 *
 * Возвращаемый указатель принадлежит Window и подчиняется обычным
 * правилам времени жизни виджета.
 */
FORMA_API FormaWidget *forma_window_find_widget(FormaWindow *window, const char *name);

FORMA_API bool forma_window_set_font(FormaWindow *window, FormaFont *font);
FORMA_API FormaFont *forma_window_get_font(const FormaWindow *window);

/*
 * Назначает widget custom titlebar текущего Window.
 *
 * Widget должен принадлежать этому Window, находиться в его дереве
 * и быть видимым на момент назначения.
 *
 * При назначении native window decorations отключаются. Область самого
 * titlebar используется как native draggable region.
 *
 * Children titlebar не наследуют draggable-состояние и перекрывают его
 * собственными hit-test regions. Поэтому interactive child по умолчанию
 * остаётся обычным interactive widget.
 *
 * Для включения drag над конкретным child следует использовать
 * forma_widget_set_draggable().
 *
 * Последующее скрытие titlebar не изменяет режим native decorations.
 *
 * Передача NULL отключает custom titlebar и возвращает native decorations.
 * Уничтожение назначенного titlebar также восстанавливает decorations.
 *
 * Layout и rendering содержимого Window функция не изменяет.
 */
FORMA_API bool forma_window_set_custom_titlebar(FormaWindow *window, FormaWidget *widget);

/*
 * Возвращает назначенный custom titlebar.
 *
 * NULL означает, что Window использует native decorations.
 */
FORMA_API FormaWidget *forma_window_get_custom_titlebar(const FormaWindow *window);

/*
 * Задаёт заголовок окна. NULL означает пустой заголовок. Расчёт на UTF-8.
 * Изменение видно в строке заголовка ОС сразу (до следующего кадра).
 */
FORMA_API bool forma_window_set_title(FormaWindow *window, const char *title);

/*
 * Индикатор прогресса в панели задач (Windows 7+: ITaskbarList3). На
 * платформах без поддержки функции возвращают false, состояние окна не
 * изменяется. Только основное окно: для спутника floatwin — false с
 * диагностической записью (popup-класс не имеет записи панели задач).
 */
typedef enum {
	FORMA_PROGRESS_NONE = 0,        /* индикатор не показан */
	FORMA_PROGRESS_INDETERMINATE,   /* неопределённый прогресс */
	FORMA_PROGRESS_NORMAL,          /* обычный: значение forma_window_set_progress_value */
	FORMA_PROGRESS_PAUSED,          /* пауза (жёлтый на Windows) */
	FORMA_PROGRESS_ERROR            /* ошибка (красный на Windows) */
} FormaProgressState;

FORMA_API bool forma_window_set_progress_state(FormaWindow *window, FormaProgressState state);

/* Значение обычного прогресса, 0.0..1.0 (вне диапазона - отказ).
 * Влияет на отображение при состоянии FORMA_PROGRESS_NORMAL. */
FORMA_API bool forma_window_set_progress_value(FormaWindow *window, float value);

/*
 * Иконка окна из файла изображения (форматы stb_image: PNG, JPEG, BMP и
 * другие). Изображение декодируется в RGBA и копируется платформе: файл
 * после возврата может быть удалён, пиксели освобождаются функцией.
 *
 * path == NULL - отказ (сброс иконки платформой не поддерживается).
 * Иконка панели задач на Linux зависит от окружения (Window Manager).
 * Только основное окно: для спутника floatwin — false с journal.
 */
FORMA_API bool forma_window_set_icon(FormaWindow *window, const char *path);

/*
 * Привлекает внимание к окну: мигание в панели задач.
 * CANCEL - отменить активное мигание; BRIEFLY - однократное; UNTIL_FOCUSED -
 * до получения окном фокуса. Только основное окно: для спутника floatwin —
 * false с journal.
 */
typedef enum {
	FORMA_FLASH_CANCEL = 0,
	FORMA_FLASH_BRIEFLY,
	FORMA_FLASH_UNTIL_FOCUSED
} FormaFlashOperation;

FORMA_API bool forma_window_flash(FormaWindow *window, FormaFlashOperation operation);

/*
 * Скрывает окно. Скрытое окно - не уничтоженное: runtime жив, event loop
 * работает. forma_window_render() продолжает выполнять задачи
 * forma_window_post и dispatch событий (WINDOW_CLOSE_REQUESTED, QUIT
 * доставляются подписчикам), но пропускает traversal, отрисовку и swap:
 * рендер при скрытом окне ничего не рисует и не потребляет GPU.
 *
 * Поведение закрытия не меняется: подписчик WINDOW_CLOSE_REQUESTED решает
 * сам - показать окно (forma_window_show) или уничтожить
 * (forma_window_destroy); перехват закрытия ради сворачивания в tray - задача
 * приложения.
 *
 * Вызов во время render/callback отклоняется (как мутации дерева).
 * Возвращает void; повторный hide - no-op.
 */
FORMA_API void forma_window_hide(FormaWindow *window);

/*
 * Показывает ранее скрытое окно и помечает кадр нужным (invalidate).
 * Повторный show для видимого окна - no-op.
 */
FORMA_API void forma_window_show(FormaWindow *window);

/* true - окно скрыто forma_window_hide() и ещё не показано обратно. */
FORMA_API bool forma_window_is_hidden(const FormaWindow *window);

/*
 * Состояние окна по данным оконного менеджера (2.0). Hidden (forma_window_hide)
 * и minimized - независимые состояния: скрытие не сворачивает окно, сворачивание
 * не скрывает его для FormaGUI.
 */
typedef enum {
	FORMA_WINDOW_STATE_NORMAL = 0,
	FORMA_WINDOW_STATE_MINIMIZED,
	FORMA_WINDOW_STATE_MAXIMIZED
} FormaWindowState;

/*
 * Запрос сворачивания окна (2.0).
 *
 * Семантика request/ack SDL: вызов асинхронен, оконный менеджер может
 * отказать. true означает, что запрос принят, а НЕ «состояние изменилось»:
 * факт перехода доставляется событием FORMA_EVENT_WINDOW_MINIMIZED в одном
 * из следующих кадров (SDL шлёт его только после фактического применения).
 * Повторный вызов до перехода - просто ещё один запрос.
 *
 * Вызов из callback виджета или подписки разрешён (гейт только
 * destroy_pending). Отказ: NULL window, чужой поток, окно уничтожается.
 */
FORMA_API bool forma_window_minimize(FormaWindow *window);

/*
 * Запрос разворачивания окна (2.0). Семантика как у forma_window_minimize;
 * доставляется FORMA_EVENT_WINDOW_MAXIMIZED. На окне, созданном с
 * resizable = false, возвращает false без отправки запроса (SDL maximize
 * в этом случае не имеет эффекта).
 */
FORMA_API bool forma_window_maximize(FormaWindow *window);

/*
 * Запрос восстановления окна из minimized/maximized (2.0). Семантика как у
 * forma_window_minimize; доставляется FORMA_EVENT_WINDOW_RESTORED. Он не
 * означает переход в NORMAL: восстановленное из минимизации окно может
 * остаться MAXIMIZED - итог определяет forma_window_get_state.
 */
FORMA_API bool forma_window_restore(FormaWindow *window);

/*
 * Актуальное состояние окна на момент вызова (2.0) - чтение SDL-флагов, а
 * не «состояние на момент доставляемого события». Все SDL-события pump
 * применяются до dispatch, поэтому при нескольких событиях состояния в
 * одном кадре подписчики любого из них видят одно и то же итоговое
 * состояние кадра. При одновременных флагах MINIMIZED|MAXIMIZED
 * (минимизированное максимизированное окно на Windows) минимизация старше.
 *
 * SDL_SyncWindow не даёт гарантии успешного перехода: для надёжного
 * определения состояния используйте события состояния, а не опрос.
 *
 * Отказ/нет данных: NULL window или чужой поток - FORMA_WINDOW_STATE_NORMAL
 * (чужой поток дополнительно пишет ERROR WRONG_THREAD в Diagnostic Journal).
 */
FORMA_API FormaWindowState forma_window_get_state(const FormaWindow *window);

/*
 * Программный запрос закрытия (2.0) - эквивалент нативного запроса (кнопка
 * заголовка, QUIT): доставляется FORMA_EVENT_WINDOW_CLOSE_REQUESTED,
 * подписчик отменяет через default_prevented. Кнопка «X» кастомного
 * titlebar должна вызывать именно эту функцию, а не forma_window_destroy.
 *
 * Запрос идемпотентен: N вызовов между кадрами дают одну доставку.
 * Совпадение с нативным запросом в одном кадре дедуплицируется (одна
 * доставка); отмена предотвращает оба намерения сразу («отмены одного
 * достаточно»). Доставка - в dispatch ближайшего кадра: из posted-задачи -
 * в том же forma_window_render, из callback подписки или между кадрами -
 * в следующем. Блокирующий forma_window_wait_event пробуждается немедленно.
 * Повторный запрос после отмены доставляется заново. При потере raw-событий
 * (OOM) доставка не выполняется - окно закрывается штатно (контракт
 * WINDOW_CLOSE_REQUESTED в forma_event.h).
 *
 * Вызов из callback виджета или подписки разрешён. No-op: NULL window,
 * чужой поток, окно уничтожается.
 */
FORMA_API void forma_window_request_close(FormaWindow *window);

/*
 * Подписывает callback на window-level события Window (0.9.1 §2):
 * FORMA_EVENT_KEY_DOWN, FORMA_EVENT_KEY_UP, FORMA_EVENT_TEXT_INPUT,
 * FORMA_EVENT_WINDOW_FOCUS, FORMA_EVENT_WINDOW_RESIZED,
 * FORMA_EVENT_WINDOW_CLOSE_REQUESTED, FORMA_EVENT_WINDOW_MINIMIZED,
 * FORMA_EVENT_WINDOW_MAXIMIZED, FORMA_EVENT_WINDOW_RESTORED. Widget-level
 * типы отклоняются - их подписка выполняется через forma_widget_on.
 *
 * Доставка: в порядке регистрации вместе с доставкой событий кадра
 * (до traversal). Подписчики виджета и window-level подписчики -
 * независимые уровни; bubbling между ними
 * отсутствует (кроме KEY_DOWN/KEY_UP/TEXT_INPUT:
 * они приходят и окну, и widget-подпискам фокус-
 * виджета - см. forma_event.h). WINDOW_RESIZED
 * передаёт логический размер клиентской области; TEXT_INPUT - UTF-8
 * текст платформенного ввода (указатель валиден только внутри callback);
 * WINDOW_CLOSE_REQUESTED - запрос закрытия: подписчик отменяет его через
 * default_prevented, окно остаётся открытым (см. forma_event.h).
 *
 * Подписка во время доставки события не получает уже обрабатываемое
 * событие, но действует со следующего. Отписка во время доставки
 * отложена до конца dispatch.
 *
 * Возврат: id подписки; 0 - отказ (NULL window/callback, недопустимый
 * тип, окно уничтожается, OOM). Полузарегистрированной подписки при OOM
 * не остаётся. Heap-аллокация - один массив на окно, растёт по мере
 * подписок.
 */
FORMA_API FormaSubscription forma_window_on(FormaWindow *window, FormaEventType type,
	FormaEventCallbackFn callback, void *userdata);

/*
 * Отменяет window-level подписку по id, полученному из forma_window_on.
 *
 * Семантика совпадает с forma_widget_off: вне доставки - немедленно,
 * во время доставки callback текущего события - отложена до конца кадра.
 * Повторная отписка того же id возвращает false. Подписки виджетов
 * отменяются только forma_widget_off.
 *
 * Возврат: true - подписка деактивирована; false - NULL window/id либо
 * подписка не существует или уже отменена.
 */
FORMA_API bool forma_window_off(FormaWindow *window, FormaSubscription id);

/*
 * Возвращает виджет с keyboard-фокусом Window (0.9.1 §4).
 *
 * Указатель разрешается поиском по дереву в момент вызова; NULL - фокуса
 * нет. Указатель принадлежит Window и подчиняется обычным правилам
 * времени жизни виджета: хранить его между кадрами запрещено.
 */
FORMA_API FormaWidget *forma_window_get_focused(FormaWindow *window);

FORMA_EXTERN_C_END

#endif
