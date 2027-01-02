#ifndef FORMA_TEST_SCOPE_PIN_H
#define FORMA_TEST_SCOPE_PIN_H

/*
 * Наблюдение за носителями скоупов для K1-пинов (Stage 3).
 *
 * До K1 носителем была запись из контекста, найденная по name_string: имя
 * ("FormaGUI", "FormaOverlay:<id>") играло роль идентичности. K1 передаёт запись
 * владельцу (FormaWindow::root_scope, FormaOverlay::scope), и имя больше не
 * заполняется — обход nk->begin даёт анонимные записи. Поэтому метка
 * восстанавливается по владению: тот же набор строк, что и до K1, но источник —
 * указатель владельца, а не строка в реестре. Ассерты и логи [K1PIN] остаются
 * побитово сравнимы с пре-K1 эталоном (logs/base_single_*.txt).
 *
 * Функции static inline: заголовок подключается в несколько TU, неиспользованные
 * копии не должны давать предупреждений.
 */

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "core/overlay/forma_overlay_internal.h"
#include "core/window/forma_window_internal.h"
#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#define FORMA_TEST_SCOPE_BUFSIZE 64

/* Метка носителя по владению. "unknown" — запись не принадлежит этому окну
 * (пустая строка слилась бы её с безымянной); "none" — указателя нет. */
static inline const char *forma_test_scope_label(char *buf, size_t cap,
	const FormaWindow *window, const struct nk_window *carrier) {
	const FormaOverlay *overlay;
	if (!buf || !cap) return "";
	buf[0] = '\0';
	if (!window || !carrier) return "none";
	if (window->root_scope.carrier == carrier) {
		snprintf(buf, cap, "%s", "FormaGUI");
		return buf;
	}
	for (overlay = window->overlays.head; overlay; overlay = overlay->next) {
		if (overlay->scope.carrier == carrier) {
			snprintf(buf, cap, "FormaOverlay:%llu", (unsigned long long)overlay->id);
			return buf;
		}
	}
	snprintf(buf, cap, "%s", "unknown");
	return buf;
}

/* Носитель по метке в порядке обхода nk->begin -> next (NULL, если не опубликован). */
static inline const struct nk_window *forma_test_scope_carrier(const FormaWindow *window,
	const struct nk_context *nk, const char *label) {
	char buf[FORMA_TEST_SCOPE_BUFSIZE];
	const struct nk_window *w;
	if (!window || !nk || !label) return NULL;
	for (w = nk->begin; w; w = w->next)
		if (strcmp(forma_test_scope_label(buf, sizeof(buf), window, w), label) == 0) return w;
	return NULL;
}

/* Сколько опубликованных носителей принадлежит панелям этого окна. Замена
 * подсчёта по префиксу имени; порядок обхода и смысл те же. */
static inline int forma_test_scope_count_overlays(const FormaWindow *window,
	const struct nk_context *nk) {
	char buf[FORMA_TEST_SCOPE_BUFSIZE];
	int n = 0;
	const struct nk_window *w;
	for (w = nk ? nk->begin : NULL; w; w = w->next)
		if (strncmp(forma_test_scope_label(buf, sizeof(buf), window, w),
				"FormaOverlay:", 13) == 0) n++;
	return n;
}

/* Метка первой записи списка обхода (верх/низ z-порядка в формулировке пинов). */
static inline const char *forma_test_scope_first(char *buf, size_t cap,
	const FormaWindow *window, const struct nk_context *nk) {
	if (!nk || !nk->begin) return "none";
	return forma_test_scope_label(buf, cap, window, nk->begin);
}

#endif /* FORMA_TEST_SCOPE_PIN_H */
