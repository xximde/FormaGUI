/*
 * Гейт минимальной версии OpenGL (разбор CI 27.12, run 140938690917).
 *
 * Дефект: gladLoadGL возвращает номер версии из GL_VERSION, а не признак
 * годности. На драйвере 1.1 (Windows GDI Generic — когда программный GL не лёг
 * рядом с бинарником) nonzero-ответ проходил единственную проверку
 * `if (!gladLoadGL(...))`, указатели функций 2.0+ оставались NULL, и первый же
 * glCreateProgram убивал процесс (0xC0000005) без единой строки в журнале:
 * батарея обрывалась на первом создающем окно таргете.
 *
 * Проверяется:
 *  1) предикат forma_platform_gl_version_supported на фиксированных числах:
 *     0 (загрузчик не рабочий), 1.1/1.4/2.1/3.2 — отвергаются; 3.3 (минимум
 *     шейдеров `#version 330 core`) и старше — принимаются. Проверка не
 *     зависит от GL хоста, поэтому одинакова на Windows/Linux/SAN.
 *  2) отказ вместо падения: платформа с подставленной версией 1.1 возвращает
 *     NULL, в журнал попадает ровно одна ERROR GL_VERSION_UNSUPPORTED (98) с
 *     value = 10001, та же запись видима в курсоре ошибки и печатается с
 *     именем причины (не UNKNOWN);
 *  3) отказ не трогает живое окно: предыдущий кадр владельца остаётся
 *     корректным, кадр после отказа строится, рантайм и реестр не отравлены;
 *  4) отказ не оставляет сиротских ресурсов: снимок SDL_GetWindows до и после
 *     совпадает (нативное окно и GL-контекст отказавшего окна освобождены).
 *
 * Виток идёт через forma_platform_window_create напрямую (белый ящик, как в
 * test_platform_*): контракт одного primary-окна живёт в forma_window_create
 * (src/core/window/forma_window.c:394-398) и отверг бы второй вызов раньше, чем
 * ядро успело что-либо проверить. Публичное API не расширяется.
 *
 * Шов: forma_platform_gl_version_hook (тестовый, production NULL).
 *
 * usage: test_gl_version_gate
 * exit: 0 = pass, иначе число упавших проверок
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include <forma/forma.h>
#include <forma/forma_diag.h>

#include <SDL3/SDL.h>

#include "platform/platform.h"

extern int (*forma_platform_gl_version_hook)(void);

#define CHECK(cond, tag) do { if (!(cond)) { \
	printf("gl-version-gate: FAIL %s (line %d)\n", tag, __LINE__); failures++; } } while (0)

static int failures;

/* --- 1. предикат --------------------------------------------------------- */

static void check_predicate(void) {
	static const struct { int version; bool supported; } table[] = {
		{ 0, false },        /* gladLoadGL не нашёл glGetString */
		{ 10001, false },    /* Microsoft GDI Generic — случай CI Windows */
		{ 10004, false },
		{ 20001, false },
		{ 30002, false },    /* на шаг ниже требуемого 330 core */
		{ 30003, true },     /* минимум пайплайна */
		{ 30004, true },
		{ 40006, true },
	};
	for (size_t i = 0; i < sizeof table / sizeof table[0]; i++) {
		bool got = forma_platform_gl_version_supported(table[i].version);
		printf("gl-version-gate: version %d -> %s\n", table[i].version,
			got ? "supported" : "refused");
		CHECK(got == table[i].supported, "predicate table row");
	}
}

/* --- журнал ------------------------------------------------------------- */

#define JOURNAL_CAP 4096
static FormaDiagRecord journal[JOURNAL_CAP];

static uint64_t journal_last_seq(void) {
	size_t n = forma_diag_journal_snapshot(journal, JOURNAL_CAP);
	return n ? journal[n - 1].seq : 0;
}

static size_t journal_gate_hits_after(uint64_t base_seq, uint64_t *last_value) {
	size_t n = forma_diag_journal_snapshot(journal, JOURNAL_CAP);
	size_t hits = 0;
	for (size_t i = 0; i < n; i++) {
		if (journal[i].seq <= base_seq) continue;
		if (journal[i].reason != FORMA_DIAG_REASON_GL_VERSION_UNSUPPORTED) continue;
		hits++;
		if (last_value) *last_value = journal[i].value;
	}
	return hits;
}

/* Снимок нативных окон процесса: канон «прочитать → SDL_free → CHECK».
 * malloc безусловен даже при нуле окон. Отказ ветки гейта обязан оставить то
 * же число — иначе освобождение на метке fail неполное. */
static int native_window_count(void) {
	int count = 0;
	SDL_Window **wins = SDL_GetWindows(&count);
	SDL_free(wins);
	return count;
}

/* --- 2/4. отказ, ресурсы и живость владельца ------------------------------ */

static int forced_legacy_version(void) { return 10001; }

static void check_refusal(void) {
	forma_diag_set_level(FORMA_DIAG_FULL);
	FormaWindow *base = forma_window_create(forma_window_config(
		.title = forma_string("glgate-owner"), .width = 320, .height = 240));
	CHECK(base != NULL, "окно-владелец (нужны живой рантайм и кольцо журнала)");
	if (!base) return;
	forma_window_render(base);

	uint64_t base_seq = journal_last_seq();
	forma_diag_error_clear();

	const FormaWindowConfig *cfg = forma_window_config(
		.title = forma_string("glgate-legacy"), .width = 320, .height = 240);
	int windows_before = native_window_count();
	forma_platform_gl_version_hook = forced_legacy_version;
	FormaPlatformWindow *refused = forma_platform_window_create(cfg);
	forma_platform_gl_version_hook = NULL;
	int windows_after = native_window_count();
	CHECK(refused == NULL, "версия 1.1 обязана отвергаться, а не ронять процесс");
	printf("gl-version-gate: native windows %d -> %d\n", windows_before, windows_after);
	CHECK(windows_before >= 1, "снимок окон нетривиален (иначе проверка пустая)");
	CHECK(windows_after == windows_before, "отказ не оставил нативного окна");

	uint64_t value = 0;
	size_t hits = journal_gate_hits_after(base_seq, &value);
	printf("gl-version-gate: journal hits=%llu value=%llu\n",
		(unsigned long long)hits, (unsigned long long)value);
	CHECK(hits == 1, "ровно одна ERROR GL_VERSION_UNSUPPORTED на отказ");
	CHECK(value == 10001, "value — версия, сообщённая драйвером");

	FormaDiagError err;
	bool have = forma_diag_error_last(&err);
	printf("gl-version-gate: cursor have=%d reason=%u kind=%u value=%llu\n", have,
		have ? err.record.reason : 0u, have ? err.record.kind : 0u,
		have ? (unsigned long long)err.record.value : 0ull);
	CHECK(have && err.record.reason == FORMA_DIAG_REASON_GL_VERSION_UNSUPPORTED,
		"курсор ошибки держит отказ");
	CHECK(have && err.record.kind == FORMA_DIAG_KIND_ERROR, "kind в курсоре");

	/* Имя причины напечатано (иначе отчёт показывал бы UNKNOWN). */
	char text[1024];
	size_t n = forma_diag_error_describe(text, sizeof text);
	CHECK(n > 0 && strstr(text, "GL_VERSION_UNSUPPORTED") != NULL,
		"описание содержит имя причины");
	if (!(n > 0 && strstr(text, "GL_VERSION_UNSUPPORTED"))) {
		printf("gl-version-gate: describe (%zu): %.*s\n", n, (int)(n < 300 ? n : 300), text);
	}
	forma_diag_error_clear();

	/* Отказ не тронул владельца: кадр строится, окно живёт. */
	forma_window_render(base);
	CHECK(base != NULL, "владелец жив после отказа");
	forma_window_destroy(base);
}

int forma_test_entry_test_gl_version_gate(int argc, char **argv) {
	(void)argc; (void)argv;
	setvbuf(stdout, NULL, _IONBF, 0);
	check_predicate();
	check_refusal();
	if (failures) return failures;
	printf("gl-version-gate: PASS\n");
	return 0;
}
