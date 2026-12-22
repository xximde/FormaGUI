/*
 * Общий носитель хуков аллокатора (фаза C, D2): единственные внешние
 * определения forma_test_malloc/calloc/realloc/free на exe. Библиотека
 * forma_test_instrumented_oom (FORMA_TEST_ALLOC_SHIM, см.
 * forma_alloc_shim.h) разрешает свои malloc/calloc/realloc/free в эти
 * символы; диспетчер передаёт вызов в установленную vtable сценария.
 *
 * Атрибуция сайтов сохраняется 1:1: диспетчер снимает
 * __builtin_return_address(0) ДО вызова vtable, поэтому хук видит адрес
 * вызова в библиотеке, а не адрес внутри fixture (не ослаблять
 * инструментирование [LEAK]-отчётов).
 *
 * Сценарий-носитель объявляет свои хуки static (одно TU-локальное
 * определение на сценарий), собирает vtable и устанавливает её первым
 * действием входа. Состояние хуков остаётся TU-локальным — перекрёстное
 * влияние сценариев одного exe исключено на уровне C; переключение
 * активной vtable происходит только в момент install следующего сценария,
 * когда библиотечных аллокаций между сценариями нет (шим применяется
 * только к TU библиотеки).
 */
#ifndef FORMA_TEST_FIXTURE_H
#define FORMA_TEST_FIXTURE_H

#include <stddef.h>

typedef struct forma_test_alloc_vtable {
	void *(*malloc_fn)(size_t size, void *site);
	void *(*calloc_fn)(size_t nmemb, size_t size, void *site);
	void *(*realloc_fn)(void *ptr, size_t size, void *site);
	void (*free_fn)(void *ptr);
} forma_test_alloc_vtable;

void forma_test_fixture_install(const forma_test_alloc_vtable *vtable);

#endif /* FORMA_TEST_FIXTURE_H */
