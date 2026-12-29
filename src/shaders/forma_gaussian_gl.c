#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "shaders/forma_gaussian_gl_internal.h"
#include "rendering/forma_coord_narrow_internal.h"
#include "core/diag/forma_diag_internal.h"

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
        "uniform vec2 extent; uniform vec2 direction; uniform int radius;"
        /* Динамическая граница цикла (GL3.3 desktop допускает): стоимость
         * строго пропорциональна радиусу, фиксированный статический потолок
         * больше не ограничивает большие ядра. G05: веса нормированы на CPU
         * (R32F-текстура, texelFetch) - без exp и деления на фрагмент.
         * RD-09: вход ВСЕГДА linear premul - копия кадра приходит из
         * SRGB8_ALPHA8 (HW-декод на сэмплинге) либо из 16F-фоллбек FBO
         * (уже линейный); свёртка линейного оператора на premul-образе
         * корректна, прежняя ветка premultiplied_input удалена вместе с
         * двойным premul прозрачных регионов. */
        "void main(){ vec2 pos=uv*extent; vec4 sum=vec4(0.0);"
        "for(int i=-radius;i<=radius;i++){"
        "float w=texelFetch(weights,abs(i),0).r;"
        "vec2 q=clamp(pos+direction*float(i),vec2(0.5),extent-vec2(0.5));"
        "vec4 value=texture(source,q/vec2(textureSize(source,0)));"
        "sum+=value*w;}"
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
        /* RD-09: un-premultiply удалён - выход linear premul, домноженный на
         * SDF-coverage (премул-цвет масштабируется всеми компонентами
         * равномерно). Запись в sRGB-кадровый буфер кодируется HW; blend
         * серии - GL_ONE, GL_ONE_MINUS_SRC_ALPHA (§5.5). */
        "color=sample_color*coverage; }\n";
    if (dev->blur_failed) return false;
    if (dev->blur_prog && dev->composite_prog) return true;
    /* GFX-06: отказ классифицируется — отвержение шейдера/программы
     * детерминированно для контекста (latch), отказ создания объектов
     * (gen == 0 без компилируемых объектов) либо OOM-выделение — транзитный:
     * состояние обнуляется, ретрай идёт через backoff в render_in_run. */
    bool definitive = false;
    dev->blur_vert = forma_gl_compile(GL_VERTEX_SHADER, vertex);
    dev->blur_frag = forma_gl_compile(GL_FRAGMENT_SHADER, blur);
    dev->composite_frag = forma_gl_compile(GL_FRAGMENT_SHADER, composite);
    if (!dev->blur_vert || !dev->blur_frag || !dev->composite_frag) { definitive = true; goto fail; }
    dev->blur_prog = forma_gl_link(dev->blur_vert, dev->blur_frag);
    dev->composite_prog = forma_gl_link(dev->blur_vert, dev->composite_frag);
    if (!dev->blur_prog || !dev->composite_prog) { definitive = true; goto fail; }
    glGenTextures(2, dev->blur_textures);
    glGenVertexArrays(1, &dev->blur_vao);
    if (!dev->blur_textures[0] || !dev->blur_textures[1] || !dev->blur_vao) goto fail;
    dev->blur_source = glGetUniformLocation(dev->blur_prog, "source");
    dev->blur_extent = glGetUniformLocation(dev->blur_prog, "extent");
    dev->blur_direction = glGetUniformLocation(dev->blur_prog, "direction");
    dev->blur_radius = glGetUniformLocation(dev->blur_prog, "radius");
    dev->blur_weights = glGetUniformLocation(dev->blur_prog, "weights");
    dev->composite_source = glGetUniformLocation(dev->composite_prog, "source");
    dev->composite_origin = glGetUniformLocation(dev->composite_prog, "origin");
    dev->composite_extent = glGetUniformLocation(dev->composite_prog, "extent");
    dev->composite_capacity = glGetUniformLocation(dev->composite_prog, "capacity");
    dev->composite_shape_origin = glGetUniformLocation(dev->composite_prog, "shape_origin");
    dev->composite_shape_extent = glGetUniformLocation(dev->composite_prog, "shape_extent");
    dev->composite_corner_radius = glGetUniformLocation(dev->composite_prog, "corner_radius");
    dev->composite_scale = glGetUniformLocation(dev->composite_prog, "scale");
    /* B2: сэмплер-юниформы постоянны для программы — выставляются один раз
     * при инициализации, не на каждый эффект. */
    glUseProgram(dev->blur_prog);
    glUniform1i(dev->blur_source, 0);
    glUniform1i(dev->blur_weights, 1);
    glUseProgram(dev->composite_prog);
    glUniform1i(dev->composite_source, 0);
    glUseProgram(0);
    return true;
fail:
    /* GFX-06: неполное состояние убирается полностью — повторная попытка
     * начинает с чистых имён и не утеляет частично созданные объекты. */
    if (dev->blur_vert) { glDeleteShader(dev->blur_vert); dev->blur_vert = 0; }
    if (dev->blur_frag) { glDeleteShader(dev->blur_frag); dev->blur_frag = 0; }
    if (dev->composite_frag) { glDeleteShader(dev->composite_frag); dev->composite_frag = 0; }
    if (dev->blur_prog) { glDeleteProgram(dev->blur_prog); dev->blur_prog = 0; }
    if (dev->composite_prog) { glDeleteProgram(dev->composite_prog); dev->composite_prog = 0; }
    if (dev->blur_textures[0] || dev->blur_textures[1]) {
        glDeleteTextures(2, dev->blur_textures);
        dev->blur_textures[0] = dev->blur_textures[1] = 0;
    }
    if (dev->blur_vao) { glDeleteVertexArrays(1, &dev->blur_vao); dev->blur_vao = 0; }
    /* Latch — только детерминированный отказ (компиляция/линковка отвергнута
     * либо объекты не создаются: контекст невалиден). Транзитный отказ
     * возвращается false без latch: учёт ретраев делает render_in_run. */
    if (definitive) dev->blur_failed = true;
    return false;
}

/* Рост — мгновенный (иначе кадр не влезет), сжатие — по дебаунсу: ёмкость
 * квантуется сеткой (тот же grain, что у региона изоляции), и пересоздание
 * под меньшую квантованную ёмкость происходит только после N подряд идущих
 * кадров, которым хватает ёмкости на grain-шаг меньше (IA-24, этап 1).
 * Формат copy_texture задаётся source_srgb только при пересоздании — как и
 * раньше (смена домена на живом устройстве не происходит).
 * RD-09: copy_texture — цель glCopyTexSubImage2D; формат задаётся доменом
 * источника (source_srgb): основной пайплайн (sRGB-кадровый буфер) —
 * SRGB8_ALPHA8 (robust к обеим семантикам копирования драйвера: raw-байты
 * и decode+encode дают одинаковый результат на u8-решётке, HW-декод на
 * сэмплинге), фоллбек (linear 16F FBO) — RGBA16F. Рабочая пара — RGBA16F
 * linear premul без квантования. */
#define FORMA_GAUSS_GRAIN 64
/* FORMA_GAUSS_SHRINK_FRAMES — в forma_gaussian_gl_internal.h (читает мост). */

static bool forma_gl_blur_capacity(FormaGaussianGL *dev, int width, int height, bool source_srgb) {
    bool shrink = false;
    if (width <= dev->blur_capacity_w && height <= dev->blur_capacity_h) {
        int qw = ((width + FORMA_GAUSS_GRAIN - 1) / FORMA_GAUSS_GRAIN) * FORMA_GAUSS_GRAIN;
        int qh = ((height + FORMA_GAUSS_GRAIN - 1) / FORMA_GAUSS_GRAIN) * FORMA_GAUSS_GRAIN;
        if (qw >= FORMA_GAUSS_GRAIN && qw < dev->blur_capacity_w &&
            qh >= FORMA_GAUSS_GRAIN && qh < dev->blur_capacity_h) {
            /* одна сетка с регионом изоляции: квантованная ёмкость,
             * лежащая под текущей, = кандидат на удержание/сжатие */
            if (dev->blur_small_frames < FORMA_GAUSS_SHRINK_FRAMES - 1) {
                dev->blur_small_frames++;
                return true;
            }
            width = qw > width ? qw : width;
            height = qh > height ? qh : height;
            shrink = true;
        } else {
            dev->blur_small_frames = 0;
            return true;
        }
    } else {
        dev->blur_small_frames = 0;
    }
    GLint maximum = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximum);
    if (width > maximum || height > maximum) return false;
    /* Рост: держим большую сторону по каждому измерению (осцилляция окна не
     * должна гонять пересоздание). Сжатие: ровно квантованный размер. */
    int w = shrink ? width : (dev->blur_capacity_w > width ? dev->blur_capacity_w : width);
    int h = shrink ? height : (dev->blur_capacity_h > height ? dev->blur_capacity_h : height);
    if (w == dev->blur_capacity_w && h == dev->blur_capacity_h && dev->copy_texture) {
        dev->blur_small_frames = 0;
        return true;
    }
    GLuint copy_texture = 0;
    GLuint textures[2] = {0,0};
    GLuint fbo_a = 0, fbo_b = 0;
    glGenTextures(1, &copy_texture);
    glGenTextures(2, textures);
    if (!copy_texture || !textures[0] || !textures[1]) goto fail;
    glBindTexture(GL_TEXTURE_2D, copy_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    while (glGetError()!=GL_NO_ERROR) {}
    glTexImage2D(GL_TEXTURE_2D,0,source_srgb?GL_SRGB8_ALPHA8:GL_RGBA16F,w,h,0,GL_RGBA,
                 source_srgb?GL_UNSIGNED_BYTE:GL_HALF_FLOAT,NULL);
    if (glGetError()!=GL_NO_ERROR) goto fail;
    for (int i=0;i<2;i++) {
        glBindTexture(GL_TEXTURE_2D, textures[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        while (glGetError()!=GL_NO_ERROR) {}
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,w,h,0,GL_RGBA,GL_HALF_FLOAT,NULL);
        if (glGetError()!=GL_NO_ERROR) goto fail;
    }
    glGenFramebuffers(1, &fbo_a);
    glGenFramebuffers(1, &fbo_b);
    if (!fbo_a || !fbo_b) goto fail;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_a);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures[0], 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) goto fail;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_b);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures[1], 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) goto fail;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (dev->copy_texture) glDeleteTextures(1,&dev->copy_texture);
    if (dev->blur_textures[0] || dev->blur_textures[1]) glDeleteTextures(2,dev->blur_textures);
    if (dev->fbo_a) glDeleteFramebuffers(1, &dev->fbo_a);
    if (dev->fbo_b) glDeleteFramebuffers(1, &dev->fbo_b);
    dev->copy_texture = copy_texture;
    memcpy(dev->blur_textures,textures,sizeof(textures));
    dev->fbo_a = fbo_a;
    dev->fbo_b = fbo_b;
    dev->blur_capacity_w=w;
    dev->blur_capacity_h=h;
    dev->blur_small_frames=0;
    return true;
fail:
    if (copy_texture) glDeleteTextures(1,&copy_texture);
    glDeleteTextures(2,textures);
    if (fbo_a) glDeleteFramebuffers(1, &fbo_a);
    if (fbo_b) glDeleteFramebuffers(1, &fbo_b);
    return false;
}

/* OPT-04: нормированные веса ядра (G05) кэшируются в ограниченном наборе
 * R32F-текстур, по одной на радиус, вытеснение LRU. Ранее слот был один:
 * при двух разных радиусах в кадре (несколько backdrop-виджетов или
 * rx!=ry при неравномерном масштабе) каждый проход трэшил слот и веса
 * пересчитывались на CPU и заливались в GPU заново. Формула сигмы прежняя:
 * fmax(0.5, radius/3), чтобы вид не изменился.
 * B2: возвращает имя текстуры (0 при сбое) и на повторном радиусе НЕ
 * биндит её - вызывающий сам решает, нужен ли бинд (bind-skip, когда
 * эта текстура уже на unit 1 с прошлого эффекта). */
static GLuint forma_gl_blur_weights(FormaGaussianGL *dev, int radius) {
    for (int i = 0; i < FORMA_GAUSS_WEIGHT_SLOTS; i++) {
        if (dev->weight_slots[i].texture && dev->weight_slots[i].radius == radius) {
            dev->weight_slots[i].stamp = ++dev->weight_stamp;
            return dev->weight_slots[i].texture;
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
    if (!weights) return 0;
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
        if (!texture) { free(weights); return 0; }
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
        /* GFX-07: неудачный glTexImage1D по вытесняемому слоту оставляет
         * содержимое текстуры неопределённым (спека: image удалён), а старый
         * radius слота дал бы последующим match'ам мусорный sampler. Поэтому
         * слот сбрасывается целиком: имя удаляется, texture/radius/stamp
         * обнуляются, следующий запрос пересоздаёт текстуру. Match возможен
         * только по слоту с успешной заливкой (texture != 0 выставляется
         * исключительно после ok). */
        glDeleteTextures(1, &texture);
        slot->texture = 0;
        slot->radius = 0;
        slot->stamp = 0;
        return 0;
    }
    slot->texture = texture;
    slot->radius = radius;
    slot->stamp = ++dev->weight_stamp;
    return texture;
}

/* B2: серия подряд идущих эффектов — GL-состояние сохраняется один раз
 * на серию (run_begin), восстанавливается один раз (run_end). Сбой внутри
 * серии не восстанавливает состояние немедленно: восстановление выполняет
 * run_end, вызываемый перед первой обычной draw-командой. */
void forma_gaussian_gl_run_begin(FormaGaussianGL *dev) {
    if (!dev || dev->run_saved) return;
    dev->run_blend = glIsEnabled(GL_BLEND);
    dev->run_scissor = glIsEnabled(GL_SCISSOR_TEST);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&dev->run_old_read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&dev->run_old_draw);
    glGetIntegerv(GL_CURRENT_PROGRAM,&dev->run_old_program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&dev->run_old_vao);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&dev->run_old_texture);
    glGetIntegerv(GL_ACTIVE_TEXTURE,&dev->run_old_active);
    /* GFX-08: unit 1 занят весами на всю серию — чужой 1D-binding
     * сохраняется здесь и возвращается в run_end (а не обнуляется). */
    glActiveTexture(GL_TEXTURE1);
    glGetIntegerv(GL_TEXTURE_BINDING_1D,&dev->run_old_tex1d);
    glActiveTexture((GLenum)dev->run_old_active);
    glGetIntegerv(GL_VIEWPORT,dev->run_old_viewport);
    glGetIntegerv(GL_SCISSOR_BOX,dev->run_old_scissor);
    glGetIntegerv(GL_BLEND_SRC_RGB,&dev->run_old_blend_src_rgb);
    glGetIntegerv(GL_BLEND_DST_RGB,&dev->run_old_blend_dst_rgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA,&dev->run_old_blend_src_alpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA,&dev->run_old_blend_dst_alpha);
    glGetIntegerv(GL_BLEND_EQUATION_RGB,&dev->run_old_blend_eq_rgb);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&dev->run_old_blend_eq_alpha);
    dev->run_saved = true;
    /* run_end возвращает unit 1 в несвязанное состояние, поэтому каждый
     * новый run обязан перепривязать веса (bind-skip действует только
     * внутри одного run). */
    dev->bound_weights = 0;
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    /* Факторы блендинга нужны только composite-проходу; выставляются один
     * раз на серию вместо каждого эффекта. RD-08: premul over-оператор —
     * композит в линейном свете (sRGB-кадровый буфер кодирует HW на записи;
     * 16F-фоллбек кодирует encode-blit'ом). */
    glBlendEquationSeparate(GL_FUNC_ADD,GL_FUNC_ADD);
    glBlendFuncSeparate(GL_ONE,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    if (dev->blur_prog && dev->blur_vao) glBindVertexArray(dev->blur_vao);
}

/* GFX-06: учёт транзитных отказов — экспоненциальный backoff по кадрам
 * (1,2,4..64) и одна journal-запись EFFECT_BLUR_RETRY на streak (latch до
 * успеха). Счётчики сбрасываются при успехе composite; re-arm при сбросе
 * девайса естественен: мост освобождает инстанс на destroy, новый calloc
 * приходит с нулями. */
static void forma_gl_blur_retry_note(FormaGaussianGL *dev) {
    if (dev->blur_retry_count < 7) dev->blur_retry_count++;
    dev->blur_backoff_frames = 1u << (dev->blur_retry_count - 1);
    if (!dev->blur_retry_reported) {
        dev->blur_retry_reported = true;
        forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_RENDER,
            FORMA_DIAG_REASON_EFFECT_BLUR_RETRY, 0, (unsigned long long)dev->blur_retry_count);
    }
}

bool forma_gaussian_gl_render_in_run(FormaGaussianGL *dev,
    const FormaGaussianBounds *marker, FormaGaussianRect clip,
    FormaGaussianScale scale, int framebuffer_w, int framebuffer_h,
    int frame_x, int frame_y, bool source_srgb) {
    if (!dev) return false;
    if (!marker || !isfinite(marker->blur_radius) || marker->blur_radius <= 0.0f) return false;
    /* GFX-06: в окне backoff GL не вызывается вовсе — эффект молча
     * пропускается, suppression не объявляется (GFX-05 fall-through). */
    if (dev->blur_backoff_frames) return false;
    /* H02: конверсии через forma_coord_narrow - валидная геометрия даёт
     * координаты за диапазоном int до отсечения framebuffer.
     * RD-14 (этап 1): регион растеризации может быть меньше окна (цель
     * изолированного прохода) - начало региона вычитается здесь, дальше все
     * координаты локальные, viewport/scissor/copy работают с framebuffer_w/h
     * цели без изменений. */
    int bx0=forma_coord_narrow(floorf(marker->bounds.x*scale.x - (float)frame_x));
    int by0=forma_coord_narrow(floorf(marker->bounds.y*scale.y - (float)frame_y));
    int bx1=forma_coord_narrow(ceilf((marker->bounds.x+marker->bounds.w)*scale.x - (float)frame_x));
    int by1=forma_coord_narrow(ceilf((marker->bounds.y+marker->bounds.h)*scale.y - (float)frame_y));
    int cx0=forma_coord_narrow(floorf(clip.x*scale.x - (float)frame_x)), cy0=forma_coord_narrow(floorf(clip.y*scale.y - (float)frame_y));
    int cx1=forma_coord_narrow(ceilf((clip.x+clip.w)*scale.x - (float)frame_x)), cy1=forma_coord_narrow(ceilf((clip.y+clip.h)*scale.y - (float)frame_y));
    int left=bx0>cx0?bx0:cx0, top=by0>cy0?by0:cy0;
    int right=bx1<cx1?bx1:cx1, bottom=by1<cy1?by1:cy1;
    if(left<0)left=0;
    if(top<0)top=0;
    if(right>framebuffer_w)right=framebuffer_w;
    if(bottom>framebuffer_h)bottom=framebuffer_h;
    if(right<=left || bottom<=top) return false;
    int rx=forma_gaussian_physical_radius(marker->blur_radius, scale.x);
    int ry=forma_gaussian_physical_radius(marker->blur_radius, scale.y);
    /* Вне поддерживаемого диапазона (физическое ядро > 512) эффект
     * пропускается целиком; внутри - рендерится с полным ядром. */
    if(!rx || !ry) return false;
    int x0=bx0-rx, y0=by0-ry, x1=bx1+rx, y1=by1+ry;
    if(x0<0)x0=0;
    if(y0<0)y0=0;
    if(x1>framebuffer_w)x1=framebuffer_w;
    if(y1>framebuffer_h)y1=framebuffer_h;
    int w=x1-x0,h=y1-y0;
    if(w<=0 || h<=0) return false;
    /* Ленивое открытие серии: эффект, отсеянный геометрией (вырожденный
     * clip/за кадром), не делает ни одного GL-вызова - как раньше. Открывать
     * обязаны ДО init/capacity: они биндят текстуры/FBO, и сохранять
     * состояние нужно до этих изменений, иначе run_end вернёт "старое"
     * состояние уже с нашими биндингами. */
    if(!dev->run_saved) forma_gaussian_gl_run_begin(dev);
    bool was_init = dev->blur_prog != 0;
    if(!forma_gl_blur_init(dev)) { forma_gl_blur_retry_note(dev); return false; }
    if(!forma_gl_blur_capacity(dev,w,h,source_srgb)) { forma_gl_blur_retry_note(dev); return false; }
    if(!was_init) glBindVertexArray(dev->blur_vao);
    /* После composite предыдущего эффекта серии scissor и blend остаются
     * включёнными: копия подчиняется scissor (обрезала бы регион), а blur
     * проходы блендились бы с мусором в целевой текстуре. Отключение
     * обязательно перед каждым эффектом, не только перед серией. */
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    /* RD-09: копия читает домен текущего кадрового буфера (run_old_draw)
     * и попадает в copy_texture, формат которой задан доменом источника
     * (source_srgb): sRGB-байты кадра в SRGB8_ALPHA8 (декод на сэмплинге)
     * либо linear 16F кадра в RGBA16F. Первый blur-проход читает
     * copy_texture, а не blur_textures[0]. */
    glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)dev->run_old_draw);
    glBindTexture(GL_TEXTURE_2D,dev->copy_texture);
    glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,x0,framebuffer_h-y1,w,h);
    glViewport(0,0,w,h);
    glUseProgram(dev->blur_prog);
    glUniform2f(dev->blur_extent,(float)w,(float)h);
    /* Горизонталь: copy -> B. Вертикаль: B -> A. Ядро на unit 1, источник
     * на unit 0. B2: пары FBO с постоянным attach вместо пер-проходного
     * glFramebufferTexture2D + glCheckFramebufferStatus. */
    for(int pass=0;pass<2;pass++) {
        glBindFramebuffer(GL_FRAMEBUFFER,pass==0?dev->fbo_b:dev->fbo_a);
        int radius=pass==0?rx:ry;
        glUniform2f(dev->blur_direction,pass==0?1.0f:0.0f,pass==1?1.0f:0.0f);
        glUniform1i(dev->blur_radius,radius);
        glActiveTexture(GL_TEXTURE1);
        GLuint weights=forma_gl_blur_weights(dev,radius);
        if(!weights) { forma_gl_blur_retry_note(dev); return false; }
        if(dev->bound_weights!=weights) {
            glBindTexture(GL_TEXTURE_1D,weights);
            dev->bound_weights=weights;
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,pass==0?dev->copy_texture:dev->blur_textures[1]);
        glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)dev->run_old_draw);
    glViewport(0,0,framebuffer_w,framebuffer_h);
    glScissor(left,framebuffer_h-bottom,right-left,bottom-top);
    glEnable(GL_SCISSOR_TEST);
    glUseProgram(dev->composite_prog);
    glUniform2f(dev->composite_origin,(float)x0,(float)(framebuffer_h-y1));
    glUniform2f(dev->composite_extent,(float)w,(float)h);
    glUniform2f(dev->composite_capacity,(float)dev->blur_capacity_w,(float)dev->blur_capacity_h);
    glUniform2f(dev->composite_shape_origin,
                marker->bounds.x - (float)frame_x/scale.x,
                ((float)frame_y + (float)framebuffer_h)/scale.y - (marker->bounds.y + marker->bounds.h));
    glUniform2f(dev->composite_shape_extent,marker->bounds.w,marker->bounds.h);
    glUniform1f(dev->composite_corner_radius,marker->corner_radius);
    glUniform2f(dev->composite_scale,scale.x,scale.y);
    glBindTexture(GL_TEXTURE_2D,dev->blur_textures[0]);
    glEnable(GL_BLEND);
    glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    /* GFX-05: успех — composite выпущен. Счётчики транзитных отказов
     * сбрасываются, streak ретраев закрыт. */
    dev->blur_retry_count = 0;
    dev->blur_backoff_frames = 0;
    dev->blur_retry_reported = false;
    return true;
}

void forma_gaussian_gl_run_end(FormaGaussianGL *dev) {
    if (!dev || !dev->run_saved) return;
    dev->run_saved = false;
    glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)dev->run_old_read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)dev->run_old_draw);
    glUseProgram((GLuint)dev->run_old_program);
    glBindVertexArray((GLuint)dev->run_old_vao);
    glActiveTexture(GL_TEXTURE1);
    /* GFX-08: возвращаем сохранённый в run_begin чужой 1D-binding,
     * а не обнуляем юнит. */
    glBindTexture(GL_TEXTURE_1D,(GLuint)dev->run_old_tex1d);
    glActiveTexture((GLenum)dev->run_old_active);
    glBindTexture(GL_TEXTURE_2D,(GLuint)dev->run_old_texture);
    glBlendEquationSeparate((GLenum)dev->run_old_blend_eq_rgb,(GLenum)dev->run_old_blend_eq_alpha);
    glBlendFuncSeparate((GLenum)dev->run_old_blend_src_rgb,(GLenum)dev->run_old_blend_dst_rgb,(GLenum)dev->run_old_blend_src_alpha,(GLenum)dev->run_old_blend_dst_alpha);
    glViewport(dev->run_old_viewport[0],dev->run_old_viewport[1],dev->run_old_viewport[2],dev->run_old_viewport[3]);
    glScissor(dev->run_old_scissor[0],dev->run_old_scissor[1],dev->run_old_scissor[2],dev->run_old_scissor[3]);
    if(dev->run_blend)glEnable(GL_BLEND);else glDisable(GL_BLEND);
    if(dev->run_scissor)glEnable(GL_SCISSOR_TEST);else glDisable(GL_SCISSOR_TEST);
}

/* Полная одиночная версия: render + restore. Совместима с прежним
 * поведением (bench_gaussian вызывает её напрямую); серию открывает
 * лениво сам render_in_run. Возвращает результат render_in_run (GFX-05).
 * Цель — весь кадровый буфер: начало региона растеризации (0,0). */
bool forma_gaussian_gl_render(FormaGaussianGL *dev,
    const FormaGaussianBounds *marker, FormaGaussianRect clip,
    FormaGaussianScale scale, int framebuffer_w, int framebuffer_h,
    bool source_srgb) {
    if (!marker || !isfinite(marker->blur_radius) || marker->blur_radius <= 0.0f) return false;
    bool drew = forma_gaussian_gl_render_in_run(dev, marker, clip, scale, framebuffer_w, framebuffer_h, 0, 0, source_srgb);
    forma_gaussian_gl_run_end(dev);
    return drew;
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
    if (dev->copy_texture) glDeleteTextures(1, &dev->copy_texture);
    if (dev->blur_textures[0] || dev->blur_textures[1]) glDeleteTextures(2, dev->blur_textures);
    for (int i = 0; i < FORMA_GAUSS_WEIGHT_SLOTS; i++)
        if (dev->weight_slots[i].texture) glDeleteTextures(1, &dev->weight_slots[i].texture);
    if (dev->fbo_a) glDeleteFramebuffers(1, &dev->fbo_a);
    if (dev->fbo_b) glDeleteFramebuffers(1, &dev->fbo_b);
    if (dev->blur_vao) glDeleteVertexArrays(1, &dev->blur_vao);
    memset(dev, 0, sizeof(*dev));
}
