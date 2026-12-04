#include <limits.h>
#include <math.h>
#include <stdlib.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include <forma/forma_image.h>
#include <forma/forma_widget.h>

#include "core/forma_validate_internal.h"
#include "core/widgets/image/forma_image_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

#include "core/forma_internal.h"
#include "core/diag/forma_diag_internal.h"

#define FORMA_IMAGE_DEFAULT_TINT forma_rgba(255, 255, 255, 255)

typedef struct {
	FormaWidget widget;
	FormaImage *source;
	FormaImageFit fit;
	FormaImageHorizontalAlign horizontal_alignment;
	FormaImageVerticalAlign vertical_alignment;
	FormaImageRegion region;
	FormaColor tint;
} FormaImageWidget;

typedef struct {
	float x;
	float y;
	float width;
	float height;
} FormaImageRect;

static const FormaWidgetClass forma_image_class;

static void forma_image_register(FormaImage *image) {
	FormaWindow *window = image->window;
	image->owner_prev = NULL;
	image->owner_next = window->images_head;
	if (window->images_head) window->images_head->owner_prev = image;
	window->images_head = image;
}

static void forma_image_unregister(FormaImage *image) {
	FormaWindow *window = image->window;
	if (image->owner_prev) image->owner_prev->owner_next = image->owner_next;
	else window->images_head = image->owner_next;
	if (image->owner_next) image->owner_next->owner_prev = image->owner_prev;
	image->owner_prev = NULL;
	image->owner_next = NULL;
}

static FormaImageWidget *forma_image_from_widget(FormaWidget *widget) { return widget && widget->klass == &forma_image_class ? (FormaImageWidget *)widget : NULL; }
static const FormaImageWidget *forma_image_from_const_widget(const FormaWidget *widget) { return widget && widget->klass == &forma_image_class ? (const FormaImageWidget *)widget : NULL; }

static bool forma_image_fit_valid(FormaImageFit fit) {
	switch (fit) {
		case FORMA_IMAGE_FIT_UNSET:
		case FORMA_IMAGE_FIT_FILL:
		case FORMA_IMAGE_FIT_CONTAIN:
		case FORMA_IMAGE_FIT_COVER:
		case FORMA_IMAGE_FIT_NONE:
		case FORMA_IMAGE_FIT_SCALE_DOWN: return true;
		default: return false;
	}
}

static bool forma_image_horizontal_alignment_valid(FormaImageHorizontalAlign alignment) {
	switch (alignment) {
		case FORMA_IMAGE_HORIZONTAL_ALIGN_UNSET:
		case FORMA_IMAGE_HORIZONTAL_ALIGN_LEFT:
		case FORMA_IMAGE_HORIZONTAL_ALIGN_CENTER:
		case FORMA_IMAGE_HORIZONTAL_ALIGN_RIGHT: return true;
		default: return false;
	}
}

static bool forma_image_vertical_alignment_valid(FormaImageVerticalAlign alignment) {
	switch (alignment) {
		case FORMA_IMAGE_VERTICAL_ALIGN_UNSET:
		case FORMA_IMAGE_VERTICAL_ALIGN_TOP:
		case FORMA_IMAGE_VERTICAL_ALIGN_MIDDLE:
		case FORMA_IMAGE_VERTICAL_ALIGN_BOTTOM: return true;
		default: return false;
	}
}

static bool forma_image_region_valid(FormaImageRegion region) {
	if (!region.set) return true;
	if (!isfinite(region.x) || !isfinite(region.y) || !isfinite(region.width) || !isfinite(region.height)) return false;
	if (region.x < 0.0f || region.y < 0.0f || region.width <= 0.0f || region.height <= 0.0f) return false;
	if (region.x > 1.0f || region.y > 1.0f || region.width > 1.0f || region.height > 1.0f) return false;
	return region.x + region.width <= 1.0f && region.y + region.height <= 1.0f;
}

/* Этап 2: source окна root разрешён виджетам спутника той же share group
 * (и наоборот) - draw в чужом окне выполняет forma_platform_image_adopt. */
static bool forma_image_cross_window_allowed(const FormaWindow *draw_window, const FormaWindow *source_window) {
	return draw_window && source_window &&
		forma_platform_same_share_group(draw_window->platform, source_window->platform);
}

static bool forma_image_source_valid(const FormaWidget *widget, const FormaImage *source) {
	return !source || source->window == widget->window ||
		forma_image_cross_window_allowed(widget->window, source->window);
}

static float forma_image_horizontal_factor(FormaImageHorizontalAlign alignment) {
	switch (alignment) {
		case FORMA_IMAGE_HORIZONTAL_ALIGN_LEFT: return 0.0f;
		case FORMA_IMAGE_HORIZONTAL_ALIGN_RIGHT: return 1.0f;
		case FORMA_IMAGE_HORIZONTAL_ALIGN_CENTER:
		default: return 0.5f;
	}
}

static float forma_image_vertical_factor(FormaImageVerticalAlign alignment) {
	switch (alignment) {
		case FORMA_IMAGE_VERTICAL_ALIGN_TOP: return 0.0f;
		case FORMA_IMAGE_VERTICAL_ALIGN_BOTTOM: return 1.0f;
		case FORMA_IMAGE_VERTICAL_ALIGN_MIDDLE:
		default: return 0.5f;
	}
}

FormaImage *forma_image_load(FormaWindow *window, const char *path) {
	FORMA_THREAD_REJECT(NULL);
	if (!window || !window->platform || !path || !path[0]) return NULL;

	FormaImage *image = calloc(1, sizeof(*image));
	if (!image) return NULL;

	image->window = window;
	image->platform = forma_platform_image_load(window->platform, path);
	if (!image->platform) {
		free(image);
		return NULL;
	}

	image->width = forma_platform_image_width(image->platform);
	image->height = forma_platform_image_height(image->platform);
	if (image->width <= 0 || image->height <= 0) {
		forma_platform_image_destroy(window->platform, image->platform);
		free(image);
		return NULL;
	}

	forma_image_register(image);
	return image;
}

int forma_image_get_width(const FormaImage *image) { FORMA_THREAD_REJECT(0); return image ? image->width : 0; }
int forma_image_get_height(const FormaImage *image) { FORMA_THREAD_REJECT(0); return image ? image->height : 0; }

/* Этап 2 (FloatWin): image создан в любом окне группы (root либо спутник),
 * ссылки - в любом другом; свип source по всем окнам группы (root и его
 * спутники). Запускается из forma_image_destroy на живом runtime. */
static void forma_image_group_sweep_source(FormaWindow *window, const FormaImage *image) {
	FormaWindow *root = forma_window_resource_owner(window);
	FormaWindow *w = root;
	while (w) {
		bool cleared = false;
		for (FormaWidget *widget = w->widgets_head; widget; widget = widget->owner_next) {
			FormaImageWidget *image_widget = forma_image_from_widget(widget);
			if (image_widget && image_widget->source == image) {
				image_widget->source = NULL;
				cleared = true;
			}
		}
		/* Этап 3 (FloatWin): снятие ссылки — визуальная мутация; dirty-сигнал
		 * открывает traversal спутника (root рендерится и без метки). */
		if (cleared) w->needs_render = true;
		w = (w == root) ? root->floatwins_head : w->floatwin_next;
	}
}

bool forma_image_destroy(FormaImage *image) {
	FORMA_THREAD_REJECT(false);
	if (!image || !image->window) return false;
	FormaWindow *window = image->window;
	/* MEM-06: текстура image принадлежит share group - ссылки живы в
	 * виджетах любого окна группы. Гейт по render_depth только окна-владельца
	 * пропускал уничтожение посреди чужого кадра группы (кадр спутника при
	 * простаивающем root и наоборот). Групповой предикат root/owner - тот же,
	 * что у шрифтовых мутаций. */
	if (!window->platform || window->destroy_pending || forma_window_group_rendering(window)) return false;
	forma_image_group_sweep_source(window, image);
	forma_image_unregister(image);
	if (image->platform) forma_platform_image_destroy(window->platform, image->platform);
	free(image);
	return true;
}

void forma_image_destroy_all(FormaWindow *window) {
	if (!window) return;

	/* Этап 2 (FloatWin): виджеты чужих окон группы могут ссылаться на image
	 * этого окна (встречное направление). Ссылки группы снимаются до
	 * освобождения - свипа виджетов собственного окна недостаточно. */
	{
		FormaWindow *root = forma_window_resource_owner(window);
		FormaWindow *w = root;
		while (w) {
			for (FormaWidget *widget = w->widgets_head; widget; widget = widget->owner_next) {
				FormaImageWidget *image_widget = forma_image_from_widget(widget);
				if (image_widget && image_widget->source &&
					image_widget->source->window == window) image_widget->source = NULL;
			}
			w = (w == root) ? root->floatwins_head : w->floatwin_next;
		}
	}

	FormaImage *image = window->images_head;
	while (image) {
		FormaImage *next = image->owner_next;
		if (image->platform) forma_platform_image_destroy(window->platform, image->platform);
		free(image);
		image = next;
	}
	window->images_head = NULL;
}

static void forma_image_widget_destroy(FormaWidget *widget) { free((FormaImageWidget *)widget); }

static FormaImageRect forma_image_source_rect(const FormaImageWidget *image_widget) {
	FormaImageRect source = {.x = 0.0f, .y = 0.0f, .width = (float)image_widget->source->width, .height = (float)image_widget->source->height};
	if (!image_widget->region.set) return source;

	source.x = image_widget->region.x * (float)image_widget->source->width;
	source.y = image_widget->region.y * (float)image_widget->source->height;
	source.width = image_widget->region.width * (float)image_widget->source->width;
	source.height = image_widget->region.height * (float)image_widget->source->height;
	return source;
}

static FormaWidgetSize forma_image_measure(FormaWidget *widget, void *context) {
	(void)context;
	FormaImageWidget *image_widget = (FormaImageWidget *)widget;
	if (!image_widget->source) return (FormaWidgetSize){0};

	FormaImageRect source = forma_image_source_rect(image_widget);
	float width = source.width;
	float height = source.height;

	if (widget->layout.width.mode == FORMA_SIZE_FIXED && widget->layout.height.mode == FORMA_SIZE_AUTO && source.width > 0.0f) height = widget->layout.width.value * source.height / source.width;
	else if (widget->layout.width.mode == FORMA_SIZE_AUTO && widget->layout.height.mode == FORMA_SIZE_FIXED && source.height > 0.0f) width = widget->layout.height.value * source.width / source.height;

	return (FormaWidgetSize){.width = width, .height = height};
}

static FormaImageRect forma_image_destination(const FormaImageWidget *image_widget, struct nk_rect bounds, FormaImageRect source) {
	float ax = forma_image_horizontal_factor(image_widget->horizontal_alignment);
	float ay = forma_image_vertical_factor(image_widget->vertical_alignment);
	FormaImageRect destination = {.x = bounds.x, .y = bounds.y, .width = bounds.w, .height = bounds.h};

	switch (image_widget->fit) {
		case FORMA_IMAGE_FIT_CONTAIN: {
			float scale = fminf(bounds.w / source.width, bounds.h / source.height);
			destination.width = source.width * scale;
			destination.height = source.height * scale;
			break;
		}
		case FORMA_IMAGE_FIT_NONE:
			destination.width = source.width;
			destination.height = source.height;
			break;
		case FORMA_IMAGE_FIT_SCALE_DOWN:
			if (source.width <= bounds.w && source.height <= bounds.h) {
				destination.width = source.width;
				destination.height = source.height;
			} else {
				float scale = fminf(bounds.w / source.width, bounds.h / source.height);
				destination.width = source.width * scale;
				destination.height = source.height * scale;
			}
			break;
		case FORMA_IMAGE_FIT_FILL:
		case FORMA_IMAGE_FIT_COVER:
		default: break;
	}

	destination.x = bounds.x + ax * (bounds.w - destination.width);
	destination.y = bounds.y + ay * (bounds.h - destination.height);
	return destination;
}

static void forma_image_cover_source(const FormaImageWidget *image_widget, struct nk_rect bounds, FormaImageRect *source) {
	float source_ratio = source->width / source->height;
	float bounds_ratio = bounds.w / bounds.h;
	float ax = forma_image_horizontal_factor(image_widget->horizontal_alignment);
	float ay = forma_image_vertical_factor(image_widget->vertical_alignment);

	if (bounds_ratio > source_ratio) {
		float height = source->width / bounds_ratio;
		source->y += ay * (source->height - height);
		source->height = height;
	} else if (bounds_ratio < source_ratio) {
		float width = source->height * bounds_ratio;
		source->x += ax * (source->width - width);
		source->width = width;
	}
}

static bool forma_image_clip_destination(FormaImageRect *destination, FormaImageRect *source, struct nk_rect bounds) {
	float left = fmaxf(destination->x, bounds.x);
	float top = fmaxf(destination->y, bounds.y);
	float right = fminf(destination->x + destination->width, bounds.x + bounds.w);
	float bottom = fminf(destination->y + destination->height, bounds.y + bounds.h);
	if (right <= left || bottom <= top || destination->width <= 0.0f || destination->height <= 0.0f) return false;

	float scale_x = source->width / destination->width;
	float scale_y = source->height / destination->height;

	source->x += (left - destination->x) * scale_x;
	source->y += (top - destination->y) * scale_y;
	source->width = (right - left) * scale_x;
	source->height = (bottom - top) * scale_y;

	destination->x = left;
	destination->y = top;
	destination->width = right - left;
	destination->height = bottom - top;
	return source->width > 0.0f && source->height > 0.0f;
}

static bool forma_image_nuklear_subimage(FormaImage *source, const struct nk_image *image, FormaImageRect region, struct nk_image *result) {
	if (!source || !image || !result) return false;
	if (source->width <= 0 || source->height <= 0) return false;
	/* GFX-15: измерения за пределами 16-битного nk-region отклоняются не молча:
	 * draw пропускается, но отказ фиксируется одной ERROR-записью на
	 * измерение на ресурс (value = проблемное измерение). */
	if (source->width > USHRT_MAX || source->height > USHRT_MAX) {
		if (source->width > USHRT_MAX && !source->oversize_width_reported) {
			source->oversize_width_reported = true;
			forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_RENDER,
				FORMA_DIAG_REASON_IMAGE_DIMENSION_LIMIT, 0, (unsigned long long)source->width);
		}
		if (source->height > USHRT_MAX && !source->oversize_height_reported) {
			source->oversize_height_reported = true;
			forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_RENDER,
				FORMA_DIAG_REASON_IMAGE_DIMENSION_LIMIT, 0, (unsigned long long)source->height);
		}
		return false;
	}

	float left = floorf(region.x);
	float top = floorf(region.y);
	float right = ceilf(region.x + region.width);
	float bottom = ceilf(region.y + region.height);
	if (left < 0.0f) left = 0.0f;
	if (top < 0.0f) top = 0.0f;
	if (right > (float)source->width) right = (float)source->width;
	if (bottom > (float)source->height) bottom = (float)source->height;
	if (right <= left || bottom <= top) return false;

	*result = nk_subimage_id(image->handle.id, (nk_ushort)source->width, (nk_ushort)source->height, nk_rect(left, top, right - left, bottom - top));
	return true;
}

static void forma_image_draw(const FormaImageWidget *image_widget, struct nk_context *nk, struct nk_rect bounds) {
	if (!image_widget->source || !image_widget->source->platform || bounds.w <= 0.0f || bounds.h <= 0.0f) return;

	/* Этап 2: draw в окне, отличном от окна-владельца shared image, требует
	 * adoption (wait publish-fence в контексте текущего окна). Принадлежность
	 * одной share group гарантирована валидацией source (set/create).
	 * Идемпотентно: повторный draw того же image в том же окне - no-op;
	 * отказ adoption (OOM записи) пропускает draw кадра. */
	if (image_widget->source->window != image_widget->widget.window &&
		!forma_platform_image_adopt(image_widget->widget.window->platform, image_widget->source->platform))
		return;

	const struct nk_image *image = forma_platform_image_nuklear(image_widget->source->platform);
	if (!image) return;

	FormaImageRect source = forma_image_source_rect(image_widget);
	if (source.width <= 0.0f || source.height <= 0.0f) return;

	FormaImageRect destination;
	if (image_widget->fit == FORMA_IMAGE_FIT_COVER) {
		forma_image_cover_source(image_widget, bounds, &source);
		destination = (FormaImageRect){.x = bounds.x, .y = bounds.y, .width = bounds.w, .height = bounds.h};
	} else {
		destination = forma_image_destination(image_widget, bounds, source);
		if (!forma_image_clip_destination(&destination, &source, bounds)) return;
	}

	struct nk_image subimage;
	if (!forma_image_nuklear_subimage(image_widget->source, image, source, &subimage)) return;

	struct nk_command_buffer *canvas = nk_window_get_canvas(nk);
	nk_draw_image(canvas, nk_rect(destination.x, destination.y, destination.width, destination.height), &subimage, forma_nuklear_color(image_widget->tint));
}

static FormaVisitResult forma_image_enter(FormaWidget *widget, void *context) {
	FormaImageWidget *image_widget = (FormaImageWidget *)widget;
	struct nk_context *nk = context;
	struct nk_rect bounds = nk_widget_bounds(nk);
	nk_spacer(nk);

	if (forma_color_is_set(widget->background)) {
		struct nk_command_buffer *canvas = nk_window_get_canvas(nk);
		nk_fill_rect(canvas, bounds, widget->radius, forma_nuklear_color(widget->background));
	}

	forma_image_draw(image_widget, nk, bounds);
	return FORMA_VISIT_CHILDREN;
}

static const FormaWidgetClass forma_image_class = {
	.accepts_children = false,
	.enter = forma_image_enter,
	.measure = forma_image_measure,
	.destroy = forma_image_widget_destroy
};

FormaWidget *forma_image_create(FormaWindow *window, const FormaImageConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!window) return NULL;
	if (config && config->name && !forma_widget_name_valid(config->name)) return NULL;

	FormaImageConfig initial = {0};
	if (config) initial = *config;

	if (!forma_optional_size_valid(initial.width) || !forma_optional_size_valid(initial.height)) return NULL;
	if (!forma_image_fit_valid(initial.fit) || !forma_image_horizontal_alignment_valid(initial.horizontal_alignment) || !forma_image_vertical_alignment_valid(initial.vertical_alignment)) return NULL;
	if (!forma_image_region_valid(initial.region)) {
		/* AL-15: region вне 0..1 отклонялся тихим NULL — разработка
		 * вслепую. Канал диагностики сообщает о входе (INVALID_ARG). */
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TREE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, (uint32_t)FORMA_DIAG_CAUSE_INVALID_ARGS);
		return NULL;
	}
	if (initial.source && initial.source->window != window &&
		!forma_image_cross_window_allowed(window, initial.source->window)) return NULL;

	FormaConstraints constraints = {
		.min_width = initial.min_width,
		.max_width = initial.max_width,
		.min_height = initial.min_height,
		.max_height = initial.max_height
	};
	if (!forma_widget_constraints_state_valid(constraints)) return NULL;

	FormaImageWidget *image_widget = calloc(1, sizeof(*image_widget));
	if (!image_widget) return NULL;
	if (!forma_widget_init(&image_widget->widget, window, &forma_image_class)) {
		free(image_widget);
		return NULL;
	}

	image_widget->source = initial.source;
	image_widget->fit = initial.fit != FORMA_IMAGE_FIT_UNSET ? initial.fit : FORMA_IMAGE_FIT_CONTAIN;
	image_widget->horizontal_alignment = initial.horizontal_alignment != FORMA_IMAGE_HORIZONTAL_ALIGN_UNSET ? initial.horizontal_alignment : FORMA_IMAGE_HORIZONTAL_ALIGN_CENTER;
	image_widget->vertical_alignment = initial.vertical_alignment != FORMA_IMAGE_VERTICAL_ALIGN_UNSET ? initial.vertical_alignment : FORMA_IMAGE_VERTICAL_ALIGN_MIDDLE;
	image_widget->region = initial.region;
	image_widget->tint = forma_color_is_set(initial.tint) ? initial.tint : FORMA_IMAGE_DEFAULT_TINT;

	if (!forma_widget_set_layout(&image_widget->widget, (FormaLayout){.width = forma_widget_resolve_size(initial.width), .height = forma_widget_resolve_size(initial.height)})) {
		forma_widget_destroy_unchecked(&image_widget->widget);
		return NULL;
	}

	forma_widget_constraints_apply(&image_widget->widget, &constraints);
	if (config && !forma_widget_name_register(&image_widget->widget, config->name)) {
		forma_widget_destroy_unchecked(&image_widget->widget);
		return NULL;
	}
	return &image_widget->widget;
}

bool forma_image_set(FormaWidget *widget, const FormaImageConfig *config) {
	FORMA_THREAD_REJECT(false);
	FormaImageWidget *image_widget = forma_image_from_widget(widget);
	if (!image_widget || !config) return false;

	if (!forma_optional_size_valid(config->width) || !forma_optional_size_valid(config->height)) return false;
	if (!forma_image_fit_valid(config->fit) || !forma_image_horizontal_alignment_valid(config->horizontal_alignment) || !forma_image_vertical_alignment_valid(config->vertical_alignment)) return false;
	if (!forma_image_region_valid(config->region)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TREE,
			FORMA_DIAG_REASON_INVALID_ARG, forma_object_id(&widget->object), (uint32_t)FORMA_DIAG_CAUSE_INVALID_ARGS);
		return false;
	}
	if (config->source && !forma_image_source_valid(widget, config->source)) return false;

	FormaConstraints constraints = {
		.min_width = config->min_width,
		.max_width = config->max_width,
		.min_height = config->min_height,
		.max_height = config->max_height
	};
	if (!forma_widget_constraints_valid(widget, &constraints)) return false;

	char *staged_name = NULL;
	if (config->name && !forma_widget_name_stage(widget, config->name, &staged_name)) return false;

	FormaLayout layout = widget->layout;
	FormaImage *source = image_widget->source;
	FormaImageFit fit = image_widget->fit;
	FormaImageHorizontalAlign horizontal_alignment = image_widget->horizontal_alignment;
	FormaImageVerticalAlign vertical_alignment = image_widget->vertical_alignment;
	FormaImageRegion region = image_widget->region;
	FormaColor tint = image_widget->tint;

	if (forma_size_is_set(config->width)) layout.width = config->width;
	if (forma_size_is_set(config->height)) layout.height = config->height;
	if (config->source) source = config->source;
	if (config->fit != FORMA_IMAGE_FIT_UNSET) fit = config->fit;
	if (config->horizontal_alignment != FORMA_IMAGE_HORIZONTAL_ALIGN_UNSET) horizontal_alignment = config->horizontal_alignment;
	if (config->vertical_alignment != FORMA_IMAGE_VERTICAL_ALIGN_UNSET) vertical_alignment = config->vertical_alignment;
	if (config->region.set) region = config->region;
	if (forma_color_is_set(config->tint)) tint = config->tint;

	widget->layout = layout;
	image_widget->source = source;
	image_widget->fit = fit;
	image_widget->horizontal_alignment = horizontal_alignment;
	image_widget->vertical_alignment = vertical_alignment;
	image_widget->region = region;
	image_widget->tint = tint;
	forma_widget_constraints_apply(widget, &constraints);
	if (staged_name) forma_widget_name_commit(widget, staged_name);
	forma_widget_measure_cache_touch(widget);
	return true;
}

bool forma_image_get(const FormaWidget *widget, FormaImageConfig *config) {
	FORMA_THREAD_REJECT(false);
	const FormaImageWidget *image_widget = forma_image_from_const_widget(widget);
	if (!image_widget || !config) return false;

	*config = (FormaImageConfig){
		.source = image_widget->source,
		.width = image_widget->widget.layout.width,
		.height = image_widget->widget.layout.height,
		.min_width = image_widget->widget.min_width,
		.max_width = image_widget->widget.max_width,
		.min_height = image_widget->widget.min_height,
		.max_height = image_widget->widget.max_height,
		.fit = image_widget->fit,
		.horizontal_alignment = image_widget->horizontal_alignment,
		.vertical_alignment = image_widget->vertical_alignment,
		.region = image_widget->region,
		.tint = image_widget->tint,
		.name = image_widget->widget.name
	};
	return true;
}

bool forma_image_clear_source(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	FormaImageWidget *image_widget = forma_image_from_widget(widget);
	if (!image_widget) return false;
	image_widget->source = NULL;
	forma_widget_measure_cache_touch(widget);
	return true;
}