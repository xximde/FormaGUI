#include <math.h>
#include <string.h>
#include "shaders/forma_window_shape_gl_internal.h"

#define FORMA_SHADER_VERSION "#version 330 core\n"

/* Ленивый init вызывается при текущем контексте окна; сбой компиляции
 * линкуется один раз (init_failed) и не роняет кадр — окно деградирует к
 * региональному скруглению (SDL_SetWindowShape) либо к прямоугольнику. */
static bool forma_shape_gl_init(FormaWindowShapeGL *dev) {
    static const GLchar *vertex = FORMA_SHADER_VERSION
        "void main(){ vec2 p=vec2((gl_VertexID & 1), (gl_VertexID >> 1));"
        "gl_Position=vec4(p*2.0-1.0,0.0,1.0); }\n";
    /* SDF rounded-box — та же математика, что у composite-шейдера Gaussian:
     * координаты в физических пикселях, AA-рампа на fwidth. Прямоугольник
     * совпадает с кадром целиком, поэтому нижне-левое начало gl_FragCoord
     * симметрично и y-flip не влияет. */
    static const GLchar *fragment = FORMA_SHADER_VERSION
        "uniform vec2 extent; uniform float radius; out vec4 color;"
        "void main(){ vec2 half_size=extent*0.5;"
        "vec2 d=abs(gl_FragCoord.xy-half_size)-(half_size-vec2(radius));"
        "float sdf=length(max(d,vec2(0.0)))+min(max(d.x,d.y),0.0)-radius;"
        "float aa=max(fwidth(sdf),0.0001);"
        "color=vec4(0.0,0.0,0.0,smoothstep(-aa,aa,sdf)); }\n";
    if (dev->init_failed) return false;
    if (dev->prog) return true;
    GLuint vert = glCreateShader(GL_VERTEX_SHADER);
    GLuint frag = glCreateShader(GL_FRAGMENT_SHADER);
    if (!vert || !frag) goto fail;
    glShaderSource(vert, 1, &vertex, NULL);
    glCompileShader(vert);
    glShaderSource(frag, 1, &fragment, NULL);
    glCompileShader(frag);
    GLint ok = GL_FALSE;
    glGetShaderiv(vert, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) goto fail;
    glGetShaderiv(frag, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) goto fail;
    GLuint prog = glCreateProgram();
    if (!prog) goto fail;
    glAttachShader(prog, vert);
    glAttachShader(prog, frag);
    glLinkProgram(prog);
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        glDeleteProgram(prog);
        goto fail;
    }
    GLuint vao = 0;
    glGenVertexArrays(1, &vao);
    if (!vao) {
        glDeleteProgram(prog);
        goto fail;
    }
    dev->prog = prog;
    dev->vert = vert;
    dev->frag = frag;
    dev->vao = vao;
    dev->uniform_extent = glGetUniformLocation(prog, "extent");
    dev->uniform_radius = glGetUniformLocation(prog, "radius");
    return true;
fail:
    if (vert) glDeleteShader(vert);
    if (frag) glDeleteShader(frag);
    dev->init_failed = true;
    return false;
}

void forma_window_shape_gl_render(FormaWindowShapeGL *dev, int fb_w, int fb_h, float radius_px) {
    if (!dev || !fb_w || !fb_h || !isfinite(radius_px) || radius_px <= 0.0f) return;
    if (!forma_shape_gl_init(dev)) return;
    float half = (float)(fb_w < fb_h ? fb_w : fb_h) * 0.5f;
    if (radius_px > half) radius_px = half;

    GLboolean old_blend = glIsEnabled(GL_BLEND);
    GLboolean old_scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLint old_program = 0, old_vao = 0;
    GLint old_viewport[4], old_scissor_box[4];
    GLint old_src_rgb, old_dst_rgb, old_src_alpha, old_dst_alpha, old_eq_rgb, old_eq_alpha;
    glGetIntegerv(GL_CURRENT_PROGRAM, &old_program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &old_vao);
    glGetIntegerv(GL_VIEWPORT, old_viewport);
    glGetIntegerv(GL_SCISSOR_BOX, old_scissor_box);
    glGetIntegerv(GL_BLEND_SRC_RGB, &old_src_rgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &old_dst_rgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &old_src_alpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &old_dst_alpha);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &old_eq_rgb);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &old_eq_alpha);

    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    /* dst.rgb *= (1-coverage), dst.a *= (1-coverage): альфа-маска углов при
     * премултиплайд-композите платформы. */
    glBlendFuncSeparate(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
    glViewport(0, 0, fb_w, fb_h);
    glUseProgram(dev->prog);
    glUniform2f(dev->uniform_extent, (float)fb_w, (float)fb_h);
    glUniform1f(dev->uniform_radius, radius_px);
    glBindVertexArray(dev->vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glBlendEquationSeparate((GLenum)old_eq_rgb, (GLenum)old_eq_alpha);
    glBlendFuncSeparate((GLenum)old_src_rgb, (GLenum)old_dst_rgb, (GLenum)old_src_alpha, (GLenum)old_dst_alpha);
    glViewport(old_viewport[0], old_viewport[1], old_viewport[2], old_viewport[3]);
    glScissor(old_scissor_box[0], old_scissor_box[1], old_scissor_box[2], old_scissor_box[3]);
    if (old_blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (old_scissor) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
    glUseProgram((GLuint)old_program);
    glBindVertexArray((GLuint)old_vao);
}

void forma_window_shape_gl_destroy(FormaWindowShapeGL *dev) {
    if (!dev) return;
    if (dev->prog && dev->vert) glDetachShader(dev->prog, dev->vert);
    if (dev->prog && dev->frag) glDetachShader(dev->prog, dev->frag);
    if (dev->vert) glDeleteShader(dev->vert);
    if (dev->frag) glDeleteShader(dev->frag);
    if (dev->prog) glDeleteProgram(dev->prog);
    if (dev->vao) glDeleteVertexArrays(1, &dev->vao);
    memset(dev, 0, sizeof(*dev));
}
