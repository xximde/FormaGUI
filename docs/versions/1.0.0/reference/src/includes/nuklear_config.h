#ifndef FORMA_NUKLEAR_CONFIG_H
#define FORMA_NUKLEAR_CONFIG_H

#ifndef NK_SCROLLBAR_HIDING_TIMEOUT
#define NK_SCROLLBAR_HIDING_TIMEOUT 0.75f
#endif

#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_VARARGS
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT
#define NK_INCLUDE_COMMAND_USERDATA
/* G02: 32-битные индексы вершин. 16-битный потолок (65535) молча отбрасывал
 * примитивы плотных сцен - nk_convert возвращал SUCCESS, потому что статус
 * конвертации проверяет только учёт буферов (needed/allocated), а доменный
 * отказ вершины (sizeof==2) возвращается до nk_buffer_alloc и учёт не
 * поднимает. При 32-битных индексах этот путь компилируется прочь: любой
 * отказ аллокации поднимает needed до allocated, и статус конвертации
 * становится полным. Бэкенд сам выбирает GL-тип индексов по
 * sizeof(nk_draw_index). */
#define NK_UINT_DRAW_INDEX

#endif
