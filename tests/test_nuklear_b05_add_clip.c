/* B05: nk_draw_list_add_clip не создаёт команд для тождественных переходов.
 * 1) повторный add_clip с тем же клипом продолжают текущую команду;
 * 2) смена клипа на непустой команде пушит, а на пустой - перенимает клип
 *    вместо цепочки пустых команд;
 * 3) геометрия попадает в команду с тем clip_rect, который был активен при
 *    её записи;
 * 4) push_image/add_image: смена текстуры создаёт переход, пустая
 *    image-команда переннимает клип (поведение push_image не менялось).
 *
 * usage: test_nuklear_b05_add_clip
 * exit: 0 = pass, >0 = число упавших проверок
 */
#define NK_IMPLEMENTATION
#include "nuklear_config.h"
#include "nuklear.h"

#include <stdio.h>
#include <string.h>

static struct nk_buffer cmds, vertices, elements;
static struct nk_draw_list list;
static struct nk_convert_config cfg;

static const struct nk_draw_vertex_layout_element layout[] = {
	{ NK_VERTEX_POSITION, NK_FORMAT_FLOAT, 0 },
	{ NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, 8 },
	{ NK_VERTEX_COLOR, NK_FORMAT_RGBA32, 16 },
	{ NK_VERTEX_LAYOUT_END }
};

typedef struct {
	float pos[2];
	float uv[2];
	nk_uint color;
} v5;

static void fixture(void) {
	memset(&cfg, 0, sizeof(cfg));
	cfg.global_alpha = 1.0f;
	cfg.line_AA = NK_ANTI_ALIASING_OFF;
	cfg.shape_AA = NK_ANTI_ALIASING_OFF;
	cfg.circle_segment_count = 12;
	cfg.arc_segment_count = 12;
	cfg.curve_segment_count = 12;
	cfg.vertex_size = sizeof(v5);
	cfg.vertex_layout = layout;

	nk_buffer_init_default(&cmds);
	nk_buffer_init_default(&vertices);
	nk_buffer_init_default(&elements);
	nk_draw_list_init(&list);
	nk_draw_list_setup(&list, &cfg, &cmds, &vertices, &elements,
		NK_ANTI_ALIASING_OFF, NK_ANTI_ALIASING_OFF);
}

static void draw_quad(void) {
	nk_draw_list_fill_rect(&list, nk_rect(10, 10, 40, 40), nk_rgb(255, 255, 255), 0.0f);
}

static const struct nk_draw_command *cmd_at(unsigned back_index) {
	/* BACK-регион растёт вниз: первая команда - по наивысшему адресу, newest -
	 * по самому низкому. Арифметика как в nk_draw_list_command_last, дальше
	 * шаг от newest в сторону oldest. */
	void *memory = nk_buffer_memory(&cmds);
	nk_size size = nk_buffer_total(&cmds);
	struct nk_draw_command *oldest = nk_ptr_add(struct nk_draw_command, memory, size - list.cmd_offset);
	return oldest - (list.cmd_count - 1) + back_index;
}

static int expect(const char *label, int cond) {
	if (!cond) {
		printf("b05 %s: FAIL\n", label);
		return 1;
	}
	printf("b05 %s: ok\n", label);
	return 0;
}

int main(void) {
	int fails = 0;

	fixture();

	/* 1) первый add_clip создаёт команду; повторный с тем же клипом - нет */
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 100, 100));
	draw_quad();
	unsigned quad_elems = cmd_at(0)->elem_count;
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 100, 100));
	draw_quad();
	fails += expect("same-clip-no-new-command", list.cmd_count == 1);
	fails += expect("same-clip-geometry-accumulates", cmd_at(0)->elem_count == 2 * quad_elems);
	fails += expect("same-clip-attribution", cmd_at(0)->clip_rect.x == 0 && cmd_at(0)->clip_rect.w == 100);

	/* 2) смена клипа на непустой команде пушит; переход на ПУСТОЙ -
	 * перенимает клип без новой команды */
	unsigned nonempty_cmds = list.cmd_count;
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 50, 50));
	fails += expect("clip-change-pushes-command", list.cmd_count == nonempty_cmds + 1);
	nk_draw_list_add_clip(&list, nk_rect(50, 0, 50, 50)); /* команда ещё пуста */
	fails += expect("empty-adopt-no-new-command", list.cmd_count == nonempty_cmds + 1);
	fails += expect("empty-adopt-clip-updated",
		cmd_at(0)->clip_rect.x == 50 && cmd_at(0)->clip_rect.w == 50);
	draw_quad();
	/* геометрия после принятия клипа - в той же команде с новым клипом */
	fails += expect("geometry-after-adopt-same-command", list.cmd_count == nonempty_cmds + 1);
	fails += expect("geometry-after-adopt-attribution", cmd_at(0)->elem_count == quad_elems);

	/* 3) геометрия расходится по командам согласно истории переходов */
	unsigned before = list.cmd_count;
	unsigned prev_elems = cmd_at(0)->elem_count;
	nk_draw_list_add_clip(&list, nk_rect(25, 25, 25, 25));
	fails += expect("clip-change-pushes-command-2", list.cmd_count == before + 1);
	draw_quad();
	fails += expect("clip-change-geometry-in-new-command",
		cmd_at(0)->elem_count == quad_elems && cmd_at(1)->elem_count == prev_elems);

	/* 4) attribution: клипы команд соответствуют истории переходов */
	fails += expect("attribution-last", cmd_at(0)->clip_rect.x == 25 && cmd_at(0)->clip_rect.y == 25);
	fails += expect("attribution-mid", cmd_at(1)->clip_rect.x == 50);

	/* 4) смена текстуры создаёт переход на непустой команде */
	unsigned cmds_before_tex = list.cmd_count;
	struct nk_image img;
	memset(&img, 0, sizeof(img));
	img.handle = nk_handle_id(42);
	img.w = 10;
	img.h = 10;
	nk_draw_list_add_image(&list, img, nk_rect(0, 0, 10, 10), nk_rgb(255, 255, 255));
	fails += expect("texture-change-pushes-command", list.cmd_count == cmds_before_tex + 1);
	/* add_image рисует квад, поэтому команда с новой текстурой непуста */
	fails += expect("texture-change-geometry-in-new-command", cmd_at(0)->elem_count == quad_elems);

	/* 5) push_image без геометрии оставляет пустую команду; add_clip с новым
	 * клипом перенимает её (текстура сохраняется) */
	unsigned cmds_before_push = list.cmd_count;
	nk_draw_list_push_image(&list, nk_handle_id(7));
	fails += expect("push-image-creates-empty-command", list.cmd_count == cmds_before_push + 1);
	unsigned cmds_before_adopt = list.cmd_count;
	nk_draw_list_add_clip(&list, nk_rect(0, 0, 5, 5));
	fails += expect("image-empty-adopt", list.cmd_count == cmds_before_adopt);
	fails += expect("image-empty-adopt-clip", cmd_at(0)->clip_rect.w == 5 && cmd_at(0)->clip_rect.h == 5);
	draw_quad();
	fails += expect("geometry-after-image-adopt-same-command", list.cmd_count == cmds_before_adopt);

	if (fails) {
		printf("test_nuklear_b05_add_clip: FAILED (%d)\n", fails);
		return 10 + fails;
	}
	printf("test_nuklear_b05_add_clip: PASS\n");
	return 0;
}
