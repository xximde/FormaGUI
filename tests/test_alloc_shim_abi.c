/*
 * Аудит ABI force-include шима аллокатора (task #26): сравнение
 * позиционных layout-решёток двух TU — скомпилированного с
 * FORMA_TEST_ALLOC_SHIM (та же механика force-include, что у
 * forma_test_instrumented_oom) и без него. Любое расхождение
 * sizeof/offsetof означает, что макросы malloc/calloc/realloc/free
 * создают различия layout между TU библиотеки — это фейл аудита.
 */
#include <stdio.h>
#include "test_alloc_shim_abi_probe.h"

int main(void)
{
    const FormaAbiLayout *shim = forma_abi_layout_shim();
    const FormaAbiLayout *plain = forma_abi_layout_plain();
    int mismatches = 0;
    int filled = 0;

    for (int i = 0; i < FORMA_ABI_PROBE_SLOTS; i++) {
        if (plain->values[i] == (size_t)-1) {
            filled = i;
            break;
        }
        if (shim->values[i] != plain->values[i]) {
            printf("MISMATCH slot %d: shim=%zu plain=%zu\n", i,
                   shim->values[i], plain->values[i]);
            mismatches++;
        }
    }

    printf("layout slots compared: %d, mismatches: %d\n", filled, mismatches);
    printf("nk_allocator: shim sizeof=%zu free-slot@%zu | plain sizeof=%zu free@%zu\n",
           shim->values[0], shim->values[2], plain->values[0], plain->values[2]);
    printf("nk_context sizeof=%zu, nk_buffer=%zu, nk_font_atlas=%zu\n",
           plain->values[3], plain->values[4], plain->values[7]);
    printf("FormaWindow=%zu, FormaWidget=%zu, FormaTreeNode=%zu\n",
           plain->values[18], plain->values[19], plain->values[20]);

    if (filled == 0) {
        printf("FAIL: probe arrays empty\n");
        return 1;
    }
    if (mismatches == 0) {
        printf("PASS: layout identical between shim TU and plain TU\n");
        return 0;
    }
    printf("FAIL: layout differs\n");
    return 1;
}
