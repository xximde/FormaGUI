#include <stddef.h>

#include "core/forma_internal.h"
#include "core/object/forma_object_internal.h"

bool forma_object_init(FormaObject *object) {
	if (!object) return false;

	FormaObjectId id = forma_runtime_next_object_id();
	if (!id) return false;

	object->id = id;
	return true;
}

FormaObjectId forma_object_id(const FormaObject *object) { return object ? object->id : 0; }