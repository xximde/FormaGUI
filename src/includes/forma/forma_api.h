#ifndef FORMA_API_H
#define FORMA_API_H

#ifdef FORMA_STATIC
	/* Статическое использование библиотеки ( FormaGUIStatic / consumers ):
	 * ни dllexport, ни dllimport — публичный API остаётся обычными
	 * внешними ссылками, зависимости от DLL/SO нет. */
	#define FORMA_API
#elif defined(_WIN32)
	#ifdef FORMA_BUILD
		#define FORMA_API __declspec(dllexport)
	#else
		#define FORMA_API __declspec(dllimport)
	#endif
#else
	/* Явный экспорт публичного ABI: библиотека собирается с hidden-видимостью
	 * по умолчанию, внутренние символы (Nuklear, GLAD, stb) наружу не выходят. */
	#define FORMA_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
	#define FORMA_EXTERN_C_BEGIN extern "C" {
	#define FORMA_EXTERN_C_END }
#else
	#define FORMA_EXTERN_C_BEGIN
	#define FORMA_EXTERN_C_END
#endif

#define FORMA_COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

#endif
