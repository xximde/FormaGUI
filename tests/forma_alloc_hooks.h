/*
 * Прототипы хуков аллокатора — ABI библиотеки forma_test_instrumented_oom
 * (собрана с FORMA_TEST_ALLOC_SHIM: все её malloc/calloc/realloc/free
 * перенаправлены в эти хуки, см. forma_alloc_shim.h). Единственные внешние
 * определения в suite_oom даёт forma_test_fixture.c, диспетчеризующий
 * вызовы в vtable активного сценария (см. forma_test_fixture.h); bench_b3
 * и bench_forma определяют хуки напрямую (по одному определению на exe).
 * Реализации ведут учёт и fault injection, а затем вызывают реальный
 * malloc/free — под ASan они штатно перехватываются санитайзером.
 */
#ifndef FORMA_ALLOC_HOOKS_H
#define FORMA_ALLOC_HOOKS_H

#include <stddef.h>

void *forma_test_malloc(size_t size);
void *forma_test_calloc(size_t nmemb, size_t size);
void *forma_test_realloc(void *ptr, size_t size);
void forma_test_free(void *ptr);

#endif /* FORMA_ALLOC_HOOKS_H */
