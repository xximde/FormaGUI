#include <stdarg.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/diag/forma_diag_internal.h"
#include "platform/platform.h"

/*
 * Ядро Diagnostic Journal (Phase 1): фиксированное кольцо записей 48B,
 * один platform-lock, process-global монотонные seq/op-счётчики,
 * кумулятивные счётчики, per-thread курсор ошибки и ambient-контекст
 * операций. Строк и указателей в записях нет; heap-аллокации возможны
 * в forma_diag_runtime_init (ring + lock), в forma_diag_journal_set_capacity
 * (новый ring), в forma_diag_print (один снимок) и в привязке SDL TLS при
 * claim слота (собственная аллокация SDL) — все
 * контролируемы, при отказе деградация без abort.
 *
 * Жизненный цикл: init/shutdown выполняются на потоке-владельце внутри
 * forma_runtime_start/stop — до публикации ACTIVE и после снятия owner.
 * Записи с чужих потоков возможны только при активном runtime (guard),
 * поэтому окно сборки/разборки состояния им недоступно; флаг ready
 * (release/acquire) дополнительно исключает чтение недостроенного или
 * уже разобранного journal. Per-thread состояние (курсор ошибки, ambient)
 * живёт независимо от journal: переживает shutdown/restart, освобождается
 * SDL-протоколом очистки TLS при завершении SDL-потока (чужие потоки — при
 * завершении процесса).
 */

typedef struct {
	FormaPlatformLock *lock;
	FormaDiagRecord *ring;
	uint32_t capacity;
	uint32_t live;       /* записей в кольце: min(next_slot, capacity) */
	uint64_t next_slot;  /* абсолютный индекс следующего слота записи */
	uint64_t base_seq;   /* кумулятивный seq на момент init: per-gen индекс
	                      * записи = seq - base_seq (seq выдаётся без пропусков) */
} FormaDiagJournal;

static FormaDiagJournal journal;
static atomic_bool journal_ready = false;

/* MEM-09: graveyard заменённого хранилища. Инвариант retained-shutdown
 * запрещает освобождать ring/lock, пока писатель, прошедший ready-проверку
 * прошлой генерации, может быть внутри record/snapshot. Замена ёмкости в
 * init_cap кладёт прежнюю пару сюда (без освобождения), а освобождает
 * следующий shutdown — к тому моменту флаг снят уже для новой генерации и
 * писатели прежней давно завершились. Аллокаций не нужно: контракт
 * lifecycle допускает ровно одну замещённую пару между shutdown и shutdown
 * (повторный init без shutdown отклоняется на входе), поэтому слот один;
 * защитный сброс при переполнении сохраняет процессу корректность для пар,
 * переживших полный цикл. */
static FormaDiagRecord *diag_grave_ring;
static FormaPlatformLock *diag_grave_lock;

static void forma_diag_graveyard_store(FormaDiagRecord *ring, FormaPlatformLock *lock) {
	if (diag_grave_ring || diag_grave_lock) {
		if (diag_grave_lock) forma_platform_lock_destroy(diag_grave_lock);
		free(diag_grave_ring);
	}
	diag_grave_ring = ring;
	diag_grave_lock = lock;
}

static void forma_diag_graveyard_release(void) {
	if (diag_grave_lock) forma_platform_lock_destroy(diag_grave_lock);
	free(diag_grave_ring);
	diag_grave_ring = NULL;
	diag_grave_lock = NULL;
}

/* Test seam (forma_diag_internal.h): подмена аллокации кольца (init_cap и
 * set_capacity) — детерминированный OOM хранилища. NULL — обычный malloc. */
void *(*forma_diag_ring_alloc_hook)(size_t size) = NULL;

static FormaDiagRecord *diag_ring_alloc(size_t bytes) {
	return forma_diag_ring_alloc_hook ? forma_diag_ring_alloc_hook(bytes) : malloc(bytes);
}

/* Process-global монотонные счётчики: не сбрасываются shutdown/restart. */
static _Atomic uint64_t diag_seq = 0;       /* выдаётся под lock журнала */
static _Atomic uint64_t diag_next_op = 0;   /* 0 зарезервирован */

static _Atomic uint32_t diag_level = FORMA_DIAG_ERRORS;

static _Atomic uint64_t stat_written = 0;
static _Atomic uint64_t stat_evicted = 0;
static _Atomic uint64_t stat_rejected = 0;
static _Atomic uint64_t stat_filtered = 0;

/* Per-thread состояние диагностики: статическая таблица слотов (Q3,
 * 2026-12-17) — динамическая аллокация TLS-состояния устранена полностью.
 *
 * Владение слотом доказывается токеном привязки SDL TLS
 * (forma_platform_tls_diag_get/bind, A1 из ADR 2026-11-20), а не совпадением
 * идентификатора потока: на POSIX идентификатор равен pthread_self и
 * переиспользуется после join, поэтому id-совпадение пропускало бы курсор
 * мёртвого предшественника в новый поток (наблюдено на Linux/Xvfb; на
 * Windows TID уникальнее, и дефект был невидим). Поток с привязанным токеном
 * обращается к своему слоту без скана; новый поток claim'ит только свободный
 * слот (id хранится для диагностики владельца), привязывая токен до
 * публикации id. При выходе SDL-потока деструктор TLS освобождает слот
 * (forma_diag_tls_release) — состояние строго нулится при первом claim,
 * повторные обращения потока возвращают своё состояние как есть (курсор/
 * ambient переживают shutdown/restart — retained-семантика internal.h).
 * Потоки вне SDL деструктором не уведомляются и держат слот до конца
 * процесса — документированная деградация. Указатель, возвращённый
 * diag_thread_state, эксклюзивно принадлежит потоку: слот никогда не
 * переписывается другим потоком, блокировка нужна только на время claim и
 * release — после возврата указателя обращения к состоянию идут без
 * синхронизации.
 * При исчерпании таблицы (256 слотов при одновременной жизни 256+ потоков
 * диагностики — за пределами профилей FormaGUI), отказе claim (шов теста)
 * или отказе bind — штатная деградация: состояние NULL, error_last/
 * error_clear недоступны, ambient не разрешается, записи в кольцо
 * продолжают писаться. Курсоры и счётчики переживают restart runtime
 * (состояние живого потока не сбрасывается).
 * Единый код для всех платформ; _Thread_local не используется вовсе —
 * на MinGW gcc раскрывает его в emutls (libwinpthread import, контракт
 * очистки нереализуем). */
typedef struct {
	FormaDiagRecord error;      /* полная копия последней ERROR-записи потока */
	uint64_t ambient_op;        /* текущая ambient-операция (0 — вне операции) */
	uint64_t ambient_parent;    /* parent ambient-операции (0 — без родителя) */
	uint64_t last_rec_op;       /* последний op, от которого поток писал: база FIRST_OF_OP */
	uint8_t has_error;
	uint8_t reserved[3];
} FormaDiagThreadState;

#define FORMA_DIAG_TLS_SLOTS 256
typedef struct {
	_Atomic uint8_t lock;       /* спин-флаг: только claim слота */
	_Atomic uint64_t id;        /* идентификатор потока-владельца; 0 — свободен */
	FormaDiagThreadState state; /* ~80B POD, без указателей */
} FormaDiagSlot;

static FormaDiagSlot diag_slots[FORMA_DIAG_TLS_SLOTS];

/* Test seam (forma_diag_internal.h): отказ claim'а per-thread состояния
 * для заданного потока. NULL — обычный протокол; вне тестов не
 * устанавливается. Проверяется только при открытии нового слота: уже
 * занятые слоты (например, состояние main-потока, созданное до установки
 * шва) не затрагиваются. */
bool (*forma_diag_tls_claim_fail_hook)(uint64_t thread_id) = NULL;

static void diag_slot_lock(FormaDiagSlot *slot) {
	uint8_t expected = 0;
	while (!atomic_compare_exchange_strong_explicit(&slot->lock, &expected, 1,
		memory_order_acquire, memory_order_relaxed))
		expected = 0;
}

static void diag_slot_unlock(FormaDiagSlot *slot) {
	atomic_store_explicit(&slot->lock, 0, memory_order_release);
}

static FormaDiagThreadState *diag_thread_state(void) {
	/* Быстрый путь: владение слотом доказано токеном привязки TLS —
	 * скан таблицы и блокировки не нужны. Токен выдаётся только этому
	 * коду и всегда в пределах таблицы. */
	uint64_t token = forma_platform_tls_diag_get();
	if (token && token <= FORMA_DIAG_TLS_SLOTS)
		return &diag_slots[token - 1].state;
	uint64_t self = forma_platform_current_thread_id();
	if (!self) return NULL;
	/* Claim только свободного слота: id живых потоков уникальны, но
	 * совпадение id с занятым слотом владения не доказывает (POSIX id
	 * переиспользуется после join) — такой слот пропускается. */
	for (uint32_t i = 0; i < FORMA_DIAG_TLS_SLOTS; i++) {
		if (atomic_load_explicit(&diag_slots[i].id, memory_order_relaxed) != 0)
			continue;
		diag_slot_lock(&diag_slots[i]);
		if (atomic_load_explicit(&diag_slots[i].id, memory_order_relaxed) != 0) {
			diag_slot_unlock(&diag_slots[i]);
			continue;
		}
		if (forma_diag_tls_claim_fail_hook &&
			forma_diag_tls_claim_fail_hook(self)) {
			diag_slot_unlock(&diag_slots[i]);
			return NULL;
		}
		/* Токен привязывается до публикации id: при отказе bind слот
		 * остаётся свободным, деградация — как при исчерпании. */
		if (!forma_platform_tls_diag_bind(i + 1)) {
			diag_slot_unlock(&diag_slots[i]);
			return NULL;
		}
		memset(&diag_slots[i].state, 0, sizeof(FormaDiagThreadState));
		atomic_store_explicit(&diag_slots[i].id, self, memory_order_release);
		diag_slot_unlock(&diag_slots[i]);
		return &diag_slots[i].state;
	}
	return NULL; /* исчерпание: штатная деградация */
}

void forma_diag_tls_release(uint64_t token) {
	if (!token || token > FORMA_DIAG_TLS_SLOTS) return;
	FormaDiagSlot *slot = &diag_slots[token - 1];
	/* Идемпотентность: повторный вызов (в т.ч. нулевой id после
	 * освобождения) ничего не делает. Освобождающий поток — владелец;
	 * синхронизация нужна только против параллельного claim'а. */
	if (!atomic_load_explicit(&slot->id, memory_order_acquire)) return;
	diag_slot_lock(slot);
	memset(&slot->state, 0, sizeof(FormaDiagThreadState));
	atomic_store_explicit(&slot->id, 0, memory_order_release);
	diag_slot_unlock(slot);
}

bool forma_diag_runtime_init(void) {
	return forma_diag_runtime_init_cap(FORMA_DIAG_JOURNAL_CAPACITY);
}

bool forma_diag_runtime_init_cap(uint32_t capacity) {
	if (atomic_load_explicit(&journal_ready, memory_order_acquire))
		return false; /* повторная инициализация без shutdown */

	/* Хранилище прошлой генерации живо (retained shutdown): совпадающая
	 * ёмкость переиспользуется без аллокаций; замена — в рамках lifecycle-
	 * контракта, конкурирующих писателей в момент stop не существует. */
	if (journal.ring && journal.lock && journal.capacity == capacity) {
		journal.live = 0;
		journal.next_slot = 0;
		journal.base_seq = atomic_load_explicit(&diag_seq, memory_order_relaxed);
		atomic_store_explicit(&journal_ready, true, memory_order_release);
		return true;
	}
	if (journal.ring || journal.lock) {
		/* MEM-09: прежнее хранилище не освобождается здесь — оно уходит в
		 * graveyard и доживает до ближайшего shutdown. */
		forma_diag_graveyard_store(journal.ring, journal.lock);
		journal.ring = NULL;
		journal.lock = NULL;
		journal.capacity = 0;
		journal.live = 0;
		journal.next_slot = 0;
		journal.base_seq = 0;
	}

	FormaDiagRecord *ring = NULL;
	if (capacity > 0) {
		ring = diag_ring_alloc((size_t)capacity * sizeof(FormaDiagRecord));
		if (!ring) return false; /* OOM: journal отсутствует, abort невозможен */
	}
	/* API2-12: lock создаётся всегда (даже при capacity 0) и живёт всю
	 * генерацию: set_capacity резолвит ring под ним, не подменяя сам lock —
	 * предзаготовка lock-а до публикации ring исключает гонку «писатель
	 * увидел NULL и ушёл в cursor-only» с последующим созданием. */
	FormaPlatformLock *lock = forma_platform_lock_create();
	if (!lock) {
		free(ring);
		return false;
	}

	journal.ring = ring;
	journal.lock = lock;
	journal.capacity = capacity;
	journal.live = 0;
	journal.next_slot = 0;
	journal.base_seq = atomic_load_explicit(&diag_seq, memory_order_relaxed);

	atomic_store_explicit(&journal_ready, true, memory_order_release);
	return true;
}

void forma_diag_runtime_shutdown(void) {
	if (!atomic_load_explicit(&journal_ready, memory_order_acquire)) return;

	atomic_store_explicit(&journal_ready, false, memory_order_release);
	/* Хранилище СОХРАНЯЕТСЯ (retained): читатель/писатель, прошедший
	 * ready-проверку до её снятия, работает с ещё живыми ring/lock — UAF
	 * кольца и mutex исключены по построению. Записи с чужих потоков
	 * невозможны после снятия ACTIVE (guard), окно гонки закрыто контрактом;
	 * следующая init_cap переиспользует хранилище или заменяет его. Слоты
	 * сбрасываются: старое содержимое наружу не отдаётся. */
	journal.live = 0;
	journal.next_slot = 0;
	journal.base_seq = 0;
	/* MEM-09: снятие ready закрывает окно для писателей прошлой генерации —
	 * graveyard (хранлище, заменённое на прошлой init) освобождается здесь,
	 * на один цикл позже замены. */
	forma_diag_graveyard_release();
	/* Счётчики, seq/op-счётчики и per-thread состояние намеренно не
	 * сбрасываются: ссылки на записи и курсоры ошибок переживают restart. */
}

uint64_t forma_diag_op_alloc(void) {
	if (atomic_load_explicit(&diag_level, memory_order_relaxed) == FORMA_DIAG_OFF)
		return 0; /* выключенная диагностика не выделяет op_id */
	uint64_t previous = atomic_fetch_add_explicit(&diag_next_op, 1, memory_order_relaxed);
	if (previous == UINT64_MAX) return 0; /* исчерпание: id больше не выдаются */
	return previous + 1;
}

FormaDiagOpCtx forma_diag_op_ctx(void) {
	if (atomic_load_explicit(&diag_level, memory_order_relaxed) == FORMA_DIAG_OFF)
		return (FormaDiagOpCtx){0, 0};
	FormaDiagThreadState *st = diag_thread_state();
	if (!st) return (FormaDiagOpCtx){0, 0};
	return (FormaDiagOpCtx){.op = st->ambient_op, .parent = st->ambient_parent};
}

void forma_diag_op_ctx_restore(FormaDiagOpCtx ctx) {
	if (atomic_load_explicit(&diag_level, memory_order_relaxed) == FORMA_DIAG_OFF)
		return;
	FormaDiagThreadState *st = diag_thread_state();
	if (!st) return;
	st->ambient_op = ctx.op;
	st->ambient_parent = ctx.parent;
}

uint64_t forma_diag_op_begin(void) {
	if (atomic_load_explicit(&diag_level, memory_order_relaxed) == FORMA_DIAG_OFF)
		return 0; /* OFF не выделяет op_id и не трогает ambient */
	FormaDiagThreadState *st = diag_thread_state();
	uint64_t id = forma_diag_op_alloc();
	if (!st || !id) return id; /* id выдан, ambient недоступен — деградация */
	st->ambient_parent = st->ambient_op; /* родитель = операция, внутри которой begin */
	st->ambient_op = id;
	return id;
}

uint64_t forma_diag_op_begin_child(uint64_t parent_op) {
	if (atomic_load_explicit(&diag_level, memory_order_relaxed) == FORMA_DIAG_OFF)
		return 0;
	FormaDiagThreadState *st = diag_thread_state();
	uint64_t id = forma_diag_op_alloc();
	if (!st || !id) return id;
	st->ambient_parent = parent_op; /* явный родитель: корреляция с постановщиком */
	st->ambient_op = id;
	return id;
}

/* Курсор-only путь: хранилища нет (pre-runtime, shutdown, capacity 0).
 * ERROR не теряется — попадает в per-thread курсор с собственным seq
 * (атомарный счётчик без lock; разрывы seq допустимы: в кольцо запись
 * не попадает, base_seq следующего поколения больше её seq, поэтому
 * detail у неё всегда false и ложных привязок к новому поколению нет). */
static void diag_record_cursor_only(FormaDiagThreadState *st, uint64_t op, uint64_t parent,
	uint8_t flags, FormaDiagKind kind, FormaDiagCategory category, uint16_t reason,
	uint64_t object_id, uint32_t value) {
	if (kind == FORMA_DIAG_KIND_ERROR && st) {
		FormaDiagRecord local = {0};
		local.seq = atomic_fetch_add_explicit(&diag_seq, 1, memory_order_relaxed);
		local.op_id = op;
		local.parent_op_id = parent;
		local.object_id = object_id;
		local.value = value;
		local.timestamp_ms = (uint32_t)forma_platform_now_ms();
		local.reason = reason;
		local.kind = (uint8_t)kind;
		local.category = (uint8_t)category;
		local.flags = flags;
		st->error = local;
		st->has_error = 1;
	}
	atomic_fetch_add_explicit(&stat_rejected, 1, memory_order_relaxed);
}

void forma_diag_record(uint64_t op_id, uint64_t parent_op_id, FormaDiagKind kind,
	FormaDiagCategory category, uint16_t reason, uint64_t object_id, uint32_t value) {
	/* OFF — ранний выход: без seq, lock, TLS, записей и счётчиков. */
	FormaDiagLevel level = atomic_load_explicit(&diag_level, memory_order_relaxed);
	if (level == FORMA_DIAG_OFF) return;
	if (level == FORMA_DIAG_ERRORS && (kind == FORMA_DIAG_KIND_STEP || kind == FORMA_DIAG_KIND_INFO)) {
		atomic_fetch_add_explicit(&stat_filtered, 1, memory_order_relaxed);
		return;
	}

	FormaDiagThreadState *st = diag_thread_state();
	uint64_t op = op_id;
	uint64_t parent = parent_op_id;
	uint8_t flags = 0;
	if (!op && st) {
		op = st->ambient_op;
		if (!parent) parent = st->ambient_parent;
	}
	if (op && st && st->last_rec_op != op) {
		/* Первая запись потока для этой операции: маркер начала цепочки
		 * для детекции TRUNCATED в отчётах. Потокобезопасность — по
		 * thread-local last_rec_op, без lock. */
		flags = FORMA_DIAG_FLAG_FIRST_OF_OP;
		st->last_rec_op = op;
	}

	/* Курсор-only путь: хранилища нет (pre-runtime, shutdown, capacity 0). */
	if (!atomic_load_explicit(&journal_ready, memory_order_acquire)) {
		diag_record_cursor_only(st, op, parent, flags, kind, category, reason, object_id, value);
		return;
	}
	FormaPlatformLock *lock = journal.lock;
	if (!lock) {
		/* capacity == 0 либо хранилище отсутствует. */
		diag_record_cursor_only(st, op, parent, flags, kind, category, reason, object_id, value);
		return;
	}

	forma_platform_lock_acquire(lock);
	/* API2-12: ring заменяется на лету set_capacity — указатель резолвится
	 * под lock; прежний буфер освобождается только внутри критической
	 * секции, конкурирующий писатель старого кольца физически невозможен. */
	FormaDiagRecord *ring = journal.ring;
	if (!ring) {
		forma_platform_lock_release(lock);
		diag_record_cursor_only(st, op, parent, flags, kind, category, reason, object_id, value);
		return;
	}
	uint64_t seq = atomic_fetch_add_explicit(&diag_seq, 1, memory_order_relaxed);
	if (seq == UINT64_MAX) {
		/* Исчерпание seq: запись без различающего номера не сохраняется. */
		forma_platform_lock_release(lock);
		atomic_fetch_add_explicit(&stat_rejected, 1, memory_order_relaxed);
		return;
	}
	uint32_t slot = (uint32_t)(journal.next_slot % journal.capacity);
	if (journal.next_slot >= journal.capacity) {
		journal.live = journal.capacity;
		atomic_fetch_add_explicit(&stat_evicted, 1, memory_order_relaxed);
	} else {
		journal.live = (uint32_t)(journal.next_slot + 1);
	}
	FormaDiagRecord *record = &ring[slot];
	record->seq = seq;
	record->op_id = op;
	record->parent_op_id = parent;
	record->object_id = object_id;
	record->value = value;
	record->timestamp_ms = (uint32_t)forma_platform_now_ms();
	record->reason = reason;
	record->kind = (uint8_t)kind;
	record->category = (uint8_t)category;
	record->flags = flags;
	record->reserved = 0;
	if (kind == FORMA_DIAG_KIND_ERROR && st) {
		/* Per-thread курсор: полная копия записи, переживает вытеснение и
		 * shutdown. Пишется только ERROR-записями этого потока. */
		st->error = *record;
		st->has_error = 1;
	}
	journal.next_slot++;
	atomic_fetch_add_explicit(&stat_written, 1, memory_order_relaxed);
	forma_platform_lock_release(lock);
}

size_t forma_diag_journal_snapshot(FormaDiagRecord *out, size_t cap) {
	if (!out || cap == 0) return 0;
	if (!atomic_load_explicit(&journal_ready, memory_order_acquire)) return 0;
	FormaPlatformLock *lock = journal.lock;
	if (!lock) return 0;

	if (cap > UINT32_MAX) cap = UINT32_MAX;
	forma_platform_lock_acquire(lock);
	/* API2-12: ring под lock — см. forma_diag_record. */
	FormaDiagRecord *ring = journal.ring;
	uint32_t copied = 0;
	if (ring && journal.live > 0) {
		uint32_t start = (journal.next_slot >= journal.capacity)
			? (uint32_t)(journal.next_slot % journal.capacity) : 0;
		uint32_t count = journal.live < (uint32_t)cap ? journal.live : (uint32_t)cap;
		for (uint32_t i = 0; i < count; i++)
			out[i] = ring[(start + i) % journal.capacity];
		copied = count;
	}
	forma_platform_lock_release(lock);
	return copied;
}

uint32_t forma_diag_journal_capacity(void) {
	if (!atomic_load_explicit(&journal_ready, memory_order_acquire)) return 0;
	FormaPlatformLock *lock = journal.lock;
	if (!lock) return 0;
	forma_platform_lock_acquire(lock);
	uint32_t cap = journal.capacity;
	forma_platform_lock_release(lock);
	return cap;
}

/*
 * API2-12: ёмкость кольца на лету. Все поля journal читаются/меняются под
 * постоянным lock (он не подменяется в генерации — см. init_cap): писатель
 * или читатель не может удержать указатель на старый ring — ring резолвится
 * под тем же lock, а прежний буфер освобождается внутри критической секции
 * (graveyard не участвует: замещённых пар не появляется).
 * Тождество seq↔slot сохранено: per-gen индекс = seq - base_seq; после
 * сжатия/расширения base_seq перебазируется на старейшую выжившую запись
 * (base + next_slot - keep) — diag_error_detail_live остаётся корректным.
 * Сам setter записей в журнал не производит (рекурсивная диагностика
 * исключена).
 */
bool forma_diag_journal_set_capacity(uint32_t capacity) {
	/* Лимит 5 МиБ хранилища; деление на 48 (статически заверено в заголовке)
	 * гарантирует отсутствие переполнения в malloc ниже. */
	if (capacity > FORMA_DIAG_JOURNAL_CAPACITY_LIMIT) return false;
	if (!atomic_load_explicit(&journal_ready, memory_order_acquire)) return false;
	FormaPlatformLock *lock = journal.lock;
	if (!lock) return false;

	forma_platform_lock_acquire(lock);
	if (journal.capacity == capacity) {
		forma_platform_lock_release(lock);
		return true;
	}
	if (capacity == 0) {
		/* Снятие хранилища — предельное сжатие: живые записи засчитываются
		 * в evicted (учёт потерь содержимого един). */
		if (journal.live > 0)
			atomic_fetch_add_explicit(&stat_evicted, journal.live, memory_order_relaxed);
		free(journal.ring);
		journal.ring = NULL;
		journal.capacity = 0;
		journal.live = 0;
		journal.next_slot = 0;
		forma_platform_lock_release(lock);
		return true;
	}
	FormaDiagRecord *fresh = diag_ring_alloc((size_t)capacity * sizeof(FormaDiagRecord));
	if (!fresh) {
		/* Прежние буфер и содержимое сохранены; отказ — без записи в журнал. */
		forma_platform_lock_release(lock);
		return false;
	}
	/* Новейшие min(live, capacity) записей — в слоты 0..keep-1 в порядке seq. */
	uint32_t keep = journal.live < capacity ? journal.live : capacity;
	if (journal.ring && keep > 0) {
		uint64_t oldest = journal.next_slot - keep;
		uint32_t old_cap = journal.capacity;
		for (uint32_t i = 0; i < keep; i++)
			fresh[i] = journal.ring[(uint32_t)((oldest + i) % old_cap)];
	}
	if (journal.live > keep)
		atomic_fetch_add_explicit(&stat_evicted,
			(uint64_t)(journal.live - keep), memory_order_relaxed);
	free(journal.ring);
	journal.base_seq += journal.next_slot - keep;
	journal.ring = fresh;
	journal.capacity = capacity;
	journal.live = keep;
	journal.next_slot = keep;
	forma_platform_lock_release(lock);
	return true;
}

void forma_diag_stats_get(FormaDiagStats *out) {
	if (!out) return;
	out->written = atomic_load_explicit(&stat_written, memory_order_relaxed);
	out->evicted = atomic_load_explicit(&stat_evicted, memory_order_relaxed);
	out->rejected = atomic_load_explicit(&stat_rejected, memory_order_relaxed);
	out->filtered = atomic_load_explicit(&stat_filtered, memory_order_relaxed);
	out->seq = atomic_load_explicit(&diag_seq, memory_order_relaxed);
	out->next_op = atomic_load_explicit(&diag_next_op, memory_order_relaxed);
	out->level = atomic_load_explicit(&diag_level, memory_order_relaxed);
	out->capacity = 0;
	out->live = 0;
	if (atomic_load_explicit(&journal_ready, memory_order_acquire)) {
		FormaPlatformLock *lock = journal.lock;
		if (lock) {
			forma_platform_lock_acquire(lock);
			out->capacity = journal.capacity;
			out->live = journal.live;
			forma_platform_lock_release(lock);
		}
	}
}

void forma_diag_set_level(FormaDiagLevel level) {
	atomic_store_explicit(&diag_level, (uint32_t)level, memory_order_relaxed);
}

FormaDiagLevel forma_diag_get_level(void) {
	return (FormaDiagLevel)atomic_load_explicit(&diag_level, memory_order_relaxed);
}

/* O(1) доступность записи в кольце. seq кумулятивен и не сбрасывается,
 * слоты нумеруются per-generation: per-gen индекс записи = seq - base_seq.
 * Жива запись с индексом в [next_slot - live, next_slot); seq ниже базы
 * поколения (прошлые генерации, restart) отбрасывается. После shutdown/при
 * отсутствии кольца — false. */
static bool diag_error_detail_live(uint64_t seq) {
	if (!atomic_load_explicit(&journal_ready, memory_order_acquire)) return false;
	FormaPlatformLock *lock = journal.lock;
	if (!lock) return false;
	forma_platform_lock_acquire(lock);
	/* API2-12: кольцо может быть заменено/снято — состояние читается под lock. */
	uint64_t index = seq - journal.base_seq;
	bool live = journal.ring && journal.live > 0
		&& seq >= journal.base_seq
		&& index >= journal.next_slot - journal.live
		&& index < journal.next_slot;
	forma_platform_lock_release(lock);
	return live;
}

bool forma_diag_error_last(FormaDiagError *out) {
	if (!out) return false;
	FormaDiagThreadState *st = diag_thread_state();
	if (!st || !st->has_error) return false;
	out->record = st->error;
	out->detail_available = diag_error_detail_live(st->error.seq);
	return true;
}

void forma_diag_error_clear(void) {
	FormaDiagThreadState *st = diag_thread_state();
	if (st) st->has_error = 0;
}

/* Офлайн-таблица имён причин: в записях только коды. */
static const char *diag_reason_name(uint16_t reason) {
	switch (reason) {
		case FORMA_DIAG_REASON_NONE: return "NONE";
		case FORMA_DIAG_REASON_GENERIC_FAILED: return "GENERIC_FAILED";
		case FORMA_DIAG_REASON_OOM: return "OOM";
		case FORMA_DIAG_REASON_WRONG_THREAD: return "WRONG_THREAD";
		case FORMA_DIAG_REASON_INVALID_ARG: return "INVALID_ARG";
		case FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN: return "WINDOW_CREATE_BEGIN";
		case FORMA_DIAG_REASON_WINDOW_CONFIG_INVALID: return "WINDOW_CONFIG_INVALID";
		case FORMA_DIAG_REASON_WINDOW_ALLOC_FAILED: return "WINDOW_ALLOC_FAILED";
		case FORMA_DIAG_REASON_WINDOW_RUNTIME_START_FAILED: return "WINDOW_RUNTIME_START_FAILED";
		case FORMA_DIAG_REASON_WINDOW_RUNTIME_ALREADY_ACTIVE: return "WINDOW_RUNTIME_ALREADY_ACTIVE";
		case FORMA_DIAG_REASON_WINDOW_LOCK_FAILED: return "WINDOW_LOCK_FAILED";
		case FORMA_DIAG_REASON_WINDOW_TREE_INIT_FAILED: return "WINDOW_TREE_INIT_FAILED";
		case FORMA_DIAG_REASON_WINDOW_PLATFORM_FAILED: return "WINDOW_PLATFORM_FAILED";
		case FORMA_DIAG_REASON_WINDOW_CLEANUP_SECONDARY: return "WINDOW_CLEANUP_SECONDARY";
		case FORMA_DIAG_REASON_POPUP_OPEN_BEGIN: return "POPUP_OPEN_BEGIN";
		case FORMA_DIAG_REASON_POPUP_INVALID_ARGS: return "POPUP_INVALID_ARGS";
		case FORMA_DIAG_REASON_POPUP_OVERLAY_FAILED: return "POPUP_OVERLAY_FAILED";
		case FORMA_DIAG_REASON_POPUP_ANCHOR_SYNC_FAILED: return "POPUP_ANCHOR_SYNC_FAILED";
		case FORMA_DIAG_REASON_POPUP_AREA_SYNC_FAILED: return "POPUP_AREA_SYNC_FAILED";
		case FORMA_DIAG_REASON_POPUP_OPEN_FAILED: return "POPUP_OPEN_FAILED";
		case FORMA_DIAG_REASON_UI_BUILD_BEGIN: return "UI_BUILD_BEGIN";
		case FORMA_DIAG_REASON_UI_ERR_NULL: return "UI_ERR_NULL";
		case FORMA_DIAG_REASON_UI_ERR_KIND: return "UI_ERR_KIND";
		case FORMA_DIAG_REASON_UI_ERR_CONFIG_MISSING: return "UI_ERR_CONFIG_MISSING";
		case FORMA_DIAG_REASON_UI_ERR_PROPERTY: return "UI_ERR_PROPERTY";
		case FORMA_DIAG_REASON_UI_ERR_CREATE: return "UI_ERR_CREATE";
		case FORMA_DIAG_REASON_UI_ERR_ADD: return "UI_ERR_ADD";
		case FORMA_DIAG_REASON_UI_ERR_EVENT: return "UI_ERR_EVENT";
		case FORMA_DIAG_REASON_UI_ERR_DEPTH: return "UI_ERR_DEPTH";
		case FORMA_DIAG_REASON_UI_ERR_ROOT_KIND: return "UI_ERR_ROOT_KIND";
		case FORMA_DIAG_REASON_UI_ERR_ROOT_INSTALL: return "UI_ERR_ROOT_INSTALL";
		case FORMA_DIAG_REASON_UI_ERR_COMPONENT: return "UI_ERR_COMPONENT";
		case FORMA_DIAG_REASON_UI_ERR_THREAD: return "UI_ERR_THREAD";
		case FORMA_DIAG_REASON_UI_ERR_META: return "UI_ERR_META";
		case FORMA_DIAG_REASON_UI_BUILD_ROLLBACK: return "UI_BUILD_ROLLBACK";
		case FORMA_DIAG_REASON_UI_BUILD_FAILED: return "UI_BUILD_FAILED";
		case FORMA_DIAG_REASON_WIDGET_INIT_FAILED: return "WIDGET_INIT_FAILED";
		case FORMA_DIAG_REASON_WIDGET_ADD_FAILED: return "WIDGET_ADD_FAILED";
		case FORMA_DIAG_REASON_WIDGET_DELETE_FAILED: return "WIDGET_DELETE_FAILED";
		case FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED: return "WIDGET_REPARENT_FAILED";
		case FORMA_DIAG_REASON_WIDGET_DETACH_FAILED: return "WIDGET_DETACH_FAILED";
		case FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED: return "WIDGET_ATTACH_FAILED";
		case FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED: return "WIDGET_DESTROY_FAILED";
		case FORMA_DIAG_REASON_WIDGET_REORDER_FAILED: return "WIDGET_REORDER_FAILED";
		case FORMA_DIAG_REASON_TREE_MUTATION_QUEUED: return "TREE_MUTATION_QUEUED";
		case FORMA_DIAG_REASON_TREE_MUTATION_APPLIED: return "TREE_MUTATION_APPLIED";
		case FORMA_DIAG_REASON_TREE_MUTATION_APPLY_FAILED: return "TREE_MUTATION_APPLY_FAILED";
		case FORMA_DIAG_REASON_POST_SUBMITTED: return "POST_SUBMITTED";
		case FORMA_DIAG_REASON_POST_SUBMIT_FAILED: return "POST_SUBMIT_FAILED";
		case FORMA_DIAG_REASON_POST_EXECUTION_BEGIN: return "POST_EXECUTION_BEGIN";
		case FORMA_DIAG_REASON_POST_EXECUTION_END: return "POST_EXECUTION_END";
		case FORMA_DIAG_REASON_POST_TASK_DROPPED: return "POST_TASK_DROPPED";
		case FORMA_DIAG_REASON_WINDOW_ROUNDING_IGNORED: return "WINDOW_ROUNDING_IGNORED";
		case FORMA_DIAG_REASON_WINDOW_ROLE_UNSUPPORTED: return "WINDOW_ROLE_UNSUPPORTED";
		case FORMA_DIAG_REASON_HIT_REGION_PUBLISH_FAILED: return "HIT_REGION_PUBLISH_FAILED";
		case FORMA_DIAG_REASON_EVENT_BATCH_INCOMPLETE: return "EVENT_BATCH_INCOMPLETE";
		case FORMA_DIAG_REASON_EVENT_TEXT_DROPPED: return "EVENT_TEXT_DROPPED";
		case FORMA_DIAG_REASON_SPACING_CROSS_IGNORED: return "SPACING_CROSS_IGNORED";
		case FORMA_DIAG_REASON_RECYCLER_JUSTIFY_UNSUPPORTED: return "RECYCLER_JUSTIFY_UNSUPPORTED";
		case FORMA_DIAG_REASON_IMAGE_DIMENSION_LIMIT: return "IMAGE_DIMENSION_LIMIT";
		case FORMA_DIAG_REASON_DPI_UPDATE_FAILED: return "DPI_UPDATE_FAILED";
		case FORMA_DIAG_REASON_WINDOW_SET_ROOT_REFUSED: return "WINDOW_SET_ROOT_REFUSED";
		case FORMA_DIAG_REASON_EVENT_TEXT_TRUNCATED: return "EVENT_TEXT_TRUNCATED";
		case FORMA_DIAG_REASON_EVENT_EDGES_SUPERSEDED: return "EVENT_EDGES_SUPERSEDED";
		case FORMA_DIAG_REASON_WINDOW_PHASE_REFUSED: return "WINDOW_PHASE_REFUSED";
		case FORMA_DIAG_REASON_WINDOW_WAKEUP_UNAVAILABLE: return "WINDOW_WAKEUP_UNAVAILABLE";
		case FORMA_DIAG_REASON_GL_CONTEXT_LOST: return "GL_CONTEXT_LOST";
		case FORMA_DIAG_REASON_OVERLAY_RENDER_ROUNDS_EXCEEDED: return "OVERLAY_RENDER_ROUNDS_EXCEEDED";
		case FORMA_DIAG_REASON_EFFECT_BLUR_RETRY: return "EFFECT_BLUR_RETRY";
		case FORMA_DIAG_REASON_OVERLAY_DEFERRED_DROPPED: return "OVERLAY_DEFERRED_DROPPED";
		case FORMA_DIAG_REASON_DIALOG_FILTER_LIMIT: return "DIALOG_FILTER_LIMIT";
		case FORMA_DIAG_REASON_RENDER_BUFFER_LIMIT: return "RENDER_BUFFER_LIMIT";
		case FORMA_DIAG_REASON_RENDER_BUFFER_OOM: return "RENDER_BUFFER_OOM";
		case FORMA_DIAG_REASON_RENDER_CONVERT_PARAM: return "RENDER_CONVERT_PARAM";
		case FORMA_DIAG_REASON_PIPELINE_LINEAR_FALLBACK: return "PIPELINE_LINEAR_FALLBACK";
		case FORMA_DIAG_REASON_GL_VERSION_UNSUPPORTED: return "GL_VERSION_UNSUPPORTED";
		case FORMA_DIAG_REASON_CLIP_RECORD_PUBLISH_FAILED: return "CLIP_RECORD_PUBLISH_FAILED";
		case FORMA_DIAG_REASON_TEST_A: return "TEST_A";
		case FORMA_DIAG_REASON_TEST_B: return "TEST_B";
		case FORMA_DIAG_REASON_TEST_C: return "TEST_C";
		default: return "UNKNOWN";
	}
}

/* Имя причины структурного отказа (FormaDiagCause в value); NULL — reason
 * не является структурным, value печатается как число. */
static const char *diag_reason_cause_name(uint16_t reason, uint32_t value) {
	if (value == FORMA_DIAG_CAUSE_NONE) return NULL;
	switch (reason) {
		case FORMA_DIAG_REASON_WIDGET_INIT_FAILED:
		case FORMA_DIAG_REASON_WIDGET_ADD_FAILED:
		case FORMA_DIAG_REASON_WIDGET_DELETE_FAILED:
		case FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED:
		case FORMA_DIAG_REASON_WIDGET_DETACH_FAILED:
		case FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED:
		case FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED:
		case FORMA_DIAG_REASON_WIDGET_REORDER_FAILED:
		case FORMA_DIAG_REASON_POST_SUBMIT_FAILED:
		case FORMA_DIAG_REASON_HIT_REGION_PUBLISH_FAILED:
		case FORMA_DIAG_REASON_CLIP_RECORD_PUBLISH_FAILED:
		case FORMA_DIAG_REASON_EVENT_BATCH_INCOMPLETE:
		case FORMA_DIAG_REASON_WINDOW_SET_ROOT_REFUSED:
		case FORMA_DIAG_REASON_WINDOW_WAKEUP_UNAVAILABLE:
			break;
		default:
			return NULL;
	}
	switch ((FormaDiagCause)value) {
		case FORMA_DIAG_CAUSE_NONE: return NULL;
		case FORMA_DIAG_CAUSE_INVALID_ARGS: return "INVALID_ARGS";
		case FORMA_DIAG_CAUSE_LIFECYCLE: return "LIFECYCLE";
		case FORMA_DIAG_CAUSE_PARENT_INVALID: return "PARENT_INVALID";
		case FORMA_DIAG_CAUSE_NOT_IN_TREE: return "NOT_IN_TREE";
		case FORMA_DIAG_CAUSE_PENDING_DELETE: return "PENDING_DELETE";
		case FORMA_DIAG_CAUSE_ROOT_FORBIDDEN: return "ROOT_FORBIDDEN";
		case FORMA_DIAG_CAUSE_CYCLE: return "CYCLE";
		case FORMA_DIAG_CAUSE_OOM: return "OOM";
		case FORMA_DIAG_CAUSE_OBJECT_ID: return "OBJECT_ID";
		case FORMA_DIAG_CAUSE_DEPTH: return "DEPTH";
		case FORMA_DIAG_CAUSE_TREE_REJECTED: return "TREE_REJECTED";
		default: return NULL;
	}
}

/* Аппендер отчёта с ограниченным буфером: needed считает ПОЛНЫЙ размер
 * (основание для ret > capacity - 1), запись обрезается на месте. */
typedef struct {
	char *buf;
	size_t cap;   /* доступно под данные, без NUL-слота */
	size_t pos;
	size_t needed;
	bool active;
} DiagReportBuf;

static void diag_rb_puts(DiagReportBuf *rb, const char *s) {
	size_t len = strlen(s);
	rb->needed += len;
	if (!rb->active || rb->pos >= rb->cap) return;
	size_t room = rb->cap - rb->pos;
	size_t copy = len < room ? len : room;
	memcpy(rb->buf + rb->pos, s, copy);
	rb->pos += copy;
}

static void diag_rb_printf(DiagReportBuf *rb, const char *fmt, ...) {
	char line[160];
	va_list args;
	va_start(args, fmt);
	int n = vsnprintf(line, sizeof(line), fmt, args);
	va_end(args);
	if (n <= 0) return;
	rb->needed += (size_t)n;
	if (!rb->active || rb->pos >= rb->cap) return;
	size_t avail = (size_t)n < sizeof(line) ? (size_t)n : sizeof(line) - 1;
	size_t room = rb->cap - rb->pos;
	size_t copy = avail < room ? avail : room;
	memcpy(rb->buf + rb->pos, line, copy);
	rb->pos += copy;
}

size_t forma_diag_error_describe(char *buffer, size_t capacity) {
	FormaDiagThreadState *st = diag_thread_state();
	if (!st || !st->has_error) return 0;
	const FormaDiagRecord *rec = &st->error;

	DiagReportBuf rb = {0};
	rb.buf = buffer;
	rb.active = buffer != NULL && capacity > 0;
	rb.cap = rb.active ? capacity - 1 : 0;

	diag_rb_puts(&rb, "FormaGUI Error Report\n");
	diag_rb_printf(&rb, "Result: %s%s\n", diag_reason_name(rec->reason),
		diag_error_detail_live(rec->seq) ? "" : " (NO_DETAIL)");
	diag_rb_printf(&rb, "  %s", diag_reason_name(rec->reason));
	if (rec->op_id)
		diag_rb_printf(&rb, " op=%llu", (unsigned long long)rec->op_id);
	if (rec->object_id)
		diag_rb_printf(&rb, " obj=%llu", (unsigned long long)rec->object_id);
	const char *cause = diag_reason_cause_name(rec->reason, rec->value);
	if (cause)
		diag_rb_printf(&rb, " cause=%s", cause);
	else if (rec->value)
		diag_rb_printf(&rb, " value=%u", rec->value);
	diag_rb_puts(&rb, "\n");

	if (rb.active) rb.buf[rb.pos] = '\0';
	return rb.needed;
}

size_t forma_diag_op_report(uint64_t op_id, char *buffer, size_t capacity) {
	if (!op_id) return 0;
	if (!atomic_load_explicit(&journal_ready, memory_order_acquire)) return 0;
	FormaPlatformLock *lock = journal.lock;
	if (!lock) return 0;

	DiagReportBuf rb = {0};
	rb.buf = buffer;
	rb.active = buffer != NULL && capacity > 0;
	rb.cap = rb.active ? capacity - 1 : 0;

	forma_platform_lock_acquire(lock);
	/* API2-12: ring под lock — см. forma_diag_record. */
	FormaDiagRecord *ring = journal.ring;
	if (!ring) {
		forma_platform_lock_release(lock);
		return 0;
	}
	/* Проход 1: сопоставление, детекция TRUNCATED, итоговый reason. */
	uint32_t start = (journal.next_slot >= journal.capacity)
		? (uint32_t)(journal.next_slot % journal.capacity) : 0;
	uint32_t matched = 0;
	bool first_flag_seen = false;
	uint8_t last_kind = 0;
	uint16_t last_reason = 0;
	for (uint32_t i = 0; i < journal.live; i++) {
		const FormaDiagRecord *rec = &ring[(start + i) % journal.capacity];
		if (rec->op_id != op_id && rec->parent_op_id != op_id) continue;
		matched++;
		if (rec->flags & FORMA_DIAG_FLAG_FIRST_OF_OP) first_flag_seen = true;
		last_kind = rec->kind;
		last_reason = rec->reason;
	}
	if (matched > 0) {
		diag_rb_puts(&rb, "FormaGUI Diagnostic Report\n");
		diag_rb_printf(&rb, "Operation: %llu%s\n", (unsigned long long)op_id,
			first_flag_seen ? "" : " (TRUNCATED)");
		diag_rb_printf(&rb, "Result: %s\n",
			last_kind == FORMA_DIAG_KIND_ERROR ? diag_reason_name(last_reason) : "INCOMPLETE");
		/* Проход 2: строки записей в порядке seq (тот же порядок слотов). */
		for (uint32_t i = 0; i < journal.live; i++) {
			const FormaDiagRecord *rec = &ring[(start + i) % journal.capacity];
			if (rec->op_id != op_id && rec->parent_op_id != op_id) continue;
			diag_rb_printf(&rb, "  %s", diag_reason_name(rec->reason));
			if (rec->op_id != op_id)
				diag_rb_printf(&rb, " op=%llu", (unsigned long long)rec->op_id);
			if (rec->object_id)
				diag_rb_printf(&rb, " obj=%llu", (unsigned long long)rec->object_id);
			if (rec->value)
				diag_rb_printf(&rb, " value=%u", rec->value);
			diag_rb_puts(&rb, "\n");
		}
	}
	forma_platform_lock_release(lock);

	if (matched == 0) return 0;
	if (rb.active) rb.buf[rb.pos] = '\0'; /* pos <= cap < capacity: слот NUL всегда внутри */
	return rb.needed;
}

void forma_diag_print(FILE *stream) {
	if (!stream) return;
	FormaDiagStats st;
	forma_diag_stats_get(&st);
	fprintf(stream,
		"FormaGUI Diagnostic Journal: level=%u capacity=%u live=%u written=%llu evicted=%llu rejected=%llu filtered=%llu\n",
		st.level, st.capacity, st.live,
		(unsigned long long)st.written, (unsigned long long)st.evicted,
		(unsigned long long)st.rejected, (unsigned long long)st.filtered);
	if (st.live == 0) return;
	/* Единственное heap-выделение функции; при отказе печатается только
	 * статистика — деградация без abort. */
	FormaDiagRecord *records = malloc((size_t)st.live * sizeof(*records));
	if (!records) {
		fprintf(stream, "  records unavailable (allocation failed)\n");
		return;
	}
	size_t count = forma_diag_journal_snapshot(records, st.live);
	for (size_t i = 0; i < count; i++) {
		const FormaDiagRecord *rec = &records[i];
		fprintf(stream,
			"  seq=%llu op=%llu parent=%llu obj=%llu value=%u kind=%u cat=%u reason=%s\n",
			(unsigned long long)rec->seq, (unsigned long long)rec->op_id,
			(unsigned long long)rec->parent_op_id, (unsigned long long)rec->object_id,
			rec->value, rec->kind, rec->category, diag_reason_name(rec->reason));
	}
	free(records);
}
