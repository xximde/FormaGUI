#ifndef FORMA_WINDOW_INTERNAL_H
#define FORMA_WINDOW_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>

#include <forma/forma_types.h>
#include <forma/forma_tooltip.h>
#include <forma/forma_window.h>

#include "core/overlay/forma_overlay_internal.h"
#include "core/object/forma_object_internal.h"
#include "core/events/forma_event_internal.h"
#include "core/focus/forma_focus_internal.h"
#include "core/forma_namemap.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/scope/forma_scope.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_dialog_internal.h"
#include "core/window/forma_tray_internal.h"
#include "platform/platform_types.h"
#include "rendering/forma_nuklear_clip_bridge_internal.h"

typedef struct FormaFont FormaFont;
typedef struct FormaFontVariantEntry FormaFontVariantEntry;
typedef struct FormaImage FormaImage;
typedef struct FormaPlatformWindow FormaPlatformWindow;
typedef struct FormaPlatformLock FormaPlatformLock;
typedef struct FormaScreenManager FormaScreenManager;
typedef struct FormaWidget FormaWidget;
typedef struct FormaPopup FormaPopup;
typedef struct FormaTooltip FormaTooltip;

/* T1: узел cross-thread task-очереди Window (forma_window_post). */
typedef struct FormaWindowTask {
	void (*fn)(FormaWindow *window, void *userdata);
	/* D07: освобождение userdata отменённой задачи (drop очереди при
	 * destroy окна, остаток flush с destroy_pending). NULL - userdata
	 * задачей не владеет. */
	void (*dtor)(void *userdata);
	void *userdata;
	struct FormaWindowTask *next;
	/* Диагностика (diag.h): ambient-контекст потока-постановщика, снятый в
	 * момент enqueue. flush в UI-потоке открывает дочернюю операцию
	 * (parent = diag_op) по этим значениям; указателей на чужой TLS нет. */
	uint64_t diag_op;
	uint64_t diag_parent;
} FormaWindowTask;

/*
 * Индекс имён виджетов Window - FormaNameMap (core/forma_namemap.h).
 *
 * Ключом каждой записи служит собственный буфер widget->name: индекс строки
 * не копирует и не освобождает. Запись удаляется в единой точке уничтожения
 * widget до free буфера, а при переименовании новая запись вставляется до
 * удаления старой - так в индексе никогда не остаётся висячего указателя.
 */

/*
 * Per-frame состояние маршрутизации прокрутки (этап 2), сбрасывается в
 * начале каждого кадра в forma_window_render.
 *
 * Wheel-цель кадра не хранится: forma_scroll_route_apply разрешает её в
 * момент применения - верхний hit-регион текущего кадра под курсором,
 * затем первый прокручиваемый контейнер по ancestor chain (0.9.0-D3).
 * Изменение offset отображается в следующем кадре через
 * forma_scroll_sync_native() в enter().
 */
typedef struct {
	bool text_edit_active;     /* активен текстовый ввод: клавиатурная прокрутка подавлена */
	/* F2: активный edit принадлежит многострочному Input — Tab уходит
	 * редактору (вставка \t) вместо обхода фокуса. */
	bool text_edit_multiline;
	/* K6: делегированный контур (умирает вместе с ним на K3). Нативный
	 * редактор форка при hover обнуляет nk_input.mouse.scroll_delta.y
	 * (nuklear.h:21426-21428), и раньше Forma узнавала об этом из самой
	 * дельты. Решения Forma дельту не читают, поэтому факт «ось Y съедена
	 * нативным потребителем» передаётся флагом кадра: форма не знает,
	 * СКОЛЬКО осталось у Nuklear, она знает, что вклад уже применён. */
	bool wheel_eaten_y;
	FormaObjectId scrollbar_scope; /* верхний scrollbar под курсором кадра (leave, post-order); 0 = нет */
	/* R01: верхняя полоса кадра зарегистрирована в overlay render (полоса
	 * popup-контента рисуется НА своей панели, а не под ней). */
	bool scrollbar_scope_overlay;
	/* LAY-35: снимок заявки press_intercept (гейт по геометрии
	 * last-presented кадра). Если полоса сдвинулась между кадрами
	 * (resize/контент), заявка сделана по прежнему track, а overlay-фаза
	 * применяет press по текущему — без фолбэка на снимок клик терялся
	 * (ни полоса, ни виджет под ней). Живёт ровно кадр: routing обнуляется
	 * в начале кадра до intercept, читается в overlay-фазе. */
	bool stale_press_valid;
	FormaObjectId stale_press_scope;
	FormaScrollAxis stale_press_axis;
	struct nk_rect stale_press_track;
	struct nk_rect stale_press_rect; /* track ∩ visible кадра заявки (геометрия, по которой решали) */
	bool stale_press_overlay;
} FormaWindowScrollRouting;

struct FormaWindow {
	/* Р-4: ядерная идентичность окна (forma_types.h: объекты с FormaObject
	 * в начале). Выдаётся при создании, не переиспользуется; наружу —
	 * forma_window_get_id/forma_window_resolve. */
	FormaObject object;
	/* Интрузивный процессный реестр окон (forma_window_resolve). */
	FormaWindow *next_window;
	FormaPlatformWindow *platform;
	FormaTree tree;
	FormaOverlayManager overlays;
	/* K1 (D4): кадровые скоупы окна. root_scope владеет носителем корневого
	 * скоупа и живёт вместе с окном; scope_current — скоуп, открытый в этом
	 * кадре (корень до overlay-прохода, панель — во время его обхода). За
	 * кадр их ровно один, поэтому стек не нужен: группы подменяют панель
	 * носителя, а не запись. Аксессоры forma_scope.* читают scope_current, а
	 * не ctx->current. */
	FormaScope root_scope;
	FormaScope *scope_current;

	FormaObjectId root_id;

	FormaWidget *widgets_head;
	FormaFont *fonts_head;
	FormaImage *images_head;
	FormaFont *font;
	/* Отложенное перестроение atlas после forma_font_destroy: destroy не
	 * печёт атлас синхронно (иначе N удалений = N полных bake, O(N²)),
	 * rebuild выполняется один раз в начале ближайшего кадра либо при
	 * следующей шрифтовой операции окна. */
	bool fonts_stale;
	/* Кэш size-вариантов шрифтов (forma_widget_set_font_size); записи
	 * window-owned, освобождаются forma_font_destroy_all. */
	FormaFontVariantEntry *font_variants;
	FormaWidget *custom_titlebar;

	/* Имена → widget; уникальность имён глобальна в пределах Window. */
	FormaNameMap name_index;

	FormaScreenManager *screen_managers_head;
	FormaScreenManager *screen_managers_tail;

	/* Реестр popup-компонентов окна: topmost-Escape (F3), modal-scope
	 * фокуса (F1). Интрузивный список, owner — окно. */
	FormaPopup *popups_head;
	/* Tooltip-компонент Window (forma_tooltip): ленивая инициализация при
	 * первом set_tooltip с непустым текстом либо при первом tick с живым
	 * hover-кандидатом. Освобождается forma_tooltip_window_cleanup. */
	FormaTooltip *tooltip;

	/* T1: cross-thread task-очередь (forma_window_post). FIFO под
	 * task_lock; flush в UI-потоке в начале forma_window_render. */
	FormaPlatformLock *task_lock;
	FormaWindowTask *task_head;
	FormaWindowTask *task_tail;

	/*
	 * T3: глубина drain-фазы posted-задач — исполнение очереди в начале
	 * forma_window_render до открытия кадра (render_depth == 0 и
	 * mutation_scope не активен: структурные мутации из задач разрешены
	 * штатными гейтами). Ненулевой счётчик откладывает forma_window_destroy
	 * (окно не освобождается под ногами у исполняемых задач) и отклоняет
	 * повторный forma_window_render из задачи.
	 */
	uint32_t task_drain_depth;

	/* Запущенные file dialog'и (forma_dialog_internal.h): refcount-контексты,
	 * уничтожаются с окном. Cleanup - до drop task-очереди (порядок в
	 * forma_window_cleanup). */
	FormaDialogContext *dialogs_head;
	FormaDialogContext *dialogs_tail;

	/* System tray (forma_tray_internal.h): window-owned, уничтожаются с
	 * окном. Cleanup - ПОСЛЕ drop task-очереди: отброшенные доставочные
	 * задачи не выполнятся, tray освобождается принудительно. */
	FormaTray *trays_head;
	FormaTray *trays_tail;

	/*
	 * Этап 2 (FloatWin): спутниковые окна. У root - голова/хвост
	 * интрузивного списка владения; у спутника - floatwin_owner и ссылка
	 * следующего. Порядок списка фиксирует порядок каскадного уничтожения
	 * (раньше platform destroy root) и синхронного скрытия/уничтожения.
	 */
	FormaWindow *floatwins_head;
	FormaWindow *floatwins_tail;
	FormaWindow *floatwin_owner;
	FormaWindow *floatwin_next;

	FormaColor root_color;

	/*
	 * Hit-test snapshot текущего GUI frame.
	 *
	 * Regions записываются в traversal order, совпадающем с порядком
	 * отрисовки (регистрация в enter до отрисовки виджета): последний
	 * регион, содержащий точку, - верхний. Platform проверяет их в обратном
	 * порядке, target resolution - тоже. Overlay-регионы (id == 0)
	 * добавляются после traversal и потому перекрывают основное дерево.
	 *
	 * Buffer сохраняется между frames и увеличивается только тогда,
	 * когда текущей capacity недостаточно.
	 */
	FormaPlatformHitRegion *hit_regions;
	size_t hit_region_count;
	size_t hit_region_capacity;
	/* EVT-24: latch диагностики отказа публикации — одна запись на streak
	 * неудач (снятие при успехе), шторм кадров не вытесняет ring. */
	bool hit_region_fail_reported;
	/* Tooltip (forma_tooltip): traversal контента неинтерактивной панели не
	 * публикует hit-регионы. Выставляется только вокруг traversal контента
	 * tooltip — scoped, обычные overlay и основное дерево не затрагивает. */
	bool suppress_hit_regions;

	/*
	 * Geometric clipping (clipping §4.2 п.7): арена записей цепей кадра.
	 * Записи ставит funnel групп (FormaBox/FormaFloatLayout) в traversal
	 * порядке; снап слоёв выполняется на лету в обходе цепи, потому что
	 * квант известен только после nk_convert. Публикуется в платформенное
	 * окно перед set_hit_regions (асинхронный системный hit-test), а
	 * внутренний hit-test читает её же напрямую (тот же поток, авторитетно).
	 * Рост буфера - как у hit_regions: между кадрами, ёмкость только вверх.
	 *
	 * clip_current_id - цепь, действующая на регистрируемый hit-регион
	 * (CLIP-цепь ближайшего открытого контейнера; регионы вне групп несут 0).
	 * clip_open_depth - число открытых цепей в кадре: ненулевой при завершении
	 * кадра означает несбалансированный begin/end.
	 */
	FormaClipRecord *clip_records;
	size_t clip_record_count;
	size_t clip_record_capacity;
	unsigned int clip_current_id;
	uint32_t clip_open_depth;
	/* Latch диагностики отказа роста арены в funnel'е групп (OOM) - одна
	 * запись на streak; отдельна от publish-лэтча ниже, чтобы успех
	 * публикации одной стороны не снимал lэтч другой. */
	bool clip_arena_fail_reported;
	/* Latch диагностики отказа публикации снимка в платформенное окно. */
	bool clip_fail_reported;
	/* Стиль tooltip уровня Window (forma_window_set_tooltip_style). Хранится
	 * в Window, а не в lazy-компоненте: стиль задаётся до первой панели и
	 * читается компонентом каждый кадр. */
	FormaTooltipStyle tooltip_style;

	FormaWindowScrollRouting scroll_routing;

	/*
	 * Scrollbar-взаимодействие (этап 3); персистентны между кадрами.
	 * hover_scope — верхний scrollbar под курсором прошлого кадра: по его
	 * геометрии свежий клик перехватывается до traversal; drag_scope —
	 * активный захват thumb, каждый кадр валидируется поиском по дереву.
	 * *_overlay (R01) — соответствующая полоса зарегистрирована в overlay
	 * render (popup-контент): её панель не блокирует собственный клик/drag.
	 */
	FormaObjectId scrollbar_hover_scope;
	bool scrollbar_hover_overlay;
	FormaObjectId scrollbar_drag_scope;
	bool scrollbar_drag_overlay;

	/* Event Core (этап 3): identity-состояния и diagnostic sink, см.
	 * core/events/forma_event_internal.h. */
	FormaEventCore event_core;

	/* Focus manager (0.9.1 §4): identity фокуса и порядок Tab-обхода, см.
	 * core/focus/forma_focus_internal.h. */
	FormaFocusManager focus;

	/*
	 * Счётчик layout-проходов геометрии. layout_frame инкрементируется в
	 * начале traversal кадра; layout_frame_done принимает его значение по
	 * завершении traversal. forma_widget_get_bounds считает геометрию
	 * актуальной, когда bounds_frame виджета равен одному из двух: проход
	 * завершён (штатное чтение между кадрами) или проход ещё идёт и виджет
	 * уже разложен в нём (чтение из callback во время traversal). Виджеты,
	 * пропущенные последним завершённым проходом (SKIP_CHILDREN, detached),
	 * отсеиваются: их stamp старше layout_frame_done.
	 */
	uint64_t layout_frame;
	uint64_t layout_frame_done;

	unsigned render_depth;
	/* P12: кадр нужен (форма изменена с прошлого рендера: ввод прошлого
	 * кадра, колбэки, invalidate). Снимается в начале каждого render. */
	bool needs_render;
	/* Метрики шрифтов изменились (успешное перестроение atlas из
	 * forma_font_apply_descriptions): компоненты с кэшированной метрикой
	 * (Recycler prefix) пересчитываются в drain-фазе следующего render,
	 * до открытия кадра. */
	bool fonts_metrics_dirty;
	/* Счётчик изменений метрик, растёт вместе с флагом: кэш, заполненный
	 * ПОСЛЕ изменения (forma_font_load до set_count), уже отражает актуальные
	 * метрики — drain не пересчитывает его повторно (сравнение поколений). */
	uint32_t fonts_metrics_generation;
	bool destroy_pending;
	bool open;
	/* Скрытое окно (forma_window_hide): runtime жив, задачи и dispatch
	 * работают, traversal/отрисовка/swap пропускаются. */
	bool hidden;

	/* Этап 3 (FloatWin): frame-epoch — цикл (вход forma_window_render root)
	 * последнего выполненного кадра окна; кадр окна выполняется не чаще
	 * одного раза на цикл. UINT64_MAX — кадра ещё не было. */
	uint64_t frame_cycle;
	/* Этап 3 (FloatWin): эффективная видимость спутника (запрошенная И root
	 * не скрыт и не свёрнут); отслеживает нативную видимость поверхности.
	 * Библиотека — единственный авторитет: изменение только через sync
	 * (forma_window_floatwin_sync_visible) с forma_platform_window_set_visible. */
	bool floatwin_effective_visible;

	/*
	 * Этап 7 (FloatWin): геометрия спутника. Позиционные hints разрешаются
	 * каждый кадр каскада render(root) вне dirty-gate: unset-ось сохраняет
	 * последнее применённое значение; set_position вытесняет anchor,
	 * set_anchor вытесняет позиционные hints. floatwin_anchor — виджет
	 * дерева owner; ссылка снимается при уничтожении виджета
	 * (forma_window_floatwin_on_widget_destroy) с сохранением последней
	 * эффективной позиции. floatwin_size — последний запрошенный логический
	 * размер спутника (0 = не задан); переприменяется при смене масштаба
	 * поверхности (per-surface DPI).
	 */
	FormaPos floatwin_pos_x;
	FormaPos floatwin_pos_y;
	const FormaWidget *floatwin_anchor;
	FormaPos floatwin_anchor_x;
	FormaPos floatwin_anchor_y;
	int floatwin_size_w;
	int floatwin_size_h;
	/* Этап 7: масштаб поверхности, при котором floatwin_size применён
	 * последний раз; расхождение с платформенным масштабом триггерит
	 * пере-применение логического размера после DPI-смены спутника. */
	float floatwin_applied_scale;

	/*
	 * S07: глубина активной декларативной сборки (forma_ui_build/forma_ui_add/
	 * forma_ui_popup). Общий бюджет рекурсии компонент-колбэков: вложенные
	 * сборки продолжают счёт вместо перезапуска с нуля, само-рекурсия
	 * компоненты упирается в FORMA_UI_MAX_DEPTH. Ноль — сборки нет.
	 */
	uint32_t ui_build_depth;

	/*
	 * FUI-05 (V-A): сессионный журнал out-слотов. Массив указателей
	 * FormaWidget**, регистрируемых walker'ом при записи .out в зоне
	 * component-колбэка (ui_component_depth > 0). Живёт строго внутри
	 * внешней декларативной сессии окна: отказ компонента обнуляет слоты
	 * по курсору входа, отказ внешней сессии — все; успех освобождает
	 * массив без обнуления. За пределами сессии адресов слотов не хранит
	 * (release на каждом внешнем выходе; free и на destroy окна).
	 */
	FormaWidget ***ui_out_slots;
	size_t ui_out_count;
	size_t ui_out_cap;

	/*
	 * FUI-05 (аудит 2026-12-03; V-A с волны 5b-R): ненулевое значение —
	 * находимся внутри component-колбэка. В этой зоне .out пишется
	 * синхронно только после регистрации слота в журнале окна
	 * (ui_out_slots); отложенных записей нет — адрес слота живёт в стеке
	 * внешней сессии.
	 */
	uint32_t ui_component_depth;

	/*
	 * FUI-27 (аудит 2026-12-03): ObjectId виджета, объявившего
	 * .meta_titlebar_self в текущей декларативной сессии (build/add/popup
	 * верхнего уровня). Повторное декларативное объявление через границу
	 * компонента в той же сессии отклоняется (FORMA_UI_ERR_META);
	 * перекрывание в разных вызовах сохраняет императивную replace-
	 * семантику: маркер сбрасывается на старте каждой новой сессии.
	 */
	FormaObjectId ui_titlebar_claim;

	/*
	 * D02: глубина области фабрики Recycler. Внутри fill-колбэка шаблона
	 * forma_widget_add разрешён в render-фазе: корень экземпляра уже
	 * attach к viewport, traversal в этот момент не итерирует его детей
	 * (их ещё нет). Ноль — области нет.
	 */
	uint32_t factory_depth;
};

/*
 * Target resolution для будущего Event Core (этап 2): верхний живой виджет
 * под точкой по hit-регионам последнего завершённого кадра.
 */
typedef enum {
	FORMA_HIT_TEST_NONE = 0,  /* региона под точкой нет */
	FORMA_HIT_TEST_BLOCKED,   /* точка под overlay/popup: цель - нативный Nuklear */
	FORMA_HIT_TEST_WIDGET     /* цель - виджет ядра, см. id/enabled */
} FormaHitTestKind;

typedef struct {
	FormaHitTestKind kind;
	FormaObjectId id;   /* WIDGET: identity цели; 0 иначе */
	bool enabled;       /* WIDGET: доступен ли виджет для ввода */
} FormaHitTestTarget;

/*
 * Разрешает target по координатам logical space (те же координаты, что у
 * hit-регионов и raw-событий после деления на ui_scale). Регионы
 * destroyed/pending delete/detached пропускаются с провалом к нижележащему;
 * идентичность валидируется поиском по дереву в момент вызова, небезопасных
 * указателей интерфейс не возвращает. Вызывать вне построения регионов.
 */
FormaHitTestTarget forma_window_hit_test(const FormaWindow *window, float x, float y);

/*
 * Жив ли виджет с такой identity: attached, видим, не pending delete.
 * Валидация id, хранящегося между кадрами (скролл routing, Event Core).
 */
bool forma_window_widget_valid(const FormaWindow *window, FormaObjectId id);

/*
 * Видимость для фокус- и keyboard-путей (F1): widget_valid плюс требование,
 * чтобы корень леса виджета был главным root окна либо открытым overlay
 * (content-хост popup). Виджеты закрытых popup (корень леса есть, overlay
 * закрыт) фокус не получают. Активный экран — часть главного дерева.
 */
bool forma_window_widget_effectively_visible(const FormaWindow *window, FormaObjectId id);

/*
 * Указатель виджета всё ещё зарегистрирован в окне (не освобождён):
 * проверка ownership-списка по указателю. Для компонентов, хранящих
 * FormaWidget* и чей виджет пользователь может удалить публичным
 * forma_widget_delete в обход компонента (popup content-хост).
 */
bool forma_window_widget_alive(const FormaWindow *window, const FormaWidget *widget);

/*
 * Регистрирует hit-регион кадра. false - регион не зарегистрирован:
 * невалидные аргументы либо отказ роста буфера при нехватке памяти. Отказ
 * не меняет состояние окна. Буфер персистентен между кадрами, а регистрация
 * начинается заново каждым кадром, поэтому после освобождения памяти кадры
 * восстанавливаются автоматически; render-path вызывающие места пропускают
 * регион сознательно - альтернативной обработки в середине traversal нет,
 * деградация ограничена одним кадром.
 */
bool forma_window_add_hit_region(FormaWindow *window, float x, float y, float width, float height, bool draggable, FormaObjectId id);

/*
 * Ставит clip_id последнему региону виджета id (гейт собственного региона
 * клипующего контейнера собственной цепью; регион регистрируется до
 * открытия цепи в visit_enter, см. forma_nuklear_group_begin). Нет региона
 * виджета в кадре (culled, вырезан скроллом) — no-op.
 */
void forma_window_patch_hit_region_clip(FormaWindow *window, FormaObjectId id, unsigned int clip_id);

/*
 * Хук fault-injection тестов: подменяет realloc при росте буфера hit-регионов.
 * NULL означает штатный realloc; сигнатура совпадает с ним.
 */
extern void *(*forma_window_hit_region_alloc_hook)(void *ptr, size_t size);

/*
 * Хук fault-injection тестов: подменяет realloc при росте арены клип-записей
 * funnel'а групп (forma_nuklear_clip_funnel.c). NULL означает штатный realloc;
 * сигнатура совпадает с ним.
 */
extern void *(*forma_window_clip_alloc_hook)(void *ptr, size_t size);

/*
 * Хук fault-injection тестов: подменяет malloc узла task-очереди
 * forma_window_post. NULL означает штатный malloc; сигнатура совпадает с ним.
 */
extern void *(*forma_window_task_alloc_hook)(size_t size);

bool forma_window_is_rendering(const FormaWindow *window);

/*
 * Живой кадр любого окна share group: root или любого из его спутников.
 * Кадр группы — единый контекст исполнения: кадр root закрывается до
 * каскада спутников, поэтому проверка одного окна (forma_window_is_rendering)
 * не покрывает вызов из колбэка спутника. Групповой ресурс (атлас шрифтов,
 * кэш size-вариантов) меняется на producer-контексте root, поэтому
 * перестроение ресурса запрещено, пока открыт кадр любой поверхности
 * группы. Резолвер — штатный root/owner-контур, без отдельного реестра окон.
 */
bool forma_window_group_rendering(const FormaWindow *window);

/* Пометка «метрики шрифтов изменились» (из forma_font_apply_descriptions).
 * Флаг только ставится; потребление — в drain-фазе forma_window_render
 * (forma_recycler_font_metrics_changed), до открытия кадра. */
void forma_window_fonts_metrics_changed(FormaWindow *window);

/* D07 + контракт API-51: внутренний пост задач, владеющих userdata: dtor
 * вызывается ровно один раз на успешный пост - после тела задачи либо на
 * отмене (tasks_drop, остаток flush с destroy_pending). Контракт в
 * forma_window.h. */
bool forma_window_post_with_dtor(FormaWindow *window, FormaWindowTaskFn task,
	FormaWindowTaskDtorFn dtor, void *userdata);

/* Этап 3 (FloatWin): резолвер владельца группового ресурсного реестра
 * (шрифты, кэш size-вариантов) для окна share group: у root — само окно,
 * у спутника — его root (producer атласа). forma_font_load через любое
 * окно группы регистрирует ресурс у root; единая точка обобщения ресурсной
 * архитектуры (§6.2 v2), без is_floatwin-разброса по API. */
FormaWindow *forma_window_resource_owner(FormaWindow *window);

/* WIN-14: ролевой предикат (спутник vs root) - центральная точка рядом с
 * resource_owner; затронутые правками места используют его вместо
 * инлайн-проверок floatwin_owner. */
bool forma_window_is_floatwin(const FormaWindow *window);

/* WIN-21/WIN-28: явный отказ root-only операций на спутнике (progress/flash/
 * icon, file dialog, tray) с journal WINDOW_ROLE_UNSUPPORTED. true = вызывающий
 * должен вернуть false/NULL. */
bool forma_window_floatwin_role_reject(FormaWindow *window);

/*
 * Этап 3 (FloatWin): эффективная видимость спутника = запрошенная (window->hidden)
 * И root не скрыт и не свёрнут. Синхронизирует нативную видимость поверхности
 * спутника с эффективным состоянием (forma_platform_window_set_visible) и
 * floatwin_effective_visible; запрошенное состояние не изменяется.
 * WIN-06: сверка с фактическим нативным флагом обязательна - равенство ledger
 * само по себе не early-exit (WM может скрыть/показать surface помимо ledger).
 * Вызывается: из forma_window_hide/show root (немедленная синхронизация всех
 * спутников), forma_window_show спутника и каскадного прохода render(root)
 * (переходы minimize/restore между кадрами).
 */
void forma_window_floatwin_sync_visible(FormaWindow *root, FormaWindow *sat);

/*
 * Этап 3 (FloatWin): root эффективен (не скрыт forma_window_hide и не
 * свёрнут) — база эффективной видимости спутников. SDL-флаги читаются
 * на момент вызова (переходы minimize/restore асинхронны).
 */
bool forma_window_root_effectively_visible(FormaWindow *root);

/* WIN-15: эффективная видимость ОКНА группы (root - его собственная;
 * спутник - root && floatwin_effective_visible). Потребители deadline-
 * очередей (tooltip next_wake) обязаны гейтить на неё, а не на
 * запрошенный hidden-флаг. */
bool forma_window_effectively_visible(FormaWindow *window);

/*
 * Этап 7 (FloatWin): пересчёт геометрии спутника в каскаде render(root),
 * вне dirty-gate спутника. Источник области — bounds anchor-виджета либо
 * клиентская область root (логическое пространство root); разрешение
 * forma_pos_resolve (CENTER/END учитывают логический размер спутника),
 * конверсия в native rel — масштаб root. Совпадающая позиция не
 * переотправляется (дифф в forma_platform_window_set_position).
 */
void forma_window_floatwin_resolve_geometry(FormaWindow *root, FormaWindow *sat);

/*
 * Этап 7 (FloatWin): хук уничтожения виджета owner. Снимает anchor-ссылки
 * спутников: спутник открепляется с сохранением последней эффективной
 * позиции (hints очищаются — каскад больше не двигает спутник).
 */
void forma_window_floatwin_on_widget_destroy(FormaWindow *window, const FormaWidget *widget);

/* Этап 2 (FloatWin): ресурс шрифта чужого окна разрешён, если окна в одной
 * share group атласа (спутник и его root; критерий совпадает с image-путём).
 * Спутник не владеет шрифтами (rebuild на нём невозможен) - потребляет
 * шрифты root; destroy шрифта свипает ссылки по спутникам владельца. */
bool forma_window_font_cross_group_allowed(const FormaWindow *window, const FormaFont *font);

#endif