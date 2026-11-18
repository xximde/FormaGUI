#ifndef FORMA_GAUSSIAN_GL_INTERNAL_H
#define FORMA_GAUSSIAN_GL_INTERNAL_H

#include <stdbool.h>
#include <glad/gl.h>

typedef struct { float x, y, w, h; } FormaGaussianRect;
typedef struct { float x, y; } FormaGaussianScale;
typedef struct { FormaGaussianRect bounds; float blur_radius; float corner_radius; } FormaGaussianBounds;

/* OPT-04: ограниченный набор текстур весов ядра (по одной на радиус).
 * Достаточно для реалистичных сцен: несколько backdrop-виджетов с разными
 * радиусами и/или rx!=ry при неравномерном масштабе. Вытеснение LRU. */
#define FORMA_GAUSS_WEIGHT_SLOTS 8

typedef struct { int radius; GLuint texture; unsigned stamp; } FormaGaussianWeightSlot;

typedef struct FormaGaussianGL {
    GLuint blur_prog, blur_vert, blur_frag, composite_prog, composite_frag;
    GLuint blur_textures[2], blur_fbo, blur_vao;
    GLint blur_source, blur_extent, blur_direction, blur_radius, blur_premultiplied_input;
    GLint blur_weights;
    GLint composite_source, composite_origin, composite_extent, composite_capacity;
    GLint composite_shape_origin, composite_shape_extent, composite_corner_radius, composite_scale;
    int blur_capacity_w, blur_capacity_h;
    FormaGaussianWeightSlot weight_slots[FORMA_GAUSS_WEIGHT_SLOTS];
    unsigned weight_stamp;
    bool blur_failed;
} FormaGaussianGL;

/* Потолок физического ядра размытия в пикселях. 512 = логический максимум
 * (FORMA_GAUSS_BACKDROP_MAX_RADIUS, 64) на масштабе дисплея до 8x, поэтому
 * весь валидный логический диапазон поддержан на любом реалистичном DPI.
 * Явная политика за границей: эффект пропускается целиком - обрезать радиус
 * нельзя, это меняет вид без ведома пользователя. */
#define FORMA_GAUSS_MAX_PHYSICAL_RADIUS 512

/* Физический радиус ядра (ceil, минимум 1) либо 0 вне поддерживаемого
 * диапазона или при невалидном входе. */
int forma_gaussian_physical_radius(float logical_radius, float scale);

void forma_gaussian_gl_destroy(FormaGaussianGL *dev);
void forma_gaussian_gl_render(FormaGaussianGL *dev, const FormaGaussianBounds *marker, FormaGaussianRect clip, FormaGaussianScale scale, int framebuffer_w, int framebuffer_h);

#endif
