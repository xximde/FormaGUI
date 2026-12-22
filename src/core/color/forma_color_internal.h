#ifndef FORMA_COLOR_INTERNAL_H
#define FORMA_COLOR_INTERNAL_H

#include <stdint.h>

#include <forma/forma_color.h>

FORMA_EXTERN_C_BEGIN

/*
 * Внутренняя граница вывода (не публичный API): encode канона в
 * sRGB-кодированные uint8 (кламп [0, 1], round). Единственная реализация
 * transfer-функции u8-границы (RD-06); потребляется тестами цветового
 * контракта (tests/test_color_contract.c). Рендер-мост
 * forma_nuklear_color (platform/nuklear.c) работает по float-канону и
 * эту функцию не использует.
 * unset-цвет кодируется как прозрачный чёрный.
 */
void forma_color_encode_srgb8(FormaColor color, uint8_t out[4]);

FORMA_EXTERN_C_END

#endif /* FORMA_COLOR_INTERNAL_H */
