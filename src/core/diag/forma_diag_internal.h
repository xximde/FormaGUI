#ifndef FORMA_DIAG_INTERNAL_H
#define FORMA_DIAG_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "forma/forma_diag.h"
#include "platform/platform.h"

/*
 * Внутренний слой Diagnostic Journal. Публичные типы и API — в forma/diag.h;
 * здесь только ядро выработки, lifecycle и ambient-контекст операций.
 *
 * Архитектурные решения (Architecture Decision Report 2026-11-20):
 *  - отдельного TLS Error Chain / TLS History Ring / scope stack /
 *    detached overflow stack / очереди копий / dedup-таблицы НЕТ;
 *  - корреляция — op_id (атомарный счётчик) + parent_op_id в записи;
 *  - per-thread состояние — полная копия последней ERROR-записи (48B) +
 *    ambient-пара (op, parent): единый SDL_TLS-слот на всех платформах
 *    (A1, dtor-реестр адаптера); всего ~80B на поток.
 *
 * Lifecycle: journal живёт от forma_runtime_start до forma_runtime_stop
 * (см. forma.c). Отказ инициализации (OOM ring/lock) НЕ фатален: runtime
 * продолжается, записи попадают в счётчик отказов. Счётчики и монотонные
 * seq/op-счётчики process-global и переживают restart: seq не сбрасывается
 * никогда, поэтому ссылки на записи и per-thread курсор ошибки остаются
 * однозначными в течение всего процесса. Хранилище при shutdown не
 * освобождается (retained storage): читатели, прошедшие ready-проверку до
 * её снятия, не встречают разрушенный mutex; init переиспользует хранилище
 * при совпадающей ёмкости.
 *
 * Контракт callback delivery (Phase 2; зафиксирован, не реализован):
 * единственный потребитель — UI-поток на границе кадра; курсор delivered_seq
 * process-global; копии читаются под lock, вызов callback — вне lock;
 * записи callback'а того же потока доставляются на следующей границе кадра
 * (recursion guard); вытеснение недоставленного диапазона считается
 * пропуском; после shutdown доставка прекращается. Никаких потоков
 * доставки не создаётся.
 */

/* Ёмкость по умолчанию (записей). 4096 * 48B = 192KB. Публичное зеркало —
 * FORMA_DIAG_JOURNAL_CAPACITY_DEFAULT (API2-12); лимит сеттера — LIMIT. */
#define FORMA_DIAG_JOURNAL_CAPACITY FORMA_DIAG_JOURNAL_CAPACITY_DEFAULT

/* Кумулятивные счётчики процесса; переживают shutdown/restart. */
typedef struct {
	uint64_t written;    /* записи, фактически попавшие в кольцо */
	uint64_t evicted;    /* перезаписанные старейшие */
	uint64_t rejected;   /* записи при отсутствии/нулевом хранилище */
	uint64_t filtered;   /* записи, отфильтрованные уровнем (не OFF) */
	uint64_t seq;        /* сырой счётчик seq: число выданных значений */
	uint64_t next_op;    /* сырой счётчик op_id: последний выданный id (0 — не выдавалось) */
	uint32_t live;       /* записей в кольце сейчас */
	uint32_t capacity;   /* ёмкость кольца; 0 — хранилище отсутствует */
	uint32_t level;      /* текущий уровень */
} FormaDiagStats;

/*
 * Инициализирует journal. Вызывается из forma_runtime_start. capacity == 0
 * эквивалентен отсутствию хранилища: инициализация успешна, все записи
 * попадают в rejected. Повторный вызов без shutdown возвращает false и не
 * трогает активное состояние. Отказ аллокации кольца или lock (OOM)
 * возвращает false: journal остаётся отсутствующим, записи отклоняются с
 * подсчётом; abort невозможен.
 */
bool forma_diag_runtime_init(void);

/* То же с явной ёмкостью (внутренняя точка для тестов граничных ёмкостей). */
bool forma_diag_runtime_init_cap(uint32_t capacity);

/*
 * Освобождает journal. Идемпотентен: без активного journal — no-op.
 * Счётчики и seq/op-счётчики не сбрасываются. После shutdown записи
 * отклоняются (rejected), чтение возвращает пустой результат, per-thread
 * курсоры ошибок сохраняются (detail_available становится false).
 *
 * Хранилище (ring, lock) НЕ освобождается: читатели/писатели, прошедшие
 * ready-проверку до её снятия, оперируют ещё живой памятью без UAF;
 * следующая init_cap переиспользует хранилище при совпадающей ёмкости
 * либо заменяет его. Память удерживается до конца процесса (~192KB при
 * ёмкости по умолчанию) — плата за shutdown, безопасный при параллельных
 * читателях.
 */
void forma_diag_runtime_shutdown(void);

/*
 * Выдаёт op_id новой операции: монотонный u64 с 1, 0 зарезервирован.
 * Не сбрасывается между сессиями runtime. При исчерпании u64 (практически
 * недостижимо) возвращает 0 и больше не выдаёт идентификаторы. При уровне
 * OFF возвращается 0 без расходования счётчика.
 */
uint64_t forma_diag_op_alloc(void);

/*
 * Записывает событие. Потокобезопасно: seq выдаётся под lock журнала,
 * порядок слотов кольца совпадает с порядком seq. Разрешение контекста:
 * op_id == 0 → ambient-операция потока (и parent_op_id == 0 → ambient-
 * родитель); явно переданные op_id/parent_op_id используются как есть.
 * Первая запись потока с данным ненулевым op_id получает
 * FORMA_DIAG_FLAG_FIRST_OF_OP — основа детекции TRUNCATED в отчётах.
 * ERROR-записи дополнительно копируются в per-thread курсор ошибки —
 * в том числе вне кольца: при отсутствии хранилища (pre-runtime, shutdown,
 * capacity 0) ERROR получает seq через атомарный счётчик без lock (разрывы
 * seq при этом допустимы: запись в кольцо не попадает, base_seq следующего
 * поколения больше её seq) и видима через error_last/error_describe.
 * Аргументы доверенные (enum-значения умещаются в поля записи),
 * дополнительной валидации нет.
 */
void forma_diag_record(uint64_t op_id, uint64_t parent_op_id, FormaDiagKind kind,
	FormaDiagCategory category, uint16_t reason, uint64_t object_id, uint32_t value);

/*
 * Дочерняя операция с ЯВНЫМ родителем (forma_window_post): id выдаётся как
 * в forma_diag_op_begin, но ambient_parent = parent_op, а не текущий
 * ambient-родитель потока. OFF — 0 без расхода счётчика; недоступное
 * per-thread состояние — id без установки ambient.
 */
uint64_t forma_diag_op_begin_child(uint64_t parent_op);

/*
 * Ambient-контекст операции: пара (op_id, parent_op_id), из которой
 * forma_diag_record разрешает записи с op_id == 0. Хранится в per-thread
 * состоянии; сохранение/восстановление — через локальные переменные C в
 * вызывающем коде (никакого scope stack):
 *
 *   FormaDiagOpCtx saved = forma_diag_op_ctx();
 *   uint64_t op = forma_diag_op_begin();       -- дочерняя: parent = прежний op
 *   ...forma_diag_record(0, 0, ...)            -- записи наследуют (op, parent)
 *   forma_diag_op_ctx_restore(saved);          -- единственная точка выхода
 *
 * forma_diag_op_begin создаёт НОВУЮ самостоятельную операцию с
 * parent_op_id = текущему ambient op. Все три функции при OFF — no-op
 * (begin не расходует счётчик); при недоступном per-thread состоянии
 * begin возвращает id без установки ambient (записи остаются вне операции).
 */
typedef struct {
	uint64_t op;
	uint64_t parent;
} FormaDiagOpCtx;

FormaDiagOpCtx forma_diag_op_ctx(void);
void forma_diag_op_ctx_restore(FormaDiagOpCtx ctx);
uint64_t forma_diag_op_begin(void);

/*
 * Test seam (Q3, 2026-12-17): отказ claim'а per-thread состояния диагностики
 * для заданного потока (идентификатор SDL-платформы). NULL — обычный
 * протокол; вне тестов не устанавливается. Хук проверяется только при
 * открытии свободного слота статической таблицы: уже занятые слоты
 * (например, состояние main-потока, созданное до установки шва) не
 * затрагиваются, поэтому деградация строго локальна для «нового» потока.
 * Отказ — та же деградация, что у исчерпания таблицы и у отказа bind:
 * состояние NULL, error_last/error_clear недоступны, ambient не
 * разрешается, записи в кольцо продолжают писаться; снятие шва
 * восстанавливает состояние при следующем обращении потока.
 * Прежние швы forma_diag_tls_alloc_hook/forma_diag_state_alloc_hook
 * удалены вместе с динамической аллокацией TLS-состояния (Q3). Отказ
 * привязки SDL TLS (bind) алгоритмически совпадает с отказом claim и
 * отдельным швом не покрыт.
 */
extern bool (*forma_diag_tls_claim_fail_hook)(uint64_t thread_id);

/*
 * Освобождение слота по токену: вызывается платформенным деструктором TLS
 * (SDL_CleanupTLS при выходе SDL-потока) с токеном, привязанным ранее.
 * Идемпотентен; 0 и токены вне таблицы игнорируются. После возврата слот
 * доступен новому потоку с нулевым состоянием — курсор мёртвого потока не
 * наследуется, даже если идентификатор потока переиспользован (POSIX
 * pthread_self после join).
 */
void forma_diag_tls_release(uint64_t token);

/*
 * Test seam (API2-12): подмена аллокации кольца журнала (runtime_init_cap и
 * forma_diag_journal_set_capacity). NULL — обычный malloc; хук возвращает
 * malloc-совместимый блок или NULL (OOM-инъекция отказа замены ёмкости при
 * сохранении прежнего содержимого).
 */
extern void *(*forma_diag_ring_alloc_hook)(size_t size);

/* Заполняет кумулятивную статистику. NULL — no-op. */
void forma_diag_stats_get(FormaDiagStats *out);

#endif
