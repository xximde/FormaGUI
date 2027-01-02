#ifndef FORMA_PLATFORM_H
#define FORMA_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <forma/forma_window.h>
#include <forma/forma_font.h>
#include <forma/forma_system.h>
#include <forma/forma_clipboard.h>
#include <forma/forma_dialog.h>
#include <forma/forma_tray.h>
#include "platform/platform_types.h"

typedef struct FormaPlatformWindow FormaPlatformWindow;
typedef struct FormaPlatformFont FormaPlatformFont;
typedef struct FormaPlatformImage FormaPlatformImage;
typedef struct FormaPlatformTray FormaPlatformTray;
struct nk_context;
struct nk_image;
struct nk_font;
struct FormaClipRecord;

typedef struct {
	const char *path;
	float size;
	FormaFontGlyphs glyphs;
	/*
	 * Плоский список пар диапазонов Unicode [first, last, ..., 0] в формате
	 * nk_rune (uint32). Обязателен: описывает запекаемые кодовые точки и
	 * живёт в runtime-запросах nk_font_find_glyph, поэтому platform
	 * хранит собственную копию. Владение остаётся у caller.
	 */
	const uint32_t *ranges;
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
 * Токен per-thread слота диагностики (ADR 2026-11-20, A1): значение,
 * привязанное SDL TLS к текущему потоку. get возвращает 0, когда у потока
 * привязки нет. bind привязывает ненулевой токен до завершения потока:
 * SDL вызывает деструктор core при выходе SDL-потока, для потоков вне SDL
 * привязка живёт до конца процесса. bind возвращает false при отказе
 * (OOM собственной аллокации SDL TLS) — core трактует это как штатную
 * деградацию per-thread состояния.
 */
uint64_t forma_platform_tls_diag_get(void);
bool forma_platform_tls_diag_bind(uint64_t token);

/*
 * Монотонные миллисекунды от старта backend (SDL_GetTicks). Базис
 * deadline-арифметики tooltip (hover-delay): сравнения только абсолютных
 * значений и вычитание «deadline - now», переполнение исключено.
 */
uint64_t forma_platform_now_ms(void);

/*
 * Создаёт и полностью инициализирует единственное нативное окно приложения.
 * Конкретное представление окна полностью принадлежит platform backend.
 */
FormaPlatformWindow *forma_platform_window_create(
	const FormaWindowConfig *config
);

/*
 * Уничтожает platform-окно и его GL-ресурсы. Контракт порядка (GFX-26):
 * окно-владелец группы (root) уничтожается ПОСЛЕДНИМ - все спутники обязаны
 * быть разрушены раньше него (core-каскад floatwin делает это
 * автоматически; прямые platform-вызовы отвечают сами). Нарушение порядка
 * не даёт UAF: destroy/release_heap share group отсоединяет живые
 * устройства (group pointer -> NULL, деградированный рендер), но
 * атласная публикация и текст после этого не гарантированы.
 */
void forma_platform_window_destroy(
	FormaPlatformWindow *window
);

/*
 * Этап 2: создаёт спутниковое окно owner - нативную плавающую поверхность
 * (POPUP_MENU, без нативного титлбара), скрытую при создании; GL-контекст
 * вступает в share group контекста owner, шрифты adopt'ятся из owner.
 * focusable=false создаёт окно с SDL_WINDOW_NOT_FOCUSABLE (R-SDL-1:
 * клавиатурная политика задаётся только при создании). Откатывает всё
 * созданное при частичной инициализации.
 */
FormaPlatformWindow *forma_platform_window_create_satellite(
	FormaPlatformWindow *owner,
	const FormaWindowConfig *config,
	bool focusable
);

/*
 * Test seam (этап 2): подмена результата инициализации GL-устройства
 * спутника. Если установлен и возвращает true, forma_platform_window_create_satellite
 * имитирует отказ nk_sdl3_init на самой глубокой точке частичной
 * инициализации (окно и контекст созданы, реестр заполнен) и выполняет
 * полный rollback. Production-код шов не задаёт.
 */
extern bool (*forma_platform_satellite_init_fail_hook)(void);

/*
 * Test seam (GFX-02): инъекция отказа make-current. Если установлен и
 * возвращает true, forma_platform_make_context_current возвращает false без
 * SDL-вызова - путь teardown не снимает GL-часть устройства. Сценарий
 * обязан снять шов после проверки; production-код шов не задаёт.
 */
extern bool (*forma_platform_make_context_fail_hook)(void);

/*
 * Test seam (GFX-02): число устройств, зарегистрированных в share group
 * backend'а окна-владельца группы (root; у спутника группы нет и вернётся 0).
 * Проверка чистоты реестра после отказного destroy. Только тестовые сборки.
 */
#ifdef FORMA_TEST_WINDOWS_HIDDEN
int forma_platform_test_group_consumer_count(const FormaPlatformWindow *owner);
#endif

/*
 * Test seam (GFX-03): число отложенных удалений shared-объектов (image
 * texture/fence) в share group владельца группы (root). Проверка отложенной
 * GC-очереди после отказного image destroy и её drain при первом доступном
 * контексте. Только тестовые сборки.
 */
#ifdef FORMA_TEST_WINDOWS_HIDDEN
int forma_platform_test_group_deferred_count(const FormaPlatformWindow *owner);
#endif

/*
 * Этап 2: окна в одной share group атласа (само окно; либо спутник и его
 * root). Обязательное условие использования window-owned ресурса (image,
 * font) чужого окна.
 */
bool forma_platform_same_share_group(
	const FormaPlatformWindow *a,
	const FormaPlatformWindow *b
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
 * Размер GPU-атласа шрифтов текущего поколения (tex_width x tex_height
 * последнего успешного stash_end). Нулевые значения - атлас ещё не
 * запечён. Для тестов и замеров стоимости диапазонов.
 */
bool forma_platform_font_atlas_size(
	const FormaPlatformWindow *window,
	int *width,
	int *height
);

/*
 * Проверка отсутствия неотработанных GL-ошибок на контексте окна
 * (drain glGetError до GL_NO_ERROR). Контекст окна делается текущим.
 * Возвращает false при ошибке контекста или наличии GL-ошибок.
 */
bool forma_platform_gl_error_check(FormaPlatformWindow *window);

/*
 * Годится ли сообщённая загрузчиком версия OpenGL (GLAD_MAKE_VERSION) для
 * пайплайна: шейдеры `#version 330 core` требуют не младше 3.3. Младший
 * драйвер оставляет указатели функций 2.0+ NULL, и первый же GL-вызов после
 * такого «успеха» gladLoadGL убивает процесс (0xC0000005) вместо отказа.
 */
bool forma_platform_gl_version_supported(int version);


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
 * Nuklear-представление platform font (для тестов и замеров: проба глифов
 * через nk_font_find_glyph). NULL - у handle нет font текущего поколения.
 */
const struct nk_font *forma_platform_font_nuklear(const FormaPlatformFont *font);

/*
 * Q8: устройство backend окна (struct nk_sdl3_device*) для чтения
 * переносимых счётчиков кадра nk_sdl3_device_stats_get в замерах (vqlab).
 * NULL - окно или устройство не созданы.
 */
void *forma_platform_nk_device(const FormaPlatformWindow *window);

#ifdef FORMA_TEST_WINDOWS_HIDDEN
/*
 * P3 §1: переопределение oversample запекания шрифтов для лабораторных A/B
 * (vqlab). Только в тестовых копиях библиотеки; вызывать до создания окна.
 * Значения вне 1..8 игнорируются.
 */
void forma_platform_test_set_oversample(int oversample_h, int oversample_v);

/*
 * P3 §3: переключение субпиксельной горизонтали текста для лабораторных
 * A/B (vqlab). Только в тестовых копиях библиотеки.
 */
void forma_platform_test_set_text_subpixel(int enabled);

/*
 * Этап 7: SDL_Window* поверхности окна (спутника или root) для нативных
 * проб геометрии в test_floatwin_geometry (Win32 GetWindowRect,
 * SDL_SetWindowSize root). NULL при отказе.
 */
void *forma_platform_test_window_handle(const FormaPlatformWindow *window);
#endif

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
 * EVT-01/EVT-02: предикат «окно держит захват мыши» (pointer capture).
 * SDL3 поставляет zero-id mouse-события (глобальные экранные координаты) и
 * BUTTON_UP с чужим windowID; в многококонной группе routing доставляет
 * их только окнам с сработавшим предикатом, с переэкранированием
 * координат в локальные. Ядро ставит запрос после создания окна. Без
 * запроса (по умолчанию) zero-id mouse-события в группе с несколькими
 * окнами отбрасываются (см. также одноконный fallback в диспетчере);
 * чужой BUTTON_UP доставляется только окну-владельцу события.
 * События с неизвестным/уничтоженным windowID: MOTION/BUTTON_DOWN
 * отбрасываются (кадр координат исчез, фиктивные позиции недопустимы);
 * BUTTON_UP завершает захват по фактической глобальной позиции курсора,
 * выведенной из потока mouse-событий, в каждом окне-держателе — без
 * ложных кликов и телепортов; если курсор ещё не наблюдался, событие
 * отбрасывается, захват развивает следующий штатный mouse-поток.
 */
typedef bool (*FormaPlatformCaptureQueryFn)(void *userdata);
void forma_platform_set_capture_query(
	FormaPlatformWindow *window,
	FormaPlatformCaptureQueryFn query,
	void *userdata
);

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

/*
 * Этап 2: adoption shared image окном, отличным от окна-владельца - wait
 * publish-fence в текущем контексте (в share group) до первого семпла.
 * Идемпотентно по указателю image.
 */
bool forma_platform_image_adopt(
	FormaPlatformWindow *window,
	FormaPlatformImage *image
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

/*
 * Публикация массива FormaClipRecord кадра (clipping §4.2 п.7). Копия в
 * свободный слот платформенного окна под seqlock (§3: читатель системного
 * hit-test асинхронен и всегда видит либо стабильный снимок, либо «цепи
 * нет»; inconsistent-снимок не отдаётся). Массивы не шринкуются: ёмкость
 * растёт только вверх, блоки предыдущих поколений удерживаются до
 * разрушения окна (читатель держит указатель вне блокировки).
 * count == 0 - штатный кадр без цепей (снимок «цепи нет»).
 * false - отказ роста буфера (OOM): публикация не выполняется, остаётся
 * последний валидный снимок.
 */
bool forma_platform_window_set_clip_records(
	FormaPlatformWindow *window,
	const struct FormaClipRecord *records,
	size_t count
);

/*
 * EVT-13: забрал бы WM press в этой логической точке (system move по
 * draggable-региону либо resize по полосе окна). Критерий и приоритет -
 * те же, что у WM hit-test callback, по снимку регионов последнего синка.
 * true для окон без custom titlebar всегда false.
 */
bool forma_platform_os_captures_press(
	FormaPlatformWindow *window,
	float x,
	float y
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
 * K6: состояние нормализованного логического ввода окна (FormaPlatformInput в
 * platform_types.h) - единственный источник правды Forma для удержания кнопок
 * мыши, кадровых переходов кнопок и клавиш прокрутки. Собственная семантика,
 * без NK-типов и NK-констант; позиция указателя для решений Forma остаётся в
 * Event Core (mouse_x/mouse_y/mouse_seen).
 *
 * button - код кнопки SDL3 (1 = левая). Вне трёх кнопок, наблюдаемых слоем
 * виджетов, возвращается «ничего не было»: down=false, переходов нет, точка
 * (0, 0). key принимает классы FORMA_KEY_CLASS_SCROLL_*; прочий клавиатурный
 * ввод Forma получает подписочными событиями, а не состоянием.
 *
 * pressed - latch DOWN-перехода кадра (активен и после отпускания в том же
 * кадре); released - последний переход кадра был UP; clicked - любой переход
 * кадра; edge_point - позиция последнего перехода.
 */
bool forma_platform_input_button_down(const FormaPlatformWindow *window, int button);
bool forma_platform_input_button_pressed(const FormaPlatformWindow *window, int button);
bool forma_platform_input_button_released(const FormaPlatformWindow *window, int button);
bool forma_platform_input_button_clicked(const FormaPlatformWindow *window, int button);
void forma_platform_input_button_edge_point(const FormaPlatformWindow *window, int button, float *x, float *y);
bool forma_platform_input_scroll_key_pressed(const FormaPlatformWindow *window, FormaKeyClass key);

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

/*
 * Этап 7 (FloatWin): масштаб отображения поверхности (ui_scale), для
 * core-конверсии логических координат root в native rel спутника.
 */
float forma_platform_window_scale(const FormaPlatformWindow *window);

/*
 * Этап 7 (FloatWin): позиция спутника в native px относительно parent
 * (координатное пространство SDL popup). Совпадающая позиция не
 * переотправляется: дифф против последней применённой; root-переезды SDL
 * отрабатывает сам, сохраняя rel.
 */
bool forma_platform_window_set_position(FormaPlatformWindow *window, int rel_x, int rel_y);

/* Последняя применённая set_position позиция (rel к parent); false —
 * позиционирования ещё не было. */
bool forma_platform_window_position(const FormaPlatformWindow *window, int *rel_x, int *rel_y);

/*
 * Этап 7 (FloatWin): программный логический размер спутника. Конверсия в
 * native — масштабом поверхности; нативная клампа min/max окна применяется
 * SDL. Совпадающий размер не переотправляется.
 */
bool forma_platform_window_set_logical_size(FormaPlatformWindow *window, int width, int height);

/* Window: заголовок, прогресс панели задач, иконка, flash, видимость. */
void forma_platform_window_set_title(FormaPlatformWindow *window, const char *title);
bool forma_platform_window_set_progress_state(FormaPlatformWindow *window, FormaProgressState state);
bool forma_platform_window_set_progress_value(FormaPlatformWindow *window, float value);
bool forma_platform_window_set_icon(FormaPlatformWindow *window, const char *path);
bool forma_platform_window_flash(FormaPlatformWindow *window, FormaFlashOperation operation);
bool forma_platform_window_set_visible(FormaPlatformWindow *window, bool visible);
/* Актуальная SDL-видимость окна (флаг HIDDEN, не «запрошенная» forma-стором).
 * Для sync-переходов спутников: owned popup ОС скрывает/показывает сам при
 * minimize/restore/hide root - лишний set_visible гонится с WM_SHOWWINDOW и
 * портит Win32-книгу ShowOwnedPopups; вызывать только при расхождении. */
bool forma_platform_window_get_visible(const FormaPlatformWindow *window);

/*
 * 2.0: состояние окна. set_state — request/ack SDL: запрос асинхронен, WM
 * может отказать; true = запрос принят, а не «состояние изменилось».
 * Фактический переход платформа записывает в raw-поток
 * (FORMA_RAW_EVENT_WINDOW_MINIMIZED/MAXIMIZED/RESTORED). MAXIMIZED при
 * отсутствии resizable — отказ без SDL-вызова. get_state читает актуальные
 * SDL-флаги на момент вызова (не «состояние на момент события»).
 */
bool forma_platform_window_set_state(FormaPlatformWindow *window, FormaWindowState state);
FormaWindowState forma_platform_window_get_state(const FormaPlatformWindow *window);

/*
 * Этап 5: SDL_WINDOW_TRANSPARENT подтверждён созданием окна (запрос
 * transparent/rounding конфига мог быть отклонён платформой — core пишет
 * INFO-предупреждение один раз на окно). false = прямоугольное окно.
 */
bool forma_platform_window_is_transparent(const FormaPlatformWindow *window);

/*
 * 2.0: программный запрос закрытия. Ставит pending-флаг (идемпотентен) и
 * будит wait_event; frame_begin потребляет флаг после poll-цикла — при уже
 * стоящем close_requested (нативный запрос этого pump) запись raw-события
 * не повторяется. Дальнейший путь — существующий контур
 * FORMA_EVENT_WINDOW_CLOSE_REQUESTED и отмены через default_prevented.
 */
void forma_platform_window_request_close(FormaPlatformWindow *window);

/* Системное окружение и буфер обмена: platform passthrough SDL3.
 * Владение возвращённых строк - контракт публичного API (forma_system.h,
 * forma_clipboard.h): SDL-owned const либо caller-owned через forma_free. */
const char *forma_platform_app_dir(void);
char *forma_platform_pref_dir(const char *org, const char *app);
const char *forma_platform_user_folder(FormaUserFolder folder);
bool forma_platform_open_url(const char *url);

bool forma_platform_clipboard_set_text(const char *text);
char *forma_platform_clipboard_get_text(void);
bool forma_platform_clipboard_has_text(void);
bool forma_platform_clipboard_set_data(FormaClipboardDataFn callback,
	FormaClipboardCleanupFn cleanup, void *userdata,
	const char *const *mime_types, size_t mime_type_count);
bool forma_platform_clipboard_clear_data(void);
void *forma_platform_clipboard_get_data(const char *mime_type, size_t *size);
bool forma_platform_clipboard_has_data(const char *mime_type);
char **forma_platform_clipboard_get_mime_types(size_t *count);
void forma_platform_free(void *memory);

/* Нативный диалог выбора файла/каталога. callback вызывается ровно один
 * раз (контракт SDL), с любого потока; filelist - контракт SDL (NULL -
 * ошибка, пустой список - отмена), действителен только внутри callback.
 * Строки configs/filters принадлежат вызывающему и действительны до callback. */
typedef void (*FormaPlatformDialogCallbackFn)(void *userdata, const char *const *filelist);
bool forma_platform_show_file_dialog(FormaFileDialogKind kind, FormaPlatformWindow *window,
	const char *title, const char *accept, const char *cancel, const char *location,
	const FormaFileDialogFilter *filters, size_t filter_count, bool many,
	FormaPlatformDialogCallbackFn callback, void *userdata);

/*
 * System Tray. entries читаются (включая строки label) только во время
 * create - SDL копирует их; callback доставляет клик пункта (entry_id -
 * индекс в entries, checked - актуальное состояние checkbox) в потоке
 * create (SDL срабатывает внутри pump), возможно внутри render - прямой
 * доступ к дереву запрещён, только постановка задач.
 *
 * NULL-возврат: OOM, отсутствие tray-поддержки платформы. При успехе
 * platform владеет SDL-объектом до forma_platform_tray_destroy.
 */
typedef void (*FormaPlatformTrayCallbackFn)(void *userdata, uint32_t entry_id, bool checked);
FormaPlatformTray *forma_platform_tray_create(FormaPlatformWindow *window,
	const char *icon_path, const char *tooltip,
	const FormaTrayEntryConfig *entries, size_t entry_count,
	FormaPlatformTrayCallbackFn callback, void *userdata);
void forma_platform_tray_destroy(FormaPlatformTray *tray);
bool forma_platform_tray_entry_set_checked(FormaPlatformTray *tray, uint32_t entry_id, bool checked);
bool forma_platform_tray_entry_set_enabled(FormaPlatformTray *tray, uint32_t entry_id, bool enabled);

#endif