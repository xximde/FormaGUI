#include <stddef.h>
#include <stdio.h>
#include <stdatomic.h>

#include "core/forma_internal.h"
#include "core/diag/forma_diag_internal.h"
#include "core/object/forma_object_internal.h"
#include "platform/platform.h"

/*
 * Всё глобальное состояние одного экземпляра FormaGUI runtime.
 *
 * Runtime хранит активное корневое Window, владельца-поток и выдаёт
 * стабильные ObjectId. Новое глобальное core-состояние должно добавляться
 * сюда, а не жить отдельными static-переменными по разным файлам.
 *
 * Исключение — состояние, которое полностью сбрасывается внутри одного
 * прохода и живёт в своём TU (measure-кэш виджетов, голова списка
 * effect-меток кадра). Перенос в runtime добавил бы только plumbing:
 * у него нет времени жизни, которое нужно было бы отвязывать от окна.
 */

/*
 * Lifecycle admission (C17 atomics, без spin-ожиданий и GUI-локов):
 *
 *   IDLE --CAS--> BOOTSTRAP --успех--> ACTIVE --stop--> IDLE
 *                     |
 *                     +--отказ platform--> IDLE (rollback)
 *
 * CAS(IDLE->BOOTSTRAP) — единственная точка допуска: конкурентный
 * forma_window_create получает отказ немедленно, не читая и не мутируя
 * неатомарное singleton-состояние. runtime.root пишется до публикации
 * ACTIVE и читается только после неё (seq_cst-порядок), owner — до неё же.
 */
enum {
	FORMA_RUNTIME_STATE_IDLE = 0,
	FORMA_RUNTIME_STATE_BOOTSTRAP = 1,
	FORMA_RUNTIME_STATE_ACTIVE = 2
};

typedef struct {
	FormaWindow *root;
} FormaRuntime;

static atomic_int runtime_state = FORMA_RUNTIME_STATE_IDLE;
/* Платформенный ID потока-владельца активного runtime; 0 — не закреплён.
 * Закрепляется при успешном forma_runtime_start, сбрасывается только в
 * forma_runtime_stop (полный shutdown): переноса владельца нет. */
static _Atomic uint64_t runtime_owner_thread = 0;
static _Atomic FormaObjectId runtime_next_object_id = 1;

static FormaRuntime runtime = {.root = NULL};

/*
 * Запускает единственный runtime FormaGUI.
 *
 * Platform backend поднимается раньше привязки Window, поэтому при ошибке
 * запуска runtime остаётся в исходном состоянии. Отказ admission (второй
 * конкурентный запуск или уже активный runtime) — отказ без ожидания.
 */
bool forma_runtime_start(FormaWindow *window) {
	if (!window) return false;
	int expected = FORMA_RUNTIME_STATE_IDLE;
	if (!atomic_compare_exchange_strong(&runtime_state, &expected, FORMA_RUNTIME_STATE_BOOTSTRAP))
		return false;
	if (!forma_platform_runtime_start()) {
		atomic_store(&runtime_state, FORMA_RUNTIME_STATE_IDLE);
		return false;
	}
	uint64_t owner = forma_platform_current_thread_id();
	if (!owner) {
		/* Владельца нет — не публиковать half-owned runtime. */
		forma_platform_runtime_stop();
		atomic_store(&runtime_state, FORMA_RUNTIME_STATE_IDLE);
		return false;
	}
	runtime.root = window;
	atomic_store(&runtime_owner_thread, owner);
	/* Diagnostic Journal поднимается до публикации ACTIVE: к моменту, когда
	 * публичный API пропускает вызовы, хранилище готово. Отказ инициализации
	 * (OOM) не фатален: runtime продолжается, записи отклоняются с подсчётом. */
	forma_diag_runtime_init();
	atomic_store(&runtime_state, FORMA_RUNTIME_STATE_ACTIVE);
	return true;
}

/*
 * Останавливает активный runtime.
 *
 * Вызывается из cleanup окна на потоке-владельце. Сначала отвязываем Window
 * и владельца, затем останавливаем platform backend и возвращаем lifecycle в
 * IDLE: после полного shutdown повторное создание runtime разрешено.
 */
void forma_runtime_stop(void) {
	if (atomic_load(&runtime_state) != FORMA_RUNTIME_STATE_ACTIVE) return;

	runtime.root = NULL;
	atomic_store(&runtime_owner_thread, 0);
	forma_platform_runtime_stop();
	/* Journal освобождается после остановки platform backend: записи к этому
	 * моменту невозможны (owner снят, guard отклоняет публичный API). */
	forma_diag_runtime_shutdown();
	atomic_store(&runtime_state, FORMA_RUNTIME_STATE_IDLE);
}

/*
 * true — текущий поток закреплён владельцем активного runtime.
 *
 * Считывается до первого доступа к любым GUI-объектам; сама проверка не
 * обращается ни к Window, ни к виджетам, ни к platform-состоянию окна.
 */
bool forma_runtime_is_owner_thread(void) {
	if (atomic_load(&runtime_state) != FORMA_RUNTIME_STATE_ACTIVE) return false;
	uint64_t owner = atomic_load(&runtime_owner_thread);
	return owner != 0 && owner == forma_platform_current_thread_id();
}

/*
 * true — runtime в состоянии ACTIVE (независимо от потока). Диагностике
 * (forma_window_create) нужно различать «runtime уже активен» и «старт
 * platform backend не удался»: оба возвращают false из forma_runtime_start.
 */
bool forma_runtime_is_active(void) {
	return atomic_load(&runtime_state) == FORMA_RUNTIME_STATE_ACTIVE;
}

/*
 * Отказ wrong-thread вызова публичного UI API: единая точка централизованного
 * thread guard (FORMA_THREAD_REJECT). Всегда пишет ERROR WRONG_THREAD в
 * Diagnostic Journal (запись попадает в курсор ВЫЗЫВАЮЩЕГО потока: per-thread
 * семантика error_last сохраняется — UI-поток ошибку worker'а не видит);
 * имя API в записях не хранится (записи без строк) — при FORMA_THREAD_DIAG
 * оно дополнительно печатается в stderr.
 *
 * stderr fprintf потокобезопасен (блокировка потока внутри stdio), heap-аллокаций
 * нет, строка форматируется только на пути отказа (не hot path). Шторм гасится
 * лимитом: первые 32 отказа на процесс печатаются, далее молчание.
 */
void forma_runtime_report_wrong_thread(const char *api_name) {
	static atomic_int reported = 0;
	int previous = atomic_fetch_add(&reported, 1);
#ifdef FORMA_THREAD_DIAG
	if (previous < 32) {
		uint64_t owner = atomic_load(&runtime_owner_thread);
		fprintf(stderr, "FormaGUI: API '%s' rejected: caller thread %llu is not runtime owner %llu\n",
			api_name,
			(unsigned long long)forma_platform_current_thread_id(),
			(unsigned long long)owner);
	}
#else
	(void)api_name;
	(void)previous;
#endif
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_THREAD,
		FORMA_DIAG_REASON_WRONG_THREAD,
		(uint64_t)forma_platform_current_thread_id(), 0);
}

/*
 * Выдаёт следующий стабильный ObjectId.
 *
 * Нулевой ID зарезервирован как invalid. После переполнения счётчика новые
 * идентификаторы больше не выдаются.
 */
FormaObjectId forma_runtime_next_object_id(void) {
	FormaObjectId previous = atomic_fetch_add(&runtime_next_object_id, 1);
	if (previous) return previous;
	/* Переполнение: счётчик насыщается, идентификаторы не переиспользуются. */
	atomic_store(&runtime_next_object_id, 0);
	return 0;
}

FormaObjectId forma_runtime_peek_object_id(void) { return atomic_load(&runtime_next_object_id); }
