#ifndef FORMA_PLATFORM_H
#define FORMA_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>

#include <forma/forma_window.h>
#include <forma/forma_font.h>
#include "platform/platform_types.h"

typedef struct FormaPlatformWindow FormaPlatformWindow;
typedef struct FormaPlatformFont FormaPlatformFont;
typedef struct FormaPlatformImage FormaPlatformImage;
struct nk_context;
struct nk_image;

typedef struct {
	const char *path;
	float size;
	FormaFontGlyphs glyphs;
} FormaPlatformFontConfig;

/*
 * Запускает и останавливает runtime платформенного backend.
 * Core не знает, какие именно системные подсистемы стоят за этим интерфейсом.
 */
bool forma_platform_runtime_start(void);
void forma_platform_runtime_stop(void);

/*
 * Стабильный идентификатор текущего потока платформы. 0 — платформа не
 * смогла определить ID; core трактует 0 как «владелец неизвестен».
 */
uint64_t forma_platform_current_thread_id(void);

/*
 * Создаёт и полностью инициализирует единственное нативное окно приложения.
 * Конкретное представление окна полностью принадлежит platform backend.
 */
FormaPlatformWindow *forma_platform_window_create(
	const FormaWindowConfig *config
);

void forma_platform_window_destroy(
	FormaPlatformWindow *window
);

/*
 * Транзакционно перестраивает полный набор platform fonts Window.
 *
 * При успехе fonts получает handles нового поколения в том же порядке,
 * что configs.
 *
 * При ошибке текущее поколение fonts остаётся полностью действительным.
 */
bool forma_platform_fonts_rebuild(
	FormaPlatformWindow *window,
	const FormaPlatformFontConfig *configs,
	FormaPlatformFont **fonts,
	size_t count
);

/*
 * Устанавливает font для последующих Nuklear операций.
 *
 * NULL означает встроенный default font backend.
 */
bool forma_platform_font_set(
	FormaPlatformWindow *window,
	const FormaPlatformFont *font
);

/*
 * P12: блокирует поток до появления события в очереди SDL или истечения
 * timeout_ms (UINT32_MAX - неограниченно). Очередь не потребляется
 * блокирующим ожиданием лишь частично: потреблённое событие сохраняется в
 * pending-слот и обрабатывается последующим forma_platform_frame_begin
 * первым, без пере-постановки. false - таймаут без событий.
 */
bool forma_platform_wait_event(
	FormaPlatformWindow *window,
	uint32_t timeout_ms
);

/*
 * E1/T1: пробуждение блокирующего ожидания (SDL_PushEvent пользовательского
 * типа). Потокобезопасно, вызывается из любого потока (forma_window_post).
 */
void forma_platform_wakeup(FormaPlatformWindow *window);

/*
 * T1: минимальный мьютекс для cross-thread task-очереди Window.
 * Механическая обёртка над платформенным примитивом; core-слой не знает
 * реализации.
 */
typedef struct FormaPlatformLock FormaPlatformLock;
FormaPlatformLock *forma_platform_lock_create(void);
void forma_platform_lock_destroy(FormaPlatformLock *lock);
void forma_platform_lock_acquire(FormaPlatformLock *lock);
void forma_platform_lock_release(FormaPlatformLock *lock);

/*
 * Загружает image resource и создаёт backend texture.
 *
 * Resource принадлежит caller и должен быть уничтожен через
 * forma_platform_image_destroy() до уничтожения FormaPlatformWindow.
 */
FormaPlatformImage *forma_platform_image_load(
	FormaPlatformWindow *window,
	const char *path
);

void forma_platform_image_destroy(
	FormaPlatformWindow *window,
	FormaPlatformImage *image
);

/*
 * Возвращает натуральный размер platform image.
 */
int forma_platform_image_width(
	const FormaPlatformImage *image
);

int forma_platform_image_height(
	const FormaPlatformImage *image
);

/*
 * Возвращает Nuklear representation platform image.
 *
 * Указатель действителен до уничтожения FormaPlatformImage.
 */
const struct nk_image *forma_platform_image_nuklear(
	const FormaPlatformImage *image
);

bool forma_platform_window_size(
	const FormaPlatformWindow *window,
	int *width,
	int *height
);

bool forma_platform_window_set_custom_titlebar(
	FormaPlatformWindow *window,
	bool enabled
);

bool forma_platform_window_set_hit_regions(
	FormaPlatformWindow *window,
	const FormaPlatformHitRegion *regions,
	size_t count
);

struct nk_context *forma_platform_frame_begin(
	FormaPlatformWindow *window
);

/* Текущий nk_context окна без pump'а событий (инспекция draw-команд в тестах). */
struct nk_context *forma_platform_nuklear(
	FormaPlatformWindow *window
);

void forma_platform_frame_end(
	FormaPlatformWindow *window
);

/*
 * Возвращает снимок исходных SDL-событий, наблюдённых в последний
 * forma_platform_frame_begin (записываются до передачи Nuklear и не влияют
 * на его обработку). Текстовый ввод не дублируется. Снимок действителен
 * до следующего frame_begin.
 */
FormaRawEventBatch forma_platform_raw_events(
	const FormaPlatformWindow *window
);

/*
 * Классификация keycode (пространство SDL3) для клавиатурной семантики
 * Event Core / Focus: навигация и активация не завязаны на числовые коды
 * в core-слое. OTHER - класс по умолчанию для всех прочих клавиш.
 */
typedef enum FormaKeyClass {
	FORMA_KEY_CLASS_OTHER = 0,
	FORMA_KEY_CLASS_TAB,
	FORMA_KEY_CLASS_ENTER, /* Enter и keypad Enter */
	FORMA_KEY_CLASS_SPACE,
	FORMA_KEY_CLASS_SCROLL_START, /* Home */
	FORMA_KEY_CLASS_SCROLL_END,   /* End */
	FORMA_KEY_CLASS_SCROLL_UP,    /* PageUp */
	FORMA_KEY_CLASS_SCROLL_DOWN,  /* PageDown */
	/* F2: навигационные стрелки для keyboard-управления focused виджетов
	 * (slider/spinner). */
	FORMA_KEY_CLASS_NAV_LEFT,
	FORMA_KEY_CLASS_NAV_RIGHT,
	FORMA_KEY_CLASS_NAV_UP,
	FORMA_KEY_CLASS_NAV_DOWN
} FormaKeyClass;

FormaKeyClass forma_platform_key_class(uint32_t keycode);

/* Классификация модификаторов bitmask события (пространство SDL3). */
bool forma_platform_key_mod_shift(uint32_t mods);

/*
 * Test seam: подмена аллокатора роста raw-буфера для OOM-инъекции в тестах.
 * NULL означает обычный realloc; вне тестов не устанавливается.
 */
extern void *(*forma_platform_raw_event_alloc_hook)(void *old_ptr, size_t size);

bool forma_platform_window_should_close(
	const FormaPlatformWindow *window
);

/*
 * Снимает pump-флаг close_requested: подписчик отменил закрытие через
 * default_prevented (0.9.1 §3). Вызывается из хвоста dispatch того же кадра;
 * следующий запрос закрытия доставляется заново.
 */
void forma_platform_window_cancel_close(FormaPlatformWindow *window);

/*
 * Нативное потребление ввода Nuklear (0.9.1 §1). Текстовые события кадра
 * больше не кормятся в Nuklear при pump: они staged платформой, и очередь
 * текста собирается после dispatch - предотвращённые подписчиком записи
 * пропускаются, остальные вставляются в исходном порядке.
 *
 * stage_count - число staged текстовых событий текущего кадра (для
 * стекового массива разрешений в dispatch; лимит - FORMA_TEXT_STAGE_MAX).
 *
 * apply пересобирает очередь текста Nuklear кадра. captured_allowed[i]
 * разрешает i-е captured-запись (та, что вошла в raw-снапшот, в их
 * порядке); NULL - разрешены все (OOM-кадр: доставки не было, отменять
 * нечего). Записи вне raw-снапшота (длиннее снапшотного лимита) вставляются
 * всегда - prevent на них не распространяется.
 */
#define FORMA_TEXT_STAGE_MAX 64
size_t forma_platform_input_text_stage_count(FormaPlatformWindow *window);
void forma_platform_input_text_apply(FormaPlatformWindow *window,
	const unsigned char *captured_allowed);

/*
 * R04: число текстовых записей кадра, не попавших в staging целиком -
 * вытесненные сверх FORMA_TEXT_STAGE_MAX и усечённые по границе буфера
 * (усечение - по границе UTF-8). Кадровый счётчик: 0 означает, что весь
 * текст коммитов кадра вставлен полностью.
 */
unsigned forma_platform_input_text_overflow(const FormaPlatformWindow *window);

/*
 * Карта SDL-клавиши в ключи Nuklear для маскирования (0.9.1 §1): тот же
 * набор, что кормит бэкенд (единая таблица в nk_sdl3_key_map), для
 * предотвращённого KEY_DOWN. Заполняет out_keys (вместимость 2), возвращает
 * число ключей (0..2). Политика исключений: Tab (фокус-семантика), Enter
 * (commit-семантика Input), Shift (модификатор состояния Nuklear) - 0.
 */
size_t forma_platform_key_nk_mask(uint32_t keycode, uint32_t mods, int *out_keys);

bool forma_platform_window_logical_size(const FormaPlatformWindow *window, float *width, float *height);

#endif