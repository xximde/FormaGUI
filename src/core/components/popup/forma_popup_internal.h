#ifndef FORMA_POPUP_INTERNAL_H
#define FORMA_POPUP_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include <forma/forma_event.h>
#include <forma/forma_types.h>

#include "core/overlay/forma_overlay_internal.h"
#include "core/object/forma_object_internal.h"

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;
typedef struct FormaPopup FormaPopup;

struct FormaPopup {
	/* Р-4: ядерная идентичность панели (forma_types.h: объекты с FormaObject
	 * в начале). Наружу — forma_popup_get_id/forma_popup_resolve. */
	FormaObject object;
	FormaWindow *window;
	FormaObjectId content_id;  /* Идентичность и живость content: все обращения
	                            * разрешают виджет по id из дерева — указатель
	                            * протухает после публичного удаления хоста
	                            * (пользователь может сделать это в любой
	                            * момент, контракт компонента это допускает) */
	FormaOverlayId overlay_id; /* 0 — до первого успешного set_bounds */
	FormaObjectId anchor_id;   /* 0 — без anchor; применяется в open */
	FormaObjectId area_id;     /* Область позиционирования (0 — окно/legacy) */
	FormaSubscription key_sub; /* window-level KEY_DOWN (Escape) */

	/* Интрузивный реестр popup'ов окна (topmost-Escape, modal-scope). */
	FormaPopup *next_popup;
	/* Фокус до открытия; восстановление при close, если фокус оказался
	 * внутри content либо popup модальный. */
	FormaObjectId restore_focus_id;

	float bounds_x;
	float bounds_y;
	float bounds_width;
	float bounds_height;
	bool bounds_set;

	FormaColor background;
	float rounding;
	bool background_set;
	bool rounding_set;

	bool modal;
	bool close_on_outside_click;
	bool close_on_escape;
};

/* Рендер-фаза overlay: щит модальности, scope фокуса, traversal контента. */
void forma_popup_render(FormaWindow *window, struct nk_context *nk, void *userdata);

/* Modal-scope фокуса (F1): true, если target может получать фокус при
 * открытых модальных popup. Без модалок всегда true; при модалке target
 * обязан лежать в content верхней модалки либо в content popup, открытых
 * поверх неё (order_seq выше). */
bool forma_popup_focus_scope_allows(FormaWindow *window, FormaObjectId target_id);

#endif
