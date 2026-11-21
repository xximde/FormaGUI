#ifndef FORMA_IMAGE_INTERNAL_H
#define FORMA_IMAGE_INTERNAL_H

typedef struct FormaWindow FormaWindow;
typedef struct FormaImage FormaImage;
typedef struct FormaPlatformImage FormaPlatformImage;

/*
 * Logical image resource FormaGUI.
 *
 * platform владеет backend-specific image resource и texture.
 * width/height хранят натуральный размер decoded image.
 *
 * owner_prev/owner_next образуют intrusive ownership list Window.
 */
struct FormaImage {
	FormaWindow *window;
	FormaPlatformImage *platform;

	int width;
	int height;

	FormaImage *owner_prev;
	FormaImage *owner_next;
};

/*
 * Уничтожает все logical images Window вместе с их platform resources.
 *
 * Вызывается после уничтожения widgets и до destruction platform Window,
 * пока backend context ещё существует.
 */
void forma_image_destroy_all(FormaWindow *window);

#endif