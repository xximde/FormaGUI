#ifndef FORMA_OBJECT_INTERNAL_H
#define FORMA_OBJECT_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include <forma/forma_types.h>

/* FormaObjectId — публичный тип (forma_types.h); определение здесь отсутствует
 * намеренно: внутренний и публичный домены идентификатора обязаны оставаться
 * одним и тем же типом. */

typedef struct {
	FormaObjectId id;
} FormaObject;

/*
 * Назначает объекту уникальную identity текущего процесса.
 * Память объекта остаётся собственностью вызывающего кода.
 */
bool forma_object_init(FormaObject *object);

/*
 * Возвращает identity объекта. Нулевой ID означает invalid object.
 */
FormaObjectId forma_object_id(const FormaObject *object);

#endif