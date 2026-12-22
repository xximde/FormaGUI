/* D7 (перепроектирование fork-класса, 2026-12-17): единственный TU
 * имплементации форка для тестов с совместимой конфигурацией. Тесты,
 * использующие NK_INTERN-функции форка (static-видимость), держат
 * имплементацию в своём TU — их список и обоснование в tests/CMakeLists.txt. */
#include "nuklear_config.h"
#define NK_IMPLEMENTATION
#include "nuklear.h"
