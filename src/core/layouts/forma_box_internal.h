#ifndef FORMA_BOX_INTERNAL_H
#define FORMA_BOX_INTERNAL_H

/* Тестовый хук failure-injection: подмена calloc в forma_box_create.
 * NULL — отказ создания box (путь очистки до регистрации в дереве). */
extern void *(*forma_box_alloc_hook)(size_t size);

#endif
