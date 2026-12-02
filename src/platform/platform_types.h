#ifndef FORMA_PLATFORM_TYPES_H
#define FORMA_PLATFORM_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Hit-регион окно-снапшота кадра. id - identity виджета ядра (FormaObjectId):
 * 0 означает регион без виджета (overlay/popup). Платформа id не читает -
 * он нужен только target resolution в ядре.
 */
typedef struct {
	float x;
	float y;
	float width;
	float height;
	bool draggable;
	uint64_t id;
} FormaPlatformHitRegion;

/*
 * Сырые SDL-события: наблюдение за исходным потоком до передачи Nuklear.
 * Значимые типы без указателей; координаты уже в logical space
 * (деление на ui_scale выполнено при захвате).
 */
typedef enum {
	FORMA_RAW_EVENT_MOUSE_MOVE,
	FORMA_RAW_EVENT_MOUSE_BUTTON,
	FORMA_RAW_EVENT_MOUSE_WHEEL,
	FORMA_RAW_EVENT_KEY,
	FORMA_RAW_EVENT_WINDOW_FOCUS,
	/* 0.9.1: window-level события для публичных подписок. TEXT_INPUT
	 * копируется в ограниченный буфер; RESIZED несёт logical размер на
	 * момент события; CLOSE_REQUESTED пишется и для WINDOW_CLOSE_REQUESTED,
	 * и для глобального SDL_EVENT_QUIT. */
	FORMA_RAW_EVENT_TEXT_INPUT,
	FORMA_RAW_EVENT_WINDOW_RESIZED,
	FORMA_RAW_EVENT_WINDOW_CLOSE_REQUESTED,
	/* Drop (drag-and-drop из ОС): DROP_FILE - путь файла, DROP_TEXT -
	 * текст. Строка data копируется платформой в кадровое хранилище
	 * (drop_items) при захвате; указатель в raw-событии валиден до
	 * следующего frame_begin - тот же контракт, что у всего снапшота. */
	FORMA_RAW_EVENT_DROP_FILE,
	FORMA_RAW_EVENT_DROP_TEXT,
	/* 2.0: состояние окна - уведомления SDL о фактическом переходе после
	 * применения WM (SD_EVENT_* шлётся только при состоявшемся изменении).
	 * Payload не несут. */
	FORMA_RAW_EVENT_WINDOW_MINIMIZED,
	FORMA_RAW_EVENT_WINDOW_MAXIMIZED,
	FORMA_RAW_EVENT_WINDOW_RESTORED
} FormaRawEventType;

/* Максимальный размер копии text в raw-событии (с завершающим NUL).
 * Более длинные TEXT_INPUT не записываются в снапшот: Nuklear получает
 * полный текст штатно, подписчикам такие события не доставляются. */
#define FORMA_RAW_EVENT_TEXT_MAX 128

typedef struct {
	FormaRawEventType type;
	union {
		struct { float x, y; } mouse_move;
		struct {
			int button;
			bool down;
			float x, y;
			unsigned clicks;
		} mouse_button;
		struct { float x, y; bool flipped; } mouse_wheel;
		struct {
			unsigned keycode;
			int scancode;
			unsigned mods;
			bool down;
			bool repeat;
		} key;
		struct { bool gained; } window_focus;
		struct {
			char text[FORMA_RAW_EVENT_TEXT_MAX];
			unsigned length;
		} text_input;
		struct { float width, height; } window_resized;
		struct { const char *data; float x, y; } drop;
	} as;
} FormaRawEvent;

/*
 * Снимок raw-событий последнего forma_platform_frame_begin.
 * items указывает на внутренний буфер окна и действителен до следующего
 * frame_begin. complete == false означает отказ роста буфера (OOM):
 * последовательность кадра неполна и не должна обрабатываться как корректная.
 *
 * Контракт потока: оптимизированный поток GUI, не полный журнал SDL.
 * Гарантии:
 * 1. Относительный порядок записанных значимых событий сохраняется
 *    (единый FIFO).
 * 2. MOUSE_BUTTON (down/up), KEY (down/up), MOUSE_WHEEL, WINDOW_FOCUS,
 *    TEXT_INPUT (в пределах лимита копии), WINDOW_RESIZED,
 *    WINDOW_CLOSE_REQUESTED, DROP_FILE, DROP_TEXT и события состояния окна
 *    (WINDOW_MINIMIZED/MAXIMIZED/RESTORED) записываются все и не
 *    объединяются и не вытесняются (кроме OOM). CLOSE_REQUESTED пишется на
 *    каждый источник запроса закрытия (заголовок окна, QUIT); платформенный
 *    close_requested остаётся единственным флагом закрытия. Программный
 *    запрос (forma_window_request_close) пишется после poll-цикла
 *    frame_begin и дедуплицируется: если close_requested уже стоит (нативный
 *    запрос этого pump), повторная запись не выполняется - один запрос за
 *    кадр доставляется один раз. Drop-строки
 *    копируются в кадровое хранилище: отказ копии помечает кадр неполным.
 * 3. Смежные в SDL-потоке MOUSE_MOVE схлопываются в последнее положение.
 *    Любое другое SDL-событие - записываемое или нет (TEXT_EDITING,
 *    прочие события окна, неизвестные типы) - разрывает серию: позиция
 *    мыши между такими событиями сохраняется.
 * 4. Координаты событий уже в logical space; ui_scale снимка - batch.ui_scale.
 * 5. При OOM: префикс последовательности валиден и упорядочен, ни одно
 *    записанное событие не вытеснено, complete == false.
 */
typedef struct {
	const FormaRawEvent *items;
	size_t count;
	bool complete;
	float ui_scale;
} FormaRawEventBatch;

#endif