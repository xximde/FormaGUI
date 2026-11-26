/*
 * Тестовый shim аллокатора для инструментированной библиотеки
 * (forma_test_instrumented_oom). Заголовок force-included (-include / /FI)
 * в каждый TU копии библиотеки ДО системных включений: включение <stdlib.h>
 * выполняется до переопределения имён, поэтому декларации CRT остаются
 * нетронутыми.
 *
 * Заменяет линкерную механику -Wl,--wrap=malloc/calloc/realloc/free.
 * Преимущества:
 *   - совместима с ASan-интерцептором: хуки теста вызывают реальный
 *     malloc, который штатно перехватывается санитайзером (линкерная
 *     --wrap-интерпозиция на Windows конфликтовала с ASan-рантаймом
 *     и роняла процесс до main);
 *   - переносима на любой фронтенд (GNU ld/lld, lld-link, MSVC);
 *   - аллокации SDL не попадают в счётчики: SDL собирается отдельной
 *     целью без шима, поэтому регион отказов sweep-теста и live-балансы
 *     детерминированы — посторонние SDL device events больше не сдвигают
 *     нумерацию аллокаций и не дают ложных утечек.
 *
 * Токен-замена безопасна для библиотеки: единственные использования имён
 * malloc/free как идентификаторов в исходниках — вызовы функций и поля
 * struct nk_allocator (nuklear.h). Поля переименовываются консистентно
 * внутри shim-TU (nk_plugin_free free -> forma_test_free); вне shim-TU
 * имена остаются прежними — для C это разные имена членов без влияния
 * на ABI и компоновку.
 */
#ifndef FORMA_ALLOC_SHIM_H
#define FORMA_ALLOC_SHIM_H

#if defined(FORMA_TEST_ALLOC_SHIM)
#include <stdlib.h>
#include <stddef.h>

void *forma_test_malloc(size_t size);
void *forma_test_calloc(size_t nmemb, size_t size);
void *forma_test_realloc(void *ptr, size_t size);
void forma_test_free(void *ptr);

#define malloc forma_test_malloc
#define calloc forma_test_calloc
#define realloc forma_test_realloc
#define free forma_test_free
#endif

#endif /* FORMA_ALLOC_SHIM_H */
