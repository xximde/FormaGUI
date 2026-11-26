/*
 * Прототипы хуков аллокатора, реализуемых тестовыми исполняемыми файлами
 * (один экземпляр каждой функции на процесс). Библиотека forma_test_
 * instrumented_oom собрана с FORMA_TEST_ALLOC_SHIM: все её malloc/calloc/
 * realloc/free перенаправлены в эти хуки (см. forma_alloc_shim.h).
 * Реализации в тестах ведут учёт и fault injection, а затем вызывают
 * реальный malloc/free — под ASan они штатно перехватываются санитайзером.
 */
#ifndef FORMA_ALLOC_HOOKS_H
#define FORMA_ALLOC_HOOKS_H

#include <stddef.h>

void *forma_test_malloc(size_t size);
void *forma_test_calloc(size_t nmemb, size_t size);
void *forma_test_realloc(void *ptr, size_t size);
void forma_test_free(void *ptr);

#endif /* FORMA_ALLOC_HOOKS_H */
