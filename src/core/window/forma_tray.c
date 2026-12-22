#include <stdlib.h>
#include <string.h>

#include "core/window/forma_tray_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/forma_internal.h"

typedef struct FormaTrayDelivery {
	FormaTray *tray;
	uint32_t entry_id;
	bool checked;
} FormaTrayDelivery;

static void forma_tray_free(FormaTray *tray) {
	if (tray->platform) forma_platform_tray_destroy(tray->platform);
	free(tray->callbacks);
	free(tray->userdatas);
	free(tray);
}

/* Владелец либо последняя доставочная задача снимает ref; при нуле -
 * SDL-объект и память. Все вызовы - поток-владелец. */
static void forma_tray_release(FormaTray *tray) {
	tray->refs--;
	if (tray->refs == 0) forma_tray_free(tray);
}

static void forma_tray_unlink(FormaTray *tray) {
	FormaWindow *window = tray->window;
	if (tray->prev) tray->prev->next = tray->next;
	else if (window->trays_head == tray) window->trays_head = tray->next;
	if (tray->next) tray->next->prev = tray->prev;
	else if (window->trays_tail == tray) window->trays_tail = tray->prev;
	tray->next = NULL;
	tray->prev = NULL;
}

/* Задача доставки: task-ref удерживался до конца пользовательского callback -
 * reentrant forma_tray_destroy из callback корректно отложен до выхода. */
static void forma_tray_deliver_task(FormaWindow *window, void *userdata) {
	(void)window;
	FormaTrayDelivery *delivery = userdata;
	FormaTray *tray = delivery->tray;
	FormaTrayEntryCallbackFn callback = tray->callbacks[delivery->entry_id];
	void *entry_userdata = tray->userdatas[delivery->entry_id];
	callback(tray, delivery->entry_id, delivery->checked, entry_userdata);
	/* Освобождение delivery и task-ref tray - в dtor: контракт
	 * post_with_dtor вызывает его ровно один раз (после тела либо на
	 * отмене); тело только доставляет колбэк. */
}

/* D07 + контракт post_with_dtor: dtor вызывается ровно один раз - после
 * тела доставки (релиз task-ref tray) либо при отмене (тело не
 * выполнится, delivery и task-ref tray освобождаются здесь). Релиз не
 * достигает нуля, пока жив владелец (owner-ref) либо уже уничтоженный
 * tray (owner снял ref) - в обоих случаях forma_tray_release безопасен на
 * UI-потоке. */
static void forma_tray_delivery_discard(void *userdata) {
	FormaTrayDelivery *delivery = userdata;
	forma_tray_release(delivery->tray);
	free(delivery);
}

void forma_tray_platform_callback(void *userdata, uint32_t entry_id, bool checked) {
	FormaTray *tray = userdata;
	if (entry_id >= tray->entry_count) return;
	/* SDL callback регистрируется только BUTTON/CHECKBOX (separator не
	 * активен) - guard дублирует инвариант для прямых внутренних вызовов. */
	if (!tray->callbacks[entry_id]) return;
	FormaTrayDelivery *delivery = malloc(sizeof(*delivery));
	if (!delivery) return;
	delivery->tray = tray;
	delivery->entry_id = entry_id;
	delivery->checked = checked;
	tray->refs++;
	/* tray уже уничтожен явно (SDL-объект снят, window обнулён): post
	 * отклоняется, клик теряется - консистентно с документированной
	 * деградацией OOM. */
	if (!forma_window_post_with_dtor(tray->window, forma_tray_deliver_task,
		forma_tray_delivery_discard, delivery)) {
		tray->refs--;
		free(delivery);
	}
}

FormaTray *forma_window_tray_create(FormaWindow *window, const FormaTrayConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window || !window->platform || window->destroy_pending || !config) return NULL;
	/* WIN-28: tray - системный синглтон процесса, отвязанный от поверхности;
	 * создание на спутнике mis-parent'ит доставку к transient-окну.
	 * Root-only: NULL + journal WINDOW_ROLE_UNSUPPORTED. */
	if (forma_window_floatwin_role_reject(window)) return NULL;
	if ((!config->entries) != (!config->entry_count)) return NULL;
	for (size_t i = 0; i < config->entry_count; i++) {
		const FormaTrayEntryConfig *entry = &config->entries[i];
		if (entry->type < FORMA_TRAY_BUTTON || entry->type > FORMA_TRAY_SEPARATOR) return NULL;
		if (entry->type != FORMA_TRAY_SEPARATOR && (!entry->label.set || !entry->label.value || !entry->label.value[0])) return NULL;
	}

	FormaTray *tray = calloc(1, sizeof(*tray));
	if (!tray) return NULL;
	tray->window = window;
	tray->entry_count = config->entry_count;
	tray->refs = 1;

	if (config->entry_count) {
		tray->callbacks = calloc(config->entry_count, sizeof(*tray->callbacks));
		tray->userdatas = calloc(config->entry_count, sizeof(*tray->userdatas));
		if (!tray->callbacks || !tray->userdatas) {
			forma_tray_free(tray);
			return NULL;
		}
		for (size_t i = 0; i < config->entry_count; i++) {
			tray->callbacks[i] = config->entries[i].callback;
			tray->userdatas[i] = config->entries[i].userdata;
		}
	}

	tray->platform = forma_platform_tray_create(window->platform, config->icon_path.value, config->tooltip.value,
		config->entries, config->entry_count, forma_tray_platform_callback, tray);
	if (!tray->platform) {
		forma_tray_free(tray);
		return NULL;
	}

	tray->prev = window->trays_tail;
	tray->next = NULL;
	if (window->trays_tail) window->trays_tail->next = tray;
	else window->trays_head = tray;
	window->trays_tail = tray;
	return tray;
}

void forma_tray_destroy(FormaTray *tray) {
	FORMA_THREAD_REJECT_VOID();
	if (!tray || !tray->window) return;
	forma_tray_unlink(tray);
	tray->window = NULL;
	/* SDL-объект снимается немедленно: новые клики невозможны; ожидающие
	 * доставочные задачи держат refs и завершаются в flush (callback
	 * получает живой FormaTray, platform-операции отклоняются). */
	if (tray->platform) {
		forma_platform_tray_destroy(tray->platform);
		tray->platform = NULL;
	}
	forma_tray_release(tray);
}

bool forma_tray_entry_set_checked(FormaTray *tray, uint32_t entry_id, bool checked) {
	FORMA_THREAD_REJECT(false);
	if (!tray || !tray->platform || entry_id >= tray->entry_count) return false;
	return forma_platform_tray_entry_set_checked(tray->platform, entry_id, checked);
}

bool forma_tray_entry_set_enabled(FormaTray *tray, uint32_t entry_id, bool enabled) {
	FORMA_THREAD_REJECT(false);
	if (!tray || !tray->platform || entry_id >= tray->entry_count) return false;
	return forma_platform_tray_entry_set_enabled(tray->platform, entry_id, enabled);
}

/* Поток cleanup: задачи отброшены до вызова, pump отсутствует - принудительное
 * уничтожение всех tray без учёта refs. */
void forma_tray_window_cleanup(FormaWindow *window) {
	FormaTray *tray = window->trays_head;
	window->trays_head = NULL;
	window->trays_tail = NULL;
	while (tray) {
		FormaTray *next = tray->next;
		tray->next = NULL;
		tray->prev = NULL;
		forma_tray_free(tray);
		tray = next;
	}
}
