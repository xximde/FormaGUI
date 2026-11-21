#ifndef FORMA_VERSION_H
#define FORMA_VERSION_H

#include <stdint.h>

#include "forma_api.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Версия FormaGUI. Меняется синхронно с project() в CMakeLists.txt.
 *
 * ПОЛИТИКА ABI (1.0.0):
 *  - Совместимость исходного кода: публичные заголовки самодостаточны
 *    (C17/C++20), публичный API в рамках мажорной версии сохраняется;
 *    конфиг-структуры наполняются фабриками (forma_*_config) или
 *    designated-инициализаторами, поэтому добавление полей в середину
 *    структур не ломает исходный код.
 *  - Двоичная совместимость НЕ декларируется: 1.0.0 — первый релиз,
 *    бинарный ABI между версиями не проверялся на практике. Потребитель
 *    обязан собираться с заголовками той же минорной версии, с которой
 *    собрана библиотека. Имена файлов эту дисциплину не поддерживают:
 *    SOVERSION различает только мажорные версии, а FormaGUI.dll
 *    на Windows безверсионна — подмена библиотеки без пересборки
 *    потребителя не поддерживается. Проверка forma_version() при
 *    загрузке позволяет отбраковать рассинхрон.
 *  - Формат конфиг-структур стабилизируется по мере практики: до
 *    объявления бинарной стабильности порядок полей может меняться.
 */

#define FORMA_VERSION_MAJOR 1
#define FORMA_VERSION_MINOR 0
#define FORMA_VERSION_PATCH 1

#define FORMA_VERSION_STRING "1.0.1"

/* (major << 16) | (minor << 8) | patch */
#define FORMA_VERSION_MAKE(major, minor, patch) \
	(((uint32_t)(major) << 16) | ((uint32_t)(minor) << 8) | (uint32_t)(patch))
#define FORMA_VERSION FORMA_VERSION_MAKE(FORMA_VERSION_MAJOR, FORMA_VERSION_MINOR, FORMA_VERSION_PATCH)

/* Версия заголовков, с которыми собран потребитель. */
#define FORMA_HEADER_VERSION FORMA_VERSION

/* Версия загруженной библиотеки. */
FORMA_API uint32_t forma_version(void);

/* Строка версии библиотеки ("1.0.0"); статическая, освобождать не нужно. */
FORMA_API const char *forma_version_string(void);

#ifdef __cplusplus
}
#endif

#endif
