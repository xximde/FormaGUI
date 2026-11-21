#ifndef FORMA_SCREEN_INTERNAL_H
#define FORMA_SCREEN_INTERNAL_H

#include <stdbool.h>

#include "core/object/forma_object_internal.h"

typedef struct FormaScreenEntry FormaScreenEntry;
typedef struct FormaScreenManager FormaScreenManager;
typedef struct FormaWindow FormaWindow;

struct FormaScreenEntry {
	char *name;
	FormaObjectId root_id;
	FormaScreenEntry *next;
};

struct FormaScreenManager {
	FormaWindow *window;
	FormaScreenEntry *screens_head;
	FormaScreenEntry *screens_tail;
	FormaObjectId active_root_id;
	FormaObjectId pending_root_id;
	bool switch_pending;
	FormaScreenManager *owner_prev;
	FormaScreenManager *owner_next;
};

bool forma_screen_manager_owns_root(const FormaWindow *window, FormaObjectId id);
void forma_screen_manager_on_widget_destroy(FormaWindow *window, FormaObjectId id);
void forma_screen_manager_commit_pending_all(FormaWindow *window);
void forma_screen_manager_destroy_all(FormaWindow *window);

#endif
