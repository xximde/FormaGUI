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
 * Новый путь (production): веса нормированы на CPU в R32F-текстуре,
 * шейдер берёт их texelFetch-ом. Старый путь (pre-G05): exp() в шейдере
 * на каждом тапе + деление на сумму. Оба пути прогоняются на ОДНОМ и том
 * же захвате бэкбуфера, результаты сравниваются попиксельно (допуск
 * 2/255 на округление и порядок суммирования), проходы таймятся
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

static const int BENCH_RADII[] = { 8, 32, 128, 512 };

static const GLchar *vertex_src =
	"#version 330 core\n"
	"out vec2 uv;\n"
	"void main(){ vec2 p=vec2((gl_VertexID & 1), (gl_VertexID >> 1));"
	"uv=p; gl_Position=vec4(p*2.0-1.0,0.0,1.0); }\n";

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
 * текущий draw-фреймбуфер (бэкбуфер), и без восстановления девайс на
 * следующем радиусе захватил бы контаминированную картинку. */
static void draw_checkerboard(void) {
	glEnable(GL_SCISSOR_TEST);
	for (int cy = 0; cy < 8; cy++) {
		for (int cx = 0; cx < 8; cx++) {
			glScissor(cx * 64, cy * 64, 64, 64);
			float shade = ((cx + cy) % 4) / 3.0f;
			glClearColor(0.15f + 0.6f * shade, 0.8f - 0.5f * shade, 0.3f + 0.4f * shade, 1.0f);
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

static int cmp_u64(const void *a, const void *b) {
	GLuint64 x = *(const GLuint64 *)a, y = *(const GLuint64 *)b;
	return (x > y) - (x < y);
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
	for (size_t c = 0; c < sizeof(BENCH_RADII) / sizeof(BENCH_RADII[0]); c++) {
		int radius = BENCH_RADII[c];
		int comparable = radius <= 192; /* статический потолок pre-G04 в старом шейдере */
		FormaGaussianBounds marker = { { 128.0f, 128.0f, 256.0f, 256.0f }, (float)radius, 2.0f };
		FormaGaussianRect clip = { 0.0f, 0.0f, (float)FB, (float)FB };
		FormaGaussianScale scale = { 1.0f, 1.0f };

		GLuint q_begin = 0, q_end = 0;
		glGenQueries(1, &q_begin);
		glGenQueries(1, &q_end);
		draw_checkerboard();
		glQueryCounter(q_begin, GL_TIMESTAMP);
		forma_gaussian_gl_render(&dev, &marker, clip, scale, FB, FB);
		glQueryCounter(q_end, GL_TIMESTAMP);
		GLuint64 stamp_end = 0, stamp_begin = 0;
		glGetQueryObjectui64v(q_end, GL_QUERY_RESULT, &stamp_end);
		glGetQueryObjectui64v(q_begin, GL_QUERY_RESULT, &stamp_begin);
		GLuint64 e2e_elapsed = stamp_end - stamp_begin;
		glDeleteQueries(1, &q_begin);
		glDeleteQueries(1, &q_end);
		{
			GLenum err = glGetError();
			if (err) fprintf(stderr, "GL error 0x%x after device render radius %d\n", err, radius);
		}

		/* Регион как в render(): маркер + ореол, зажатый в бэкбуфер. */
		int x0 = 128 - radius < 0 ? 0 : 128 - radius, y0 = x0;
		int x1 = 384 + radius > FB ? FB : 384 + radius, y1 = x1;
		int w = x1 - x0, h = y1 - y0;

		/* Чтение production-результата (текстура 0, вертикаль записала A). */
		unsigned char *got = malloc((size_t)w * h * 4);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo_work);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dev.blur_textures[0], 0);
		glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, got);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);

		int maxdiff = -1;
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
			glUniform1i(glGetUniformLocation(old_prog, "premultiplied_input"), 0);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, t0);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t0, 0);
			glUniform2f(glGetUniformLocation(old_prog, "direction"), 0.0f, 1.0f);
			glUniform1i(glGetUniformLocation(old_prog, "premultiplied_input"), 1);
			glBindTexture(GL_TEXTURE_2D, t1);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
			/* t0 содержит результат вертикального прохода, как production. */
			unsigned char *want = malloc((size_t)w * h * 4);
			glBindFramebuffer(GL_FRAMEBUFFER, fbo_work);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t0, 0);
			glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, want);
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
					glUniform1i(glGetUniformLocation(old_prog, "premultiplied_input"), pass == 0 ? 0 : 1);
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
			maxdiff = 0;
			for (size_t i = 0; i < (size_t)w * h * 4; i++) {
				int d = got[i] - want[i];
				if (d < 0) d = -d;
				if (d > maxdiff) maxdiff = d;
			}
			free(want);
			glDeleteTextures(1, &t0);
			glDeleteTextures(1, &t1);
			if (maxdiff > 2) {
				fprintf(stderr, "radius %d: visual mismatch maxdiff=%d\n", radius, maxdiff);
				code |= 8;
			}
		}

		/* Новый путь, проходы: dev.blur_prog + весовая текстура production
		 * (e2e уже залил веса для этого радиуса). tn0 <- захват эталона. */
		GLuint tn0 = make_texture_2d(w, h), tn1 = make_texture_2d(w, h);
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
				glUniform1i(dev.blur_premultiplied_input, pass == 0 ? 0 : 1);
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
			printf("radius=%4d region=%dx%d e2e=%6.3f ms | old pair min=%7.3f med=%7.3f ms | new pair min=%7.3f med=%7.3f ms | speedup=%4.2fx | maxdiff=%d | %.1fM px-samples/pair\n",
				radius, w, h, (double)e2e_elapsed / 1e6,
				(double)old_min / 1e6, (double)old_med / 1e6,
				(double)new_min / 1e6, (double)new_med / 1e6,
				old_med ? (double)old_med / (double)new_med : 0.0,
				maxdiff, pixels / 1e6);
		else
			printf("radius=%4d region=%dx%d e2e=%6.3f ms | old pair n/a (pre-G04 cap)     | new pair min=%7.3f med=%7.3f ms | maxdiff=n/a | %.1fM px-samples/pair\n",
				radius, w, h, (double)e2e_elapsed / 1e6,
				(double)new_min / 1e6, (double)new_med / 1e6, pixels / 1e6);

		free(got);
	}

	if (!code) {
		printf("OK new weight-texture path visually equivalent to pre-G05 path (tolerance 2/255)\n");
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
