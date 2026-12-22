/* Общий носитель хуков аллокатора (фаза C, D2) — см. forma_test_fixture.h. */
#include "forma_test_fixture.h"

#include "forma_alloc_hooks.h"

#include <stdlib.h>

static const forma_test_alloc_vtable *g_active;

void forma_test_fixture_install(const forma_test_alloc_vtable *vtable)
{
	g_active = vtable;
}

void *forma_test_malloc(size_t size)
{
	void *site = __builtin_return_address(0);
	if (g_active != NULL && g_active->malloc_fn != NULL) {
		return g_active->malloc_fn(size, site);
	}
	return malloc(size);
}

void *forma_test_calloc(size_t nmemb, size_t size)
{
	void *site = __builtin_return_address(0);
	if (g_active != NULL && g_active->calloc_fn != NULL) {
		return g_active->calloc_fn(nmemb, size, site);
	}
	return calloc(nmemb, size);
}

void *forma_test_realloc(void *ptr, size_t size)
{
	void *site = __builtin_return_address(0);
	if (g_active != NULL && g_active->realloc_fn != NULL) {
		return g_active->realloc_fn(ptr, size, site);
	}
	return realloc(ptr, size);
}

void forma_test_free(void *ptr)
{
	if (g_active != NULL && g_active->free_fn != NULL) {
		g_active->free_fn(ptr);
		return;
	}
	free(ptr);
}
