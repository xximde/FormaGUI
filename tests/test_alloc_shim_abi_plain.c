/*
 * TU без шима: оригинальные имена членов, системный malloc/free нетронуты.
 */
#include <stddef.h>
#include <string.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/object/forma_object_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "test_alloc_shim_abi_probe.h"

const FormaAbiLayout *forma_abi_layout_plain(void)
{
    static FormaAbiLayout l;
    size_t i = 0;
    /* Сентиел SIZE_MAX: offsetof может легально вернуть 0, ноль не годится
     * как маркер заполненности. */
    memset(&l, 0xFF, sizeof(l));
#define F(v) if (i < FORMA_ABI_PROBE_SLOTS) l.values[i++] = (size_t)(v)
    /* Allocator: позиция слота free — под шимом член переименован
     * (forma_test_free), сравнивается с одноимённым слотом shim-TU. */
    F(sizeof(struct nk_allocator));
    F(offsetof(struct nk_allocator, alloc));
    F(offsetof(struct nk_allocator, free));
    F(sizeof(struct nk_context));
    F(sizeof(struct nk_buffer));
    F(sizeof(struct nk_command_buffer));
    F(sizeof(struct nk_draw_list));
    F(sizeof(struct nk_font_atlas));
    F(sizeof(struct nk_style));
    F(sizeof(struct nk_input));
    F(sizeof(struct nk_window));
    F(sizeof(struct nk_panel));
    F(sizeof(struct nk_image));
    F(sizeof(struct nk_vec2));
    F(sizeof(struct nk_rect));
    F(sizeof(struct nk_color));
    F(sizeof(struct nk_property_state));
    F(sizeof(struct nk_edit_state));
    /* Внутренние структуры Forma: не содержат имён malloc/free, но должны
     * быть байт-в-байт одинаковы между TU — контроль отсутствия случайного
     * влияния force-include на системные заголовки (stddef/stdlib), от
     * которых зависят size_t/offsets. */
    F(sizeof(struct FormaWindow));
    F(sizeof(struct FormaWidget));
    F(sizeof(FormaTreeNode));
    F(sizeof(FormaTree));
    F(sizeof(FormaObject));
    F(offsetof(struct FormaWindow, font));
    F(offsetof(struct FormaWindow, fonts_stale));
    F(offsetof(struct FormaWindow, tree));
    F(offsetof(struct FormaWidget, bounds_x));
    F(offsetof(struct FormaWidget, subscriptions));
    F(offsetof(FormaTreeNode, widget));
#undef F
    return &l;
}
