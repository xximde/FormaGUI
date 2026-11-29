/* Покрытие version API (A6): forma_version/forma_version_string.
 *
 * Контракт:
 *   1. Библиотека сообщает ту же версию, что зашита в заголовки потребителя
 *      (forma_version() == FORMA_VERSION) — отбраковка рассинхрона
 *      заголовки/библиотека при загрузке.
 *   2. forma_version_string() — статическая строка "MAJOR.MINOR.PATCH",
 *      согласована с числовой версией и FORMA_VERSION_STRING заголовка.
 *   3. FORMA_VERSION_MAKE кодирует (major<<16)|(minor<<8)|patch.
 *
 * Тест не создаёт окно: version API не требует runtime.
 *
 * usage: test_version
 * exit: 0 = pass, >0 = код упавшей проверки
 */
/* -std=c17 (CMAKE_C_EXTENSIONS OFF) на glibc прячет POSIX-объявления:
 * без _DEFAULT_SOURCE нет strtok_r. */
#if !defined(_WIN32)
#define _DEFAULT_SOURCE
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma.h>

static int fail(int code, const char *what, const char *detail) {
	fprintf(stderr, "test_version: %s (%s) [%d]\n", what, detail, code);
	return code;
}

static int parse_uint(const char *s, unsigned *out) {
	if (!s || !*s) return 0;
	unsigned value = 0;
	for (const char *p = s; *p; p++) {
		if (*p < '0' || *p > '9') return 0;
		value = value * 10u + (unsigned)(*p - '0');
		if (value > 9999u) return 0;
	}
	*out = value;
	return 1;
}

int main(void) {
	/* 1. Числовая версия библиотеки совпадает с версией заголовков. */
	if (forma_version() != FORMA_VERSION)
		return fail(1, "forma_version != FORMA_VERSION", "header/library mismatch");
	if (FORMA_HEADER_VERSION != FORMA_VERSION)
		return fail(2, "FORMA_HEADER_VERSION != FORMA_VERSION", "header macro drift");

	/* 3. Кодирование MAKE. */
	if (FORMA_VERSION_MAKE(1, 2, 3) != 0x00010203u ||
		FORMA_VERSION_MAKE(0, 0, 1) != 0x00000001u ||
		FORMA_VERSION_MAKE(65535, 255, 255) != 0xFFFFFFFFu)
		return fail(3, "FORMA_VERSION_MAKE encoding", "bit layout");

	/* 2. Строка: не NULL, статическая (повторные вызовы стабильны),
	 *    согласована с FORMA_VERSION_STRING и числовыми частями. */
	const char *str = forma_version_string();
	if (!str) return fail(4, "version_string NULL", "contract");
	if (strcmp(str, FORMA_VERSION_STRING) != 0)
		return fail(5, "version_string != FORMA_VERSION_STRING", "macro drift");
	if (forma_version_string() != str)
		return fail(6, "version_string не статическая", "pointer changed");
	if (forma_version_string() != forma_version_string())
		return fail(7, "version_string нестабильна", "pointer changed");

	/* Строка = "MAJOR.MINOR.PATCH", согласована с defines. */
	char major_s[16], minor_s[16], patch_s[16];
	if (snprintf(major_s, sizeof(major_s), "%u", FORMA_VERSION_MAJOR) < 0 ||
		snprintf(minor_s, sizeof(minor_s), "%u", FORMA_VERSION_MINOR) < 0 ||
		snprintf(patch_s, sizeof(patch_s), "%u", FORMA_VERSION_PATCH) < 0)
		return fail(8, "snprintf", "unexpected");
	size_t expected_len = strlen(major_s) + 1 + strlen(minor_s) + 1 + strlen(patch_s);
	if (strlen(str) != expected_len)
		return fail(9, "version_string длина", str);
	{
		char buffer[64];
		if (strlen(str) >= sizeof(buffer)) return fail(10, "buffer", "unexpected");
		strcpy(buffer, str);
		char *save = NULL;
		const char *major = strtok_r(buffer, ".", &save);
		const char *minor = strtok_r(NULL, ".", &save);
		const char *patch = strtok_r(NULL, ".", &save);
		if (!major || !minor || !patch || strtok_r(NULL, ".", &save) != NULL)
			return fail(11, "version_string формат", "not MAJOR.MINOR.PATCH");
		unsigned mjr = 0, mnr = 0, pat = 0;
		if (!parse_uint(major, &mjr) || !parse_uint(minor, &mnr) || !parse_uint(patch, &pat))
			return fail(12, "version_string нечисловые части", str);
		if (mjr != FORMA_VERSION_MAJOR || mnr != FORMA_VERSION_MINOR || pat != FORMA_VERSION_PATCH)
			return fail(13, "version_string != числовые части", str);
	}

	/* 4. Числовая версия согласована со строкой (двойная проверка кодирования). */
	{
		uint32_t v = forma_version();
		if (((v >> 16) & 0xFFFFu) != FORMA_VERSION_MAJOR ||
			((v >> 8) & 0xFFu) != FORMA_VERSION_MINOR ||
			(v & 0xFFu) != FORMA_VERSION_PATCH)
			return fail(14, "forma_version bit layout", "encoding drift");
	}

	printf("test_version: ok %s (0x%08X)\n", str, forma_version());
	return 0;
}
