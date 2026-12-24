#include <stdint.h>
#include <stdlib.h>

#include "core/widgets/forma_nuklear_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/diag/forma_diag_internal.h"

void *(*forma_window_clip_alloc_hook)(void *ptr, size_t size) = NULL;

/*
 * Резерв слота клип-арены для funnel'а групп (см. объявление в
 * forma_nuklear_internal.h). Единственный TU funnel'а с diag-записью:
 * forma_diag_internal.h тянет platform.h, несовместимый с графом
 * включений самого заголовка funnel'а.
 */
bool forma_nuklear_clip_reserve(const FormaClipFunnelView *view, unsigned int *out_slot) {
	if (*view->count == *view->capacity) {
		size_t new_capacity = *view->capacity ? *view->capacity * 2 : 16;
		FormaClipRecord *grown;
		if (new_capacity > SIZE_MAX / sizeof(*grown)) goto fail;
		void *(*alloc_fn)(void *, size_t) = forma_window_clip_alloc_hook ? forma_window_clip_alloc_hook : realloc;
		grown = alloc_fn(*view->records, new_capacity * sizeof(*grown));
		if (!grown) goto fail;
		*view->records = grown;
		*view->capacity = new_capacity;
	}
	if (*view->count == 0) {
		/* Слот 0 неадресуем в кодеке (мост §4.1: forma_clip_slot(encode(0,·))
		 * декодируется как «цепи нет»), поэтому первая цепь кадра обязана
		 * жить в слоте 1: заглушка резервируется лениво, перед первым
		 * контейнером, и никогда не адресуется (dead первым читает walk). */
		(*view->records)[0] = (FormaClipRecord){ .parent_slot = FORMA_CLIP_SLOT_NONE, .dead = 1 };
		*view->count = 1;
	}
	/* Слот кодируется в 30 битах clip_shape_id (мост-кодек §4.1); переполнение
	 * ниже любой физической ёмкости кадра, но коррупт-путь дешевле закрыть. */
	if (*view->count > 0x00FFFFFFu) goto fail;
	*out_slot = (unsigned int)(*view->count)++;
	/* Семантика latch как у hit-регионов: успех завершает streak отказа. */
	*view->arena_fail_reported = false;
	return true;
fail:
	if (!*view->arena_fail_reported) {
		*view->arena_fail_reported = true;
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_EVENT,
			FORMA_DIAG_REASON_CLIP_RECORD_PUBLISH_FAILED, 0, FORMA_DIAG_CAUSE_OOM);
	}
	return false;
}
