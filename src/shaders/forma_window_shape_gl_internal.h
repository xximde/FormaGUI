#ifndef FORMA_WINDOW_SHAPE_GL_INTERNAL_H
#define FORMA_WINDOW_SHAPE_GL_INTERNAL_H

#include <stdbool.h>
#include <glad/gl.h>

/* Этап 5 (FloatWin): erase-пасс визуального скругления прозрачного окна.
 * Полноэкранная четвёрка поверх готового кадра (после nk-рендера, до swap)
 * умножает альфу кадрового буфера на антиалиасированное покрытие
 * rounded-box: угол за дугой получает alpha=0, композитор платформы не
 * показывает пиксель. RGB-канал умножается тем же фактором — премултиплайд-
 * совместимое затухание края. Контейнерные объекты (program, VAO) создаются
 * в контексте окна и живут с ним: у каждого окна собственный инстанс. */
typedef struct FormaWindowShapeGL {
    GLuint prog, vert, frag;
    GLint uniform_extent;
    GLint uniform_radius;
    GLuint vao;
    bool init_failed;
} FormaWindowShapeGL;

/* Затирание углов в текущем draw-фреймбуфере (fb_w x fb_h px, полный кадр).
 * radius_px — физический радиус скругления, клампится к половине меньшей
 * стороны. GL-состояние сохраняется/восстанавливается вокруг пасса. */
void forma_window_shape_gl_render(FormaWindowShapeGL *dev, int fb_w, int fb_h, float radius_px);

void forma_window_shape_gl_destroy(FormaWindowShapeGL *dev);

#endif
