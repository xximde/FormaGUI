#include <math.h>
#include <stdio.h>

#include <forma/forma.h>
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include "core/object/forma_object_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

/*
 * Регрессия вертикального scroll extent прокручиваемого Box (forma_box.c)
 * под управлением прокрутки FormaGUI (этап 2).
 *
 * Геометрия: extent = content относительно layout space, viewport.y =
 * bounds.h - 2*padding (ведущая строка group_padding + нижний padding),
 * viewport.x = bounds.w (group_padding запечён в bounds). При переполнении
 * собственная полоса (10 px, style.window.scrollbar_size) резервируется
 * со второго кадра: viewport соответствующей оси ужимается на толщину.
 *
 * Инвариант: на максимальной прокрутке нижний край последнего элемента
 * отстоит от нижней границы group (bounds.y + bounds.h) ровно на padding;
 * при помещении контента в viewport (content <= bounds.h - 2*padding)
 * прокрутка отсутствует при любом padding, включая 0.
 *
 * Offset инъецируется прямой записью в FormaScrollState контейнера
 * (forma_box_scroll, внутренний тестовый доступ): логический offset —
 * источник истины, enter() синхронизирует native-представление до
 * открытия group, поэтому инъекция видима в первом же кадре. Offset
 * больше scroll_max клампится в leave() и виден со второго кадра.
 *
 * Hit regions клипятся областью видимости (forma_widget.c), поэтому строки,
 * полностью ушедшие за viewport, не регистрируются; проверки последней
 * строки выполняются поиском по rect, а не по фиксированному индексу.
 */

#define WINDOW_SIZE 600.0f
#define SCROLLER_HEIGHT 350.0f
/* Нижняя граница group по вертикали: bounds.h = полный slot (NO_SCROLLBAR
 * не резервирует footer). На максимальной прокрутке низ последнего элемента
 * равен VIEWPORT_BOTTOM - padding. */
#define VIEWPORT_BOTTOM SCROLLER_HEIGHT
#define ROW_HEIGHT 50.0f
/* Толщина собственной полосы FormaGUI (style.window.scrollbar_size.x).
 * Полоса резервируется со второго кадра после появления overflow, поэтому
 * проверки первого кадра используют базовую ширину строк, а кадры после
 * прокрутки — forma_test_row_width_scrolled. */
#define SCROLLBAR_THICKNESS 10.0f

typedef struct {
	FormaWindow *window;
	FormaWidget *root;
	FormaWidget *scroller;
	FormaWidget *rows[20];
	int row_count;
} Scene;

static FormaWindow *forma_test_window(void) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string("FormaGUI Box scroll padding regression"), .width = 600, .height = 600
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static void forma_test_inject_offset(FormaWidget *scroller, float offset_y) {
	FormaScrollState *state = forma_box_scroll(scroller);
	state->offset.y = offset_y;
}

static bool scene_build(Scene *scene, float padding, float spacing, int rows, float row_height) {
	*scene = (Scene){0};
	scene->window = forma_test_window();
	if (!scene->window) return false;
	scene->root = forma_box_create(scene->window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	scene->scroller = forma_box_create(scene->window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_HEIGHT),
		.padding = forma_padding(padding), .spacing = forma_spacing(spacing),
		.scrollable = forma_bool(true)
	));
	if (!scene->root || !scene->scroller ||
		!forma_window_set_root(scene->window, scene->root) ||
		!forma_widget_add(scene->root, scene->scroller)) return false;
	for (int i = 0; i < rows; i++) {
		scene->rows[i] = forma_button_create(scene->window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(row_height)
		));
		if (!scene->rows[i] || !forma_widget_add(scene->scroller, scene->rows[i])) return false;
	}
	scene->row_count = rows;
	return true;
}

static void scene_destroy(Scene *scene) {
	if (scene->window) forma_window_destroy(scene->window);
	*scene = (Scene){0};
}

static const FormaPlatformHitRegion *forma_test_find_region(const FormaWindow *window, float x, float y, float width, float height, float eps) {
	for (size_t i = 0; i < window->hit_region_count; i++) {
		const FormaPlatformHitRegion *region = &window->hit_regions[i];
		if (fabsf(region->x - x) <= eps && fabsf(region->y - y) <= eps &&
			fabsf(region->width - width) <= eps && fabsf(region->height - height) <= eps) return region;
	}
	return NULL;
}

/* Ширина cross-FILL строки внутри scroller с padding P: padding запечён в
 * bounds; базовый кадр (полоса ещё не зарезервирована) — весь viewport. */
static float forma_test_row_width(float padding) {
	return WINDOW_SIZE - 2.0f * padding;
}

/* Ширина строки в кадрах с активной вертикальной полосой (overflow):
 * viewport.x ужат на толщину полосы. */
static float forma_test_row_width_scrolled(float padding) {
	return WINDOW_SIZE - 2.0f * padding - SCROLLBAR_THICKNESS;
}

/*
 * Матрица padding x spacing при 20 строках (переполнение).
 * scroll_max = content - viewport = content - (350 - 2*padding); на нём
 * последний элемент упирается низом в VIEWPORT_BOTTOM - padding.
 */
static int test_matrix(void) {
	static const float paddings[] = {0.0f, 5.0f, 10.0f, 20.0f, 40.0f};
	static const float spacings[] = {0.0f, 10.0f};
	const int rows = 20;

	for (int p = 0; p < 5; p++) {
		for (int s = 0; s < 2; s++) {
			float padding = paddings[p];
			float spacing = spacings[s];
			float content = rows * ROW_HEIGHT + spacing * (float)(rows - 1);
			float scroll_max = content - (SCROLLER_HEIGHT - padding * 2.0f);
			float row_width = forma_test_row_width(padding);
			float scrolled_width = forma_test_row_width_scrolled(padding);
			float last_top = padding + content - ROW_HEIGHT - scroll_max;
			float last_bottom = last_top + ROW_HEIGHT;

			Scene scene;
			if (!scene_build(&scene, padding, spacing, rows, ROW_HEIGHT)) { scene_destroy(&scene); return 11; }

			forma_window_render(scene.window);
			if (scene.window->hit_region_count < 3 ||
				scene.window->hit_regions[2].x != padding || scene.window->hit_regions[2].y != padding ||
				scene.window->hit_regions[2].width != row_width) {
				fprintf(stderr, "matrix p=%.1f s=%.1f: base row0 wrong (count=%zu x=%.2f y=%.2f w=%.2f expected x=%.1f y=%.1f w=%.1f)\n",
					padding, spacing, scene.window->hit_region_count,
					scene.window->hit_regions[2].x, scene.window->hit_regions[2].y, scene.window->hit_regions[2].width,
					padding, padding, row_width);
				scene_destroy(&scene);
				return 12;
			}
			if (scroll_max <= 0.0f) { scene_destroy(&scene); return 13; }

			forma_test_inject_offset(scene.scroller, scroll_max);
			forma_window_render(scene.window);

			if (last_top < 0.0f || last_bottom != VIEWPORT_BOTTOM - padding ||
				!forma_test_find_region(scene.window, padding, last_top, scrolled_width, ROW_HEIGHT, 0.0f)) {
				fprintf(stderr, "matrix p=%.1f s=%.1f: last row at scroll_max %.0f wrong (bottom=%.2f expected %.2f top=%.2f)\n",
					padding, spacing, scroll_max, last_bottom, VIEWPORT_BOTTOM - padding, last_top);
				scene_destroy(&scene);
				return 14;
			}

			forma_window_render(scene.window);
			if (!forma_test_find_region(scene.window, padding, last_top, scrolled_width, ROW_HEIGHT, 0.0f)) {
				fprintf(stderr, "matrix p=%.1f s=%.1f: last row drifted in the next frame\n", padding, spacing);
				scene_destroy(&scene);
				return 15;
			}
			scene_destroy(&scene);
		}
	}
	return 0;
}

/*
 * Точное совпадение content с available: 6*50 + 5*6 = 330 =
 * 350 - 2*10(pad). Прокрутки нет; инъецированный offset стирается.
 */
static int test_exact_fit(void) {
	Scene scene;
	if (!scene_build(&scene, 10.0f, 6.0f, 6, ROW_HEIGHT)) { scene_destroy(&scene); return 31; }

	forma_window_render(scene.window);
	if (scene.window->hit_region_count != 8) {
		fprintf(stderr, "exact fit: base count=%zu expected 8\n", scene.window->hit_region_count);
		scene_destroy(&scene);
		return 32;
	}
	for (int i = 0; i < 6; i++) {
		if (scene.window->hit_regions[2 + i].y != 10.0f + (float)i * 56.0f) {
			fprintf(stderr, "exact fit: base row %d y=%.2f\n", i, scene.window->hit_regions[2 + i].y);
			scene_destroy(&scene);
			return 33;
		}
	}

	forma_test_inject_offset(scene.scroller, 100.0f);
	forma_window_render(scene.window); /* raw placement со смещением */
	forma_window_render(scene.window); /* offset стёрт: target > scroll_max */
	if (scene.window->hit_region_count != 8) { scene_destroy(&scene); return 34; }
	for (int i = 0; i < 6; i++) {
		if (scene.window->hit_regions[2 + i].y != 10.0f + (float)i * 56.0f) {
			fprintf(stderr, "exact fit: row %d y=%.2f after wiped offset\n", i, scene.window->hit_regions[2 + i].y);
			scene_destroy(&scene);
			return 35;
		}
	}
	scene_destroy(&scene);
	return 0;
}

/* Небольшое переполнение: scroll_max = 320 - (350 - 40) = 10. */
static int test_slight_overflow(void) {
	Scene scene;
	if (!scene_build(&scene, 20.0f, 4.0f, 6, ROW_HEIGHT)) { scene_destroy(&scene); return 41; }

	/* Базовый кадр устанавливает scroll_max; без него sync_native клампит
	 * инъекцию по нулевому (ещё не измеренному) пределу. */
	forma_window_render(scene.window);
	if (scene.window->hit_region_count != 8) {
		scene_destroy(&scene);
		return 42;
	}
	forma_test_inject_offset(scene.scroller, 10.0f);
	forma_window_render(scene.window);
	if (scene.window->hit_region_count != 8) {
		fprintf(stderr, "slight overflow: count=%zu expected 8\n", scene.window->hit_region_count);
		scene_destroy(&scene);
		return 42;
	}
	for (int i = 0; i < 6; i++) {
		if (scene.window->hit_regions[2 + i].y != 10.0f + (float)i * 54.0f) {
			fprintf(stderr, "slight overflow: row %d y=%.2f expected %.2f\n",
				i, scene.window->hit_regions[2 + i].y, 10.0f + (float)i * 54.0f);
			scene_destroy(&scene);
			return 43;
		}
	}
	if (scene.window->hit_regions[7].y + ROW_HEIGHT != VIEWPORT_BOTTOM - 20.0f) {
		scene_destroy(&scene);
		return 44;
	}
	forma_window_render(scene.window);
	if (scene.window->hit_region_count != 8 || scene.window->hit_regions[7].y + ROW_HEIGHT != VIEWPORT_BOTTOM - 20.0f) {
		scene_destroy(&scene);
		return 45;
	}
	scene_destroy(&scene);
	return 0;
}

/* Одна строка: content 50 < available 330, прокрутки нет. */
static int test_single_row(void) {
	Scene scene;
	if (!scene_build(&scene, 10.0f, 0.0f, 1, ROW_HEIGHT)) { scene_destroy(&scene); return 51; }

	forma_window_render(scene.window);
	if (scene.window->hit_region_count != 3 || scene.window->hit_regions[2].y != 10.0f) {
		scene_destroy(&scene);
		return 52;
	}
	forma_test_inject_offset(scene.scroller, 500.0f);
	forma_window_render(scene.window);
	forma_window_render(scene.window);
	if (scene.window->hit_region_count != 3 || scene.window->hit_regions[2].y != 10.0f) {
		scene_destroy(&scene);
		return 53;
	}
	scene_destroy(&scene);
	return 0;
}

/* Пустой scroller: только root и сам scroller, без прокрутки и падений. */
static int test_empty(void) {
	Scene scene;
	if (!scene_build(&scene, 10.0f, 0.0f, 0, ROW_HEIGHT)) { scene_destroy(&scene); return 61; }

	forma_window_render(scene.window);
	if (scene.window->hit_region_count != 2) { scene_destroy(&scene); return 62; }
	forma_window_render(scene.window);
	if (scene.window->hit_region_count != 2) { scene_destroy(&scene); return 63; }
	scene_destroy(&scene);
	return 0;
}

/*
 * Изменение высоты Box: 350 -> 500. Пересчёт scroll_max (690 -> 540) следует
 * за новым viewport (330 -> 480), последний низ = bounds_bottom - padding.
 */
static int test_height_change(void) {
	Scene scene;
	if (!scene_build(&scene, 20.0f, 0.0f, 20, ROW_HEIGHT)) { scene_destroy(&scene); return 71; }

	/* Базовый кадр устанавливает scroll_max до инъекции. */
	forma_window_render(scene.window);
	forma_test_inject_offset(scene.scroller, 690.0f); /* 1000 - (350 - 40) */
	forma_window_render(scene.window);
	if (!forma_test_find_region(scene.window, 20.0f, 280.0f, forma_test_row_width_scrolled(20.0f), ROW_HEIGHT, 0.0f)) {
		scene_destroy(&scene);
		return 72;
	}

	if (!forma_box_set(scene.scroller, forma_box_config(.size.height = forma_size_fixed(500.0f)))) {
		scene_destroy(&scene);
		return 73;
	}
	forma_test_inject_offset(scene.scroller, 540.0f); /* 1000 - (500 - 40) */
	forma_window_render(scene.window);
	if (!forma_test_find_region(scene.window, 20.0f, 430.0f, forma_test_row_width_scrolled(20.0f), ROW_HEIGHT, 0.0f)) {
		fprintf(stderr, "height change 500: last row bottom=%.2f expected 480\n",
			scene.window->hit_region_count ? scene.window->hit_regions[scene.window->hit_region_count - 1].y + ROW_HEIGHT : 0.0f);
		scene_destroy(&scene);
		return 74;
	}
	forma_window_render(scene.window);
	if (!forma_test_find_region(scene.window, 20.0f, 430.0f, forma_test_row_width_scrolled(20.0f), ROW_HEIGHT, 0.0f)) {
		scene_destroy(&scene);
		return 75;
	}
	scene_destroy(&scene);
	return 0;
}

/*
 * Вложенность: scrollable Box в scrollable Box. При outer offset 50 slot
 * inner смещён на y = 10 + 0 - 50 = -40; origin inner = -40 + 5 = -35,
 * последняя строка (layout 495..535) при offset 245 даёт экран 215..255,
 * низ 255 = clip bottom (-40 + 300) - 5.
 */
static int test_nested(void) {
	FormaWindow *window = forma_test_window();
	if (!window) return 81;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *outer = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(10.0f), .spacing = forma_spacing(10.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *inner = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(300.0f),
		.padding = forma_padding(5.0f), .spacing = forma_spacing(5.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *inner_rows[12] = {0};
	FormaWidget *fillers[6] = {0};
	if (!root || !outer || !inner || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, outer) || !forma_widget_add(outer, inner)) {
		forma_window_destroy(window);
		return 82;
	}
	for (int i = 0; i < 12; i++) {
		inner_rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(40.0f)
		));
		if (!inner_rows[i] || !forma_widget_add(inner, inner_rows[i])) {
			forma_window_destroy(window);
			return 82;
		}
	}
	for (int i = 0; i < 6; i++) {
		fillers[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("F"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(60.0f)
		));
		if (!fillers[i] || !forma_widget_add(outer, fillers[i])) {
			forma_window_destroy(window);
			return 82;
		}
	}

	forma_window_render(window);
	forma_box_scroll(outer)->offset.y = 50.0f;
	forma_box_scroll(inner)->offset.y = 5000.0f;
	forma_window_render(window);
	forma_window_render(window); /* LAY-12: 5000 клампится к scroll_max =
	                                * (535 + 5 trailing pad) - 290 = 250 */

	/* Последняя строка inner: x=15, w = 600-2*10-10(полоса outer)
	 * -10(полоса inner)-2*5 = 550. LAY-12: extent включает нижний padding,
	 * поэтому в конце прокрутки строка встаёт на 5px выше (y=210, h=40),
	 * а зазор pad_bottom виден под ней. Полосы резервируются со второго
	 * кадра. */
	if (!forma_test_find_region(window, 15.0f, 210.0f, 550.0f, 40.0f, 0.0f)) {
		fprintf(stderr, "nested: inner last row (210..250) not found (count=%zu)\n", window->hit_region_count);
		forma_window_destroy(window);
		return 83;
	}
	/* Первый filler outer: y = 10 + (300+10) - 50 = 270, w = 600-2*10-10 = 570. */
	if (!forma_test_find_region(window, 10.0f, 270.0f, 570.0f, 60.0f, 0.0f)) {
		forma_window_destroy(window);
		return 84;
	}
	forma_window_render(window);
	if (!forma_test_find_region(window, 15.0f, 210.0f, 550.0f, 40.0f, 0.0f)) {
		forma_window_destroy(window);
		return 85;
	}
	forma_window_destroy(window);
	return 0;
}

/*
 * Широкий ребёнок: горизонтальное переполнение (viewport.x = bounds.w) не
 * меняет вертикальную геометрию; footer под scrollable-флаг больше не
 * резервируется, вертикальный viewport занимает весь slot минус padding.
 */
static int test_wide_child(void) {
	FormaWindow *window = forma_test_window();
	if (!window) return 91;
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	FormaWidget *scroller = forma_box_create(window, forma_box_config(
		.direction = FORMA_DIRECTION_VERTICAL,
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(SCROLLER_HEIGHT),
		.padding = forma_padding(10.0f), .spacing = forma_spacing(0.0f),
		.scrollable = forma_bool(true)
	));
	FormaWidget *wide = forma_button_create(window, forma_button_config(
		.text = forma_string("W"), .size.width = forma_size_fixed(700.0f), .size.height = forma_size_fixed(ROW_HEIGHT)
	));
	FormaWidget *rows[7] = {0};
	if (!root || !scroller || !wide || !forma_window_set_root(window, root) ||
		!forma_widget_add(root, scroller) || !forma_widget_add(scroller, wide)) {
		forma_window_destroy(window);
		return 92;
	}
	for (int i = 0; i < 7; i++) {
		rows[i] = forma_button_create(window, forma_button_config(
			.text = forma_string("R"), .size.width = forma_size_fill(), .size.height = forma_size_fixed(ROW_HEIGHT)
		));
		if (!rows[i] || !forma_widget_add(scroller, rows[i])) {
			forma_window_destroy(window);
			return 92;
		}
	}

	forma_window_render(window);
	/* Ширина 700 клипится границей группы (600-2*10 = 580) в hit region. */
	if (!forma_test_find_region(window, 10.0f, 10.0f, forma_test_row_width(10.0f), ROW_HEIGHT, 0.0f)) {
		forma_window_destroy(window);
		return 93;
	}

	forma_box_scroll(scroller)->offset.y = 70.0f; /* content 400 - (350 - 20) */
	forma_window_render(window);
	/* Последняя строка: y = 10 + 400 - 50 - 70 = 290, низ 340 = 350 - 10;
	 * вертикальная полоса уже зарезервирована, ширина строк 570. */
	if (!forma_test_find_region(window, 10.0f, 290.0f, forma_test_row_width_scrolled(10.0f), ROW_HEIGHT, 0.0f)) {
		fprintf(stderr, "wide child: last row (290..340) not found (count=%zu)\n", window->hit_region_count);
		forma_window_destroy(window);
		return 94;
	}
	forma_window_render(window);
	if (!forma_test_find_region(window, 10.0f, 290.0f, forma_test_row_width_scrolled(10.0f), ROW_HEIGHT, 0.0f)) {
		forma_window_destroy(window);
		return 95;
	}
	forma_window_destroy(window);
	return 0;
}

/*
 * Дробные размеры: P=7.5, S=2.5, h=50.5. Hit regions квантуются по краям
 * (origin floor, край floor от суммы), поэтому проверки ведутся по
 * квантованным координатам; допуск 2.0 покрывает квантование hit region.
 */
static int test_fractional(void) {
	Scene scene;
	if (!scene_build(&scene, 7.5f, 2.5f, 10, 50.5f)) { scene_destroy(&scene); return 101; }

	forma_window_render(scene.window);
	/* Hit regions квантуются по краям (K3, owner Q1): единый round-half-
	 * away снап границ на физической сетке (forma_pixel_snap_edge), тот же
	 * домен, что clipping/отрисовка: origin 7.5 -> 8, низ 58.0 -> 58,
	 * высота 50 — не независимый floor составляющих (старая сетка:
	 * origin floor давал 7/51). */
	if (scene.window->hit_region_count < 3 ||
		scene.window->hit_regions[2].x != 8.0f || scene.window->hit_regions[2].y != 8.0f ||
		scene.window->hit_regions[2].width != 585.0f || scene.window->hit_regions[2].height != 50.0f) {
		fprintf(stderr, "fractional base: count=%zu r2=(%.4f,%.4f,%.4f,%.4f) y3=%.4f y4=%.4f\n",
			scene.window->hit_region_count,
			scene.window->hit_region_count > 2 ? scene.window->hit_regions[2].x : -1.0f,
			scene.window->hit_region_count > 2 ? scene.window->hit_regions[2].y : -1.0f,
			scene.window->hit_region_count > 2 ? scene.window->hit_regions[2].width : -1.0f,
			scene.window->hit_region_count > 2 ? scene.window->hit_regions[2].height : -1.0f,
			scene.window->hit_region_count > 3 ? scene.window->hit_regions[3].y : -1.0f,
			scene.window->hit_region_count > 4 ? scene.window->hit_regions[4].y : -1.0f);
		scene_destroy(&scene);
		return 102;
	}
	/* scroll_max = 527.5 - (350 - 15) = 192.5. */
	forma_box_scroll(scene.scroller)->offset.y = 192.5f;
	forma_window_render(scene.window);
	/* K3: идеальный top 292.5 -> origin 293 (half-away), край 343.0 -> 343,
	 * h 50. */
	float region_top = 293.0f;
	if (!forma_test_find_region(scene.window, 8.0f, region_top, 575.0f, 50.0f, 0.01f)) {
		fprintf(stderr, "fractional: last row top %.2f not found (count=%zu)\n", region_top, scene.window->hit_region_count);
		scene_destroy(&scene);
		return 103;
	}
	/* Регион-низ 343 против идеала 342.5: расхождение <= 2.0 покрывает
	 * квантование hit region по краям. */
	if (fabsf((region_top + 50.0f) - (VIEWPORT_BOTTOM - 7.5f)) > 2.0f) {
		scene_destroy(&scene);
		return 104;
	}
	forma_window_render(scene.window);
	if (!forma_test_find_region(scene.window, 8.0f, region_top, 575.0f, 50.0f, 0.01f)) {
		scene_destroy(&scene);
		return 105;
	}
	scene_destroy(&scene);
	return 0;
}

/* Scrollable -> false: offset сбрасывается в ноль немедленно (commit_state),
 * размещение возвращается к базовому в следующем кадре. */
static int test_disable_resets_offset(void) {
	Scene scene;
	if (!scene_build(&scene, 10.0f, 0.0f, 10, ROW_HEIGHT)) { scene_destroy(&scene); return 111; }

	forma_window_render(scene.window);
	float base[4];
	for (int i = 0; i < 4; i++) base[i] = scene.window->hit_regions[2 + i].y;

	forma_test_inject_offset(scene.scroller, 30.0f);
	forma_window_render(scene.window);
	/* Строка 0 частично уходит за верх и клипится; строки 1..3 видны целиком. */
	if (scene.window->hit_regions[3].y != base[1] - 30.0f ||
		scene.window->hit_regions[4].y != base[2] - 30.0f) {
		fprintf(stderr, "disable reset: offset 30 not applied (row1 y=%.2f expected %.2f)\n",
			scene.window->hit_regions[3].y, base[1] - 30.0f);
		scene_destroy(&scene);
		return 112;
	}

	if (!forma_box_set(scene.scroller, forma_box_config(.scrollable = forma_bool(false)))) {
		scene_destroy(&scene);
		return 113;
	}
	forma_window_render(scene.window);
	for (int i = 0; i < 4; i++) {
		if (scene.window->hit_regions[2 + i].y != base[i]) {
			fprintf(stderr, "disable reset: row %d y=%.2f expected %.2f\n",
				i, scene.window->hit_regions[2 + i].y, base[i]);
			scene_destroy(&scene);
			return 114;
		}
	}
	scene_destroy(&scene);
	return 0;
}

int forma_test_entry_test_box_scroll_padding(int argc, char **argv) {
    (void)argc; (void)argv;
	int result = 0;
	if ((result = test_matrix()) != 0) { fprintf(stderr, "test_matrix failed: %d\n", result); return result; }
	if ((result = test_exact_fit()) != 0) { fprintf(stderr, "test_exact_fit failed: %d\n", result); return result; }
	if ((result = test_slight_overflow()) != 0) { fprintf(stderr, "test_slight_overflow failed: %d\n", result); return result; }
	if ((result = test_single_row()) != 0) { fprintf(stderr, "test_single_row failed: %d\n", result); return result; }
	if ((result = test_empty()) != 0) { fprintf(stderr, "test_empty failed: %d\n", result); return result; }
	if ((result = test_height_change()) != 0) { fprintf(stderr, "test_height_change failed: %d\n", result); return result; }
	if ((result = test_nested()) != 0) { fprintf(stderr, "test_nested failed: %d\n", result); return result; }
	if ((result = test_wide_child()) != 0) { fprintf(stderr, "test_wide_child failed: %d\n", result); return result; }
	if ((result = test_fractional()) != 0) { fprintf(stderr, "test_fractional failed: %d\n", result); return result; }
	if ((result = test_disable_resets_offset()) != 0) { fprintf(stderr, "test_disable_resets_offset failed: %d\n", result); return result; }
	printf("test_box_scroll_padding: OK\n");
	return 0;
}
