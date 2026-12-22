#include <stdlib.h>
#include <string.h>

#include "core/window/forma_dialog_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/diag/forma_diag_internal.h"

static char *forma_dialog_string_copy(const char *src) {
	if (!src) return NULL;
	size_t length = strlen(src);
	char *copy = forma_dialog_alloc_hook ? forma_dialog_alloc_hook(length + 1) : malloc(length + 1);
	if (!copy) return NULL;
	memcpy(copy, src, length + 1);
	return copy;
}

static void forma_dialog_files_free(char **files) {
	if (!files) return;
	for (size_t i = 0; files[i]; i++) free(files[i]);
	free(files);
}

/* Глубокая копия filelist SDL (контракт: SDL-owned, валиден только внутри
 * callback). filelist NULL - ошибка диалога, возвращается NULL как есть. */
static char **forma_dialog_files_copy(const char *const *filelist) {
	size_t count = 0;
	while (filelist[count]) count++;
	char **copy = malloc((count + 1) * sizeof(*copy));
	if (!copy) return NULL;
	for (size_t i = 0; i < count; i++) {
		copy[i] = forma_dialog_string_copy(filelist[i]);
		if (!copy[i]) {
			copy[i] = NULL;
			forma_dialog_files_free(copy);
			return NULL;
		}
	}
	copy[count] = NULL;
	return copy;
}

void *(*forma_dialog_alloc_hook)(size_t size) = NULL;

static void forma_dialog_context_free(FormaDialogContext *ctx) {
	if (!ctx) return;
	if (ctx->lock) forma_platform_lock_destroy(ctx->lock);
	free(ctx->title);
	free(ctx->accept);
	free(ctx->cancel);
	free(ctx->location);
	if (ctx->filters) {
		for (size_t i = 0; i < ctx->filter_count; i++) {
			free((void *)ctx->filters[i].name);
			free((void *)ctx->filters[i].pattern);
		}
	}
	free(ctx->filters);
	forma_dialog_files_free(ctx->files);
	free(ctx);
}

/* Членство в списке окна - только UI-поток (show/delivery/cleanup). */
static void forma_dialog_link(FormaWindow *window, FormaDialogContext *ctx) {
	ctx->prev = window->dialogs_tail;
	ctx->next = NULL;
	if (window->dialogs_tail) window->dialogs_tail->next = ctx;
	else window->dialogs_head = ctx;
	window->dialogs_tail = ctx;
}

static void forma_dialog_unlink(FormaDialogContext *ctx) {
	FormaWindow *window = ctx->window;
	if (ctx->prev) ctx->prev->next = ctx->next;
	else if (window->dialogs_head == ctx) window->dialogs_head = ctx->next;
	if (ctx->next) ctx->next->prev = ctx->prev;
	else if (window->dialogs_tail == ctx) window->dialogs_tail = ctx->prev;
	ctx->next = NULL;
	ctx->prev = NULL;
}

/* T1: доставка результата в UI-потоке (flush task-очереди). refs: dialog-ref
 * уже отпущен SDL callback, pending-ref - здесь. */
static void forma_dialog_deliver_task(FormaWindow *window, void *userdata) {
	(void)window;
	FormaDialogContext *ctx = userdata;
	forma_dialog_unlink(ctx);
	bool last;
	forma_platform_lock_acquire(ctx->lock);
	ctx->refs--;
	last = ctx->refs == 0;
	forma_platform_lock_release(ctx->lock);
	char **files = ctx->files;
	ctx->files = NULL;
	ctx->callback((const char *const *)files, ctx->userdata);
	forma_dialog_files_free(files);
	if (last) forma_dialog_context_free(ctx);
}

/* SDL callback - ровно один вызов, любой поток. */
static void forma_dialog_sdl_callback(void *userdata, const char *const *filelist) {
	FormaDialogContext *ctx = userdata;
	char **files = NULL;
	bool deliver = false;
	bool last = false;

	forma_platform_lock_acquire(ctx->lock);
	ctx->refs--; /* dialog-ref */
	last = ctx->refs == 0;
	if (!ctx->destroyed) {
		deliver = true;
		if (filelist) {
			files = forma_dialog_files_copy(filelist);
			if (!files) deliver = false; /* OOM копии: доставка отменяется */
		} /* filelist NULL - ошибка диалога, доставляется как NULL */
		if (deliver && forma_window_post(ctx->window, forma_dialog_deliver_task, ctx))
			ctx->files = files;
		else
			deliver = false; /* OOM узла либо destroy_pending: pending-ref остаётся на cleanup */
	}
	forma_platform_lock_release(ctx->lock);

	if (!deliver && files) forma_dialog_files_free(files);
	if (last) forma_dialog_context_free(ctx);
}

bool forma_dialog_show(FormaWindow *window, const FormaFileDialogConfig *config) {
	if (!window || !config || !config->callback) return false;
	/* WIN-28: file dialog - runtime-синглтон, прикрученный per-surface: на
	 * спутнике owner модалки становится popup-поверхность (модальность
	 * привязывается к временной window surface). Гейт root-only: false +
	 * journal WINDOW_ROLE_UNSUPPORTED. */
	if (forma_window_floatwin_role_reject(window)) return false;
	if (config->kind < FORMA_FILE_DIALOG_OPEN || config->kind > FORMA_FILE_DIALOG_OPEN_FOLDER) return false;
	if (config->filters && !config->filter_count) return false;
	if (config->filter_count && !config->filters) return false;
	/* MEM-08: bounds guard единственной аллокации массива фильтров
	 * (filter_count * sizeof без потолка выше — переполнение size_t и
	 * произвольное выделение). Жёсткий лимит: диалог отклоняется целиком
	 * с journal-записью DIALOG_FILTER_LIMIT (Q8: сигнал вместо тихой
	 * потери/переполнения), усечения списка нет. */
	if (config->filter_count > FORMA_DIALOG_FILTER_MAX) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_DIALOG_FILTER_LIMIT, 0, (unsigned long long)config->filter_count);
		return false;
	}
	for (size_t i = 0; i < config->filter_count; i++)
		if (!config->filters[i].name || !config->filters[i].name[0] || !config->filters[i].pattern || !config->filters[i].pattern[0]) return false;

	FormaDialogContext *ctx = calloc(1, sizeof(*ctx));
	if (!ctx) return false;
	ctx->lock = forma_platform_lock_create();
	if (!ctx->lock) { free(ctx); return false; }
	ctx->window = window;
	ctx->callback = config->callback;
	ctx->userdata = config->userdata;

	bool ok = true;
	if (config->title.set && config->title.value) { ctx->title = forma_dialog_string_copy(config->title.value); ok = ctx->title != NULL; }
	if (ok && config->accept.set && config->accept.value) { ctx->accept = forma_dialog_string_copy(config->accept.value); ok = ctx->accept != NULL; }
	if (ok && config->cancel.set && config->cancel.value) { ctx->cancel = forma_dialog_string_copy(config->cancel.value); ok = ctx->cancel != NULL; }
	if (ok && config->location.set && config->location.value) { ctx->location = forma_dialog_string_copy(config->location.value); ok = ctx->location != NULL; }
	if (ok && config->filter_count) {
		size_t filters_bytes = config->filter_count * sizeof(*ctx->filters);
		ctx->filter_count = config->filter_count;
		ctx->filters = forma_dialog_alloc_hook ? forma_dialog_alloc_hook(filters_bytes) : calloc(config->filter_count, sizeof(*ctx->filters));
		if (ctx->filters && forma_dialog_alloc_hook) memset(ctx->filters, 0, filters_bytes);
		ok = ctx->filters != NULL;
		for (size_t i = 0; ok && i < config->filter_count; i++) {
			ctx->filters[i].name = forma_dialog_string_copy(config->filters[i].name);
			ctx->filters[i].pattern = forma_dialog_string_copy(config->filters[i].pattern);
			ok = ctx->filters[i].name && ctx->filters[i].pattern;
		}
	}
	if (!ok) { forma_dialog_context_free(ctx); return false; }

	ctx->refs = 2;
	ctx->destroyed = false;

	if (!forma_platform_show_file_dialog(config->kind, window->platform,
			ctx->title, ctx->accept, ctx->cancel, ctx->location,
			ctx->filters, ctx->filter_count, forma_bool_is_set(config->many) && config->many.value,
			forma_dialog_sdl_callback, ctx)) {
		forma_dialog_context_free(ctx);
		return false;
	}
	/* Синхронный отказ SDL вызывает callback до возврата platform-вызова:
	 * доставка не требует членства в списке, а cleanup параллельно show
	 * невозможен (оба UI-поток). */
	forma_dialog_link(window, ctx);
	return true;
}

void forma_dialog_window_cleanup(FormaWindow *window) {
	FormaDialogContext *ctx = window->dialogs_head;
	window->dialogs_head = NULL;
	window->dialogs_tail = NULL;
	while (ctx) {
		FormaDialogContext *next = ctx->next;
		ctx->next = NULL;
		ctx->prev = NULL;
		forma_platform_lock_acquire(ctx->lock);
		ctx->destroyed = true;
		ctx->refs--; /* pending-ref */
		bool last = ctx->refs == 0;
		forma_platform_lock_release(ctx->lock);
		if (last) forma_dialog_context_free(ctx);
		ctx = next;
	}
}
