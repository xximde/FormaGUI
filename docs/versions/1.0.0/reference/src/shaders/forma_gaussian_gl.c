#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "shaders/forma_gaussian_gl_internal.h"
#include "rendering/forma_coord_narrow_internal.h"

#define FORMA_SHADER_VERSION "#version 330 core\n"

/* G04: чистая функция решения - головной тест покрывает граничную матрицу
 * радиус/масштаб без GL-контекста. */
int forma_gaussian_physical_radius(float logical_radius, float scale) {
    if (!isfinite(logical_radius) || logical_radius <= 0.0f) return 0;
    if (!isfinite(scale) || scale <= 0.0f) return 0;
    float physical = ceilf(logical_radius * scale);
    if (physical > (float)FORMA_GAUSS_MAX_PHYSICAL_RADIUS) return 0;
    return physical < 1.0f ? 1 : (int)physical;
}

/* Вспомогательный Gaussian renderer. Координаты GPU — в физических пикселях снизу вверх. */
static GLuint forma_gl_compile(GLenum kind, const GLchar *source) {
    GLuint shader = glCreateShader(kind);
    GLint ok = GL_FALSE;
    if (!shader) return 0;
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) { glDeleteShader(shader); return 0; }
    return shader;
}

static GLuint forma_gl_link(GLuint vertex, GLuint fragment) {
    GLuint program = glCreateProgram();
    GLint ok = GL_FALSE;
    if (!program) return 0;
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) { glDeleteProgram(program); return 0; }
    return program;
}

/* Вызывается только при активном GL context; сбой эффекта не ломает обычный UI. */
static bool forma_gl_blur_init(FormaGaussianGL *dev) {
    static const GLchar *vertex = FORMA_SHADER_VERSION
        "out vec2 uv;\n"
        "void main(){ vec2 p=vec2((gl_VertexID & 1), (gl_VertexID >> 1));"
        "uv=p; gl_Position=vec4(p*2.0-1.0,0.0,1.0); }\n";
    static const GLchar *blur = FORMA_SHADER_VERSION
        "in vec2 uv; out vec4 color; uniform sampler2D source; uniform sampler1D weights;"
        "uniform vec2 extent; uniform vec2 direction; uniform int radius; uniform int premultiplied_input;"
        /* Динамическая граница цикла (GL3.3 desktop допускает): стоимость
         * строго пропорциональна радиусу, фиксированный статический потолок
         * больше не ограничивает большие ядра. G05: веса нормированы на CPU
         * (R32F-текстура, texelFetch) - без exp и деления на фрагмент. */
        "void main(){ vec2 pos=uv*extent; vec4 sum=vec4(0.0);"
        "for(int i=-radius;i<=radius;i++){"
        "float w=texelFetch(weights,abs(i),0).r;"
        "vec2 q=clamp(pos+direction*float(i),vec2(0.5),extent-vec2(0.5));"
        "vec4 value=texture(source,q/vec2(textureSize(source,0)));"
        "if(premultiplied_input==0)value.rgb*=value.a; sum+=value*w;}"
        "color=sum; }\n";
    static const GLchar *composite = FORMA_SHADER_VERSION
        "in vec2 uv; out vec4 color; uniform sampler2D source;"
        "uniform vec2 origin; uniform vec2 extent; uniform vec2 capacity;"
        "uniform vec2 shape_origin; uniform vec2 shape_extent; uniform float corner_radius; uniform vec2 scale;"
        "void main(){ vec2 p=gl_FragCoord.xy-origin;"
        "vec2 q=clamp(p,vec2(0.5),extent-vec2(0.5));"
        "vec4 sample_color=texture(source,q/capacity);"
        "float coverage=1.0;"
        "if(corner_radius>0.0){ vec2 logical_p=gl_FragCoord.xy/scale;"
        "vec2 center=shape_origin+shape_extent*0.5; vec2 half_size=shape_extent*0.5;"
        "vec2 d=abs(logical_p-center)-half_size+vec2(corner_radius);"
        "float sdf=length(max(d,vec2(0.0)))+min(max(d.x,d.y),0.0)-corner_radius;"
        "float aa=max(fwidth(sdf),0.0001); coverage=1.0-smoothstep(-aa,aa,sdf); }"
        "if(sample_color.a>0.00001)sample_color.rgb/=sample_color.a; else sample_color.rgb=vec3(0.0);"
        "sample_color.a*=coverage; color=sample_color; }\n";
    if (dev->blur_failed) return false;
    if (dev->blur_prog && dev->composite_prog) return true;
    dev->blur_vert = forma_gl_compile(GL_VERTEX_SHADER, vertex);
    dev->blur_frag = forma_gl_compile(GL_FRAGMENT_SHADER, blur);
    dev->composite_frag = forma_gl_compile(GL_FRAGMENT_SHADER, composite);
    if (!dev->blur_vert || !dev->blur_frag || !dev->composite_frag) goto fail;
    dev->blur_prog = forma_gl_link(dev->blur_vert, dev->blur_frag);
    dev->composite_prog = forma_gl_link(dev->blur_vert, dev->composite_frag);
    if (!dev->blur_prog || !dev->composite_prog) goto fail;
    glGenTextures(2, dev->blur_textures);
    glGenFramebuffers(1, &dev->blur_fbo);
    glGenVertexArrays(1, &dev->blur_vao);
    if (!dev->blur_textures[0] || !dev->blur_textures[1] || !dev->blur_fbo || !dev->blur_vao) goto fail;
    dev->blur_source = glGetUniformLocation(dev->blur_prog, "source");
    dev->blur_extent = glGetUniformLocation(dev->blur_prog, "extent");
    dev->blur_direction = glGetUniformLocation(dev->blur_prog, "direction");
    dev->blur_radius = glGetUniformLocation(dev->blur_prog, "radius");
    dev->blur_premultiplied_input = glGetUniformLocation(dev->blur_prog, "premultiplied_input");
    dev->blur_weights = glGetUniformLocation(dev->blur_prog, "weights");
    dev->composite_source = glGetUniformLocation(dev->composite_prog, "source");
    dev->composite_origin = glGetUniformLocation(dev->composite_prog, "origin");
    dev->composite_extent = glGetUniformLocation(dev->composite_prog, "extent");
    dev->composite_capacity = glGetUniformLocation(dev->composite_prog, "capacity");
    dev->composite_shape_origin = glGetUniformLocation(dev->composite_prog, "shape_origin");
    dev->composite_shape_extent = glGetUniformLocation(dev->composite_prog, "shape_extent");
    dev->composite_corner_radius = glGetUniformLocation(dev->composite_prog, "corner_radius");
    dev->composite_scale = glGetUniformLocation(dev->composite_prog, "scale");
    return true;
fail:
    dev->blur_failed = true;
    return false;
}

/* Только увеличение capacity. При сбое сохраняем старые валидные ресурсы. */
static bool forma_gl_blur_capacity(FormaGaussianGL *dev, int width, int height) {
    if (width <= dev->blur_capacity_w && height <= dev->blur_capacity_h) return true;
    GLint maximum = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximum);
    if (width > maximum || height > maximum) return false;
    int w = dev->blur_capacity_w > width ? dev->blur_capacity_w : width;
    int h = dev->blur_capacity_h > height ? dev->blur_capacity_h : height;
    GLuint textures[2] = {0,0};
    glGenTextures(2, textures);
    if (!textures[0] || !textures[1]) goto fail;
    for (int i=0;i<2;i++) {
        glBindTexture(GL_TEXTURE_2D, textures[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        while (glGetError()!=GL_NO_ERROR) {}
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
        if (glGetError()!=GL_NO_ERROR) goto fail;
    }
    if (dev->blur_textures[0] || dev->blur_textures[1]) glDeleteTextures(2,dev->blur_textures);
    memcpy(dev->blur_textures,textures,sizeof(textures));
    dev->blur_capacity_w=w;
    dev->blur_capacity_h=h;
    return true;
fail:
    glDeleteTextures(2,textures);
    return false;
}

/* OPT-04: нормированные веса ядра (G05) кэшируются в ограниченном наборе
 * R32F-текстур, по одной на радиус, вытеснение LRU. Ранее слот был один:
 * при двух разных радиусах в кадре (несколько backdrop-виджетов или
 * rx!=ry при неравномерном масштабе) каждый проход трэшил слот и веса
 * пересчитывались на CPU и заливались в GPU заново. Формула сигмы прежняя:
 * fmax(0.5, radius/3), чтобы вид не изменился. */
static bool forma_gl_blur_weights(FormaGaussianGL *dev, int radius) {
    for (int i = 0; i < FORMA_GAUSS_WEIGHT_SLOTS; i++) {
        if (dev->weight_slots[i].texture && dev->weight_slots[i].radius == radius) {
            dev->weight_slots[i].stamp = ++dev->weight_stamp;
            return true;
        }
    }
    FormaGaussianWeightSlot *slot = NULL;
    for (int i = 0; i < FORMA_GAUSS_WEIGHT_SLOTS && !slot; i++)
        if (!dev->weight_slots[i].texture) slot = &dev->weight_slots[i];
    if (!slot) {
        slot = &dev->weight_slots[0];
        for (int i = 1; i < FORMA_GAUSS_WEIGHT_SLOTS; i++)
            if (dev->weight_slots[i].stamp < slot->stamp) slot = &dev->weight_slots[i];
    }
    float *weights = malloc((size_t)(radius + 1) * sizeof(float));
    if (!weights) return false;
    float sigma = fmaxf(0.5f, (float)radius / 3.0f);
    double ss = (double)sigma * (double)sigma;
    for (int i = 0; i <= radius; i++)
        weights[i] = (float)exp(-0.5 * (double)i * (double)i / ss);
    double total = weights[0];
    for (int i = 1; i <= radius; i++) total += 2.0 * weights[i];
    for (int i = 0; i <= radius; i++) weights[i] = (float)(weights[i] / total);
    GLuint texture = slot->texture;
    if (!texture) {
        glGenTextures(1, &texture);
        if (!texture) { free(weights); return false; }
        glBindTexture(GL_TEXTURE_1D, texture);
        glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_1D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    } else {
        glBindTexture(GL_TEXTURE_1D, texture);
    }
    while (glGetError()!=GL_NO_ERROR) {}
    glTexImage1D(GL_TEXTURE_1D, 0, GL_R32F, radius + 1, 0, GL_RED, GL_FLOAT, weights);
    bool ok = glGetError()==GL_NO_ERROR;
    free(weights);
    if (!ok) {
        /* Свежая текстура с несостоявшейся заливкой не нужна; при вытеснении
         * валидный прежний слот не тронут (radius/stamp обновляются только
         * после успешной заливки). */
        if (!slot->texture) glDeleteTextures(1, &texture);
        return false;
    }
    slot->texture = texture;
    slot->radius = radius;
    slot->stamp = ++dev->weight_stamp;
    return ok;
}

/* Returns with original Nuklear drawing state restored, including framebuffer and scissor. */
void forma_gaussian_gl_render(FormaGaussianGL *dev,
    const FormaGaussianBounds *marker, FormaGaussianRect clip,
    FormaGaussianScale scale, int framebuffer_w, int framebuffer_h) {
    if (!marker || !isfinite(marker->blur_radius) || marker->blur_radius <= 0.0f) return;
    /* H02: конверсии через forma_coord_narrow - валидная геометрия даёт
     * координаты за диапазоном int до отсечения framebuffer. */
    int bx0=forma_coord_narrow(floorf(marker->bounds.x*scale.x));
    int by0=forma_coord_narrow(floorf(marker->bounds.y*scale.y));
    int bx1=forma_coord_narrow(ceilf((marker->bounds.x+marker->bounds.w)*scale.x));
    int by1=forma_coord_narrow(ceilf((marker->bounds.y+marker->bounds.h)*scale.y));
    int cx0=forma_coord_narrow(floorf(clip.x*scale.x)), cy0=forma_coord_narrow(floorf(clip.y*scale.y));
    int cx1=forma_coord_narrow(ceilf((clip.x+clip.w)*scale.x)), cy1=forma_coord_narrow(ceilf((clip.y+clip.h)*scale.y));
    int left=bx0>cx0?bx0:cx0, top=by0>cy0?by0:cy0;
    int right=bx1<cx1?bx1:cx1, bottom=by1<cy1?by1:cy1;
    if(left<0)left=0;
    if(top<0)top=0;
    if(right>framebuffer_w)right=framebuffer_w;
    if(bottom>framebuffer_h)bottom=framebuffer_h;
    if(right<=left || bottom<=top) return;
    int rx=forma_gaussian_physical_radius(marker->blur_radius, scale.x);
    int ry=forma_gaussian_physical_radius(marker->blur_radius, scale.y);
    /* Вне поддерживаемого диапазона (физическое ядро > 512) эффект
     * пропускается целиком; внутри - рендерится с полным ядром. */
    if(!rx || !ry) return;
    int x0=bx0-rx, y0=by0-ry, x1=bx1+rx, y1=by1+ry;
    if(x0<0)x0=0;
    if(y0<0)y0=0;
    if(x1>framebuffer_w)x1=framebuffer_w;
    if(y1>framebuffer_h)y1=framebuffer_h;
    int w=x1-x0,h=y1-y0;
    if(w<=0 || h<=0) return;
    GLint old_read=0,old_draw=0,old_program=0,old_vao=0,old_viewport[4],old_scissor[4],old_texture=0;
    GLint old_active=GL_TEXTURE0;
    GLint old_blend_src_rgb=0,old_blend_dst_rgb=0,old_blend_src_alpha=0,old_blend_dst_alpha=0;
    GLint old_blend_eq_rgb=0,old_blend_eq_alpha=0;
    GLboolean blend=glIsEnabled(GL_BLEND), scissor=glIsEnabled(GL_SCISSOR_TEST);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&old_read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&old_draw);
    glGetIntegerv(GL_CURRENT_PROGRAM,&old_program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&old_vao);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&old_texture);
    glGetIntegerv(GL_ACTIVE_TEXTURE,&old_active);
    glGetIntegerv(GL_VIEWPORT,old_viewport);
    glGetIntegerv(GL_SCISSOR_BOX,old_scissor);
    glGetIntegerv(GL_BLEND_SRC_RGB,&old_blend_src_rgb);
    glGetIntegerv(GL_BLEND_DST_RGB,&old_blend_dst_rgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA,&old_blend_src_alpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA,&old_blend_dst_alpha);
    glGetIntegerv(GL_BLEND_EQUATION_RGB,&old_blend_eq_rgb);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&old_blend_eq_alpha);
    if(!forma_gl_blur_init(dev)) goto restore;
    if(!forma_gl_blur_capacity(dev,w,h)) goto restore;
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glBindVertexArray(dev->blur_vao);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)old_draw);
    glBindTexture(GL_TEXTURE_2D,dev->blur_textures[0]);
    glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,x0,framebuffer_h-y1,w,h);
    glBindFramebuffer(GL_FRAMEBUFFER,dev->blur_fbo);
    glViewport(0,0,w,h);
    glUseProgram(dev->blur_prog);
    glUniform1i(dev->blur_source,0);
    glUniform1i(dev->blur_weights,1);
    glUniform2f(dev->blur_extent,(float)w,(float)h);
    /* Горизонталь: A -> B. Вертикаль: B -> A. Ядро на unit 1, источник на unit 0. */
    for(int pass=0;pass<2;pass++) {
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,dev->blur_textures[1-pass],0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) goto restore;
        int radius=pass==0?rx:ry;
        glUniform2f(dev->blur_direction,pass==0?1.0f:0.0f,pass==1?1.0f:0.0f);
        glUniform1i(dev->blur_radius,radius);
        glActiveTexture(GL_TEXTURE1);
        if(!forma_gl_blur_weights(dev,radius)) goto restore;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,dev->blur_textures[pass]);
        glUniform1i(dev->blur_premultiplied_input,pass==0?0:1);
        glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)old_draw);
    glViewport(0,0,framebuffer_w,framebuffer_h);
    glScissor(left,framebuffer_h-bottom,right-left,bottom-top);
    glEnable(GL_SCISSOR_TEST);
    glUseProgram(dev->composite_prog);
    glUniform1i(dev->composite_source,0);
    glUniform2f(dev->composite_origin,(float)x0,(float)(framebuffer_h-y1));
    glUniform2f(dev->composite_extent,(float)w,(float)h);
    glUniform2f(dev->composite_capacity,(float)dev->blur_capacity_w,(float)dev->blur_capacity_h);
    glUniform2f(dev->composite_shape_origin,marker->bounds.x, (float)framebuffer_h/scale.y-(marker->bounds.y+marker->bounds.h));
    glUniform2f(dev->composite_shape_extent,marker->bounds.w,marker->bounds.h);
    glUniform1f(dev->composite_corner_radius,marker->corner_radius);
    glUniform2f(dev->composite_scale,scale.x,scale.y);
    glBindTexture(GL_TEXTURE_2D,dev->blur_textures[0]);
    glEnable(GL_BLEND);
    glBlendEquationSeparate(GL_FUNC_ADD,GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLE_STRIP,0,4);
restore:
    glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)old_read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)old_draw);
    glUseProgram((GLuint)old_program);
    glBindVertexArray((GLuint)old_vao);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_1D,0);
    glActiveTexture((GLenum)old_active);
    glBindTexture(GL_TEXTURE_2D,(GLuint)old_texture);
    glBlendEquationSeparate((GLenum)old_blend_eq_rgb,(GLenum)old_blend_eq_alpha);
    glBlendFuncSeparate((GLenum)old_blend_src_rgb,(GLenum)old_blend_dst_rgb,(GLenum)old_blend_src_alpha,(GLenum)old_blend_dst_alpha);
    glViewport(old_viewport[0],old_viewport[1],old_viewport[2],old_viewport[3]);
    glScissor(old_scissor[0],old_scissor[1],old_scissor[2],old_scissor[3]);
    if(blend)glEnable(GL_BLEND);else glDisable(GL_BLEND);
    if(scissor)glEnable(GL_SCISSOR_TEST);else glDisable(GL_SCISSOR_TEST);
}

void forma_gaussian_gl_destroy(FormaGaussianGL *dev) {
    if (!dev) return;
    if (dev->blur_prog && dev->blur_vert) glDetachShader(dev->blur_prog, dev->blur_vert);
    if (dev->blur_prog && dev->blur_frag) glDetachShader(dev->blur_prog, dev->blur_frag);
    if (dev->composite_prog && dev->blur_vert) glDetachShader(dev->composite_prog, dev->blur_vert);
    if (dev->composite_prog && dev->composite_frag) glDetachShader(dev->composite_prog, dev->composite_frag);
    if (dev->blur_vert) glDeleteShader(dev->blur_vert);
    if (dev->blur_frag) glDeleteShader(dev->blur_frag);
    if (dev->composite_frag) glDeleteShader(dev->composite_frag);
    if (dev->blur_prog) glDeleteProgram(dev->blur_prog);
    if (dev->composite_prog) glDeleteProgram(dev->composite_prog);
    if (dev->blur_textures[0] || dev->blur_textures[1]) glDeleteTextures(2, dev->blur_textures);
    for (int i = 0; i < FORMA_GAUSS_WEIGHT_SLOTS; i++)
        if (dev->weight_slots[i].texture) glDeleteTextures(1, &dev->weight_slots[i].texture);
    if (dev->blur_fbo) glDeleteFramebuffers(1, &dev->blur_fbo);
    if (dev->blur_vao) glDeleteVertexArrays(1, &dev->blur_vao);
    memset(dev, 0, sizeof(*dev));
}
