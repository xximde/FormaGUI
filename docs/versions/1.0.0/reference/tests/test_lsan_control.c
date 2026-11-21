/* Контроль обнаружения ошибок памяти при активном Mesa suppression
 * (tests/sanitizers/lsan_mesa.supp через LSAN_OPTIONS в CI-джобе).
 *
 * Родитель запускает самого себя (readlink /proc/self/exe) в трёх
 * дочерних режимах; каждый ребёнок порождает известную ошибку памяти
 * и наследует LSAN_OPTIONS джобы, включая suppressions:
 *   leak-child     — приложение теряет 4321 байт (malloc без free);
 *   overflow-child — запись 1 байта за границей 16-байтового malloc;
 *   misalign-child — невыровненная загрузка int.
 * Родитель требует ненулевой exit ребёнка и ожидаемую сигнатуру в его
 * выводе. Если отчёта нет — suppression слишком широк или detection
 * сломан: тест красный. Тем самым зелёный CI означает, что узкое
 * подавление затрагивает только стеки через libGLX_mesa.so.0, а
 * LSan/ASan/UBSan продолжают работать.
 *
 * Только Linux (fork/exec и /proc/self/exe); регистрируется в
 * sanitizer-сборках наряду с test_sdl_gl_external_repro.
 */
/* -std=c17 (CMAKE_C_EXTENSIONS OFF) на glibc прячет POSIX-объявления:
 * без _DEFAULT_SOURCE нет readlink. */
#if !defined(_WIN32)
#define _DEFAULT_SOURCE
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int leak_mode(void) {
	/* Блок не должен оставаться достижимым ни из одного корня LSan (глобалы,
	 * стек живых кадров): static/global удержал бы его живым, и LSan не
	 * увидел бы утечку. Volatile-локал умирает вместе с кадром. */
	void *volatile leaked = malloc(4321);
	(void)leaked;
	return 0;
}

static int overflow_mode(void) {
	char *p = malloc(16);
	if (!p) return 11;
	p[16] = 'x'; /* ASan: heap-buffer-overflow */
	free(p);
	return 0;
}

static int misalign_mode(void) {
	char raw[16];
	int *volatile p = (int *)(void *)(raw + 1);
	volatile int sink = *p; /* UBSan: misaligned load */
	(void)sink;
	return 0;
}

static int child_exit(const char *mode) {
	if (strcmp(mode, "leak-child") == 0) return leak_mode();
	if (strcmp(mode, "overflow-child") == 0) return overflow_mode();
	if (strcmp(mode, "misalign-child") == 0) return misalign_mode();
	return 9;
}

struct control_case {
	const char *mode;
	const char *const *needles;
	const char *what;
};

static int check_output(const char *path, const char *const *needles) {
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	static char buf[65536];
	size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = '\0';
	for (size_t i = 0; needles[i]; i++)
		if (!strstr(buf, needles[i])) {
			printf("lsan-control: FAIL нет сигнатуры '%s' в выводе ребёнка:\n%s",
				needles[i], buf);
			return 0;
		}
	return 1;
}

int main(int argc, char **argv) {
	if (argc == 2) return child_exit(argv[1]);

	static const char *const leak_needles[] = {
		"LeakSanitizer: detected memory leaks",
		"test_lsan_control",
		NULL
	};
	static const char *const asan_needles[] = { "heap-buffer-overflow", NULL };
	static const char *const ubsan_needles[] = { "misaligned", NULL };
	static const struct control_case cases[] = {
		{ "leak-child", leak_needles, "утечка приложения обнаружена LSan (suppression не слишком широк)" },
		{ "overflow-child", asan_needles, "ASan жив" },
		{ "misalign-child", ubsan_needles, "UBSan жив" },
	};

	char exe[4096];
	ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
	if (n <= 0) {
		printf("lsan-control: FAIL readlink /proc/self/exe\n");
		return 1;
	}
	exe[n] = '\0';

	/* UBSan в recover-режиме печатает ошибку и продолжает: misalign-child
	 * выходил бы с 0. Флаги UBSan парсятся при инициализации процесса до
	 * main, поэтому setenv внутри ребёнка опоздал бы — родитель кладёт
	 * halt_on_error в окружение до system(): pre-init ребёнка его видит
	 * и misaligned load умирает с ненулевым кодом. Leak/overflow-детям
	 * флаг безразличен (LSan читает LSAN_OPTIONS, ASan-ошибки фатальны
	 * всегда). */
	setenv("UBSAN_OPTIONS", "halt_on_error=1", 1);

	int fails = 0;
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		char out[4128], cmd[8448];
		snprintf(out, sizeof(out), "/tmp/test_lsan_control_%s.out", cases[i].mode);
		snprintf(cmd, sizeof(cmd), "'%s' %s > '%s' 2>&1", exe, cases[i].mode, out);
		int rc = system(cmd);
		int ok = 1;
		/* Дочерний процесс обязан быть прерван санитайзером (LSan exitcode
		 * 23 / SIGABRT) — ноль означает отсутствие обнаружения. */
		if (rc == 0) {
			printf("lsan-control: FAIL %s: ребёнок вернул 0 — ошибка памяти не обнаружена\n",
				cases[i].mode);
			ok = 0;
		}
		if (ok && !check_output(out, cases[i].needles)) ok = 0;
		printf("lsan-control: %s — %s: %s\n",
			ok ? "OK" : "FAIL", cases[i].what, cases[i].mode);
		if (!ok) fails++;
		remove(out);
	}

	if (fails) {
		printf("lsan-control: FAIL (%d/%d)\n",
			fails, (int)(sizeof(cases) / sizeof(cases[0])));
		return 1;
	}
	printf("lsan-control: PASS\n");
	return 0;
}
