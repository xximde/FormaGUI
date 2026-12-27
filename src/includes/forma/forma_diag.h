#ifndef FORMA_DIAG_H
#define FORMA_DIAG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "forma_api.h"

FORMA_EXTERN_C_BEGIN

/*
 * Diagnostic Journal: единое диагностическое хранилище FormaGUI.
 *
 * Отказ публичного API → запись в кольцо фиксированных 48-байтовых записей
 * → per-thread error_last → корреляция по op_id → читаемый отчёт
 * forma_diag_op_report. Тексты в записях не хранятся: причина — код из
 * реестра FormaDiagReason, имя печатается отчётом на стороне чтения.
 *
 * Уровень диагностики process-global и работает без активного runtime.
 * По умолчанию ERRORS: пишутся ERROR/CAUSE/SECONDARY; STEP/INFO — на FULL.
 * OFF — полная выработка отключена: записи не создаются, op_id не
 * расходуются, счётчики не двигаются; error_last/error_clear продолжают
 * обслуживать состояние, накопленное до OFF, а journal_snapshot/op_report
 * читают содержимое кольца, накопленное до OFF.
 */

typedef enum {
	FORMA_DIAG_OFF = 0,    /* выработка отключена, ноль побочных эффектов записи */
	FORMA_DIAG_ERRORS = 1, /* ERROR/CAUSE/SECONDARY (по умолчанию) */
	FORMA_DIAG_FULL = 2    /* все виды, включая STEP/INFO */
} FormaDiagLevel;

/* Вид события. ERROR — терминальный исход операции; CAUSE — вклад в отказ;
 * SECONDARY — отказ cleanup/побочного шага; STEP — шаг операции; INFO —
 * контекстное событие. */
typedef enum {
	FORMA_DIAG_KIND_STEP = 0,
	FORMA_DIAG_KIND_CAUSE = 1,
	FORMA_DIAG_KIND_ERROR = 2,
	FORMA_DIAG_KIND_SECONDARY = 3,
	FORMA_DIAG_KIND_INFO = 4
} FormaDiagKind;

/* Категория подсистемы-источника. */
typedef enum {
	FORMA_DIAG_CAT_LIFECYCLE = 0,
	FORMA_DIAG_CAT_TREE = 1,
	FORMA_DIAG_CAT_EVENT = 2,
	FORMA_DIAG_CAT_RENDER = 3,
	FORMA_DIAG_CAT_RESOURCE = 4,
	FORMA_DIAG_CAT_THREAD = 5,
	FORMA_DIAG_CAT_TEST = 6,
	FORMA_DIAG_CAT_UI = 7,
	FORMA_DIAG_CAT_POPUP = 8
} FormaDiagCategory;

/*
 * Реестр причин. Значения не переиспользуются; расширение — новыми
 * значениями. Имя причины в отчётах печатает forma_diag_op_report /
 * forma_diag_print / forma_diag_error_describe; код доступен программно
 * в FormaDiagRecord.reason.
 */
typedef enum {
	FORMA_DIAG_REASON_NONE = 0,
	FORMA_DIAG_REASON_GENERIC_FAILED = 1,
	FORMA_DIAG_REASON_OOM = 2,
	/* Нарушение thread-affinity (единый reject-guard потоков, forma_internal.h).
	 * object_id несёт идентификатор потока-нарушителя (не ObjectId). */
	FORMA_DIAG_REASON_WRONG_THREAD = 3,
	FORMA_DIAG_REASON_INVALID_ARG = 4,

	/* Window creation (категория LIFECYCLE). */
	FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN = 10,     /* STEP: начало составной операции */
	FORMA_DIAG_REASON_WINDOW_CONFIG_INVALID = 11,   /* ERROR: невалидная конфигурация */
	FORMA_DIAG_REASON_WINDOW_ALLOC_FAILED = 12,     /* ERROR: OOM при calloc окна */
	FORMA_DIAG_REASON_WINDOW_RUNTIME_START_FAILED = 13, /* ERROR: runtime не поднялся */
	FORMA_DIAG_REASON_WINDOW_RUNTIME_ALREADY_ACTIVE = 14, /* ERROR: runtime уже активен */
	FORMA_DIAG_REASON_WINDOW_LOCK_FAILED = 15,      /* ERROR: OOM task-lock */
	FORMA_DIAG_REASON_WINDOW_TREE_INIT_FAILED = 16, /* ERROR: отказ forma_tree_init */
	FORMA_DIAG_REASON_WINDOW_PLATFORM_FAILED = 17,  /* ERROR: отказ platform window */
	FORMA_DIAG_REASON_WINDOW_CLEANUP_SECONDARY = 18, /* SECONDARY: cleanup после частичного отказа */
	FORMA_DIAG_REASON_WINDOW_TRANSPARENCY_UNAVAILABLE = 19, /* INFO: прозрачность/скругление не поддержаны
	                                    платформой; окно прямоугольное, один раз на окно */

	/* Popup open (категория POPUP). */
	FORMA_DIAG_REASON_POPUP_OPEN_BEGIN = 20,        /* STEP: начало операции */
	FORMA_DIAG_REASON_POPUP_INVALID_ARGS = 21,      /* ERROR: NULL/bounds не заданы */
	FORMA_DIAG_REASON_POPUP_OVERLAY_FAILED = 22,    /* ERROR: отказ создания overlay */
	FORMA_DIAG_REASON_POPUP_ANCHOR_SYNC_FAILED = 23, /* ERROR: отказ синхронизации anchor */
	FORMA_DIAG_REASON_POPUP_AREA_SYNC_FAILED = 24,  /* ERROR: отказ синхронизации area */
	FORMA_DIAG_REASON_POPUP_OPEN_FAILED = 25,       /* ERROR: отказ overlay_set_open */

	/* Declarative UI (категория UI). UI_ERR_* зеркалят FormaUIError;
	 * value упаковывает (child_index << 8) | depth: depth <= UINT8_MAX
	 * (FORMA_UI_MAX_DEPTH), child_index — 24 бита без коллизий соседям
	 * (FUI-20). */
	FORMA_DIAG_REASON_UI_BUILD_BEGIN = 30,          /* STEP: начало сборки */
	FORMA_DIAG_REASON_UI_ERR_NULL = 31,             /* ERROR: FORMA_UI_ERR_NULL */
	FORMA_DIAG_REASON_UI_ERR_KIND = 32,             /* ERROR: FORMA_UI_ERR_KIND */
	FORMA_DIAG_REASON_UI_ERR_CONFIG_MISSING = 33,   /* ERROR: FORMA_UI_ERR_CONFIG_MISSING */
	FORMA_DIAG_REASON_UI_ERR_PROPERTY = 34,         /* ERROR: FORMA_UI_ERR_PROPERTY */
	FORMA_DIAG_REASON_UI_ERR_CREATE = 35,           /* ERROR: FORMA_UI_ERR_CREATE */
	FORMA_DIAG_REASON_UI_ERR_ADD = 36,              /* ERROR: FORMA_UI_ERR_ADD */
	FORMA_DIAG_REASON_UI_ERR_EVENT = 37,            /* ERROR: FORMA_UI_ERR_EVENT */
	FORMA_DIAG_REASON_UI_ERR_DEPTH = 38,            /* ERROR: FORMA_UI_ERR_DEPTH */
	FORMA_DIAG_REASON_UI_ERR_ROOT_KIND = 39,        /* ERROR: FORMA_UI_ERR_ROOT_KIND */
	FORMA_DIAG_REASON_UI_ERR_ROOT_INSTALL = 40,     /* ERROR: FORMA_UI_ERR_ROOT_INSTALL */
	FORMA_DIAG_REASON_UI_ERR_COMPONENT = 41,        /* ERROR: FORMA_UI_ERR_COMPONENT */
	FORMA_DIAG_REASON_UI_ERR_THREAD = 42,           /* ERROR: FORMA_UI_ERR_THREAD */
	FORMA_DIAG_REASON_UI_ERR_META = 43,             /* ERROR: FORMA_UI_ERR_META */
	FORMA_DIAG_REASON_UI_BUILD_ROLLBACK = 44,       /* SECONDARY: выполнен откат root;
	                                                     value: 1 = set_root(NULL) при откате
	                                                     отклонён (FUI-35/FUI-33), 2 = откат
	                                                     содержимого компонента не выполнен
	                                                     (FUI-04), 3 = forma_popup_destroy
	                                                     при отказе popup отклонён (FUI-33),
	                                                     4 = откат содержимого компонента
	                                                     отменён: в хвосте обнаружен
	                                                     предсуществующий виджет (re-parent,
	                                                     FUI-04/R1), 5 = родитель/host/корень
	                                                     потерян успешным колбэком
	                                                     (ревализация границы или
	                                                     потеря при успешном обходе,
	                                                     FUI-17); scope = ObjectId
	                                                     потерянного виджета */
	FORMA_DIAG_REASON_UI_BUILD_FAILED = 45,         /* ERROR: итоговый отказ сборки;
	                                                     value = FormaUIError первичной ошибки */

	/* Widget structural operations (категория TREE).
	 * value = FormaDiagCause. object_id — виджет-контекст отказа. */
	FORMA_DIAG_REASON_WIDGET_INIT_FAILED = 50,      /* ERROR: конструктор widget */
	FORMA_DIAG_REASON_WIDGET_ADD_FAILED = 51,       /* ERROR: forma_widget_add */
	FORMA_DIAG_REASON_WIDGET_DELETE_FAILED = 52,    /* ERROR: forma_widget_delete */
	FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED = 53,  /* ERROR: forma_widget_reparent */
	FORMA_DIAG_REASON_WIDGET_DETACH_FAILED = 54,    /* ERROR: forma_widget_detach */
	FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED = 55,    /* ERROR: forma_widget_attach */
	FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED = 56,   /* ERROR: forma_widget_destroy */
	FORMA_DIAG_REASON_WIDGET_REORDER_FAILED = 57,   /* ERROR: forma_widget_reorder */
	FORMA_DIAG_REASON_TREE_MUTATION_QUEUED = 58,    /* STEP (FULL): отложенная мутация
	                                    принята; value: 1=delete, 2=reparent,
	                                    3=detach, 4=attach; op — ambient операции
	                                    запроса; commit ссылается на тот же op */
	FORMA_DIAG_REASON_TREE_MUTATION_APPLIED = 59,   /* STEP (FULL): применение в commit */
	FORMA_DIAG_REASON_TREE_MUTATION_APPLY_FAILED = 60, /* ERROR: apply мутации в commit
	                                    провалился (target жив, операция отклонена) */

	/* Cross-thread post (категория LIFECYCLE). */
	FORMA_DIAG_REASON_POST_SUBMITTED = 70,          /* STEP (FULL): задача поставлена;
	                                    op — ambient постановщика */
	FORMA_DIAG_REASON_POST_SUBMIT_FAILED = 71,      /* ERROR: постановка отклонена;
	                                    value = FormaDiagCause */
	FORMA_DIAG_REASON_POST_EXECUTION_BEGIN = 72,    /* STEP (FULL): дочерняя op в
	                                    UI-потоке; parent = op постановщика */
	FORMA_DIAG_REASON_POST_EXECUTION_END = 73,      /* STEP (FULL): callback вернулся */
	FORMA_DIAG_REASON_POST_TASK_DROPPED = 74,       /* STEP (FULL): задача отменена без
	                                    выполнения (drop очереди, destroy_pending) */
	FORMA_DIAG_REASON_WINDOW_ROUNDING_IGNORED = 75, /* INFO: rounding у основного окна
	                                    с системным титлбаром неприменим (кастомный
	                                    титлбар не активен); один раз на окно */

	/* R2: молчаливые отказы (wave band 76..99). */
	FORMA_DIAG_REASON_WINDOW_ROLE_UNSUPPORTED = 76, /* ERROR: root-only window-API вызван
	                                    на спутнике (popup-класс не носит taskbar
	                                    progress/flash/icon); операция отклонена */
	FORMA_DIAG_REASON_HIT_REGION_PUBLISH_FAILED = 77, /* ERROR: OOM расширения буфера
	                                    hit-регионов; value = FormaDiagCause;
	                                    кадр остаётся без hit-цели. Одна запись
	                                    на streak неудач (latch до успеха) */
	FORMA_DIAG_REASON_EVENT_BATCH_INCOMPLETE = 78,  /* ERROR: raw-батч кадра неполон
	                                    (OOM стейджинга платформы): пакет отклонён
	                                    целиком, hover/captures сброшены без эмиссии.
	                                    Одна запись на streak (latch до complete-кадра) */
	FORMA_DIAG_REASON_EVENT_TEXT_DROPPED = 79,      /* SECONDARY: staged-текст
	                                    отклонённого пакета не передан в Nuklear;
	                                    value = число потерянных записей staging */
	FORMA_DIAG_REASON_SPACING_CROSS_IGNORED = 80,   /* INFO: перекрёстная компонента
	                                    FormaSpacing (y у горизонтального Box, x у
	                                    вертикального) не применяется layout'ом;
	                                    одна запись на значение до обнуления */
	FORMA_DIAG_REASON_RECYCLER_JUSTIFY_UNSUPPORTED = 81, /* ERROR: justify != START
	                                    отклонён recycler-конфигом (prefix-модель
	                                    геометрии несовместима с justify_gap);
	                                    value = FormaJustify */
	FORMA_DIAG_REASON_IMAGE_DIMENSION_LIMIT = 82,   /* ERROR: измерение изображения
	                                    > USHRT_MAX недоступно backend-пайплайну
	                                    (nk_image region 16-бит); draw пропускается;
	                                    одна запись на ресурс на измерение */
	FORMA_DIAG_REASON_DPI_UPDATE_FAILED = 83,       /* ERROR: отказ применения
	                                    window limits при смене масштаба; ui_scale
	                                    не закоммичен (пачка атомарна).
	                                    value: 1 = limits, 2 = rollback limits */
	FORMA_DIAG_REASON_WINDOW_SET_ROOT_REFUSED = 84, /* ERROR: forma_window_set_root
	                                    отклонён фазовым гейтом (кадр, traversal,
	                                    mutation scope, destroy_pending) либо
	                                    невалидным root; value = FormaDiagCause */

	/* R3: события/ввод/жизненный цикл окон (wave band 76..99, продолжение). */
	FORMA_DIAG_REASON_EVENT_TEXT_TRUNCATED = 85,    /* SECONDARY: TEXT_INPUT усечён
	                                    по границе UTF-8 на лимите снапшота/стейджинга
	                                    (единый кап EVT-07); value = число отсечённых
	                                    байт; одна запись на кадр */
	FORMA_DIAG_REASON_EVENT_EDGES_SUPERSEDED = 86,  /* INFO: в одном батче несколько
	                                    edge одного типа/кнопки с разными целями:
	                                    built-in гейты кадра берут последний edge
	                                    (last-wins), предшествующие цели видны только
	                                    через подписочную доставку; value = число
	                                    замещённых edge */
	FORMA_DIAG_REASON_WINDOW_PHASE_REFUSED = 87,    /* ERROR: show/hide/wait_event
	                                    отклонены внутри фазы кадра (render/traversal/
	                                    dispatch); value: 1 = show/hide, 2 = wait_event;
	                                    возврат false, состояние не изменено */
	FORMA_DIAG_REASON_WINDOW_WAKEUP_UNAVAILABLE = 88, /* ERROR: wakeup-канал окна недоступен
	                                    (отказ SDL_RegisterEvents или SDL_PushEvent при
	                                    пробуждении): wait_event может спать до deadline
	                                    несмотря на поставленную задачу; value = FormaDiagCause */
	FORMA_DIAG_REASON_GL_CONTEXT_LOST = 89,         /* ERROR: make-current отказ в
	                                    frame_begin/frame_end: кадр не отрисован и не
	                                    представлен; одна запись на streak потерь до
	                                    успешного кадра */
	FORMA_DIAG_REASON_OVERLAY_RENDER_ROUNDS_EXCEEDED = 90, /* ERROR: render-обход
	                                    overlay (WIN-17) не сошёлся за предел раундов:
	                                    колбэки панели плодили новые панели;
	                                    value = число непройденных overlay в кадре */

	/* R5: память/эффекты (wave band 76..99, продолжение). */
	FORMA_DIAG_REASON_EFFECT_BLUR_RETRY = 91,       /* ERROR: транзитный отказ
	                                    Gaussian-ресурсов (init/capacity/weights):
	                                    эффект пропущен, ретрай с экспоненциальным
	                                    backoff по кадрам; одна запись на streak
	                                    до успеха composite; value = порядковый
	                                    номер отказа в streak */
	FORMA_DIAG_REASON_OVERLAY_DEFERRED_DROPPED = 92, /* ERROR: deferred-free overlay
	                                    исчерпал и grow-очередь, и spill, и
	                                    overflow-цепочку (каскадный OOM): объект
	                                    потерян без освобождения; value = число
	                                    потерянных записей на streak (latch до успеха) */
	FORMA_DIAG_REASON_DIALOG_FILTER_LIMIT = 93,     /* ERROR: filter_count file dialog
	                                    превышает bounds guard (переполнение
	                                    аллокации/произвольный размер): диалог
	                                    отклонён целиком; value = заявленное
	                                    число фильтров */

	/* R6-local: GFX-13 (отказ эмитирования кадра, band 94..99). */
	FORMA_DIAG_REASON_RENDER_BUFFER_LIMIT = 94,     /* ERROR: nk_convert отказал —
	                                    рост буфера вывода уткнулся в технический
	                                    потолок (NK_SDL3_*_BUFFER_CEILING или
	                                    nk_sdl3_set_buffer_caps): кадр не эмитирован
	                                    и не представлен (swap пропущен), предыдущий
	                                    полный кадр остаётся на экране; одна запись
	                                    на streak отказов до успешного кадра;
	                                    value = биты nk_convert_result
	                                    (1=param, 2=cmds, 4=vertices, 8=elements) */
	FORMA_DIAG_REASON_RENDER_BUFFER_OOM = 95,       /* ERROR: то же, причина — host
	                                    malloc отказ при динамическом росте буфера
	                                    вывода; кадры восстанавливаются сами при
	                                    освободившейся памяти; value — как выше */
	FORMA_DIAG_REASON_RENDER_CONVERT_PARAM = 96,    /* ERROR: nk_convert отклонил
	                                    параметры конвертации (внутренняя несогласованность
	                                    бэкенда): кадр не представлен; swap пропущен;
	                                    value = биты nk_convert_result */
	/* R03 (RD-08 §5.6): устройство живёт в линейном фоллбеке — backbuffer
	 * без sRGB-способности (запрос SDL не выполнен либо щуп
	 * GL_FRAMEBUFFER_SRGB не прошёл). Кадр рисуется через RGBA16F FBO с
	 * encode-blit'ом; INFO-запись одна на окно. */
	FORMA_DIAG_REASON_PIPELINE_LINEAR_FALLBACK = 97,

	/* Windows-контур GL (round 3, run 140938690917): загрузчик вернул версию
	 * ниже минимальной для пайплайна (шейдеры `#version 330 core`). Окно не
	 * создаётся — отказ с диагностикой вместо AV на первом же GL-вызове
	 * 2.0+. value = версия как GLAD_MAKE_VERSION (10001 = 1.1), 0 =
	 * загрузчик не рабочей. */
	FORMA_DIAG_REASON_GL_VERSION_UNSUPPORTED = 98,

	/* Clipping §4.2 п.7: OOM расширения арены clip-записей либо буфера
	 * публикации; value = FormaDiagCause. Кадр отдаётся без цепей
	 * (unclipped, согласованно для рендера и обоих hit-test'ов). Одна запись
	 * на streak неудач (latch до успеха) - как у hit-регионов. */
	FORMA_DIAG_REASON_CLIP_RECORD_PUBLISH_FAILED = 99,

	/* Маркеры тестов; в production-кодах не используются. */
	FORMA_DIAG_REASON_TEST_A = 100,
	FORMA_DIAG_REASON_TEST_B = 101,
	FORMA_DIAG_REASON_TEST_C = 102
} FormaDiagReason;

/*
 * Причина отказа структурной операции (значение value у WIDGET_*_FAILED,
 * POST_SUBMIT_FAILED). Имя печатает forma_diag_error_describe; код доступен
 * программно.
 */
typedef enum {
	FORMA_DIAG_CAUSE_NONE = 0,
	FORMA_DIAG_CAUSE_INVALID_ARGS = 1,    /* NULL/некорректные аргументы */
	FORMA_DIAG_CAUSE_LIFECYCLE = 2,       /* render-фаза, destroy_pending,
	                                      состояние не допускает операцию */
	FORMA_DIAG_CAUSE_PARENT_INVALID = 3,  /* родитель разрушен, чужое окно,
	                                      не принимает детей */
	FORMA_DIAG_CAUSE_NOT_IN_TREE = 4,     /* widget отсутствует в FormaTree */
	FORMA_DIAG_CAUSE_PENDING_DELETE = 5,  /* сторона в pending-delete */
	FORMA_DIAG_CAUSE_ROOT_FORBIDDEN = 6,  /* root Window/ScreenManager не перемещается */
	FORMA_DIAG_CAUSE_CYCLE = 7,           /* новый parent в поддереве widget */
	FORMA_DIAG_CAUSE_OOM = 8,             /* нехватка памяти */
	FORMA_DIAG_CAUSE_OBJECT_ID = 9,       /* исчерпание ObjectId */
	FORMA_DIAG_CAUSE_DEPTH = 10,          /* превышение глубины дерева */
	FORMA_DIAG_CAUSE_TREE_REJECTED = 11   /* ядро дерева отклонило операцию
	                                      (identity/depth/OOM — на уровне ядра) */
} FormaDiagCause;

/* flags записи. */
#define FORMA_DIAG_FLAG_WORKER 0x1u        /* событие из не-owner потока (последующие фазы) */
#define FORMA_DIAG_FLAG_FIRST_OF_OP 0x2u   /* первая запись этой операции в журнале потока:
                                                отчёт без этого флага в цепочке помечает TRUNCATED */
#define FORMA_DIAG_FLAG_LATCHED 0x4u       /* зарезервировано последующим фазам */

/*
 * Фиксированная запись журнала: sizeof == 48, alignof == 8. Полей-указателей
 * и строк нет: запись самодостаточна и переживает вытеснение соседей.
 */
typedef struct {
	uint64_t seq;          /* монотонный process-global, не сбрасывается restart'ом */
	uint64_t op_id;        /* идентификатор логической операции; 0 = вне операции */
	uint64_t parent_op_id; /* самостоятельная дочерняя операция: op_id родителя */
	uint64_t object_id;    /* FormaObjectId объекта-контекста или 0; для
	                       WRONG_THREAD — id потока-нарушителя */
	uint32_t value;        /* числовая деталь; смысл задокументирован у reason */
	uint32_t timestamp_ms; /* время записи (forma_platform_now_ms), обрезано до u32 */
	uint16_t reason;       /* код причины (FormaDiagReason) */
	uint8_t kind;          /* FormaDiagKind */
	uint8_t category;      /* FormaDiagCategory */
	uint8_t flags;         /* FORMA_DIAG_FLAG_* */
	uint8_t reserved;
} FormaDiagRecord;

/* BUILD-16 (аудит 2026-12-03): документированный ABI кольцевого журнала
 * (capacity * sizeof, D13 §R8) фиксируется на уровне заголовка — сдвиг
 * layout в любом TU падает на компиляции, а не в CI-абигации. */
#ifndef __cplusplus
_Static_assert(sizeof(FormaDiagRecord) == 48, "FormaDiagRecord size changed: documented ABI is 48 bytes");
_Static_assert(_Alignof(FormaDiagRecord) == 8, "FormaDiagRecord alignment changed: documented ABI is 8");
#else
static_assert(sizeof(FormaDiagRecord) == 48, "FormaDiagRecord size changed: documented ABI is 48 bytes");
static_assert(alignof(FormaDiagRecord) == 8, "FormaDiagRecord alignment changed: documented ABI is 8");
#endif

/* API2-12: ёмкость кольца — публичное свойство журнала. Дефолт задаётся
 * runtime_init; лимит — 5 МиБ хранилища (5 242 880 байт), выраженный в
 * записях через зафиксированный выше размер. */
#define FORMA_DIAG_JOURNAL_CAPACITY_DEFAULT 4096u
#define FORMA_DIAG_JOURNAL_CAPACITY_LIMIT \
	((uint32_t)(5242880u / sizeof(FormaDiagRecord)))

/*
 * Последняя ошибка текущего потока. record — полная копия записи, поэтому
 * данные гарантированы независимо от вытеснения в кольце; перезаписывается
 * только следующей ERROR-записью этого же потока (или forma_diag_error_clear).
 * detail_available — запись ещё жива в кольце: полный контекст операции можно
 * получить через forma_diag_op_report; O(1), без чтения записей.
 */
typedef struct {
	FormaDiagRecord record;
	bool detail_available;
} FormaDiagError;

/*
 * Устанавливает/читает уровень диагностики. Process-global, не сбрасывается
 * restart'ом runtime; допустимо до runtime_start и после shutdown.
 */
FORMA_API void forma_diag_set_level(FormaDiagLevel level);
FORMA_API FormaDiagLevel forma_diag_get_level(void);

/*
 * Последняя ошибка ТЕКУЩЕГО потока. false — ошибки нет (не было записи,
 * был clear, либо per-thread состояние недоступно — отказ FLS/OOM):
 * диагностика деградирует без abort. out == NULL → false. Ошибка не
 * очищается автоматически успешными вызовами API — только следующей
 * ERROR-записью этого потока или явным forma_diag_error_clear.
 * Переживает shutdown/restart runtime. ERROR-записи вне кольца (pre-runtime,
 * после shutdown, отсутствие хранилища) также попадают в курсор с
 * detail_available == false; читаемое описание — forma_diag_error_describe.
 */
FORMA_API bool forma_diag_error_last(FormaDiagError *out);

/* Явно сбрасывает последнюю ошибку текущего потока. */
FORMA_API void forma_diag_error_clear(void);

/*
 * Читаемое описание последней ошибки ТЕКУЩЕГО потока — из per-thread
 * курсора, без кольца журнала: работает до runtime_start, после shutdown
 * и при деградации хранилища. Не требует активного runtime, не создаёт
 * второй журнал, не делает heap-аллокаций.
 *
 * Формат (каждая строка завершается \n):
 *   FormaGUI Error Report
 *   Result: <REASON>[(NO_DETAIL)]   NO_DETAIL — запись не отражена в кольце
 *                                   (pre-runtime, деградация, вытеснение)
 *     <REASON>[ op=<id>][ obj=<id>][ value=<v>]
 *                                   для структурных отказов value печатается
 *                                   как cause=<ИМЯ_FORMA_DIAG_CAUSE>
 *
 * Для WRONG_THREAD obj — идентификатор потока-нарушителя.
 *
 * Контракт размера совпадает с forma_diag_op_report: возвращает полный
 * размер без NUL; buffer == NULL или capacity == 0 — запрос размера;
 * ret > capacity - 1 — усечённо, всегда NUL-терминировано при capacity > 0.
 * Ошибки нет — 0, буфер не изменяется. level == OFF не влияет: курсор
 * обслуживается независимо от уровня.
 */
FORMA_API size_t forma_diag_error_describe(char *buffer, size_t capacity);

/*
 * Копирует живые записи кольца от старейшей к новейшей, не более capacity.
 * Возвращает число скопированных записей; 0 — кольцо отсутствует (до
 * runtime_start, после shutdown), записей нет, buffer == NULL или
 * capacity == 0. При capacity меньше live копируются старейшие capacity
 * записей. Копирование под внутренним мьютексом: результат консистентен
 * (порядок seq возрастает, разрывов нет). heap-аллокаций нет.
 */
FORMA_API size_t forma_diag_journal_snapshot(FormaDiagRecord *buffer, size_t capacity);

/*
 * Фактическая ёмкость кольца активных записей (API2-12). 0 — хранилище
 * отсутствует (до runtime_start, после shutdown, ёмкость 0). Для корректного
 * размера буфера snapshot достаточно capacity() записей.
 */
FORMA_API uint32_t forma_diag_journal_capacity(void);

/*
 * Меняет ёмкость кольца активного runtime (API2-12): capacity == 0
 * отключает хранилище (записи — в per-thread курсор и rejected), иначе
 * 1..FORMA_DIAG_JOURNAL_CAPACITY_LIMIT. Возвращает false без изменений:
 * ёмкость сверх лимита, отсутствие активного runtime, OOM (прежние буфер
 * и содержимое сохраняются). Увеличение сохраняет все живые записи в
 * порядке seq; уменьшение сохраняет новейшие, отброшенные старейшие
 * засчитываются в evicted. Операция потокобезопасна относительно
 * записи/чтения журнала; сама она записей в журнал не производит.
 */
FORMA_API bool forma_diag_journal_set_capacity(uint32_t capacity);

/*
 * Читаемый отчёт по операции: записи кольца с op_id == op_id (плюс записи
 * самостоятельных дочерних операций с parent_op_id == op_id), в порядке seq.
 *
 * Формат (каждая строка завершается \n):
 *   FormaGUI Diagnostic Report
 *   Operation: <op_id>[(TRUNCATED)]        TRUNCATED — первая запись
 *                                          операции вытеснена (нет флага
 *                                          FIRST_OF_OP ни у одной записи)
 *   Result: <REASON>|INCOMPLETE            reason последней записи цепочки,
 *                                          если она ERROR; иначе INCOMPLETE
 *     <REASON>[ op=<id>][ obj=<id>][ value=<v>]   записи в порядке seq;
 *                                          op печатается для записей
 *                                          дочерних операций
 *
 * Возвращает размер полного отчёта в байтах без завершающего NUL.
 * buffer == NULL или capacity == 0 — запрос размера: ничего не пишется,
 * возвращается необходимая ёмкость (выделите capacity >= ret + 1).
 * Если ret > capacity - 1, буфер заполнен усечённо (всегда NUL-терминирован
 * при capacity > 0); размер advisory — кольцо меняется конкурентно.
 * op_id == 0, операция не найдена или кольцо отсутствует — 0, буфер не
 * изменяется. Форматирование выполняется вне пользовательских callback'ов;
 * heap-аллокаций нет.
 */
FORMA_API size_t forma_diag_op_report(uint64_t op_id, char *buffer, size_t capacity);

/*
 * Печатает состояние журнала (статистика + все живые записи) в stream.
 * stream == NULL — no-op. Одно heap-выделение под снимок записей; при
 * отказе печатает только статистику. Отладочное удобство, не форматтер
 * отдельной операции.
 */
FORMA_API void forma_diag_print(FILE *stream);

FORMA_EXTERN_C_END

#endif
