#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include "shaders/forma_gaussian_gl_internal.h"

/*
 * G05: измерение проходов Gaussian и проверка эквивалентности.
 *
 * Новый путь (production, RD-09): контент кадрового буфера linear premul,
 * копия -> copy_texture (по source_srgb; здесь false - линейный домен харнесса),
 * пара проходов в RGBA16F без квантования. Референс (pre-R03): тот же
 * premul-контент через старый RGBA8-путь (premultiplied_input=1 в обоих
 * проходах: premul выполняется на контенте), промежуточные u8 - квантование
 * на каждом проходе. Оба пути прогоняются на ОДНОМ и том же захвате
 * кадрового буфера, результаты сравниваются в 1/255-единицах (допуск 2:
 * округление u8-референса и порядок суммирования), проходы таймятся
 * GL_TIME_ELAPSED.
 *
 * Радиусы задаются логическими при scale 1 - харнесс вызывает renderer
 * напрямую и намеренно обходит API-валидацию логического радиуса (её
 * покрывает test_gaussian_radius); здесь проверяется сам рендерер и
 * физическое ядро. Старый шейдер ограничен 192 (pre-G04 потолок), поэтому
 * эквивалентность сравнивается на радиусах 8/32/128; 512 - только время
 * нового пути (старый путь такой эффект вообще отбрасывал).
 *
 * Порог эквивалентности - критерий прохождения; времена - только печать.
 */

#define FB 512
#define ITERS 30
#define E2E_REPEATS 15

static const int BENCH_RADII[] = { 8, 32, 128, 512 };

static const GLchar *vertex_src =
	"#version 330 core\n"
	"out vec2 uv;\n"
	"void main(){ vec2 p=vec2((gl_VertexID & 1), (gl_VertexID >> 1));"
	"uv=p; gl_Position=vec4(p*2.0-1.0,0.0,1.0); }\n";

/* Обычная draw-команда, чередующаяся с эффектами: сплошной quad по ndc-rect. */
static const GLchar *quad_vert_src =
	"#version 330 core\nuniform vec4 ndc; out vec2 uv;\n"
	"void main(){ vec2 p=vec2((gl_VertexID & 1), (gl_VertexID >> 1));"
	"uv=p; gl_Position=vec4(ndc.xy+p*ndc.zw,0.0,1.0); }\n";
static const GLchar *quad_frag_src =
	"#version 330 core\nin vec2 uv; out vec4 color; uniform vec4 tint;\n"
	"void main(){ color=tint; }\n";

/* Pre-G05 reference: exp() per tap, runtime normalization. */
static const GLchar *old_blur_src =
	"#version 330 core\n"
	"in vec2 uv; out vec4 color; uniform sampler2D source;"
	"uniform vec2 extent; uniform vec2 direction; uniform float sigma; uniform int radius; uniform int premultiplied_input;"
	"void main(){ vec2 pos=uv*extent; vec4 sum=vec4(0.0); float total=0.0;"
	"for(int i=-192;i<=192;i++){if(abs(i)>radius)continue;"
	"float w=exp(-0.5*float(i*i)/(sigma*sigma));"
	"vec2 q=clamp(pos+direction*float(i),vec2(0.5),extent-vec2(0.5));"
	"vec4 value=texture(source,q/vec2(textureSize(source,0)));"
	"if(premultiplied_input==0)value.rgb*=value.a; sum+=value*w; total+=w;}"
	"color=sum/max(total,0.00001); }\n";

/* Эталонный узор. Вызывается и на старте, и перед каждым e2e-вызовом
 * девайса: композитный проход production пишет результат размытия в
 * текущий draw-фреймбуфер, и без восстановления девайс на следующем
 * радиусе захватил бы контаминированную картинку.
 * RD-09: контент кадрового буфера linear premul - rgb умножаются на
 * alpha на CPU (производственный шейдер premul уже не делает). */
static void draw_checkerboard_alpha(float alpha_lo) {
	glEnable(GL_SCISSOR_TEST);
	for (int cy = 0; cy < 8; cy++) {
		for (int cx = 0; cx < 8; cx++) {
			glScissor(cx * 64, cy * 64, 64, 64);
			float shade = ((cx + cy) % 4) / 3.0f;
			float alpha = ((cx + cy) % 2) ? 1.0f : alpha_lo;
			glClearColor((0.15f + 0.6f * shade) * alpha, (0.8f - 0.5f * shade) * alpha,
				(0.3f + 0.4f * shade) * alpha, alpha);
			glClear(GL_COLOR_BUFFER_BIT);
		}
	}
	glDisable(GL_SCISSOR_TEST);
}

static void draw_checkerboard(void) {
	draw_checkerboard_alpha(1.0f);
}

/* Иной узор для проверки «динамического контента»: сдвинутая фаза, другие
 * цвета, полупрозрачные чётные клетки. */
static void draw_checkerboard_alt(void) {
	glEnable(GL_SCISSOR_TEST);
	for (int cy = 0; cy < 8; cy++) {
		for (int cx = 0; cx < 8; cx++) {
			glScissor(cx * 64, cy * 64, 64, 64);
			float shade = ((cx + cy + 2) % 4) / 3.0f;
			float alpha = ((cx + cy) % 2) ? 0.5f : 1.0f;
			glClearColor((0.9f - 0.5f * shade) * alpha, (0.2f + 0.4f * shade) * alpha,
				(0.7f - 0.3f * shade) * alpha, alpha);
			glClear(GL_COLOR_BUFFER_BIT);
		}
	}
	glDisable(GL_SCISSOR_TEST);
}

static GLuint compile(GLenum kind, const GLchar *src) {
	GLuint sh = glCreateShader(kind);
	glShaderSource(sh, 1, &src, NULL);
	glCompileShader(sh);
	GLint ok = GL_FALSE;
	glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (ok != GL_TRUE) { fprintf(stderr, "shader compile failed\n"); exit(3); }
	return sh;
}

static GLuint link(GLuint vert, GLuint frag) {
	GLuint prog = glCreateProgram();
	glAttachShader(prog, vert);
	glAttachShader(prog, frag);
	glLinkProgram(prog);
	GLint ok = GL_FALSE;
	glGetProgramiv(prog, GL_LINK_STATUS, &ok);
	if (ok != GL_TRUE) { fprintf(stderr, "program link failed\n"); exit(3); }
	return prog;
}

static GLuint make_texture_2d(int width, int height) {
	GLuint tex = 0;
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	return tex;
}

/* RD-09: 16F-промежуточные нового пути (без квантования). */
static GLuint make_texture_2d_f(int width, int height) {
	GLuint tex = 0;
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
	return tex;
}

static int cmp_u64(const void *a, const void *b) {
	GLuint64 x = *(const GLuint64 *)a, y = *(const GLuint64 *)b;
	return (x > y) - (x < y);
}

/* ---------- Матрица эквивалентности серий эффектов ----------
 *
 * Каждый шаг сценария: содержимое бэкбуфера -> эталон (старый путь, пара
 * проходов на захваченном регионе) -> production render_in_run -> чтение
 * вертикального результата (blur_textures[0]) -> попиксельная сверка
 * (допуск 2/255). После серии - проверка полного восстановления GL-состояния
 * и (для clip-сценария) неизменности пикселей вне scissor-пересечения.
 * Радиусы шагов <= 192: старый шейдер ограничен pre-G04 потолком. */

typedef struct {
	float bx, by, bw, bh;
	float radius;
	float clip[4]; /* -1 = весь бэкбуфер */
	int alt;       /* 1 = перерисовать альтернативный узор перед эффектом */
	int quad;      /* 1 = сплошной quad перед эффектом (чередование draws) */
} MatrixStep;

typedef struct {
	GLint read_fbo, draw_fbo, program, vao, tex2d, active, tex1d_unit1;
	GLint viewport[4], scissor[4];
	GLint blend_eq_rgb, blend_eq_alpha;
	GLint blend_src_rgb, blend_dst_rgb, blend_src_alpha, blend_dst_alpha;
	GLboolean blend, scissor_test;
} GLState;

static void gl_state_capture(GLState *s) {
	glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &s->read_fbo);
	glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &s->draw_fbo);
	glGetIntegerv(GL_CURRENT_PROGRAM, &s->program);
	glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &s->vao);
	glGetIntegerv(GL_VIEWPORT, s->viewport);
	glGetIntegerv(GL_SCISSOR_BOX, s->scissor);
	glGetIntegerv(GL_ACTIVE_TEXTURE, &s->active);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &s->tex2d);
	s->blend = glIsEnabled(GL_BLEND);
	s->scissor_test = glIsEnabled(GL_SCISSOR_TEST);
	glGetIntegerv(GL_BLEND_EQUATION_RGB, &s->blend_eq_rgb);
	glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &s->blend_eq_alpha);
	glGetIntegerv(GL_BLEND_SRC_RGB, &s->blend_src_rgb);
	glGetIntegerv(GL_BLEND_DST_RGB, &s->blend_dst_rgb);
	glGetIntegerv(GL_BLEND_SRC_ALPHA, &s->blend_src_alpha);
	glGetIntegerv(GL_BLEND_DST_ALPHA, &s->blend_dst_alpha);
	glActiveTexture(GL_TEXTURE1);
	glGetIntegerv(GL_TEXTURE_BINDING_1D, &s->tex1d_unit1);
	glActiveTexture((GLenum)s->active);
}

static int gl_state_compare(const GLState *a, const GLState *b, const char *name) {
	int code = 0;
#define STATE_CHECK(field, label) \
	do { if ((a)->field != (b)->field) { \
		printf("  matrix %s state mismatch %s: %d -> %d\n", name, label, \
			(int)(a)->field, (int)(b)->field); code |= 2; } } while (0)
	STATE_CHECK(read_fbo, "read_fbo");
	STATE_CHECK(draw_fbo, "draw_fbo");
	STATE_CHECK(program, "program");
	STATE_CHECK(vao, "vao");
	STATE_CHECK(tex2d, "tex2d");
	STATE_CHECK(active, "active_texture");
	STATE_CHECK(tex1d_unit1, "tex1d@unit1");
	STATE_CHECK(viewport[0], "viewport.x");
	STATE_CHECK(viewport[1], "viewport.y");
	STATE_CHECK(viewport[2], "viewport.w");
	STATE_CHECK(viewport[3], "viewport.h");
	STATE_CHECK(scissor[0], "scissor.x");
	STATE_CHECK(scissor[1], "scissor.y");
	STATE_CHECK(scissor[2], "scissor.w");
	STATE_CHECK(scissor[3], "scissor.h");
	STATE_CHECK(blend_eq_rgb, "blend_eq_rgb");
	STATE_CHECK(blend_eq_alpha, "blend_eq_alpha");
	STATE_CHECK(blend_src_rgb, "blend_src_rgb");
	STATE_CHECK(blend_dst_rgb, "blend_dst_rgb");
	STATE_CHECK(blend_src_alpha, "blend_src_alpha");
	STATE_CHECK(blend_dst_alpha, "blend_dst_alpha");
	STATE_CHECK(blend, "blend_enable");
	STATE_CHECK(scissor_test, "scissor_enable");
#undef STATE_CHECK
	return code;
}

/* Захват региона текущего бэкбуфера в текстуру (координаты top-down). */
static void capture_backbuffer(GLuint dst, int x0, int y0, int w, int h) {
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	glBindTexture(GL_TEXTURE_2D, dst);
	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, x0, FB - y0 - h, w, h);
}

/* Пара проходов старого пути: горизонталь t0->t1, вертикаль t1->t0.
 * После возврата t0 содержит вертикальный результат (аналог blur_textures[0]).
 * RD-09: контент уже premul - premultiplied_input=1 в обоих проходах
 * (старый шейдер не домножает rgb на alpha).
 * Blend/scissor отключаются явно: composite предыдущего шага серии оставляет
 * blend включённым, а мишени t0/t1 содержат неинициализированные пиксели -
 * блендинг с ними испортил бы эталон. */
static void old_path_pair(GLuint prog, GLuint fbo, GLuint t0, GLuint t1, int radius, int w, int h) {
	glDisable(GL_BLEND);
	glDisable(GL_SCISSOR_TEST);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glViewport(0, 0, w, h);
	glUseProgram(prog);
	glUniform1i(glGetUniformLocation(prog, "source"), 0);
	glUniform2f(glGetUniformLocation(prog, "extent"), (float)w, (float)h);
	glUniform1i(glGetUniformLocation(prog, "radius"), radius);
	glUniform1f(glGetUniformLocation(prog, "sigma"), fmaxf(0.5f, (float)radius / 3.0f));
	glUniform1i(glGetUniformLocation(prog, "premultiplied_input"), 1);
	glUniform2f(glGetUniformLocation(prog, "direction"), 1.0f, 0.0f);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t1, 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, t0);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	glUniform2f(glGetUniformLocation(prog, "direction"), 0.0f, 1.0f);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t0, 0);
	glBindTexture(GL_TEXTURE_2D, t1);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

/* RD-09: попиксельная сверка в 1/255-единицах с чтением обеих текстур как
 * GL_FLOAT: референс u8 читается точно (байт/255), production 16F - без
 * clamp/округления, которое внес бы GL_UNSIGNED_BYTE-чтение. */
static float tex_maxdiff(GLuint fbo_work, GLuint a, GLuint b, int w, int h) {
	size_t n = (size_t)w * h * 4;
	float *pa = malloc(n * sizeof(float)), *pb = malloc(n * sizeof(float));
	if (!pa || !pb) { free(pa); free(pb); return 255.0f; }
	glBindFramebuffer(GL_FRAMEBUFFER, fbo_work);
	for (int k = 0; k < 2; k++) {
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, k ? b : a, 0);
		glReadPixels(0, 0, w, h, GL_RGBA, GL_FLOAT, k ? pb : pa);
	}
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	float maxdiff = 0.0f;
	for (size_t i = 0; i < n; i++) {
		float d = fabsf(pa[i] - pb[i]) * 255.0f;
		if (d > maxdiff) maxdiff = d;
	}
	free(pa);
	free(pb);
	return maxdiff;
}

/* alpha_lo < 1 задаёт полупрозрачные чётные клетки стартового узора. */
static int matrix_scenario(FormaGaussianGL *dev, GLuint old_prog, GLuint quad_prog,
	GLuint fbo_work, GLuint fbo_pass, float alpha_lo, int check_clip,
	const MatrixStep *steps, size_t count, const char *name) {
	int code = 0;
	draw_checkerboard_alpha(alpha_lo);
	GLuint pristine0 = make_texture_2d(FB, FB);
	capture_backbuffer(pristine0, 0, 0, FB, FB);
	GLState before, after;
	gl_state_capture(&before);
	forma_gaussian_gl_run_begin(dev);
	FormaGaussianScale scale = { 1.0f, 1.0f };
	for (size_t i = 0; i < count; i++) {
		const MatrixStep *s = &steps[i];
		if (s->alt) draw_checkerboard_alt();
		if (s->quad) {
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
			glViewport(0, 0, FB, FB);
			glUseProgram(quad_prog);
			glUniform4f(glGetUniformLocation(quad_prog, "ndc"), -0.8f, -0.8f, 1.0f, 1.0f);
			/* RD-08: premul over - tint premul на CPU, факторы GL_ONE. */
			glUniform4f(glGetUniformLocation(quad_prog, "tint"),
				0.9f * 0.9f, 0.15f * 0.9f, 0.45f * 0.9f, 0.9f);
			glEnable(GL_BLEND);
			glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		}
		/* Регион ввода как в render_in_run: marker ± физический радиус,
		 * зажатый в бэкбуфер; scale = 1. */
		int bx0 = (int)floorf(s->bx), by0 = (int)floorf(s->by);
		int bx1 = (int)ceilf(s->bx + s->bw), by1 = (int)ceilf(s->by + s->bh);
		int rx = forma_gaussian_physical_radius(s->radius, 1.0f);
		int x0 = bx0 - rx, y0 = by0 - rx, x1 = bx1 + rx, y1 = by1 + rx;
		if (x0 < 0) x0 = 0;
		if (y0 < 0) y0 = 0;
		if (x1 > FB) x1 = FB;
		if (y1 > FB) y1 = FB;
		int w = x1 - x0, h = y1 - y0;
		GLuint t0 = make_texture_2d(w, h), t1 = make_texture_2d(w, h);
		capture_backbuffer(t0, x0, y0, w, h);
		old_path_pair(old_prog, fbo_pass, t0, t1, (int)s->radius, w, h);
		FormaGaussianBounds marker = { { s->bx, s->by, s->bw, s->bh }, s->radius, 0.0f };
		FormaGaussianRect clip = s->clip[0] < 0.0f
			? (FormaGaussianRect){ 0.0f, 0.0f, (float)FB, (float)FB }
			: (FormaGaussianRect){ s->clip[0], s->clip[1], s->clip[2], s->clip[3] };
		forma_gaussian_gl_render_in_run(dev, &marker, clip, scale, FB, FB, 0, 0, false);
		float maxdiff = tex_maxdiff(fbo_work, t0, dev->blur_textures[0], w, h);
		printf("  matrix %s step %zu: region=%dx%d r=%.0f maxdiff=%.1f %s\n",
			name, i, w, h, s->radius, maxdiff, maxdiff <= 2.0f ? "ok" : "MISMATCH");
		if (maxdiff > 2.0f) code |= 1;
		glDeleteTextures(1, &t0);
		glDeleteTextures(1, &t1);
	}
	forma_gaussian_gl_run_end(dev);
	gl_state_capture(&after);
	code |= gl_state_compare(&before, &after, name);

	if (check_clip && count == 1) {
		/* composite scissor = marker ∩ clip (top-down); вне его бэкбуфер
		 * обязан совпадать с содержимым до серии попиксельно, внутри -
		 * отличаться хотя бы в одном пикселе (узор имеет высокочастотные
		 * границы, blur их размывает). */
		const MatrixStep *s = &steps[0];
		int cx0 = (int)floorf(s->clip[0]), cy0 = (int)floorf(s->clip[1]);
		int cx1 = (int)ceilf(s->clip[0] + s->clip[2]), cy1 = (int)ceilf(s->clip[1] + s->clip[3]);
		int bx0 = (int)floorf(s->bx), by0 = (int)floorf(s->by);
		int bx1 = (int)ceilf(s->bx + s->bw), by1 = (int)ceilf(s->by + s->bh);
		int left = bx0 > cx0 ? bx0 : cx0, top = by0 > cy0 ? by0 : cy0;
		int right = bx1 < cx1 ? bx1 : cx1, bottom = by1 < cy1 ? by1 : cy1;
		if (left < 0) left = 0;
		if (top < 0) top = 0;
		if (right > FB) right = FB;
		if (bottom > FB) bottom = FB;
		unsigned char *now_buf = malloc((size_t)FB * FB * 4);
		unsigned char *was_buf = malloc((size_t)FB * FB * 4);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo_work);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pristine0, 0);
		glReadPixels(0, 0, FB, FB, GL_RGBA, GL_UNSIGNED_BYTE, was_buf);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glReadPixels(0, 0, FB, FB, GL_RGBA, GL_UNSIGNED_BYTE, now_buf);
		int outside_diff = 0, inside_diff = 0;
		for (int y = 0; y < FB; y++) {
			for (int x = 0; x < FB; x++) {
				int in = x >= left && x < right && y >= FB - bottom && y < FB - top;
				unsigned char *pn = now_buf + ((size_t)y * FB + x) * 4;
				unsigned char *pw = was_buf + ((size_t)y * FB + x) * 4;
				int d = 0;
				for (int k = 0; k < 4; k++) { int dd = pn[k] - pw[k]; if (dd < 0) dd = -dd; if (dd > d) d = dd; }
				if (in) inside_diff |= d > 0;
				else if (d) outside_diff = 1;
			}
		}
		if (outside_diff) { printf("  matrix %s clip: pixels changed outside scissor intersection\n", name); code |= 4; }
		if (!inside_diff) { printf("  matrix %s clip: no pixels changed inside scissor intersection\n", name); code |= 4; }
		free(now_buf);
		free(was_buf);
	}
	glDeleteTextures(1, &pristine0);
	return code;
}

int main(void) {
	if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError()); return 1; }
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_Window *window = SDL_CreateWindow("bench_gaussian", FB, FB, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
	if (!window) { fprintf(stderr, "window failed: %s\n", SDL_GetError()); return 1; }
	SDL_GLContext context = SDL_GL_CreateContext(window);
	if (!context) { fprintf(stderr, "context failed: %s\n", SDL_GetError()); return 1; }
	gladLoadGL((GLADloadfunc)SDL_GL_GetProcAddress);

	/* Шахматный узор 8x8: ненулевая вариация в обоих направлениях.
	 * glClear режется ножницами только при ВКЛЮЧЁННОМ GL_SCISSOR_TEST -
	 * без него весь бэкбуфер заливается цветом последней ячейки и оба
	 * пути размывают константное поле (сравнение вырождается). */
	draw_checkerboard();

	/* Эталонная копия бэкбуфера: старый путь захватывает из неё, чтобы не
	 * зависеть от порядка вызовов (production composite пишет в бэкбуфер). */
	GLuint pristine = make_texture_2d(FB, FB);
	glBindTexture(GL_TEXTURE_2D, pristine);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, FB, FB);
	/* Захват должен быть непустым: скрытое окно годится, только если
	 * драйвер реально рендерит в его бэкбуфер. Ряд читается поперёк
	 * границы ячеек x=64 - внутри одной ячейки узор однороден и ложным
	 * срабатывал бы на корректном узоре. */
	unsigned char probe[64];
	glReadPixels(56, 0, 16, 1, GL_RGBA, GL_UNSIGNED_BYTE, probe);
	int uniform_row = 1;
	for (size_t i = 4; i < sizeof(probe); i++) if (probe[i] != probe[0]) { uniform_row = 0; break; }
	if (uniform_row) { fprintf(stderr, "backbuffer capture is empty (hidden window not renderable)\n"); return 4; }

	GLuint vert = compile(GL_VERTEX_SHADER, vertex_src);
	GLuint old_prog = link(vert, compile(GL_FRAGMENT_SHADER, old_blur_src));
	GLuint vao = 0;
	glGenVertexArrays(1, &vao);
	glBindVertexArray(vao);

	FormaGaussianGL dev;
	memset(&dev, 0, sizeof(dev));
	GLuint fbo_work = 0;
	glGenFramebuffers(1, &fbo_work);

	int code = 0;

	/* ---------- Матрица эквивалентности серий ---------- */
	{
		GLuint quad_prog = link(compile(GL_VERTEX_SHADER, quad_vert_src),
			compile(GL_FRAGMENT_SHADER, quad_frag_src));
		GLuint fbo_pass = 0;
		glGenFramebuffers(1, &fbo_pass);
		int matrix_code = 0;

		/* Перекрывающиеся эффекты: второй blur захватывает бэкбуфер уже с
		 * композитом первого. */
		const MatrixStep overlap[] = {
			{ 64.0f, 64.0f, 200.0f, 150.0f, 24.0f, { -1, -1, -1, -1 }, 0, 0 },
			{ 160.0f, 120.0f, 220.0f, 160.0f, 24.0f, { -1, -1, -1, -1 }, 0, 0 }
		};
		matrix_code |= matrix_scenario(&dev, old_prog, quad_prog, fbo_work, fbo_pass, 1.0f, 0, overlap, 2, "overlap");

		/* Последовательные разные радиусы в одной серии. */
		const MatrixStep radii_seq[] = {
			{ 64.0f, 64.0f, 200.0f, 150.0f, 8.0f, { -1, -1, -1, -1 }, 0, 0 },
			{ 160.0f, 120.0f, 220.0f, 160.0f, 128.0f, { -1, -1, -1, -1 }, 0, 0 }
		};
		matrix_code |= matrix_scenario(&dev, old_prog, quad_prog, fbo_work, fbo_pass, 1.0f, 0, radii_seq, 2, "radii");

		/* Рост ёмкости: крошечный регион, затем почти полный кадр. */
		const MatrixStep resize[] = {
			{ 10.0f, 10.0f, 60.0f, 60.0f, 16.0f, { -1, -1, -1, -1 }, 0, 0 },
			{ 50.0f, 50.0f, 440.0f, 440.0f, 48.0f, { -1, -1, -1, -1 }, 0, 0 }
		};
		matrix_code |= matrix_scenario(&dev, old_prog, quad_prog, fbo_work, fbo_pass, 1.0f, 0, resize, 2, "resize");

		/* Динамический контент: перед вторым эффектом узор перерисован. */
		const MatrixStep dynamic[] = {
			{ 64.0f, 64.0f, 200.0f, 150.0f, 32.0f, { -1, -1, -1, -1 }, 0, 0 },
			{ 64.0f, 64.0f, 200.0f, 150.0f, 32.0f, { -1, -1, -1, -1 }, 1, 0 }
		};
		matrix_code |= matrix_scenario(&dev, old_prog, quad_prog, fbo_work, fbo_pass, 1.0f, 0, dynamic, 2, "dynamic");

		/* Чередование draws и эффектов: обычная draw-команда между blur. */
		const MatrixStep interleaved[] = {
			{ 64.0f, 64.0f, 200.0f, 150.0f, 32.0f, { -1, -1, -1, -1 }, 0, 0 },
			{ 160.0f, 120.0f, 220.0f, 160.0f, 32.0f, { -1, -1, -1, -1 }, 0, 1 }
		};
		matrix_code |= matrix_scenario(&dev, old_prog, quad_prog, fbo_work, fbo_pass, 1.0f, 0, interleaved, 2, "interleaved");

		/* Клип: маркер шире clip; вне пересечения бэкбуфер обязан остаться
		 * попиксельно неизменным. */
		const MatrixStep clipped[] = {
			{ 100.0f, 100.0f, 300.0f, 200.0f, 32.0f, { 160.0f, 140.0f, 150.0f, 100.0f }, 0, 0 }
		};
		matrix_code |= matrix_scenario(&dev, old_prog, quad_prog, fbo_work, fbo_pass, 1.0f, 1, clipped, 1, "clip");

		/* Прозрачный захват: полупрозрачные клетки, premultiplied-путь. */
		const MatrixStep transparent[] = {
			{ 64.0f, 64.0f, 300.0f, 240.0f, 32.0f, { -1, -1, -1, -1 }, 0, 0 }
		};
		matrix_code |= matrix_scenario(&dev, old_prog, quad_prog, fbo_work, fbo_pass, 0.4f, 0, transparent, 1, "transparent");

		if (!matrix_code)
			printf("OK matrix: overlap/radii/resize/dynamic/interleaved/clip/transparency equivalent (tolerance 2/255), GL state restored\n");
		else
			fprintf(stderr, "matrix scenarios FAILED code=%d\n", matrix_code);
		code |= matrix_code;
		glDeleteFramebuffers(1, &fbo_pass);
		glDeleteProgram(quad_prog);
	}

	for (size_t c = 0; c < sizeof(BENCH_RADII) / sizeof(BENCH_RADII[0]); c++) {
		int radius = BENCH_RADII[c];
		int comparable = radius <= 192; /* статический потолок pre-G04 в старом шейдере */
		FormaGaussianBounds marker = { { 128.0f, 128.0f, 256.0f, 256.0f }, (float)radius, 2.0f };
		FormaGaussianRect clip = { 0.0f, 0.0f, (float)FB, (float)FB };
		FormaGaussianScale scale = { 1.0f, 1.0f };

		/* e2e: E2E_REPEATS повторов с GL_TIMESTAMP — min/med/max вместо
		 * одиночного замера (ранее односэмповый e2e давал ложные расхождения
		 * порядка 10% между прогонами). */
		GLuint64 e2e_samples[E2E_REPEATS];
		for (int k = 0; k < E2E_REPEATS; k++) {
			GLuint q_begin = 0, q_end = 0;
			glGenQueries(1, &q_begin);
			glGenQueries(1, &q_end);
			draw_checkerboard();
			glQueryCounter(q_begin, GL_TIMESTAMP);
			forma_gaussian_gl_render(&dev, &marker, clip, scale, FB, FB, false);
			glQueryCounter(q_end, GL_TIMESTAMP);
			GLuint64 stamp_end = 0, stamp_begin = 0;
			glGetQueryObjectui64v(q_end, GL_QUERY_RESULT, &stamp_end);
			glGetQueryObjectui64v(q_begin, GL_QUERY_RESULT, &stamp_begin);
			e2e_samples[k] = stamp_end - stamp_begin;
			glDeleteQueries(1, &q_begin);
			glDeleteQueries(1, &q_end);
		}
		qsort(e2e_samples, E2E_REPEATS, sizeof(GLuint64), cmp_u64);
		GLuint64 e2e_min = e2e_samples[0];
		GLuint64 e2e_med = e2e_samples[E2E_REPEATS / 2];
		GLuint64 e2e_max = e2e_samples[E2E_REPEATS - 1];
		{
			GLenum err = glGetError();
			if (err) fprintf(stderr, "GL error 0x%x after device render radius %d\n", err, radius);
		}

		/* Регион как в render(): маркер + ореол, зажатый в бэкбуфер. */
		int x0 = 128 - radius < 0 ? 0 : 128 - radius, y0 = x0;
		int x1 = 384 + radius > FB ? FB : 384 + radius, y1 = x1;
		int w = x1 - x0, h = y1 - y0;

		/* Чтение production-результата (текстура 0, вертикаль записала A).
		 * RD-09: 16F - чтение как GL_FLOAT (u8-чтение вносило бы clamp). */
		float *got = malloc((size_t)w * h * 4 * sizeof(float));
		glBindFramebuffer(GL_FRAMEBUFFER, fbo_work);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dev.blur_textures[0], 0);
		glReadPixels(0, 0, w, h, GL_RGBA, GL_FLOAT, got);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);

		float maxdiff = -1.0f;
		GLuint64 old_min = 0, old_med = 0;
		if (comparable) {
			/* Старый путь: захват того же региона из эталона + 2 прохода.
			 * GL_FRAMEBUFFER, а не только READ: glFramebufferTexture2D на
			 * таргете GL_FRAMEBUFFER при draw-биндинге 0 (дефолтный FBO)
			 * даёт GL_INVALID_OPERATION и захват молча уходит не оттуда. */
			GLuint t0 = make_texture_2d(w, h), t1 = make_texture_2d(w, h);
			glBindFramebuffer(GL_FRAMEBUFFER, fbo_work);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pristine, 0);
			glBindTexture(GL_TEXTURE_2D, t0);
			glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, x0, FB - y1, w, h);
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
			GLuint fbo_pass = 0;
			glGenFramebuffers(1, &fbo_pass);
			glBindFramebuffer(GL_FRAMEBUFFER, fbo_pass);
			glViewport(0, 0, w, h);
			glUseProgram(old_prog);
			glUniform1i(glGetUniformLocation(old_prog, "source"), 0);
			glUniform2f(glGetUniformLocation(old_prog, "extent"), (float)w, (float)h);
			glUniform1i(glGetUniformLocation(old_prog, "radius"), radius);
			glUniform1f(glGetUniformLocation(old_prog, "sigma"), fmaxf(0.5f, (float)radius / 3.0f));
			/* Референсная пара без запросов: в сравнение идёт ровно одно
			 * размытие. Таймирующий цикл ниже размывает те же текстуры ещё
			 * ITERS*2 раз - после него t0 уже не результат одной пары. */
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t1, 0);
			glUniform2f(glGetUniformLocation(old_prog, "direction"), 1.0f, 0.0f);
			glUniform1i(glGetUniformLocation(old_prog, "premultiplied_input"), 1);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, t0);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t0, 0);
			glUniform2f(glGetUniformLocation(old_prog, "direction"), 0.0f, 1.0f);
			glBindTexture(GL_TEXTURE_2D, t1);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
			/* t0 содержит результат вертикального прохода, как production. */
			float *want = malloc((size_t)w * h * 4 * sizeof(float));
			glBindFramebuffer(GL_FRAMEBUFFER, fbo_work);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t0, 0);
			glReadPixels(0, 0, w, h, GL_RGBA, GL_FLOAT, want);
			glBindFramebuffer(GL_FRAMEBUFFER, fbo_pass);
			GLuint64 *samples = malloc((size_t)ITERS * 2 * sizeof(GLuint64));
			GLuint query = 0;
			glGenQueries(1, &query);
			GLuint targets[2] = { t1, t0 };
			GLuint sources[2] = { t0, t1 };
			for (int it = 0; it < ITERS; it++) {
				for (int pass = 0; pass < 2; pass++) {
					glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, targets[pass], 0);
					glUniform2f(glGetUniformLocation(old_prog, "direction"), pass == 0 ? 1.0f : 0.0f, pass == 1 ? 1.0f : 0.0f);
					glUniform1i(glGetUniformLocation(old_prog, "premultiplied_input"), 1);
					glActiveTexture(GL_TEXTURE0);
					glBindTexture(GL_TEXTURE_2D, sources[pass]);
					glBeginQuery(GL_TIME_ELAPSED, query);
					glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
					glEndQuery(GL_TIME_ELAPSED);
					GLuint64 available = 0;
					glGetQueryObjectui64v(query, GL_QUERY_RESULT, &available);
					samples[it * 2 + pass] = available;
				}
			}
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
			glDeleteQueries(1, &query);
			glDeleteFramebuffers(1, &fbo_pass);
			qsort(samples, (size_t)ITERS * 2, sizeof(GLuint64), cmp_u64);
			old_min = samples[0];
			old_med = samples[(ITERS * 2) / 2];
			free(samples);
			maxdiff = 0.0f;
			for (size_t i = 0; i < (size_t)w * h * 4; i++) {
				float d = fabsf(got[i] - want[i]) * 255.0f;
				if (d > maxdiff) maxdiff = d;
			}
			free(want);
			glDeleteTextures(1, &t0);
			glDeleteTextures(1, &t1);
			if (maxdiff > 2.0f) {
				fprintf(stderr, "radius %d: visual mismatch maxdiff=%.1f\n", radius, maxdiff);
				code |= 8;
			}
		}

		/* Новый путь, проходы: dev.blur_prog + весовая текстура production
		 * (e2e уже залил веса для этого радиуса). tn0 <- захват эталона
		 * (u8->16F копия конвертирует без потерь). RD-09: мишени 16F, как в
		 * production-парах; контент premul. */
		GLuint tn0 = make_texture_2d_f(w, h), tn1 = make_texture_2d_f(w, h);
		GLuint weight_texture = 0;
		for (int s = 0; s < FORMA_GAUSS_WEIGHT_SLOTS; s++)
			if (dev.weight_slots[s].texture && dev.weight_slots[s].radius == radius)
				weight_texture = dev.weight_slots[s].texture;
		if (!weight_texture) { fprintf(stderr, "radius %d: weight slot missing after e2e\n", radius); return 5; }
		glBindFramebuffer(GL_FRAMEBUFFER, fbo_work);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pristine, 0);
		glBindTexture(GL_TEXTURE_2D, tn0);
		glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, x0, FB - y1, w, h);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		GLuint64 *samples = malloc((size_t)ITERS * 2 * sizeof(GLuint64));
		GLuint query = 0, fbo_pass = 0;
		glGenQueries(1, &query);
		glGenFramebuffers(1, &fbo_pass);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo_pass);
		glViewport(0, 0, w, h);
		glUseProgram(dev.blur_prog);
		glUniform1i(dev.blur_source, 0);
		glUniform1i(dev.blur_weights, 1);
		glUniform2f(dev.blur_extent, (float)w, (float)h);
		glUniform1i(dev.blur_radius, radius);
		GLuint targets[2] = { tn1, tn0 };
		GLuint sources[2] = { tn0, tn1 };
		for (int it = 0; it < ITERS; it++) {
			for (int pass = 0; pass < 2; pass++) {
				glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, targets[pass], 0);
				glUniform2f(dev.blur_direction, pass == 0 ? 1.0f : 0.0f, pass == 1 ? 1.0f : 0.0f);
				glActiveTexture(GL_TEXTURE1);
				glBindTexture(GL_TEXTURE_1D, weight_texture);
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D, sources[pass]);
				glBeginQuery(GL_TIME_ELAPSED, query);
				glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
				glEndQuery(GL_TIME_ELAPSED);
				GLuint64 available = 0;
				glGetQueryObjectui64v(query, GL_QUERY_RESULT, &available);
				samples[it * 2 + pass] = available;
			}
		}
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glDeleteQueries(1, &query);
		glDeleteFramebuffers(1, &fbo_pass);
		qsort(samples, (size_t)ITERS * 2, sizeof(GLuint64), cmp_u64);
		GLuint64 new_min = samples[0], new_med = samples[(ITERS * 2) / 2];
		free(samples);
		glDeleteTextures(1, &tn0);
		glDeleteTextures(1, &tn1);

		double pixels = (double)w * h * (2.0 * radius + 1.0) * 2.0;
		if (comparable)
			printf("radius=%4d region=%dx%d e2e min=%6.3f med=%6.3f max=%6.3f ms | old pair min=%7.3f med=%7.3f ms | new pair min=%7.3f med=%7.3f ms | speedup=%4.2fx | maxdiff=%.1f | %.1fM px-samples/pair\n",
				radius, w, h,
				(double)e2e_min / 1e6, (double)e2e_med / 1e6, (double)e2e_max / 1e6,
				(double)old_min / 1e6, (double)old_med / 1e6,
				(double)new_min / 1e6, (double)new_med / 1e6,
				old_med ? (double)old_med / (double)new_med : 0.0,
				maxdiff, pixels / 1e6);
		else
			printf("radius=%4d region=%dx%d e2e min=%6.3f med=%6.3f max=%6.3f ms | old pair n/a (pre-G04 cap)     | new pair min=%7.3f med=%7.3f ms | maxdiff=n/a | %.1fM px-samples/pair\n",
				radius, w, h,
				(double)e2e_min / 1e6, (double)e2e_med / 1e6, (double)e2e_max / 1e6,
				(double)new_min / 1e6, (double)new_med / 1e6, pixels / 1e6);

		free(got);
	}

	if (!code) {
		printf("OK new RD-09 path (16F linear premul) equivalent to RGBA8 reference (tolerance 2/255)\n");
		printf("bench_gaussian: OK\n");
	}
	forma_gaussian_gl_destroy(&dev);
	glDeleteFramebuffers(1, &fbo_work);
	glDeleteTextures(1, &pristine);
	glDeleteVertexArrays(1, &vao);
	SDL_GL_DestroyContext(context);
	SDL_DestroyWindow(window);
	SDL_Quit();
	return code;
}
