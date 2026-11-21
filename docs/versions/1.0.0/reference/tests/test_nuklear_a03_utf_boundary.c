/* A03: запрос следующего глифа в nk_draw_list_add_text обязан ограничиваться
 * оставшейся длиной строки. Прежняя версия звала nk_utf_decode с константным
 * NK_UTF_SIZE, и запрос ровно на границе буфера читал байты за его концом.
 *
 * Поведенческой разницы нет (результат декодирования границы в цикл не
 * попадает), поэтому перечит читается детерминированно: строка размещается
 * вплотную к концу страницы, следующая страница делается PAGE_NOACCESS.
 * Прежний код ловил AV при декодировании за границей, исправный проходит.
 * Дополнительно проверяются счётчики глифов: len короче буфера рисует
 * ровно len байтов ввода, многобайтовые последовательности дают один квад.
 *
 * usage: test_nuklear_a03_utf_boundary
 * exit: 0 = pass, >0 = номер упавшей проверки
 */
/* -std=c17 (CMAKE_C_EXTENSIONS OFF) на glibc прячет POSIX-объявления:
 * без _DEFAULT_SOURCE нет sysconf/mmap/mprotect/MAP_ANONYMOUS. */
#if !defined(_WIN32)
#define _DEFAULT_SOURCE
#endif

#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <sys/mman.h>
#endif

struct test_vertex {
	float position[2];
	float uv[2];
	nk_byte col[4];
};

static void stub_query(nk_handle handle, float height, struct nk_user_font_glyph *glyph,
	nk_rune codepoint, nk_rune next) {
	(void)handle; (void)height; (void)next; (void)codepoint;
	glyph->uv[0] = nk_vec2(0.0f, 0.0f);
	glyph->uv[1] = nk_vec2(1.0f, 1.0f);
	glyph->offset = nk_vec2(0.0f, 0.0f);
	glyph->width = 8.0f;
	glyph->height = 10.0f;
	glyph->xadvance = 8.4f;
}

static struct nk_user_font stub_font;
static struct nk_buffer cmds, verts, elems;
static struct nk_draw_list list;

static void fill_convert_config(struct nk_convert_config *config) {
	static const struct nk_draw_vertex_layout_element vertex_layout[] = {
		{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, NK_OFFSETOF(struct test_vertex, position) },
		{ NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, NK_OFFSETOF(struct test_vertex, uv) },
		{ NK_VERTEX_COLOR, NK_FORMAT_R8G8B8A8, NK_OFFSETOF(struct test_vertex, col) },
		{ NK_VERTEX_LAYOUT_END }
	};
	memset(config, 0, sizeof(*config));
	config->vertex_layout = vertex_layout;
	config->vertex_size = sizeof(struct test_vertex);
	config->vertex_alignment = NK_ALIGNOF(struct test_vertex);
	config->tex_null.texture = nk_handle_id(0);
	config->tex_null.uv = nk_vec2(0.0f, 0.0f);
	config->circle_segment_count = 32;
	config->curve_segment_count = 32;
	config->arc_segment_count = 32;
	config->global_alpha = 1.0f;
	config->shape_AA = NK_ANTI_ALIASING_OFF;
	config->line_AA = NK_ANTI_ALIASING_OFF;
}

/* Рисует текст в draw list; возвращает число вершин, проверяя их конечность. */
static int draw_text_and_count(const char *text, int len) {
	struct nk_convert_config config;
	nk_size used;
	nk_size i;
	int count;

	fill_convert_config(&config);
	nk_buffer_reset(&cmds, NK_BUFFER_FRONT);
	nk_buffer_reset(&verts, NK_BUFFER_FRONT);
	nk_buffer_reset(&elems, NK_BUFFER_FRONT);
	nk_draw_list_init(&list);
	nk_draw_list_setup(&list, &config, &cmds, &verts, &elems,
		NK_ANTI_ALIASING_OFF, NK_ANTI_ALIASING_OFF);
	list.clip_rect = nk_rect(0.0f, 0.0f, 200.0f, 100.0f);

	nk_draw_list_add_text(&list, &stub_font, nk_rect(10.0f, 20.0f, 100.0f, 14.0f),
		text, len, 14.0f, nk_rgba(255, 255, 255, 255));

	used = verts.allocated;
	if (used % sizeof(struct test_vertex)) return -1;
	count = (int)(used / sizeof(struct test_vertex));
	for (i = 0; i < (nk_size)count; i++) {
		const struct test_vertex *v =
			(const struct test_vertex *)((const nk_byte *)verts.memory.ptr +
				i * sizeof(struct test_vertex));
		if (!(v->position[0] == v->position[0]) ||
			!(v->position[1] == v->position[1])) return -2;
	}
	return count;
}

int main(void) {
	int rc;
#ifdef _WIN32
	SYSTEM_INFO si;
	BYTE *mem;
	BYTE *guard;
	BYTE *boundary;
	DWORD old_protect;
#else
	size_t page;
	unsigned char *mem;
	unsigned char *guard;
	unsigned char *boundary;
#endif

	stub_font.query = stub_query;
	stub_font.height = 14.0f;
	stub_font.texture = nk_handle_id(1);

	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&verts);
	nk_buffer_init_default(&elems);

	/* --- страница-страж: строка вплотную к концу страницы --------------- */
#ifdef _WIN32
	GetSystemInfo(&si);
	mem = (BYTE *)VirtualAlloc(NULL, si.dwPageSize * 2,
		MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
	if (!mem) return 10;
	guard = mem + si.dwPageSize;
	if (!VirtualProtect(guard, si.dwPageSize, PAGE_NOACCESS, &old_protect)) {
		VirtualFree(mem, 0, MEM_RELEASE);
		return 11;
	}
	boundary = mem + si.dwPageSize;
#else
	{
		long ps = sysconf(_SC_PAGESIZE);
		page = (ps > 0) ? (size_t)ps : 4096;
		mem = (unsigned char *)mmap(NULL, page * 2, PROT_READ | PROT_WRITE,
			MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (mem == MAP_FAILED) return 10;
		guard = mem + page;
		if (mprotect(guard, page, PROT_NONE) != 0) {
			munmap(mem, page * 2);
			return 11;
		}
		boundary = mem + page;
	}
#endif

	/* 'A' последним байтом страницы; len=1 */
	boundary[-1] = 'A';
	rc = draw_text_and_count((const char *)(boundary - 1), 1);
	if (rc != 4) {
		printf("a03 guard 'A': FAIL vertices=%d expected 4 (AV => старый код перечитал)\n", rc);
		return 20;
	}
	/* 2-байтовая UTF-8 последовательность целиком последними байтами */
	boundary[-2] = (unsigned char)0xC3;
	boundary[-1] = (unsigned char)0xA9;
	rc = draw_text_and_count((const char *)(boundary - 2), 2);
	if (rc != 4) {
		printf("a03 guard utf8-2: FAIL vertices=%d expected 4\n", rc);
		return 21;
	}
	/* обрезанный lead 'A' + 0xC3: второй байт - последний на странице */
	boundary[-2] = 'A';
	boundary[-1] = (unsigned char)0xC3;
	rc = draw_text_and_count((const char *)(boundary - 2), 2);
	if (rc != 4) {
		printf("a03 guard truncated: FAIL vertices=%d expected 4\n", rc);
		return 22;
	}

#ifdef _WIN32
	VirtualProtect(guard, si.dwPageSize, PAGE_READWRITE, &old_protect);
	VirtualFree(mem, 0, MEM_RELEASE);
#else
	mprotect(guard, page, PROT_READ | PROT_WRITE);
	munmap(mem, page * 2);
#endif

	/* --- обычные счётчики глифов --------------------------------------- */
	{
		char buf[8];
		memset(buf, 0, sizeof(buf));
		buf[0] = 'A';
		buf[1] = 'B';
		rc = draw_text_and_count(buf, 2);
		if (rc != 8) {
			printf("a03 'AB' len=2: FAIL vertices=%d expected 8\n", rc);
			return 30;
		}
		rc = draw_text_and_count(buf, 1);
		if (rc != 4) {
			printf("a03 'AB' len=1: FAIL vertices=%d expected 4\n", rc);
			return 31;
		}
		/* len больше фактических байтов не допускается: nk_utf_decode
		 * обрежется по len, а лишние байты буфера не читаются */
		memset(buf, 0x41, sizeof(buf)); /* 'A'... */
		buf[6] = 'Z';
		rc = draw_text_and_count(buf, 6);
		if (rc != 24) {
			printf("a03 six glyphs: FAIL vertices=%d expected 24\n", rc);
			return 32;
		}
	}

	nk_buffer_free(&cmds);
	nk_buffer_free(&verts);
	nk_buffer_free(&elems);
	printf("test_nuklear_a03_utf_boundary: PASS\n");
	return 0;
}
