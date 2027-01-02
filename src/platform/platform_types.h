#ifndef FORMA_PLATFORM_TYPES_H
#define FORMA_PLATFORM_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Hit-регион окно-снапшота кадра. id - identity виджета ядра (FormaObjectId):
 * 0 означает регион без виджета (overlay/popup). Платформа id не читает -
 * он нужен только target resolution в ядре.
 *
 * clip_id - действующая цепь geometric clipping на момент регистрации региона
 * (FormaClipRecord-слот + роль). AABB региона отвечает за прямоугольную
 * обрезку, clip_id - за скруглённую; оба читаются из одного снимка кадра,
 * поэтому рендер, системный и внутренний hit-test используют одну цепь.
 * 0 = цепи нет (регион ведёт себя как до geometric clipping).
 */
typedef struct {
	float x;
	float y;
	float width;
	float height;
	bool draggable;
	uint64_t id;
	unsigned int clip_id;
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
	FORMA_RAW_EVENT_WINDOW_RESTORED,
	/* WIN-16: курсор ушёл с нативной поверхности окна. Потребитель - hover/
	 * tooltip-инвалидация (корень мог потерять cursor на спутник, не теряя
	 * фокуса: спутники NOT_FOCUSABLE). Захваты кнопок не сбрасываются. */
	FORMA_RAW_EVENT_WINDOW_MOUSE_LEAVE
} FormaRawEventType;

/* Максимальный размер копии text в raw-событии (с завершающим NUL). EVT-07:
 * единый кап снапшота и кадрового стейджинга (FORMA_TEXT_STAGE_BYTES):
 * более длинный TEXT_INPUT усекается по границе UTF-8 в обоих представлениях
 * с journal-записью EVENT_TEXT_TRUNCATED — подписчики видят тот же префикс,
 * что получает Nuklear (тихое выпадение записи из снапшота запрещено). */
#define FORMA_RAW_EVENT_TEXT_MAX 256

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
		/* EVT-16: mouse_x/mouse_y - позиция курсора на момент колеса в logical
		 * space (SDL wheel.mouse_x/y); has_position=false - позиция недоступна
		 * (синтетические события), потребитель резолвит target по последней
		 * известной позиции как прежде. */
		struct { float x, y; bool flipped; float mouse_x, mouse_y; bool has_position; } mouse_wheel;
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
 *    TEXT_INPUT (единый префикс по границе UTF-8, EVT-07), WINDOW_RESIZED,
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
 *    EVT-05: смена масштаба применяется на границе DPI-edge (события до
 *    DISPLAY_SCALE_CHANGED/DISPLAY_CHANGED в старой шкале, после - в новой,
 *    серия motion-коалесценции на границе разорвана); batch.ui_scale -
 *    шкала хвоста пакета.
 * 5. При OOM: префикс последовательности валиден и упорядочен, ни одно
 *    записанное событие не вытеснено, complete == false.
 */
typedef struct {
	const FormaRawEvent *items;
	size_t count;
	bool complete;
	float ui_scale;
} FormaRawEventBatch;

/*
 * K6: нормализованное логическое состояние ввода окна - единственный
 * авторитет Forma для удержания кнопок мыши и кадровых переходов ввода. Не
 * знает типов, перечислений и констант Nuklear: коды кнопок - собственные
 * FORMA_EVENT_MOUSE_BUTTON_* (нумерация SDL3), классы клавиш - FormaKeyClass.
 *
 * Обновляется в pump на тех же SDL-событиях и в том же порядке, что кормит
 * фид Nuklear (переход состояния кнопки - только смена down; повторный DOWN
 * при уже нажатой кнопке перехода не создаёт), поэтому покадрово совпадает с
 * ним без отдельной синхронизации. Сюда же входят синтетические снятия
 * удержания: потеря фокуса окна и EVT-13 (WINDOW_HIT_TEST при нажатой кнопке),
 * где фид вызывает release_input, а штатный UP либо приходит в смещённых
 * координатах, либо не приходит вовсе.
 *
 * Кадровые флаги (press_edge/release_edge/scroll_key_pressed) сбрасываются на
 * границе кадра вместе со сбросом накоплений фида; down и позиция перехода
 * живут между кадрами.
 */
#define FORMA_PLATFORM_INPUT_BUTTON_FIRST 1 /* FORMA_EVENT_MOUSE_BUTTON_LEFT */
#define FORMA_PLATFORM_INPUT_BUTTON_COUNT 3 /* LEFT, MIDDLE, RIGHT */
#define FORMA_PLATFORM_INPUT_SCROLL_KEY_COUNT 4 /* SCROLL_START..SCROLL_DOWN */

typedef struct {
	bool down; /* удержание между кадрами */
	bool press_edge; /* DOWN-переход этого кадра */
	bool release_edge; /* последний переход кадра - UP */
	float edge_x, edge_y; /* позиция последнего перехода, logical space */
} FormaInputButtonState;

typedef struct {
	/* Индекс = код кнопки - FORMA_PLATFORM_INPUT_BUTTON_FIRST. */
	FormaInputButtonState button[FORMA_PLATFORM_INPUT_BUTTON_COUNT];
	/* Бит = класс - FORMA_KEY_CLASS_SCROLL_START, ставится на каждом
	 * KEY_DOWN-событии класса и сбрасывается на границе кадра: удержание без
	 * новых событий прокрутку не повторяет, автоповтор - повторяет. Собственного
	 * удержания клавиши здесь нет: оно наблюдаемо только через кадровое событие,
	 * а решение Forma читает именно факт нажатия этого кадра. */
	unsigned char scroll_key_pressed;
} FormaPlatformInput;

#endif