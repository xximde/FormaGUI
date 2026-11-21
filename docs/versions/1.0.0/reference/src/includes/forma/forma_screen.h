#ifndef FORMA_SCREEN_H
#define FORMA_SCREEN_H

#include <stdbool.h>

#include "forma_api.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;
typedef struct FormaScreenManager FormaScreenManager;

FORMA_API FormaScreenManager *forma_screen_manager_create(FormaWindow *window);
FORMA_API bool forma_screen_manager_destroy(FormaScreenManager *manager);
FORMA_API bool forma_screen_manager_register(FormaScreenManager *manager, const char *name, FormaWidget *layout_root);
FORMA_API bool forma_screen_manager_unregister(FormaScreenManager *manager, const char *name);
FORMA_API bool forma_screen_manager_switch(FormaScreenManager *manager, const char *name);
FORMA_API const char *forma_screen_manager_get_active(const FormaScreenManager *manager);

FORMA_EXTERN_C_END

#endif
