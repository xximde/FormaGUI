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
    /* R03 RD-09: copy_texture — цель glCopyTexSubImage2D (домен источника
     * задаёт источник: sRGB-кадровый буфер → SRGB8_ALPHA8, HW-декод на
     * сэмплинге; линейный 16F-фоллбек FBO → RGBA16F). blur_textures —
     * рабочая пара RGBA16F (linear premul, свёртка без квантования),
     * постоянные attach'и fbo_a/fbo_b. */
    GLuint copy_texture;
    GLuint blur_textures[2], blur_vao;
    /* B2: пара FBO, постоянный attach к blur_textures[0]/[1]; пер-проходный
     * glFramebufferTexture2D + glCheckFramebufferStatus заменены биндом.
     * Полнота проверяется один раз при изменении ёмкости. */
    GLuint fbo_a, fbo_b;
    GLint blur_source, blur_extent, blur_direction, blur_radius;
    GLint blur_weights;
    GLint composite_source, composite_origin, composite_extent, composite_capacity;
    GLint composite_shape_origin, composite_shape_extent, composite_corner_radius, composite_scale;
    int blur_capacity_w, blur_capacity_h;
    FormaGaussianWeightSlot weight_slots[FORMA_GAUSS_WEIGHT_SLOTS];
    unsigned weight_stamp;
    /* B2: сохранённое состояние для серии подряд идущих эффектов —
     * save/restore выполняются один раз на серию, не на каждый эффект. */
    GLint run_old_read, run_old_draw, run_old_program, run_old_vao;
    GLint run_old_viewport[4], run_old_scissor[4];
    GLint run_old_texture, run_old_active;
    /* GFX-08: binding unit 1 (weights) тоже чужое состояние — сохраняется и
     * восстанавливается вместе с остальным, а не сбрасывается в 0. */
    GLint run_old_tex1d;
    GLint run_old_blend_src_rgb, run_old_blend_dst_rgb, run_old_blend_src_alpha, run_old_blend_dst_alpha;
    GLint run_old_blend_eq_rgb, run_old_blend_eq_alpha;
    GLboolean run_blend, run_scissor;
    bool run_saved;
    /* Последняя залитая весовая текстура на unit 1: бинд пропускается,
     * если радиус тот же (сбрасывается в run_begin). */
    GLuint bound_weights;
    /* GFX-06: blur_failed — только детерминированный отказ (шейдер/программа
     * отвергнута драйвером либо объекты не создаются вовсе — контекст
     * невалиден). Ресурсные транзитные сбои (gen=0, OOM загрузки) latch не
     * ставят: они уходят в счётчик ретраев с экспоненциальным backoff по
     * кадрам и journal-записью EFFECT_BLUR_RETRY на streak. Re-arm — при
     * сбросе девайса (destroy → новый calloc-инстанс либо reset ниже). */
    bool blur_failed;
    unsigned blur_retry_count;      /* подряд транзитных отказов init/capacity/weights */
    unsigned blur_backoff_frames;   /* кадров до следующей попытки */
    bool blur_retry_reported;       /* latch journal-записи до успеха/сброса */
    /* IA-24 (этап 1): streak кадров, когда квантованная потребность обеих
     * сторон строго меньше ёмкости; по достижении порога — сжатие.
     * §0.4: мост засчитывает streak выдержанным при событийной паузе
     * (frame_end с idle_gap) — освобождение не ждёт ещё 30 кадров. */
    unsigned blur_small_frames;
} FormaGaussianGL;

/* Потолок физического ядра размытия в пикселях. 512 = логический максимум
 * (FORMA_GAUSS_BACKDROP_MAX_RADIUS, 64) на масштабе дисплея до 8x, поэтому
 * весь валидный логический диапазон поддержан на любом реалистичном DPI.
 * Явная политика за границей: эффект пропускается целиком - обрезать радиус
 * нельзя, это меняет вид без ведома пользователя. */
#define FORMA_GAUSS_MAX_PHYSICAL_RADIUS 512

/* Порог дебаунса усадки blur-ёмкости (кадров подряд). Мост выставляет
 * streak выдержанным при событийной паузе (§0.4), поэтому константа
 * объявлена здесь — её читает forma_nuklear_effect_bridge.c. */
#define FORMA_GAUSS_SHRINK_FRAMES 30

/* Физический радиус ядра (ceil, минимум 1) либо 0 вне поддерживаемого
 * диапазона или при невалидном входе. */
int forma_gaussian_physical_radius(float logical_radius, float scale);

void forma_gaussian_gl_destroy(FormaGaussianGL *dev);
/* Полная одиночная версия: save + render + restore. Совместима с прежним
 * поведением (bench_gaussian вызывает её напрямую).
 * GFX-05: true — composite-проход реально выполнен (эффект нарисован);
 * false — эффект пропущен (геометрия, backoff, отказ ресурса).
 * source_srgb (RD-09): домен содержимого текущего кадрового буфера —
 * sRGB-кодированные байты (основной pipeline §5.1) либо linear premul float
 * (фоллбек §5.6). Определяет формат copy_texture. */
bool forma_gaussian_gl_render(FormaGaussianGL *dev, const FormaGaussianBounds *marker, FormaGaussianRect clip, FormaGaussianScale scale, int framebuffer_w, int framebuffer_h, bool source_srgb);
/* B2: серия эффектов — состояние сохраняется/восстанавливается один раз:
 * render_in_run лениво открывает серию (run_begin) при первом эффекте,
 * прошедшем геометрию, и не делает save/restore на последующих; run_end
 * вызывается перед первой обычной draw-командой и в конце кадра.
 * RD-14 (этап 1): framebuffer_w/h — размер текущей цели растеризации
 * (регион изолированного прохода либо кадр), frame_x/frame_y — её левый
 * верхний угол в физических px окна (top-origin); маркер и клип приходят
 * в оконных логических координатах и переводятся в локальные здесь. */
void forma_gaussian_gl_run_begin(FormaGaussianGL *dev);
void forma_gaussian_gl_run_end(FormaGaussianGL *dev);
bool forma_gaussian_gl_render_in_run(FormaGaussianGL *dev, const FormaGaussianBounds *marker, FormaGaussianRect clip, FormaGaussianScale scale, int framebuffer_w, int framebuffer_h, int frame_x, int frame_y, bool source_srgb);

#endif
