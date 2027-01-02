#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>

#include <SDL3/SDL.h>
#include <glad/gl.h>
#include "core/diag/forma_diag_internal.h"
#include "platform/forma_gl_unpack_internal.h"
#include "rendering/forma_nuklear_effect_bridge_internal.h"
#include "rendering/forma_nuklear_clip_bridge_internal.h"
#include "shaders/forma_window_shape_gl_internal.h"

#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include <nuklear/nuklear_sdl3_gl3.h>

#include "platform/platform.h"

#include <stb/stb_image.h>

#define FORMA_WINDOW_RESIZE_BORDER 6

/* P3 §1: oversampling запекания шрифтов. Production default 1×1 — вердикт
 * аудита render-regression-audit-2026-11-29: побитовый A/B доказал, что весь
 * сдвиг метрик текста a459b2e (промежуточные пиксели +11–44% на 9 кеглях,
 * обвал сплошных на мелких) создаётся box-даунсемплом oversampled-растра;
 * при (1,1) метрики побитово совпадают с до-P3. Вердикт P3 A/B 2026-11-27
 * (4×4 убирает лесенки 1×1 на 9–24px) не воспроизводится как выигрыш:
 * смягчение рамп читается как размытие. Compile-time значения задают
 * МАКСИМУМ: адаптивный клэмп по bake-размеру только понижает (§2/§5),
 * подняться выше дефолта tiers не могут. Сборки лаборатории
 * (FORMA_TEST_WINDOWS_HIDDEN) переопределяют на лету для A/B.
 * Верхняя граница = STBTT_MAX_OVERSAMPLE. */
#ifndef FORMA_FONT_OVERSAMPLE_H
#define FORMA_FONT_OVERSAMPLE_H 1
#endif
#ifndef FORMA_FONT_OVERSAMPLE_V
#define FORMA_FONT_OVERSAMPLE_V 1
#endif
#if FORMA_FONT_OVERSAMPLE_H < 1 || FORMA_FONT_OVERSAMPLE_H > 8 || \
	FORMA_FONT_OVERSAMPLE_V < 1 || FORMA_FONT_OVERSAMPLE_V > 8
#error "FORMA_FONT_OVERSAMPLE_H/V must be in 1..8 (STBTT_MAX_OVERSAMPLE)"
#endif

/* P3 §2/§5: пороги адаптивного клэмпа oversampling по растровому размеру
 * (см. forma_platform_oversample_for_size). */
#ifndef FORMA_FONT_OVERSAMPLE_2X_ABOVE
#define FORMA_FONT_OVERSAMPLE_2X_ABOVE 32.0f
#endif
#ifndef FORMA_FONT_OVERSAMPLE_1X_ABOVE
#define FORMA_FONT_OVERSAMPLE_1X_ABOVE 64.0f
#endif

static int forma_platform_oversample_h = FORMA_FONT_OVERSAMPLE_H;
static int forma_platform_oversample_v = FORMA_FONT_OVERSAMPLE_V;

static void forma_platform_oversample_for_size(float bake_size, int *out_h,
                                               int *out_v) {
	int h = forma_platform_oversample_h;
	int v = forma_platform_oversample_v;
	if (bake_size >= FORMA_FONT_OVERSAMPLE_1X_ABOVE) {
		h = 1;
		v = 1;
	} else if (bake_size >= FORMA_FONT_OVERSAMPLE_2X_ABOVE) {
		if (h > 2) h = 2;
		if (v > 2) v = 2;
	}
	*out_h = h;
	*out_v = v;
}

#ifdef FORMA_TEST_WINDOWS_HIDDEN
void forma_platform_test_set_oversample(int oversample_h, int oversample_v)
{
	if (oversample_h >= 1 && oversample_h <= 8) forma_platform_oversample_h = oversample_h;
	if (oversample_v >= 1 && oversample_v <= 8) forma_platform_oversample_v = oversample_v;
}

void forma_platform_test_set_text_subpixel(int enabled)
{
	nk_sdl3_text_subpixel_x = enabled ? 1 : 0;
}
#endif


#define FORMA_SCROLLBAR_DEFAULT_SIZE 10.0f
#define FORMA_SCROLLBAR_DEFAULT_THICKNESS 4.0f
#define FORMA_SCROLLBAR_DEFAULT_END_PADDING 8.0f
#define FORMA_SCROLLBAR_DEFAULT_TRACK_RADIUS 5.0f
#define FORMA_SCROLLBAR_DEFAULT_CURSOR_RADIUS 2.0f

#define FORMA_SLIDER_DEFAULT_HEIGHT 4.0f
#define FORMA_SLIDER_DEFAULT_CURSOR_SIZE 16.0f
#define FORMA_SLIDER_DEFAULT_TRACK_RADIUS 4.0f

/* Кадровый staging текстового события (0.9.1 §1): полный текст целиком в
 * границах единого капа (EVT-07: FORMA_TEXT_STAGE_BYTES == копия raw-снапшота,
 * один усечённый префикс и подписчикам, и Nuklear), captured - вошла ли
 * запись в снапшот. Усечение длинных коммитов - только по границе UTF-8 (R04)
 * с journal-сигналом EVENT_TEXT_TRUNCATED (не молча). */
#define FORMA_TEXT_STAGE_BYTES FORMA_RAW_EVENT_TEXT_MAX
typedef struct {
	char text[FORMA_TEXT_STAGE_BYTES];
	unsigned length;
	bool captured;
} FormaStagedText;

/* EVT-07: единая политика длины текста на пути от SDL до потребителей.
 * Префикс не длиннее capacity-1 байт, срез отступает к началу UTF-8
 * последовательности (продолжающие байты 10xxxxxx). Возвращает итоговую
 * длину; отсечённые байты прибавляются к кадровому счётчику. */
static size_t forma_text_utf8_prefix(const char *text, size_t length, size_t capacity,
	unsigned *truncated_bytes) {
	if (length < capacity) return length;
	size_t cut = capacity - 1;
	while (cut > 0 && ((unsigned char)text[cut] & 0xC0) == 0x80) cut--;
	if (truncated_bytes && cut < length) *truncated_bytes += (unsigned)(length - cut);
	return cut;
}

struct FormaPlatformFont {
	struct nk_font *font;
	/* P11: font_set проверяет членство указателя в текущем наборе и
	 * generation; owner не хранится — чужой window-handle не входит в набор. */
	uint64_t generation;
};

struct FormaPlatformImage {
	GLuint texture;
	struct nk_image image;
	int width;
	int height;
	/* §3.1.1: заголовок публикации. Upload immutable, re-publish нет -
	 * fence живёт до уничтожения ресурса (п.2/5/6 §3.1.1). */
	GLsync publish_fence;
	uint64_t publish_generation;
};

struct FormaPlatformWindow {
	SDL_Window *handle;
	SDL_GLContext context;
	struct nk_sdl3_device *nksdl;
	struct nk_context *nk;

	float ui_scale;
	int min_width, min_height, max_width, max_height;
	/* Этап 7 (FloatWin): последняя применённая native-позиция спутника
	 * относительно parent (координаты SDL popup). Дифф против intended
	 * каждый кадр каскада; root-переезды SDL отрабатывает сам, сохраняя
	 * rel — хранимое значение меняется только нашими вызовами. */
	int position_x, position_y;
	bool position_applied;

	FormaPlatformFont *fonts;
	size_t font_count;
	FormaPlatformFontConfig *font_configs;
	float font_raster_scale;
	/* GFX-10: latch детерминированного отказа DPI-перепечения. Повтор
	 * той же шкалы не ретраится каждый кадр (полный rebuild атласа на
	 * отказном пути дорог); новая шкала даёт новую попытку. */
	bool font_raster_fail_latched;
	float font_raster_fail_scale;
	struct nk_font *default_font;
	/* P11: поколение набора fonts — растёт на каждом успешном build. */
	uint64_t fonts_generation;

	FormaPlatformHitRegion *hit_regions;
	size_t hit_region_count;
	size_t hit_region_capacity;

	/*
	 * Geometric clipping §4.2 п.7: снимки цепей арены для асинхронного
	 * системного hit-test. Два слота под seqlock: публикация пишет
	 * неактивный слот и переводит счётчик на следующий чётный номер
	 * (release); читатель снимает acquire-номер, читает активный слот,
	 * считает hit и перепроверяет номер - несовпадение отбрасывает попытку
	 * (одна повторная, затем вырожденный случай «цепи нет»). Активный слот
	 * выводится из счётчика ((seq >> 1) & 1), отдельного поля не нужно.
	 * Рост ёмкости - только новым блоком: прежний переезжает в clip_retired
	 * и удерживается до разрушения окна, поэтому читатель вне блокировки
	 * никогда не держит освобождённую память.
	 */
	FormaClipRecord *clip_records[2];
	size_t clip_record_count[2];
	size_t clip_record_capacity[2];
	FormaClipRecord **clip_retired;
	size_t clip_retired_count;
	size_t clip_retired_capacity;
	atomic_uint clip_seq;
	/* Буфер выживших слоёв адаптера clip_resolve (UI-поток, кадр): растёт
	 * до точного размера цепи без капа (D9), только вверх, без шринка. */
	FormaClipLayer *clip_layers;
	size_t clip_layer_capacity;

	FormaRawEvent *raw_events;
	size_t raw_event_count;
	size_t raw_event_capacity;
	bool raw_event_oom;
	/* K6: логическое состояние ввода (удержание кнопок, переходы кадра,
	 * клавиши прокрутки). Ведётся на тех же событиях и в том же порядке, что
	 * фид Nuklear, - см. FormaPlatformInput. */
	FormaPlatformInput input;
	/* Предыдущее SDL-событие потока было motion: коалесценция допустима
	 * только для смежных в SDL-потоке motion; любое другое событие
	 * (записываемое или нет) разрывает серию. */
	bool raw_event_stream_last_move;
	/* EVT-07: байты, отсечённые на едином капе текста этого кадра; одна
	 * journal-запись в хвосте pump. */
	unsigned text_truncated_bytes;
	/* GFX-21: latch streak-а потери контекста — одна ERROR-запись до
	 * первого успешного frame_end. */
	bool context_lost_reported;
	/* RD-08: WARN о линейном фоллбеке — одна запись на окно. */
	bool pipeline_fallback_reported;

	/*
	 * Этап 1 (S7): per-window очередь SDL-событий. Единый pump (frame_begin
	 * любого зарегистрированного окна) диспетчит события по реестру
	 * windowID→window в очереди владельцев; окно обрабатывает свою очередь
	 * в своём frame_begin внутри input-скобки. Хвостовая коалесценция
	 * motion сохраняет семантику «последняя позиция в кадре». OOM записи
	 * помечается sdl_queue_oom и в frame_begin окна сводится в
	 * raw_event_oom (контракт неполного кадра).
	 */
	SDL_Event *sdl_queue;
	size_t sdl_queue_count;
	size_t sdl_queue_capacity;
	bool sdl_queue_oom;

	/*
	 * Кадровое хранилище drop-строк (DROP_FILE/DROP_TEXT): SDL отдаёт
	 * temporary string, действительный только во время PollEvent, поэтому
	 * строка копируется при захвате и живёт до следующего frame_begin -
	 * тот же контракт валидности, что у raw-снапшота. Отказ копии помечает
	 * кадр неполным (raw_event_oom).
	 */
	char **drop_items;
	size_t drop_count;
	size_t drop_capacity;

	/*
	 * Кадровый staging текстового ввода (0.9.1 §1): текстовые события
	 * больше не кормятся в Nuklear при pump - очередь текста собирается
	 * после dispatch (per-event prevent). Полный текст хранится независимо
	 * от raw-снапшота (тот режет длинные тексты); captured - вошла ли
	 * запись в raw-снапшот и потому подвержена prevent (записи вне
	 * снапшота вставляются всегда). Записи сверх FORMA_TEXT_STAGE_MAX
	 * не staged и не вставляются (снапшотный лимит кадра); R04: усечённые
	 * и вытесненные записи считаются в staged_text_overflow - переполнение
	 * не теряется молча. Счётчики кадровые, сбрасываются в frame_begin.
	 */
	FormaStagedText staged_texts[FORMA_TEXT_STAGE_MAX];
	size_t staged_text_count;
	unsigned staged_text_overflow;

	Uint64 last_frame_ticks;

	bool resizable;
	bool custom_titlebar;
	bool close_requested;
	/*
	 * 2.0: программный запрос закрытия (forma_platform_window_request_close).
	 * Пишется UI-потоком между кадрами (в т.ч. из callback во время render),
	 * потребляется в frame_begin после poll-цикла: нативные запросы этого
	 * pump уже выставили close_requested, поэтому дубль не записывается.
	 * Прямой push в raw-буфер невозможен - буфер сбрасывается в начале
	 * каждого frame_begin.
	 */
	bool close_request_pending;

	/*
	 * E1: событие, потреблённое блокирующим wait_event. frame_begin
	 * обрабатывает его первым — порядок очереди сохраняется без
	 * пере-постановки в хвост. wakeup_event_type — зарегистрированный
	 * SDL_RegisterEvents тип для forma_platform_wakeup (0 — wakeup
	 * недоступен).
	 */
	SDL_Event pending_event;
	bool pending_valid;
	Uint32 wakeup_event_type;

	/*
	 * EVT-01/EVT-02: запрос ядра «держит ли это окно захват мыши» (pointer
	 * capture). SDL3 отдаёт zero-id mouse-события и чужие BUTTON_UP без
	 * привязки к окну; routing использует этот предикат для переэкранирования
	 * координат в локальные окна-держатели захвата.
	 */
	bool (*capture_query)(void *userdata);
	void *capture_query_userdata;

	/*
	 * Этап 2 (§3.1.1): share group атласа. Root создаёт группу и владеет
	 * ею (gl_group != NULL, satellite_parent == NULL); спутники ссылаются
	 * на группу root (gl_group == NULL, satellite_parent != NULL) и
	 * регистрируются в ней при nk_sdl3_init. GL-ресурсы атласа живут до
	 * destroy root; frame-fence каждого устройства живёт в его device.
	 */
	struct nk_sdl3_share_group *gl_group;
	FormaPlatformWindow *satellite_parent;

	/*
	 * Этап 2: идемпотентные adoption-записи shared image этого окна
	 * (forma_platform_image_adopt); уникальны по указателю image. Записи
	 * снимаются при forma_platform_image_destroy.
	 */
	FormaPlatformImage **image_adoptions;
	size_t image_adopt_count;
	size_t image_adopt_capacity;

	/*
	 * Этап 5: прозрачность и скругление окна (FormaWindowConfig.transparent /
	 * .rounding). transparent_requested — запрос конфига; у root это только
	 * явный transparent (rounding у окна с системным титлбаром неприменим
	 * и прозрачность из-за него не запрашивается), у безрамочного спутника
	 * transparent либо rounding > 0. transparent_active — SDL_WINDOW_TRANSPARENT
	 * подтверждён фактом создания (SDL-прозрачность нельзя включить после
	 * создания). shaped — регион SDL_SetWindowShape применён успешно;
	 * shape_px_w/h — пиксельный размер применённой маски (пере-применение в
	 * frame_end при изменившемся размере: SDL сам растягивает сохранённую
	 * маску, точный радиус восстанавливает библиотека). shape_gl — erase-пасс
	 * визуального скругления, контейнерные GL-объекты живут в контексте этого
	 * окна. Скругление применимо безрамочным окнам (спутник; либо активный
	 * кастомный титлбар — forma_platform_window_set_custom_titlebar
	 * пере-применяет скругление при включении и снимает маску при выключении).
	 */
	bool transparent_requested;
	bool transparent_active;
	/* GFX-13: подряд идущие кадры с отказом nk_convert (0 = предыдущий
	 * кадр представлен). Одна ERROR-запись на streak — как при потере
	 * контекста; журнал не тонет в пер-кадровом шуме устойчивого OOM. */
	int render_fail_streak;
	bool shaped;
	float rounding;
	int shape_px_w, shape_px_h;
	FormaWindowShapeGL shape_gl;
};

#ifdef FORMA_TEST_WINDOWS_HIDDEN
void *forma_platform_test_window_handle(const FormaPlatformWindow *window)
{
	return window && window->handle ? (void *)window->handle : NULL;
}
#endif

struct FormaPlatformLock {
	SDL_Mutex *mutex;
};

/*
 * Текстовые диапазоны задаются caller'ом конфигов (configs[i].ranges —
 * плоские пары nk_rune с терминатором 0). Platform хранит собственную
 * копию массива: nk_font_config хранит указатель range до конца жизни
 * font, массив caller'а действует только на время rebuild.
 */

/* Тестовый шов (GFX-02): инъекция отказа make-current. NULL - штатное
 * поведение; сценарий обязан снять шов после проверки. */
bool (*forma_platform_make_context_fail_hook)(void) = NULL;

/* RD-08 test seam: форс линейного фоллбека (§5.6) для всех создаваемых
 * после установки окон — device_create пропускает щуп sRGB и переводит
 * устройство в фоллбек-режим. NULL - решение по щупу. Сценарий обязан
 * снять шов после проверки. */
bool (*forma_platform_pipeline_force_linear_fallback)(void) = NULL;

/* Минимальная версия OpenGL, годная для пайплайна: все шейдеры —
 * `#version 330 core` (nuklear_sdl3_gl3.h, forma_gaussian_gl.c,
 * forma_window_shape_gl.c), и контекст запрашивается 3.3 core. Возврат
 * gladLoadGL — GLAD_MAKE_VERSION(major, minor) из GL_VERSION, а не признак
 * годности: на драйвере 1.1 (Windows GDI Generic, когда программный GL не
 * разложен рядом с бинарником) загрузчик возвращает 10001 и nonzero-успех,
 * указатели функций 2.0+ остаются NULL, и первый же glCreateProgram даёт
 * 0xC0000005 вместо отказа. 0 — загрузчик не нашёл glGetString. */
bool forma_platform_gl_version_supported(int version) {
	return version >= GLAD_MAKE_VERSION(3, 3);
}

/* Тестовый шов: подставляет версию GL вместо сообщённой драйвером — младшего
 * драйвера на здоровом хосте не получить, а проверить нужно именно отказ до
 * первого GL-вызова, а не AV. NULL - штатное поведение; сценарий обязан снять
 * шов после проверки. */
int (*forma_platform_gl_version_hook)(void) = NULL;

/* GFX-03: drain отложенных удалений группы окна (форвард: определение ниже). */
static struct nk_sdl3_share_group *forma_platform_window_group(const FormaPlatformWindow *window);

static bool forma_platform_make_context_current(FormaPlatformWindow *window) {
	if (!window || !window->handle || !window->context) return false;
	if (forma_platform_make_context_fail_hook && forma_platform_make_context_fail_hook()) return false;
	bool ok = (SDL_GL_GetCurrentWindow() == window->handle && SDL_GL_GetCurrentContext() == window->context) ||
		SDL_GL_MakeCurrent(window->handle, window->context);
	/* GFX-03: первый доступный контекст группы исполняет отложенные удаления
	 * (wait-all протокол §3.1.1 п.6 внутри drain). */
	if (ok) nk_sdl3_group_drain_deferred(forma_platform_window_group(window));
	return ok;
}

/*
 * §7: синтетическое масштабирование для лабораторных прогонов. FORMA_UI_SCALE
 * переопределяет display_scale от SDL (реальный DPI доступен без неё) и
 * действует на оба потребителя: ui_scale окна и растеризационный масштаб
 * атласа. Неконечное/неположительное значение игнорируется.
 */
static float forma_platform_env_scale_override(void) {
	const char *raw = SDL_getenv("FORMA_UI_SCALE");
	float value;
	if (!raw || !*raw) return 0.0f;
	value = (float)SDL_atof(raw);
	return (isfinite(value) && value > 0.0f) ? value : 0.0f;
}

static float forma_platform_get_ui_scale(SDL_Window *handle) {
	float display_scale = forma_platform_env_scale_override();
	if (display_scale <= 0.0f) display_scale = SDL_GetWindowDisplayScale(handle);
	float pixel_density = SDL_GetWindowPixelDensity(handle);

	if (!isfinite(display_scale) || !isfinite(pixel_density) || display_scale <= 0.0f || pixel_density <= 0.0f) return 1.0f;

	float scale = display_scale / pixel_density;
	return isfinite(scale) && scale > 0.0f ? scale : 1.0f;
}

static float forma_platform_font_raster_scale(SDL_Window *handle) {
	float density = SDL_GetWindowPixelDensity(handle);
	float display_scale = forma_platform_env_scale_override();
	if (display_scale <= 0.0f) display_scale = SDL_GetWindowDisplayScale(handle);
	if (!isfinite(density) || density <= 0.0f || !isfinite(display_scale) || display_scale <= 0.0f) return 1.0f;
	return display_scale;
}

static void forma_platform_font_configs_free(FormaPlatformFontConfig *configs, size_t count) {
	if (!configs) return;
	for (size_t i = 0; i < count; i++) {
		free((void *)configs[i].path);
		free((void *)configs[i].ranges);
	}
	free(configs);
}

static FormaPlatformFontConfig *forma_platform_font_configs_copy(const FormaPlatformFontConfig *configs, size_t count) {
	if (!count) return NULL;
	if (count > SIZE_MAX / sizeof(*configs)) return NULL;
	FormaPlatformFontConfig *copy = calloc(count, sizeof(*copy));
	if (!copy) return NULL;
	for (size_t i = 0; i < count; i++) {
		size_t length = strlen(configs[i].path);
		if (length == SIZE_MAX) { forma_platform_font_configs_free(copy, count); return NULL; }
		char *path = malloc(length + 1);
		if (!path) { forma_platform_font_configs_free(copy, count); return NULL; }
		memcpy(path, configs[i].path, length + 1);
		copy[i].path = path;
		copy[i].size = configs[i].size;
		copy[i].glyphs = configs[i].glyphs;
		if (configs[i].ranges) {
			/* Плоские пары с терминатором 0: [f, t, ..., 0]. */
			size_t entries = 0;
			while (configs[i].ranges[entries]) entries++;
			if (entries % 2 != 0 || entries > SIZE_MAX / sizeof(uint32_t) - 1) {
				forma_platform_font_configs_free(copy, count);
				return NULL;
			}
			uint32_t *ranges = malloc((entries + 1) * sizeof(*ranges));
			if (!ranges) { forma_platform_font_configs_free(copy, count); return NULL; }
			memcpy(ranges, configs[i].ranges, (entries + 1) * sizeof(*ranges));
			copy[i].ranges = ranges;
		}
	}
	return copy;
}

static void forma_platform_font_apply_scale(struct nk_font *font, float logical_size, float raster_scale) {
	font->scale = 1.0f / raster_scale;
	font->handle.height = logical_size;
}

/* Активный слот снимка цепей для читателя того же потока, что публикует
 * (resolve-адаптер исполняется в render UI-потока): relaxed достаточно -
 * писатель один и это тот же поток. */
static const FormaClipRecord *forma_platform_clip_active_records(const FormaPlatformWindow *window, size_t *count) {
	unsigned seq = atomic_load_explicit(&window->clip_seq, memory_order_relaxed);
	unsigned slot = (seq >> 1) & 1u;
	*count = window->clip_record_count[slot];
	return window->clip_records[slot];
}

/*
 * Точка внутри цепи региона по снимку под seqlock (clipping §3). Читатель -
 * WM-поток: acquire-номер, обход активного слота, перепроверка номера после
 * обхода. Схема двойного буфера исключает разрыв чтения публикацией: пишется
 * всегда неактивный слот; порвать попытку может только вторая публикация
 * подряд (она пишет слот читателя), и её bump номера ловится перепроверкой.
 * Несовпавший номер отбрасывает попытку; одна повторная, затем - вырожденный
 * случай «регион без цепи»: устойчивый издатель (два гона подряд в
 * микросекундном окне) делает корректный снимок недостижимым, штатная
 * публикация - одна на кадр.
 */
static bool forma_platform_clip_point_inside(FormaPlatformWindow *window, unsigned int clip_shape_id, float x, float y) {
	const struct nk_draw_list *list = window->nk ? &window->nk->draw_list : NULL;
	for (int attempt = 0; attempt < 2; ++attempt) {
		unsigned seq = atomic_load_explicit(&window->clip_seq, memory_order_acquire);
		unsigned slot = (seq >> 1) & 1u;
		const FormaClipRecord *records = window->clip_records[slot];
		size_t count = window->clip_record_count[slot];
		bool inside = forma_clip_chain_hit(records, count, clip_shape_id, list, x, y);
		if (atomic_load_explicit(&window->clip_seq, memory_order_acquire) == seq) return inside;
	}
	return true;
}

/*
 * Бэкенд-строка nk_sdl3_clip_layer (nuklear_sdl3_gl3.h) читает слои через
 * приведение указателя FormaClipLayer (мост), см. nk_sdl3_clip_resolve:
 * раскладки обязаны совпадать побитово. Единственное место, где видны оба
 * полных типа - здесь.
 */
_Static_assert(sizeof(FormaClipLayer) == sizeof(struct nk_sdl3_clip_layer) &&
                   offsetof(FormaClipLayer, radius) == offsetof(struct nk_sdl3_clip_layer, radius) &&
                   offsetof(FormaClipLayer, h) == offsetof(struct nk_sdl3_clip_layer, h),
    "clip layer layout parity FormaClipLayer vs nk_sdl3_clip_layer");

/*
 * Адаптер hook.clip_resolve бэкенда (P0 §3: мосты ставятся хуками, бэкенд
 * сам ничего не знает о FormaGUI). Обход дважды - подсчётный и заполняющий
 * (обход чистый, без состояния): буфер слоёв растёт до точного числа
 * выживших без капа (D9), шринка нет. false - цепи нет либо отказ роста
 * (OOM): команда ведёт себя как без маски.
 */
static bool forma_platform_clip_resolve_hook(void *userdata, unsigned int clip_shape_id,
	const struct FormaClipLayer **layers, size_t *count, unsigned int *role, float *bg_alpha) {
	FormaPlatformWindow *window = userdata;
	FormaClipChain chain;
	size_t records_count;
	const FormaClipRecord *records;

	if (!window || !window->nk || !clip_shape_id) return false;
	records = forma_platform_clip_active_records(window, &records_count);
	if (!records || !records_count) return false;
	if (!forma_clip_chain_walk(records, records_count, clip_shape_id, &window->nk->draw_list, NULL, &chain)) return false;

	if (chain.count > window->clip_layer_capacity) {
		FormaClipLayer *grown = realloc(window->clip_layers, chain.count * sizeof(*grown));
		if (!grown) return false;
		window->clip_layers = grown;
		window->clip_layer_capacity = chain.count;
	}

	if (!forma_clip_chain_walk(records, records_count, clip_shape_id, &window->nk->draw_list, window->clip_layers, &chain)) return false;
	*layers = window->clip_layers;
	*count = chain.count;
	*role = chain.role;
	*bg_alpha = chain.bg_alpha;
	return true;
}

/*
 * Адаптер hook.clip_slot_of (изолированная композиция): декодирование id в
 * слот арены. 0 = цепи нет/невозможный слот; маркер корня
 * FORMA_CLIP_SLOT_NONE моста командными id не носится — защита на испорченный
 * id всё равно нужна.
 */
static unsigned int forma_platform_clip_slot_of_hook(unsigned int clip_shape_id) {
	unsigned int slot = forma_clip_slot(clip_shape_id);
	return slot == FORMA_CLIP_SLOT_NONE ? 0u : slot;
}

/*
 * Адаптер hook.clip_resolve_scoped (изолированная композиция): протокол
 * clip_resolve с «этажом». floor_slot = 0 от бэкенда означает полный обход;
 * иначе слой floor'а (BASE-контейнер группы) и выше в цепь не входят, а
 * точка резолва на собственном BASE-контейнере этажа даёт роль 3 моста
 * (квадрат без слоёв, свой фон в bg_alpha). Скретч слоёв общий с
 * clip_resolve: бэкенд копирует слои до возврата из вызова.
 */
static bool forma_platform_clip_resolve_scoped_hook(void *userdata, unsigned int clip_shape_id,
	unsigned int floor_slot, const struct FormaClipLayer **layers, size_t *count,
	unsigned int *role, float *bg_alpha) {
	FormaPlatformWindow *window = userdata;
	FormaClipChain chain;
	size_t records_count;
	const FormaClipRecord *records;
	unsigned int floor = floor_slot ? floor_slot : FORMA_CLIP_SLOT_NONE;

	if (!window || !window->nk || !clip_shape_id) return false;
	records = forma_platform_clip_active_records(window, &records_count);
	if (!records || !records_count) return false;
	if (!forma_clip_chain_walk_scoped(records, records_count, clip_shape_id, floor,
		&window->nk->draw_list, NULL, &chain)) return false;

	if (chain.count > window->clip_layer_capacity) {
		FormaClipLayer *grown = realloc(window->clip_layers, chain.count * sizeof(*grown));
		if (!grown) return false;
		window->clip_layers = grown;
		window->clip_layer_capacity = chain.count;
	}

	if (!forma_clip_chain_walk_scoped(records, records_count, clip_shape_id, floor,
		&window->nk->draw_list, window->clip_layers, &chain)) return false;
	*layers = window->clip_layers;
	*count = chain.count;
	*role = chain.role;
	*bg_alpha = chain.bg_alpha;
	return true;
}

/* Разрушение всех блоков снимков цепей. Вызывается только на teardown-путях
 * после SDL_SetWindowHitTest(NULL)/SDL_DestroyWindow (читатель WM отключён)
 * и обнуляет поля, чтобы повторный вызов был безопасен. */
static void forma_platform_clip_records_free(FormaPlatformWindow *window) {
	for (unsigned slot = 0; slot < 2; ++slot) {
		free(window->clip_records[slot]);
		window->clip_records[slot] = NULL;
		window->clip_record_count[slot] = 0;
		window->clip_record_capacity[slot] = 0;
	}
	for (size_t i = 0; i < window->clip_retired_count; i++) free(window->clip_retired[i]);
	free(window->clip_retired);
	window->clip_retired = NULL;
	window->clip_retired_count = 0;
	window->clip_retired_capacity = 0;
	free(window->clip_layers);
	window->clip_layers = NULL;
	window->clip_layer_capacity = 0;
}

/* Единый критерий WM-перехвата для данной точки: физическая пара - для
 * полосы resize (WM мыслит физическими пикселями), логическая - для
 * региона walk. Возвращает результат, который forma_platform_hit_test
 * отдал бы WM для этих координат. */
static SDL_HitTestResult forma_platform_hit_result(FormaPlatformWindow *window, int px, int py, float x, float y) {
	if (window->resizable) {
		int width;
		int height;

		if (SDL_GetWindowSize(window->handle, &width, &height)) {
			const int border = FORMA_WINDOW_RESIZE_BORDER;

			bool left = px >= 0 && px < border;
			bool right = px >= width - border && px < width;
			bool top = py >= 0 && py < border;
			bool bottom = py >= height - border && py < height;

			if (top && left) return SDL_HITTEST_RESIZE_TOPLEFT;
			if (top && right) return SDL_HITTEST_RESIZE_TOPRIGHT;
			if (bottom && left) return SDL_HITTEST_RESIZE_BOTTOMLEFT;
			if (bottom && right) return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
			if (top) return SDL_HITTEST_RESIZE_TOP;
			if (bottom) return SDL_HITTEST_RESIZE_BOTTOM;
			if (left) return SDL_HITTEST_RESIZE_LEFT;
			if (right) return SDL_HITTEST_RESIZE_RIGHT;
		}
	}

	for (size_t i = window->hit_region_count; i > 0; i--) {
		const FormaPlatformHitRegion *region = &window->hit_regions[i - 1];

		if (x < region->x || y < region->y || x >= region->x + region->width || y >= region->y + region->height) continue;
		/* Clipping §3: регион под скруглённой цепью не перехватывается вне
		 * своей маски; согласование с рендером - через ту же реализацию
		 * обхода, что у GPU и внутреннего hit-test (D9). */
		if (region->clip_id && !forma_platform_clip_point_inside(window, region->clip_id, x, y)) continue;
		return region->draggable ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
	}

	return SDL_HITTEST_NORMAL;
}

/*
 * EVT-13: «заберёт ли WM этот press» - тот же критерий и тот же приоритет,
 * что у WM-callback (полоса resize перекрывает регионы, выше - верхний
 * draggable-регион). Координаты логические (raw-пространство Event Core).
 * dispatch DOWN помечает такую точку BLOCKED: виджет не активируется
 * параллельно с системным move/resize (двойное потребление).
 */
bool forma_platform_os_captures_press(FormaPlatformWindow *window, float x, float y) {
	if (!window || !window->custom_titlebar) return false;
	float scale = window->handle ? SDL_GetWindowDisplayScale(window->handle) : 0.0f;
	if (!(scale > 0.0f)) scale = window->ui_scale;
	if (!(scale > 0.0f)) scale = 1.0f;
	return forma_platform_hit_result(window, (int)(x * scale), (int)(y * scale), x, y) != SDL_HITTEST_NORMAL;
}

static SDL_HitTestResult SDLCALL forma_platform_hit_test(SDL_Window *handle, const SDL_Point *point, void *userdata) {
	FormaPlatformWindow *window = userdata;
	if (!window || !window->custom_titlebar || !point) return SDL_HITTEST_NORMAL;

	/* WIN-22: hit-test вызывается WM асинхронно (drag титлбара), кэш ui_scale
	 * обновляется только в хвосте frame_begin - на DPI-ребре внутри drag'а
	 * физическая точка уже в новой шкале, а кэш ещё в старой (границы drag'а
	 * смещены на кадр). Делим на фактический текущий scale окна, кэш -
	 * только когда SDL не отдал валидный. */
	float scale = SDL_GetWindowDisplayScale(handle);
	if (!(scale > 0.0f)) scale = window->ui_scale;
	float x = (float)point->x / scale;
	float y = (float)point->y / scale;

	return forma_platform_hit_result(window, point->x, point->y, x, y);
}

static void forma_platform_apply_scrollbar_defaults(struct nk_style_scrollbar *style, struct nk_vec2 padding) {
	struct nk_color transparent = nk_rgba(0, 0, 0, 0);

	style->normal = nk_style_item_color(transparent);
	style->hover = nk_style_item_color(transparent);
	style->active = nk_style_item_color(transparent);

	style->cursor_normal = nk_style_item_color(transparent);
	style->cursor_hover = nk_style_item_color(nk_rgba(130, 130, 144, 205));
	style->cursor_active = nk_style_item_color(nk_rgba(155, 155, 170, 240));

	style->border = 0.0f;
	style->rounding = FORMA_SCROLLBAR_DEFAULT_TRACK_RADIUS;
	style->border_cursor = 0.0f;
	style->rounding_cursor = FORMA_SCROLLBAR_DEFAULT_CURSOR_RADIUS;
	style->padding = padding;
	style->show_buttons = nk_false;
}

static void forma_platform_apply_slider_defaults(struct nk_style_slider *style) {
	struct nk_color transparent = nk_rgba(0, 0, 0, 0);

	style->normal = nk_style_item_color(transparent);
	style->hover = nk_style_item_color(transparent);
	style->active = nk_style_item_color(transparent);

	style->bar_normal = nk_rgb(48, 48, 48);
	style->bar_hover = nk_rgb(48, 48, 48);
	style->bar_active = nk_rgb(48, 48, 48);
	style->bar_filled = nk_rgb(80, 100, 220);

	style->cursor_normal = nk_style_item_color(nk_rgb(160, 160, 160));
	style->cursor_hover = nk_style_item_color(nk_rgb(92, 112, 232));
	style->cursor_active = nk_style_item_color(nk_rgb(68, 88, 208));

	style->border = 0.0f;
	style->rounding = FORMA_SLIDER_DEFAULT_TRACK_RADIUS;
	style->bar_height = FORMA_SLIDER_DEFAULT_HEIGHT;
	style->padding = nk_vec2(0.0f, 0.0f);
	style->spacing = nk_vec2(0.0f, 0.0f);
	style->cursor_size = nk_vec2(FORMA_SLIDER_DEFAULT_CURSOR_SIZE, FORMA_SLIDER_DEFAULT_CURSOR_SIZE);
}

static void forma_platform_apply_defaults(struct nk_context *nk) {
	float inset = (FORMA_SCROLLBAR_DEFAULT_SIZE - FORMA_SCROLLBAR_DEFAULT_THICKNESS) * 0.5f;

	nk->style.window.scrollbar_size = nk_vec2(FORMA_SCROLLBAR_DEFAULT_SIZE, FORMA_SCROLLBAR_DEFAULT_SIZE);
	forma_platform_apply_scrollbar_defaults(&nk->style.scrollv, nk_vec2(inset, FORMA_SCROLLBAR_DEFAULT_END_PADDING));
	forma_platform_apply_scrollbar_defaults(&nk->style.scrollh, nk_vec2(FORMA_SCROLLBAR_DEFAULT_END_PADDING, inset));
	forma_platform_apply_slider_defaults(&nk->style.slider);

	/*
	 * Multiline edit: nk_style_default скопировал style->scrollv в
	 * edit.scrollbar ДО применения темы, поэтому визуализация
	 * вертикального scrollbar'а edit остаётся в stock-стиле Nuklear.
	 * Механика (offset, wheel, thumb drag) остаётся за Nuklear —
	 * синхронизируется только стиль. padding.y = 0: собственный
	 * renderer FormaGUI не делает along-axis inset thumb'а, а
	 * nk_do_scrollbarv вычитает border+padding из thumb'а.
	 */
	nk->style.edit.scrollbar = nk->style.scrollv;
	nk->style.edit.scrollbar.padding.y = 0.0f;
}

bool forma_platform_runtime_start(void) {
#ifdef FORMA_TEST_WINDOWS_HIDDEN
	/* Показ тестового окна через SDL_ShowWindow идёт по SW_SHOW и забирает
	 * foreground рабочего стола: клик/клавиша пользователя в этот момент
	 * уходит в тест. Хинт переводит WIN_ShowWindow на SWP_NOACTIVATE-путь;
	 * фокус-события тесты инжектируют синтетически, активация им не нужна. */
	SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
#endif
	return SDL_InitSubSystem(SDL_INIT_VIDEO);
}

/* EVT-01: фактическое глобальное положение курсора, выведенное из потока
 * mouse-событий (см. forma_platform_track_mouse_global). Живёт всю жизнь
 * процесса; сбрасывается на stop, чтобы новый runtime не наследовал
 * позицию прежнего. */
static float g_mouse_global_x;
static float g_mouse_global_y;
static bool g_mouse_global_valid;

void forma_platform_runtime_stop(void) {
	g_mouse_global_valid = false;
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

uint64_t forma_platform_current_thread_id(void) { return (uint64_t)SDL_GetCurrentThreadID(); }

/* A1 (ADR 2026-11-20): единый SDL TLS-слот для per-thread состояния
 * диагностики. Идентификатор потока (на POSIX — pthread_self) переиспользуется
 * после join, поэтому владение слотом доказывается привязанным токеном, а не
 * совпадением id. SDL_CleanupTLS выполняется в SDL_RunThread после user-функци
 * — деструктор уведомляет core об освобождении слота при выходе SDL-потока;
 * для потоков вне SDL (сырые pthread/std::thread) деструктор не вызывается, и
 * привязка живёт до конца процесса — контракт таблицы слотов core. */
static SDL_TLSID forma_diag_tls_id;

static void forma_diag_tls_dtor(void *value) {
	forma_diag_tls_release((uint64_t)(uintptr_t)value);
}

uint64_t forma_platform_tls_diag_get(void) {
	return (uint64_t)(uintptr_t)SDL_GetTLS(&forma_diag_tls_id);
}

bool forma_platform_tls_diag_bind(uint64_t token) {
	return SDL_SetTLS(&forma_diag_tls_id, (const void *)(uintptr_t)token, forma_diag_tls_dtor);
}

uint64_t forma_platform_now_ms(void) { return (uint64_t)SDL_GetTicks(); }

static float forma_platform_initial_ui_scale(void) {
	SDL_DisplayID display = SDL_GetPrimaryDisplay();
	if (!display) return 1.0f;

	float scale = SDL_GetDisplayContentScale(display);
	return isfinite(scale) && scale > 0.0f ? scale : 1.0f;
}

static int forma_platform_scale_dimension(int value, float scale) {
	if (value <= 0) return value;
	double result = round((double)value * scale);
	return result > INT_MAX ? INT_MAX : (int)result;
}


/* GFX-11: тестовый шов отказа - true принудительно валит применение limits
 * до SDL-вызовов (смешанное состояние шкалы при отказе воспроизводимо
 * только через инжекцию). NULL - отказ не инжектируется. */
bool (*forma_platform_apply_window_limits_fail_hook)(void) = NULL;

static bool forma_platform_apply_window_limits(FormaPlatformWindow *window, float scale) {
	if (!window || !window->handle) return false;
	if (forma_platform_apply_window_limits_fail_hook && forma_platform_apply_window_limits_fail_hook()) return false;
	int min_width = forma_platform_scale_dimension(window->min_width, scale);
	int min_height = forma_platform_scale_dimension(window->min_height, scale);
	int max_width = forma_platform_scale_dimension(window->max_width, scale);
	int max_height = forma_platform_scale_dimension(window->max_height, scale);
	if (max_width && min_width > max_width) max_width = min_width;
	if (max_height && min_height > max_height) max_height = min_height;
	if ((window->min_width || window->min_height) && !SDL_SetWindowMinimumSize(window->handle, min_width, min_height)) return false;
	if ((window->max_width || window->max_height) && !SDL_SetWindowMaximumSize(window->handle, max_width, max_height)) return false;
	return true;
}

/*
 * Этап 1 (S7): реестр windowID→FormaPlatformWindow. Pump остаётся один —
 * frame_begin любого окна опрашивает глобальную очередь SDL и диспетчит
 * события владельцам; чужие windowID (не в реестре) отбрасываются.
 */
typedef struct {
	SDL_WindowID id;
	FormaPlatformWindow *window;
} FormaPlatformWindowEntry;

static FormaPlatformWindowEntry *g_forma_windows;
static size_t g_forma_window_count;
static size_t g_forma_window_capacity;

static bool forma_platform_registry_add(FormaPlatformWindow *window) {
	if (g_forma_window_count == g_forma_window_capacity) {
		size_t new_capacity = g_forma_window_capacity ? g_forma_window_capacity * 2 : 8;
		if (new_capacity > SIZE_MAX / sizeof(*g_forma_windows)) return false;
		FormaPlatformWindowEntry *grown =
			realloc(g_forma_windows, new_capacity * sizeof(*g_forma_windows));
		if (!grown) return false;
		g_forma_windows = grown;
		g_forma_window_capacity = new_capacity;
	}
	g_forma_windows[g_forma_window_count].id = SDL_GetWindowID(window->handle);
	g_forma_windows[g_forma_window_count].window = window;
	g_forma_window_count++;
	return true;
}

static void forma_platform_registry_remove(FormaPlatformWindow *window) {
	for (size_t i = 0; i < g_forma_window_count; i++) {
		if (g_forma_windows[i].window == window) {
			g_forma_windows[i] = g_forma_windows[g_forma_window_count - 1];
			g_forma_window_count--;
			return;
		}
	}
}

static FormaPlatformWindow *forma_platform_registry_find(SDL_WindowID id) {
	for (size_t i = 0; i < g_forma_window_count; i++) {
		if (g_forma_windows[i].id == id) return g_forma_windows[i].window;
	}
	return NULL;
}

/* SDL3 владеет строками TEXT_INPUT и DROP_FILE/DROP_TEXT как temporary
 * memory: SDL_events.c освобождает её в начале КАЖДОГО SDL_PumpEvents.
 * Очередь событий окна хранит структурные копии между pump (многоконный
 * режим, pending), поэтому строки переходят в собственность FormaGUI при
 * постановке в очередь и освобождаются при снятии. */
static char *forma_platform_event_string_copy(const char *src) {
	size_t length = strlen(src) + 1;
	char *copy = malloc(length);
	if (copy) memcpy(copy, src, length);
	return copy;
}

static void forma_platform_sdl_event_own_strings(SDL_Event *event) {
	if (event->type == SDL_EVENT_TEXT_INPUT) {
		event->text.text = event->text.text
			? forma_platform_event_string_copy(event->text.text) : NULL;
	} else if (event->type == SDL_EVENT_DROP_FILE || event->type == SDL_EVENT_DROP_TEXT) {
		event->drop.data = event->drop.data
			? forma_platform_event_string_copy(event->drop.data) : NULL;
	}
}

static void forma_platform_sdl_event_free_strings(SDL_Event *event) {
	/* Поля SDL объявлены как const char*, но хранят наши malloc-копии
	 * (см. own_strings выше) — приведение снимает qualifier без смены владения. */
	if (event->type == SDL_EVENT_TEXT_INPUT) {
		free((char *)event->text.text);
		event->text.text = NULL;
	} else if (event->type == SDL_EVENT_DROP_FILE || event->type == SDL_EVENT_DROP_TEXT) {
		free((char *)event->drop.data);
		event->drop.data = NULL;
	}
}

static void forma_platform_sdl_queue_free_strings(FormaPlatformWindow *window) {
	for (size_t i = 0; i < window->sdl_queue_count; i++)
		forma_platform_sdl_event_free_strings(&window->sdl_queue[i]);
	if (window->pending_valid)
		forma_platform_sdl_event_free_strings(&window->pending_event);
}

/* Этап 2: группа публикации атласа окна (root - собственная; спутник - root). */
static struct nk_sdl3_share_group *forma_platform_window_group(const FormaPlatformWindow *window) {
	if (!window) return NULL;
	return window->satellite_parent ? window->satellite_parent->gl_group : window->gl_group;
}

bool forma_platform_same_share_group(const FormaPlatformWindow *a, const FormaPlatformWindow *b) {
	if (!a || !b) return false;
	if (a == b) return true;
	struct nk_sdl3_share_group *group = forma_platform_window_group(a);
	return group && group == forma_platform_window_group(b);
}

/* Commit only after atlas upload succeeds; the old generation stays live on failure. */
static bool forma_platform_fonts_build(FormaPlatformWindow *window, const FormaPlatformFontConfig *configs, FormaPlatformFont *target, size_t count, float raster_scale);

/*
 * Этап 7 (FloatWin): per-surface DPI. Спутник печёт СВОЙ набор шрифтов из
 * конфигов root в собственном stash (контекст спутника в share group): масштаб
 * спутника больше не заморожен (этап 2), растеризация текста выполняется в
 * масштабе поверхности спутника. Публичные handles core остаются указателями
 * в массив root; приватный набор спутника штампуется поколением producer'а
 * (font_set сверяет с window->fonts_generation и маппит индекс в приватный
 * набор). Отказ перестроения оставляет прежний валидный набор спутника -
 * dangling-указателей на атлас root не возникает в принципе (атлас свой).
 */
static bool forma_platform_fonts_adopt(FormaPlatformWindow *window, const FormaPlatformWindow *root) {
	if (!forma_platform_make_context_current(window)) return false;
	FormaPlatformFontConfig *configs = NULL;
	FormaPlatformFont *fonts = NULL;
	if (root->font_count) {
		configs = forma_platform_font_configs_copy(root->font_configs, root->font_count);
		if (!configs) return false;
		fonts = calloc(root->font_count, sizeof(*fonts));
		if (!fonts) {
			forma_platform_font_configs_free(configs, root->font_count);
			return false;
		}
	}
	float raster_scale = forma_platform_font_raster_scale(window->handle);
	if (!forma_platform_fonts_build(window, configs, fonts, root->font_count, raster_scale)) {
		free(fonts);
		forma_platform_font_configs_free(configs, root->font_count);
		return false;
	}
	for (size_t i = 0; i < root->font_count; i++)
		fonts[i].generation = root->fonts_generation;
	window->fonts_generation = root->fonts_generation;
	free(window->fonts);
	forma_platform_font_configs_free(window->font_configs, window->font_count);
	window->fonts = fonts;
	window->font_configs = configs;
	window->font_count = root->font_count;
	return true;
}

/* Этап 7: синхронный пере-adopt (перепечёт приватных наборов) всех спутников
 * root после успешного commit нового поколения конфигов root. Интервал между
 * commit и re-adopt не содержит рендера спутника - однопоточный UI; отказ
 * re-adopt оставляет спутнику прежний валидный набор (атлас спутника свой). */
static void forma_platform_fonts_readopt_satellites(FormaPlatformWindow *root) {
	for (size_t i = 0; i < g_forma_window_count; i++) {
		FormaPlatformWindow *win = g_forma_windows[i].window;
		if (win->satellite_parent == root) forma_platform_fonts_adopt(win, root);
	}
}

/* Этап 5: физический радиус скругления окна в пикселях кадра. Логический
 * радиус конфига масштабируется display_scale — тем же фактором, что
 * растеризация текста; кламп к половине меньшей стороны кадра. */
static float forma_platform_shape_radius_px(const FormaPlatformWindow *window, int px_w, int px_h) {
	float radius = ceilf(window->rounding * forma_platform_font_raster_scale(window->handle));
	float half = (float)(px_w < px_h ? px_w : px_h) * 0.5f;
	if (radius > half) radius = half;
	return radius > 0.0f ? radius : 1.0f;
}

/* Этап 5: маска SDL_SetWindowShape — поверхность пиксельного размера окна:
 * непрозрачное тело, нулевая альфа в углах за дугой. Windows-путь
 * (WIN_UpdateWindowShape) вырезает из региона пиксели с alpha==0; антиалиас
 * дуги остаётся erase-пассу (форма включена пиксели с alpha>0). */
static void forma_platform_shape_clear_corners(SDL_Surface *surface, int px_w, int px_h, float radius) {
	Uint8 *pixels = (Uint8 *)surface->pixels;
	int pitch = surface->pitch;
	int r = (int)radius;
	if (r <= 0 || r * 2 > px_w || r * 2 > px_h) return;
	/* PLAT-19: смещение байта альфы берётся из маски формата, а не константой
	 * «3»: константа верна для ABGR8888 только на little-endian, тогда как
	 * остальной файл пользуется endian-маппингом RGBA32. */
	const SDL_PixelFormatDetails *details = SDL_GetPixelFormatDetails(surface->format);
	Uint32 amask = details ? details->Amask : 0;
	int alpha_off = -1;
	for (int off = 0; off < 4; off++) {
		if (((amask >> (off * 8)) & 0xFFu) != 0) { alpha_off = off; break; }
	}
	if (alpha_off < 0) return; /* формата без альфы: маска неприменима */
	float rr = radius * radius;
	for (int corner_y = 0; corner_y < 2; corner_y++) {
		int y0 = corner_y ? px_h - r : 0;
		float cy = corner_y ? (float)px_h - radius : radius;
		for (int corner_x = 0; corner_x < 2; corner_x++) {
			int x0 = corner_x ? px_w - r : 0;
			float cx = corner_x ? (float)px_w - radius : radius;
			for (int y = y0; y < y0 + r; y++) {
				float dy = (float)y + 0.5f - cy;
				for (int x = x0; x < x0 + r; x++) {
					float dx = (float)x + 0.5f - cx;
					if (dx * dx + dy * dy > rr)
						pixels[(size_t)y * (size_t)pitch + (size_t)x * 4 + (size_t)alpha_off] = 0;
				}
			}
		}
	}
}

/* Rounding-контракт: скругление всей поверхности окна применимо только
 * безрамочным окнам — спутникам (popup-класс безрамочный всегда) и окнам
 * с активным кастомным титлбаром. У root с системными декорациями клиентскую
 * область отдельно не скругляем; включение кастомного титлбара после создания
 * делает скругление применимым (forma_platform_window_set_custom_titlebar). */
static bool forma_platform_rounding_applicable(const FormaPlatformWindow *window) {
	return window->satellite_parent != NULL || window->custom_titlebar;
}

/* Требует SDL_WINDOW_TRANSPARENT (контракт SDL_SetWindowShape). Успех
 * запоминает размер: frame_end пере-применяет маску при изменившемся
 * пиксельном размере (SDL между кадрами растягивает сохранённую маску,
 * из-за чего радиус уплывает пропорционально размеру окна). */
static bool forma_platform_window_apply_shape(FormaPlatformWindow *window) {
	if (!window || !window->handle || !(window->rounding > 0.0f)) return false;
	int px_w = 0, px_h = 0;
	if (!SDL_GetWindowSizeInPixels(window->handle, &px_w, &px_h) || px_w <= 0 || px_h <= 0) return false;
	SDL_Surface *surface = SDL_CreateSurface(px_w, px_h, SDL_PIXELFORMAT_ABGR8888);
	if (!surface) return false;
	bool ok = false;
	if (SDL_FillSurfaceRect(surface, NULL, SDL_MapSurfaceRGB(surface, 255, 255, 255))) {
		float radius = forma_platform_shape_radius_px(window, px_w, px_h);
		if (SDL_LockSurface(surface)) {
			forma_platform_shape_clear_corners(surface, px_w, px_h, radius);
			SDL_UnlockSurface(surface);
			ok = SDL_SetWindowShape(window->handle, surface);
		}
	}
	SDL_DestroySurface(surface);
	if (ok) {
		window->shaped = true;
		window->shape_px_w = px_w;
		window->shape_px_h = px_h;
	}
	return ok;
}

/* Снятие shape-маски: SDL не имеет отдельной операции очистки, полная
 * непрозрачная поверхность эквивалентна прямоугольному окну. */
static void forma_platform_window_unshape(FormaPlatformWindow *window) {
	if (!window->handle) return;
	int px_w = 0, px_h = 0;
	if (!SDL_GetWindowSizeInPixels(window->handle, &px_w, &px_h) || px_w <= 0 || px_h <= 0) return;
	SDL_Surface *surface = SDL_CreateSurface(px_w, px_h, SDL_PIXELFORMAT_ABGR8888);
	if (!surface) return;
	if (SDL_FillSurfaceRect(surface, NULL, SDL_MapSurfaceRGB(surface, 255, 255, 255)) &&
		SDL_SetWindowShape(window->handle, surface)) {
		window->shaped = false;
		window->shape_px_w = 0;
		window->shape_px_h = 0;
	}
	SDL_DestroySurface(surface);
}

FormaPlatformWindow *forma_platform_window_create(const FormaWindowConfig *config) {
	if (!config) return NULL;

	FormaPlatformWindow *window = calloc(1, sizeof(*window));
	if (!window) return NULL;

	window->resizable = forma_bool_is_set(config->resizable) && config->resizable.value;
	window->min_width = config->min_width;
	window->min_height = config->min_height;
	window->max_width = config->max_width;
	window->max_height = config->max_height;
	/* Этап 5 + rounding-контракт: у root прозрачность — только явный
	 * config->transparent; rounding>0 не складывается в запрос (окно с
	 * системным титлбаром не скругляется, прозрачность из-за него не
	 * запрашивается). rounding запоминается: включение кастомного титлбара
	 * после создания пере-применяет скругление при доступной прозрачности.
	 * Спутник (create_satellite) — безрамочный, складывает как раньше. */
	window->rounding = config->rounding.set && isfinite(config->rounding.value) && config->rounding.value > 0.0f ? config->rounding.value : 0.0f;
	window->transparent_requested = forma_bool_is_set(config->transparent) && config->transparent.value;
	/* E1: тип wakeup-события для forma_platform_wakeup; 0 — регистрация
	 * не удалась (wakeup не работает, wait_event деградирует к таймауту). */
	window->wakeup_event_type = SDL_RegisterEvents(1);
	if (!window->wakeup_event_type) {
		/* WIN-10: тихая деградация к таймауту запрещена (K2) — одна запись
		 * на окно при создании. */
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_EVENT,
			FORMA_DIAG_REASON_WINDOW_WAKEUP_UNAVAILABLE, 0, FORMA_DIAG_CAUSE_OOM);
	}

	SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_HIGH_PIXEL_DENSITY;
	if (window->resizable) flags |= SDL_WINDOW_RESIZABLE;
	if (window->transparent_requested) flags |= SDL_WINDOW_TRANSPARENT;
#ifdef FORMA_TEST_WINDOWS_HIDDEN
	/* Только инструментированная сборка (tests/CMakeLists.txt): окна
	 * создаются скрытыми — без вспышки и перехвата фокуса. Production-
	 * сборки макрос не задают; рендер и GL-захват скрытого окна бит-в-бит
	 * совпадают с видимым (валидация vqlab 2026-11-26). */
	flags |= SDL_WINDOW_HIDDEN;
	/* WS_EX_NOACTIVATE: ShowWindow(SW_SHOW/SW_RESTORE/SW_MAXIMIZE) из тестов
	 * не забирает foreground рабочего стола (клик/клавиша пользователя не
	 * уходит в тест). Фокус-события тесты инжектируют синтетически. */
	flags |= SDL_WINDOW_NOT_FOCUSABLE;
#endif

	/* Этап 5: альфа в кадровом буфере нужна прозрачным окнам (DWM-композит
	 * читает альфу backbuffer). SDL_GL-атрибуты глобальны и переживают
	 * создание: возвращаем прежнее значение сразу после создания окна
	 * (пиксельный формат уже выбран), чтобы не влиять на другие окна. */
	GLint old_alpha_size = 0;
	bool alpha_size_set = false;
	if (window->transparent_requested) {
		alpha_size_set = SDL_GL_GetAttribute(SDL_GL_ALPHA_SIZE, &old_alpha_size) &&
			SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
	}
	/* RD-08 (§5.2 п.1): backbuffer sRGB-capable — запрос (SDL не гарантирует
	 * выбор формата); фактическая способность определяется щупом
	 * GL_FRAMEBUFFER_SRGB в device_create, провал щупа = фоллбек §5.6.
	 * Атрибут не восстанавливается: все окна FormaGUI (root и спутники)
	 * создаются sRGB-capable по единой политике. Если драйвер не даёт
	 * подходящий формат и окно не создаётся — повтор без атрибута: SDL
	 * хранит значение как int и бэкенды проверяют его на ноль
	 * (gl_config.framebuffer_srgb_capable), поэтому «не запрашивать» —
	 * это 0, а не -1: -1 по-прежнему требовал бы sRGB-визуал и повтор
	 * был бы бесполезен (наблюдено на Linux/Xvfb, GLX без sRGB-конфигов). */
	bool srgb_attr_set = SDL_GL_SetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 1);
	if (!SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3) ||
		!SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3) ||
		!SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE) ||
		!SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1) ||
		/* Этап 2: root создаётся без current context -> контекст root не
		 * шарится ни с кем; спутники создаются при current контексте owner
		 * и транзитивно вступают в одну share group. */
		!SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1))
		goto fail;

	float initial_scale = forma_platform_initial_ui_scale();

	int width = forma_platform_scale_dimension(config->width, initial_scale);
	int height = forma_platform_scale_dimension(config->height, initial_scale);

	window->handle = SDL_CreateWindow(config->title.set ? config->title.value : NULL, width, height, flags);
	if (!window->handle && srgb_attr_set) {
		SDL_GL_SetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 0);
		srgb_attr_set = false;
		window->handle = SDL_CreateWindow(config->title.set ? config->title.value : NULL, width, height, flags);
	}
	if (!window->handle && window->transparent_requested && alpha_size_set) {
		/* Прямоугольный fallback (mandate): платформа не поддерживает
		 * прозрачность — создание повторяется без TRANSPARENT. Предупреждение
		 * в Diagnostic Journal пишет core один раз на окно. */
		SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, old_alpha_size);
		alpha_size_set = false;
		flags &= (SDL_WindowFlags)~SDL_WINDOW_TRANSPARENT;
		window->handle = SDL_CreateWindow(config->title.set ? config->title.value : NULL, width, height, flags);
	}
	if (window->transparent_requested && alpha_size_set)
		SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, old_alpha_size);
	if (!window->handle) goto fail;
	if (window->transparent_requested) {
		window->transparent_active =
			(SDL_GetWindowFlags(window->handle) & SDL_WINDOW_TRANSPARENT) != 0;
		if (window->transparent_active && forma_platform_rounding_applicable(window))
			forma_platform_window_apply_shape(window);
	}
	/* Этап 1 (S7): окно видно реестру сразу после создания — события,
	 * пришедшие до первого frame_begin, не теряются. */
	if (!forma_platform_registry_add(window)) goto fail;

	window->ui_scale = forma_platform_get_ui_scale(window->handle);

	if (!forma_platform_apply_window_limits(window, window->ui_scale)) goto fail;

	window->context = SDL_GL_CreateContext(window->handle);
	if (!window->context) goto fail;
	if (!forma_platform_make_context_current(window)) goto fail;

	int gl_version = gladLoadGL((GLADloadfunc)SDL_GL_GetProcAddress);
	if (forma_platform_gl_version_hook) gl_version = forma_platform_gl_version_hook();
	if (!forma_platform_gl_version_supported(gl_version)) {
		/* Отказ до создания backend: младший драйвер оставляет указатели
		 * функций 2.0+ NULL, и следующий же GL-вызов убил бы процесс
		 * (0xC0000005). value — версия, как её сообщил драйвер
		 * (GLAD_MAKE_VERSION), 0 — загрузчик не рабочей. Контекст, окно и
		 * реестр освобождает метка fail. */
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_RENDER,
			FORMA_DIAG_REASON_GL_VERSION_UNSUPPORTED, 0, (uint32_t)gl_version);
		goto fail;
	}

	/* Этап 2: группа публикации атласа, владелец - root. */
	window->gl_group = nk_sdl3_share_group_create();
	if (!window->gl_group) goto fail;

	window->nksdl = nk_sdl3_init(window->handle, window->gl_group,
		forma_platform_pipeline_force_linear_fallback &&
		forma_platform_pipeline_force_linear_fallback());
	if (!window->nksdl) goto fail;
	window->nk = nk_sdl3_context(window->nksdl);
	if (!window->nk) goto fail;

	/* P0 §3: расширение бэкенда — мост эффектов устанавливается как хуки;
	 * бэкенд сам ничего не знает о FormaGUI. userdata = окно: ключ
	 * per-device GL-инстансов эффектов (VAO/FBO контейнерные объекты,
	 * не шарятся между контекстами share-group). */
	struct nk_sdl3_hooks hooks = {0};
	hooks.userdata = window;
	hooks.command_intercept = forma_nuklear_effect_bridge_draw;
	hooks.iso_pad = forma_nuklear_effect_bridge_iso_pad;
	hooks.regular_draw_begin = forma_nuklear_effect_bridge_before_regular;
	hooks.frame_end = forma_nuklear_effect_bridge_clear;
	hooks.device_destroy_begin = forma_nuklear_effect_bridge_destroy;
	hooks.device_release_heap_begin = forma_nuklear_effect_bridge_release_heap;
	hooks.clip_resolve = forma_platform_clip_resolve_hook;
	hooks.clip_slot_of = forma_platform_clip_slot_of_hook;
	hooks.clip_resolve_scoped = forma_platform_clip_resolve_scoped_hook;
	nk_sdl3_set_hooks(window->nksdl, &hooks);

	nk_sdl3_set_ui_scale(window->nksdl, window->ui_scale);

	forma_platform_apply_defaults(window->nk);

	struct nk_font_atlas *atlas = NULL;
	if (!nk_sdl3_font_stash_begin(window->nksdl, &atlas)) goto fail;

	window->font_raster_scale = forma_platform_font_raster_scale(window->handle);
	struct nk_font_config default_config = nk_font_config(13.0f * window->font_raster_scale);
	/* P3 §2/§5: тот же адаптивный клэмп, что и в fonts_build. */
	{
		int oh = 0, ov = 0;
		forma_platform_oversample_for_size(13.0f * window->font_raster_scale, &oh, &ov);
		default_config.oversample_h = (unsigned char)oh;
		default_config.oversample_v = (unsigned char)ov;
	}
	window->default_font = nk_font_atlas_add_default(atlas, 13.0f * window->font_raster_scale, &default_config);
	if (!window->default_font) {
		nk_sdl3_font_stash_abort(window->nksdl);
		goto fail;
	}

	if (!nk_sdl3_font_stash_end(window->nksdl)) {
		window->default_font = NULL;
		goto fail;
	}

	forma_platform_font_apply_scale(window->default_font, 13.0f, window->font_raster_scale);
	nk_style_set_font(window->nk, &window->default_font->handle);
	window->last_frame_ticks = SDL_GetTicks();
	return window;

fail:
	if (window->handle) {
		window->custom_titlebar = false;
		window->hit_region_count = 0;
		SDL_SetWindowHitTest(window->handle, NULL, NULL);
	}

	if (window->nksdl) {
		if (forma_platform_make_context_current(window)) {
			nk_sdl3_shutdown(window->nksdl);
		} else {
			/* GFX-02/03: контекст недоступен - GL-половина shutdown не
			 * исполняется (объекты умирают с контекстом ниже), но heap
			 * устройства обязана освободиться до free(window): регистрация
			 * в share group и heap расширения (эффекты). */
			nk_sdl3_device_release_heap(window->nksdl);
		}
		window->nksdl = NULL;
		window->nk = NULL;
	}
	if (window->gl_group) {
		if (forma_platform_make_context_current(window)) {
			nk_sdl3_share_group_destroy(window->gl_group);
		} else {
			/* GFX-03: heap группы (атласные слоты, deferred-массив)
			 * освобождается без GL; GL-объекты слотов и publish-fence
			 * умирают с контекстом владельца, который удаляется ниже. */
			nk_sdl3_share_group_release_heap(window->gl_group);
		}
		window->gl_group = NULL;
	}
	if (window->context) SDL_GL_DestroyContext(window->context);
	if (window->handle) SDL_DestroyWindow(window->handle);

	forma_platform_registry_remove(window);
	forma_platform_sdl_queue_free_strings(window);
	free(window->sdl_queue);
	free(window->hit_regions);
	forma_platform_clip_records_free(window);
	free(window->raw_events);
	forma_platform_font_configs_free(window->font_configs, window->font_count);
	free(window->fonts);
	free(window);
	return NULL;
}

void forma_platform_window_destroy(FormaPlatformWindow *window) {
	if (!window) return;

	if (window->handle) {
		window->custom_titlebar = false;
		window->hit_region_count = 0;
		SDL_SetWindowHitTest(window->handle, NULL, NULL);
	}

	if (window->nksdl) {
		if (forma_platform_make_context_current(window)) {
			nk_sdl3_shutdown(window->nksdl);
		} else {
			/* GFX-02/03: контекст недоступен - nk_sdl3_shutdown не исполняется
			 * (GL-объекты умирают с контекстом ниже), но heap устройства —
			 * регистрация в share group и heap расширения (эффекты) —
			 * освобождается до free(window): wait-all протокол читает
			 * consumers[], heap не должна пережить владельца. */
			nk_sdl3_device_release_heap(window->nksdl);
		}
		window->nksdl = NULL;
		window->nk = NULL;
	}
	/* Этап 5: erase-пасс держит program/VAO в контексте окна (контейнерные
	 * объекты не живут в share group) — освобождение на том же контексте. */
	if (window->context && forma_platform_make_context_current(window))
		forma_window_shape_gl_destroy(&window->shape_gl);
	/* Этап 2: группа атласа уничтожается владельцем (root) на своём
	 * контексте; спутники (gl_group == NULL) сняли регистрацию из группы
	 * root в device_destroy. */
	if (window->gl_group) {
		if (forma_platform_make_context_current(window)) {
			nk_sdl3_share_group_destroy(window->gl_group);
		} else {
			/* GFX-03: heap группы освобождается без GL; GL-объекты слотов
			 * и publish-fence умирают с контекстом владельца ниже. */
			nk_sdl3_share_group_release_heap(window->gl_group);
		}
		window->gl_group = NULL;
	}
	if (window->context) SDL_GL_DestroyContext(window->context);
	if (window->handle) SDL_DestroyWindow(window->handle);

	/* GFX-26: отсоединить живых спутников от уничтожаемого владельца:
	 * satellite_parent/gl_group указатели не должны пережить free(window).
	 * Core-каскад floatwin гарантирует порядок (спутники раньше root),
	 * поэтому на штатных путях walk находит пусто; enforcement для прямых
	 * platform-вызовов и будущих путей - деградация вместо UAF. */
	for (size_t w = 0; w < g_forma_window_count; w++) {
		FormaPlatformWindow *win = g_forma_windows[w].window;
		if (win && win->satellite_parent == window) win->satellite_parent = NULL;
	}

	forma_platform_registry_remove(window);
	forma_platform_sdl_queue_free_strings(window);
	free(window->sdl_queue);
	free(window->hit_regions);
	forma_platform_clip_records_free(window);
	free(window->raw_events);
	for (size_t i = 0; i < window->drop_count; i++) free(window->drop_items[i]);
	free(window->drop_items);
	forma_platform_font_configs_free(window->font_configs, window->font_count);
	free(window->fonts);
	free(window->image_adoptions);
	free(window);
}

#ifdef FORMA_TEST_WINDOWS_HIDDEN
/* Test seam (GFX-02): чистота реестра share group после отказного teardown. */
int forma_platform_test_group_consumer_count(const FormaPlatformWindow *owner) {
	if (!owner || !owner->gl_group) return 0;
	return nk_sdl3_group_consumer_count(owner->gl_group);
}
/* Test seam (GFX-03): число отложенных удалений в группе owner. */
int forma_platform_test_group_deferred_count(const FormaPlatformWindow *owner) {
	if (!owner || !owner->gl_group) return 0;
	return nk_sdl3_group_deferred_count(owner->gl_group);
}
#endif

/*
 * Этап 2: создание спутникового окна - нативной плавающей поверхности,
 * привязанной к owner. POPUP_MENU без нативного титлбара, создаётся
 * скрытой (позиционирование anchor+offset - этап 3); GL-контекст вступает
 * в share group контекста owner (транзитивно одна группа на runtime),
 * устройство регистрируется в общей группе публикации атласа, шрифты
 * adopt'ятся из owner (без stash). Ввод маршрутизируется per-window
 * (этап 1); кадры - тем же render-путём, что и root.
 *
 * Отказ на любом шаге откатывает всё созданное. Восстановление previous
 * контекста сохраняет дисциплину MakeCurrent вызывающего кода.
 */
/* Тестовый шов (этап 2): см. platform.h. */
bool (*forma_platform_satellite_init_fail_hook)(void) = NULL;

FormaPlatformWindow *forma_platform_window_create_satellite(FormaPlatformWindow *owner, const FormaWindowConfig *config, bool focusable) {
	if (!owner || !owner->handle || !owner->context || !owner->gl_group || !config) return NULL;

	/* R-SDL-1 (focus) + §3.1.1: контекст owner должен быть current при
	 * создании спутника, иначе контекст спутника не вступит в share group. */
	SDL_Window *previous_window = SDL_GL_GetCurrentWindow();
	SDL_GLContext previous_context = SDL_GL_GetCurrentContext();
	if (!SDL_GL_MakeCurrent(owner->handle, owner->context)) return NULL;

	/* Объявления до первого goto fail: прыжок в обход инициализаторов оставил
	 * бы флаг неинициализированным на fail-пути (gcc -Wmaybe-uninitialized),
	 * и метка восстановила бы SDL_GL_ALPHA_SIZE=0 вместо «не трогать». */
	GLint old_alpha_size = 0;
	bool alpha_size_set = false;

	FormaPlatformWindow *window = calloc(1, sizeof(*window));
	if (!window) goto fail;
	/* Этап 2: ссылка на owner - единственный источник группы для всех
	 * последующих решений (window_group, rebuild-guard, font_set producer,
	 * update_ui_scale guard, re-adopt matching). */
	window->satellite_parent = owner;

	window->wakeup_event_type = SDL_RegisterEvents(1);
	if (!window->wakeup_event_type) {
		/* WIN-10: та же запись, что у root-окна — деградация к таймауту не
		 * должна быть невидимой. */
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_EVENT,
			FORMA_DIAG_REASON_WINDOW_WAKEUP_UNAVAILABLE, 0, FORMA_DIAG_CAUSE_OOM);
	}

	/* Этап 5: прозрачность/скругление спутника — те же поля FormaWindowConfig,
	 * что у root. SDL-атрибут альфы выставляется на время создания окна
	 * (пиксельный формат спутника выбирается при создании) и восстанавливается
	 * сразу после него; TRANSPARENT-свойство попап задан всегда (существующее
	 * поведение). Спутник безрамочный — rounding применим (см.
	 * forma_platform_rounding_applicable), поэтому rounding>0 складывается в
	 * transparent_requested; visual-эффекты (erase-пасс, shape) gated
	 * применимостью и прозрачностью. */
	window->rounding = config->rounding.set && isfinite(config->rounding.value) && config->rounding.value > 0.0f ? config->rounding.value : 0.0f;
	window->transparent_requested = window->rounding > 0.0f;

	if (window->transparent_requested) {
		alpha_size_set = SDL_GL_GetAttribute(SDL_GL_ALPHA_SIZE, &old_alpha_size) &&
			SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
	}

	SDL_PropertiesID props = SDL_CreateProperties();
	if (!props) goto fail;
	bool props_ok =
		SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, config->title.set && config->title.value ? config->title.value : "") &&
		SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, forma_platform_scale_dimension(config->width, owner->ui_scale)) &&
		SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, forma_platform_scale_dimension(config->height, owner->ui_scale)) &&
		SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_PARENT_POINTER, owner->handle) &&
		SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_MENU_BOOLEAN, true) &&
		SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_OPENGL_BOOLEAN, true) &&
		SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIDDEN_BOOLEAN, true) &&
		SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_TRANSPARENT_BOOLEAN, true) &&
		SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true) &&
		SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_CONSTRAIN_POPUP_BOOLEAN, false) &&
		/* R-SDL-1: SDL_SetWindowFocusable на видимом POPUP_MENU - SIGSEGV;
		 * focusable задаётся только при создании. */
		SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_FOCUSABLE_BOOLEAN, focusable);
	if (!props_ok) {
		SDL_DestroyProperties(props);
		goto fail;
	}

	window->handle = SDL_CreateWindowWithProperties(props);
	SDL_DestroyProperties(props);
	if (!window->handle) goto fail;
	if (window->transparent_requested && alpha_size_set)
		SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, old_alpha_size);
	if (window->transparent_requested) {
		window->transparent_active =
			(SDL_GetWindowFlags(window->handle) & SDL_WINDOW_TRANSPARENT) != 0;
		if (window->transparent_active && forma_platform_rounding_applicable(window))
			forma_platform_window_apply_shape(window);
	}

	if (!forma_platform_registry_add(window)) goto fail;

	window->ui_scale = forma_platform_get_ui_scale(window->handle);

	/* Этап 7: min/max конфига спутника — та же нативная WM-клампа, что у
	 * root (контракт forma_floatwin_set_size: SDL_SetWindowMinimumSize/
	 * MaximumSize popup не отвергают). */
	window->min_width = config->min_width;
	window->min_height = config->min_height;
	window->max_width = config->max_width;
	window->max_height = config->max_height;
	if (!forma_platform_apply_window_limits(window, window->ui_scale)) goto fail;

	window->context = SDL_GL_CreateContext(window->handle);
	if (!window->context) goto fail;
	if (!SDL_GL_MakeCurrent(window->handle, window->context)) goto fail;
	/* glad не перезаряжается: process-global функции GL те же (3.3 core). */

	/* Самая глубокая точка частичной инициализации: окно и GL-контекст
	 * созданы, реестр заполнен, устройство ещё нет — fail-path обязан
	 * откатить всё и восстановить previous context. */
	if (forma_platform_satellite_init_fail_hook &&
		forma_platform_satellite_init_fail_hook()) goto fail;

	window->nksdl = nk_sdl3_init(window->handle, owner->gl_group,
		forma_platform_pipeline_force_linear_fallback &&
		forma_platform_pipeline_force_linear_fallback());
	if (!window->nksdl) goto fail;
	window->nk = nk_sdl3_context(window->nksdl);
	if (!window->nk) goto fail;

	/* Этап 7 (per-surface DPI): спутник печёт приватный набор шрифтов
	 * (forma_platform_fonts_adopt ниже) в собственных атласных слотах
	 * устройства; слоты группы не трогаются (там - handles root). */
	nk_sdl3_set_private_fonts(window->nksdl, true);

	/* Тот же мост эффектов, что и у root (P0 §3); userdata = спутник. */
	struct nk_sdl3_hooks hooks = {0};
	hooks.userdata = window;
	hooks.command_intercept = forma_nuklear_effect_bridge_draw;
	hooks.iso_pad = forma_nuklear_effect_bridge_iso_pad;
	hooks.regular_draw_begin = forma_nuklear_effect_bridge_before_regular;
	hooks.frame_end = forma_nuklear_effect_bridge_clear;
	hooks.device_destroy_begin = forma_nuklear_effect_bridge_destroy;
	hooks.device_release_heap_begin = forma_nuklear_effect_bridge_release_heap;
	hooks.clip_resolve = forma_platform_clip_resolve_hook;
	hooks.clip_slot_of = forma_platform_clip_slot_of_hook;
	hooks.clip_resolve_scoped = forma_platform_clip_resolve_scoped_hook;
	nk_sdl3_set_hooks(window->nksdl, &hooks);

	nk_sdl3_set_ui_scale(window->nksdl, window->ui_scale);

	forma_platform_apply_defaults(window->nk);

	if (!forma_platform_fonts_adopt(window, owner)) goto fail;

	window->last_frame_ticks = SDL_GetTicks();
	if (previous_context) SDL_GL_MakeCurrent(previous_window, previous_context);
	return window;

fail:
	if (window) {
		if (window->nksdl) {
			if (forma_platform_make_context_current(window)) {
				nk_sdl3_shutdown(window->nksdl);
			} else {
				/* GFX-02/03: контекст недоступен - GL-половина shutdown не
				 * исполняется (объекты умирают с контекстом ниже), но heap
				 * устройства - регистрация в группе owner и heap расширения
				 * (эффекты) - обязана освободиться до free(window). */
				nk_sdl3_device_release_heap(window->nksdl);
			}
			window->nksdl = NULL;
			window->nk = NULL;
		}
		if (window->context) SDL_GL_DestroyContext(window->context);
		if (window->handle) SDL_DestroyWindow(window->handle);
		forma_platform_registry_remove(window);
		forma_platform_sdl_queue_free_strings(window);
	free(window->sdl_queue);
		free(window->hit_regions);
	forma_platform_clip_records_free(window);
		free(window->raw_events);
		free(window->fonts);
		free(window);
	}
	if (alpha_size_set) SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, old_alpha_size);
	if (previous_context) SDL_GL_MakeCurrent(previous_window, previous_context);
	return NULL;
}

/* P11: тестовый хук наблюдаемости — попытка перестроения atlas (успех или
 * отказ). NULL - вызовы отсутствуют. */
void (*forma_platform_fonts_build_hook)(void) = NULL;

/* GFX-10: тестовый шов отказа - true принудительно валит bake до GL-шагов.
 * NULL - отказ не инжектируется. */
bool (*forma_platform_fonts_build_fail_hook)(void) = NULL;

/* Commit only after atlas upload succeeds; the old generation stays live on failure. */
static bool forma_platform_fonts_build(FormaPlatformWindow *window, const FormaPlatformFontConfig *configs, FormaPlatformFont *target, size_t count, float raster_scale) {
	if (!isfinite(raster_scale) || raster_scale <= 0.0f) return false;
	if (forma_platform_fonts_build_hook) forma_platform_fonts_build_hook();
	if (forma_platform_fonts_build_fail_hook && forma_platform_fonts_build_fail_hook()) return false;
	struct nk_font **built = count ? calloc(count, sizeof(*built)) : NULL;
	if (count && !built) return false;
	/* PLAT-14: nk_font_atlas_add_from_file открыт stdio fopen — на Windows
	 * ANSI кодовая страница, UTF-8 пути из локализованных профилей не
	 * открываются. Читаем байты через SDL (широкие пути) в caller-owned
	 * буферы: add_from_memory не принимает владение, bake происходит в
	 * stash_end, значит буферы живы до него (и освобождаются на всех
	 * выходах после stash-вызова). Буфер принадлежит аллокатору SDL:
	 * освобождение только SDL_free — библиотечный free чужой аллокационной
	 * пары некорректен и ломает учёт test-шима (forma_alloc_shim.h). */
	struct { void *data; size_t size; } *blobs = count ? calloc(count, sizeof(*blobs)) : NULL;
	if (count && !blobs) { free(built); return false; }
	for (size_t i = 0; i < count; i++) {
		blobs[i].data = SDL_LoadFile(configs[i].path, &blobs[i].size);
		if (!blobs[i].data || !blobs[i].size) {
			for (size_t j = 0; j < count; j++) SDL_free(blobs[j].data);
			free(blobs);
			free(built);
			return false;
		}
	}
	struct nk_font_atlas *atlas = NULL;
	if (!nk_sdl3_font_stash_begin(window->nksdl, &atlas)) {
		for (size_t i = 0; i < count; i++) SDL_free(blobs[i].data);
		free(blobs); free(built); return false;
	}

	struct nk_font_config default_config = nk_font_config(13.0f * raster_scale);
	/* P3 §2/§5: адаптивный клэмп oversampling по растровому размеру
	 * (stb guidance; A/B-данные: выигрыш 4×4 концентрируется <32px, при 48px
	 * умеренный, ≥64px незаметен). Без клэмпа 4×4 раздувает rects в 16× по
	 * площади: 15-шрифтовый свип (text.ttf 8..96) уже на scale 1.0 даёт
	 * атлас 1024×32768 rgba32 = 128MB, а на 1.25 переполняет max_height
	 * (32768) и роняет bake. Клэмп по BAKE-размеру (size*raster_scale),
	 * не по логическому. */
	{
		int oh = 0, ov = 0;
		forma_platform_oversample_for_size(13.0f * raster_scale, &oh, &ov);
		default_config.oversample_h = (unsigned char)oh;
		default_config.oversample_v = (unsigned char)ov;
	}
	struct nk_font *default_font = nk_font_atlas_add_default(atlas, 13.0f * raster_scale, &default_config);
	if (!default_font) goto abort;
	for (size_t i = 0; i < count; i++) {
		float bake_size = configs[i].size * raster_scale;
		if (!isfinite(bake_size) || bake_size <= 0.0f) goto abort;
		struct nk_font_config config = nk_font_config(bake_size);
		/* FONT-01 (12.5-C): A14 квантует позиции глифов в физические пиксели,
		 * поэтому субпиксельное позиционирование не используется.
		 * Oversample: production default (1,1) — вердикт аудита рендеринга
		 * 2026-11-29 (box-даунсемпл oversampled-растра размывает края глифов;
		 * побитовый A/B в render-regression-audit-2026-11-29).
		 * FORMA_FONT_OVERSAMPLE_H/V задаёт максимум; адаптивный клэмп выше
		 * только понижает по bake-размеру. Doc-пара pixel_snap ->
		 * oversample (1,1) снова действует; лабораторные A/B переопределяют
		 * на лету (default из FORMA_FONT_OVERSAMPLE_H/V). */
		{
			int oh = 0, ov = 0;
			forma_platform_oversample_for_size(bake_size, &oh, &ov);
			config.oversample_h = (unsigned char)oh;
			config.oversample_v = (unsigned char)ov;
		}
		config.range = (const nk_rune *)configs[i].ranges;
		built[i] = nk_font_atlas_add_from_memory(atlas, blobs[i].data, blobs[i].size, bake_size, &config);
		if (!built[i]) goto abort;
	}
	/* PLAT-14: буферы обязательны до stash_end (там bake), ниже — освобождение. */
	if (!nk_sdl3_font_stash_end(window->nksdl)) {
		for (size_t i = 0; i < count; i++) SDL_free(blobs[i].data);
		free(blobs); free(built); return false;
	}
	for (size_t i = 0; i < count; i++) SDL_free(blobs[i].data);
	free(blobs);

	forma_platform_font_apply_scale(default_font, 13.0f, raster_scale);
	/* P11: штамп поколения ставится только после успешного commit — при
	 * отказе старые handles остаются действительными. Перестроение DPI
	 * проходит через ту же функцию и пере-штампует тот же массив. */
	uint64_t generation = window->fonts_generation + 1;
	for (size_t i = 0; i < count; i++) {
		forma_platform_font_apply_scale(built[i], configs[i].size, raster_scale);
		target[i].font = built[i];
		target[i].generation = generation;
	}
	window->default_font = default_font;
	window->font_raster_scale = raster_scale;
	window->fonts_generation = generation;
	nk_style_set_font(window->nk, &default_font->handle);
	free(built);
	return true;
abort:
	nk_sdl3_font_stash_abort(window->nksdl);
	for (size_t i = 0; i < count; i++) SDL_free(blobs[i].data);
	free(blobs);
	free(built);
	return false;
}

bool forma_platform_fonts_rebuild(FormaPlatformWindow *window, const FormaPlatformFontConfig *configs, FormaPlatformFont **fonts, size_t count) {
	if (!window || !window->nk || !forma_platform_make_context_current(window)) return false;
	/* Этап 2/7: rebuild'ится только producer группы; спутники синхронно
	 * пере-adopt'ят новое поколение конфигов (перепечёт приватных наборов
	 * в собственном масштабе каждого спутника). */
	if (window->satellite_parent) return false;
	if (count && (!configs || !fonts)) return false;
	for (size_t i = 0; i < count; i++) {
		if (!configs[i].path || !configs[i].path[0] || !isfinite(configs[i].size) || configs[i].size <= 0.0f) return false;
		if (configs[i].glyphs != FORMA_FONT_GLYPHS_TEXT && configs[i].glyphs != FORMA_FONT_GLYPHS_ICONS) return false;
		/* range обязателен и остаётся в runtime-запросах nk_font_find_glyph:
		 * без него font не находит ни одного глифа. */
		if (!configs[i].ranges) return false;
	}
	if (count > SIZE_MAX / sizeof(FormaPlatformFont)) return false;
	FormaPlatformFontConfig *saved = forma_platform_font_configs_copy(configs, count);
	if (count && !saved) return false;
	FormaPlatformFont *new_fonts = count ? calloc(count, sizeof(*new_fonts)) : NULL;
	if (count && !new_fonts) { forma_platform_font_configs_free(saved, count); return false; }
	float raster_scale = forma_platform_font_raster_scale(window->handle);
	/* Bake и штамп поколения идут по SAVED-копии: массивы ranges внутри
	 * nk-конфигов доживают до конца жизни window, массив caller'а — только
	 * до выхода из rebuild. */
	if (!forma_platform_fonts_build(window, saved, new_fonts, count, raster_scale)) {
		free(new_fonts);
		forma_platform_font_configs_free(saved, count);
		return false;
	}
	FormaPlatformFont *old_fonts = window->fonts;
	FormaPlatformFontConfig *old_configs = window->font_configs;
	size_t old_count = window->font_count;
	window->fonts = new_fonts;
	window->font_configs = saved;
	window->font_count = count;
	for (size_t i = 0; i < count; i++) fonts[i] = &new_fonts[i];
	free(old_fonts);
	forma_platform_font_configs_free(old_configs, old_count);
	forma_platform_fonts_readopt_satellites(window);
	return true;
}

static bool forma_platform_fonts_rebuild_dpi(FormaPlatformWindow *window, float raster_scale) {
	if (!forma_platform_make_context_current(window)) return false;
	/* Keep the FormaPlatformFont array allocated: Core holds pointers into it. */
	if (!forma_platform_fonts_build(window, window->font_configs, window->fonts, window->font_count, raster_scale)) return false;
	/* Этап 7: спутник пере-печёт приватный набор в своём масштабе; поколение
	 * штампуется producer'ом - публичные handles core остаются валидными для
	 * font_set (сверка с window->fonts_generation). Root изменяет поколение
	 * и синхронно пере-adopt'ит спутники (перепечёт их приватных наборов). */
	if (window->satellite_parent) {
		const FormaPlatformWindow *producer = window->satellite_parent;
		for (size_t i = 0; i < window->font_count; i++)
			window->fonts[i].generation = producer->fonts_generation;
		window->fonts_generation = producer->fonts_generation;
		return true;
	}
	forma_platform_fonts_readopt_satellites(window);
	return true;
}

bool forma_platform_font_atlas_size(const FormaPlatformWindow *window, int *width, int *height) {
	if (!window || !width || !height) return false;
	(void)window;
	return nk_sdl3_font_atlas_size(window->nksdl, width, height);
}

bool forma_platform_gl_error_check(FormaPlatformWindow *window) {
	if (!window || !forma_platform_make_context_current(window)) return false;
	bool ok = true;
	while (glGetError() != GL_NO_ERROR) ok = false;
	return ok;
}

bool forma_platform_font_set(FormaPlatformWindow *window, const FormaPlatformFont *font) {
	if (!window || !window->nk || !window->default_font) return false;

	if (!font) {
		nk_style_set_font(window->nk, &window->default_font->handle);
		return true;
	}

	/* Членство в текущем наборе — сравнением указателей, без разыменования:
	 * handle прежнего поколения (после destroy/load) указывает в
	 * освобождённый calloc-массив (см. forma_platform_fonts_rebuild), чтение
	 * его полей было бы use-after-free. Членство проверяется по массиву
	 * ПРОИЗВОДИТЕЛЯ группы (root): публичные handles core — указатели в
	 * массив root. Этап 7: у спутника приватный набор своего масштаба
	 * (per-surface DPI) — стиль ставится по индексу публичного handle в
	 * приватном массиве. DPI-rebuild сохраняет массивы — те же указатели
	 * проходят членство, а устаревшее поколение отклоняется. Чужой
	 * window-handle не входит в этот набор и отсекается здесь же. */
	const FormaPlatformWindow *producer =
		window->satellite_parent ? window->satellite_parent : window;
	size_t member_index = producer->font_count;
	for (size_t i = 0; i < producer->font_count; i++) {
		if (font == &producer->fonts[i]) { member_index = i; break; }
	}
	if (member_index == producer->font_count) return false;
	const FormaPlatformFont *variant = font;
	if (window->satellite_parent) {
		if (member_index >= window->font_count) return false;
		variant = &window->fonts[member_index];
	}
	if (!variant->font) return false;
	if (variant->generation != window->fonts_generation) return false;
	nk_style_set_font(window->nk, &variant->font->handle);
	return true;
}

const struct nk_font *forma_platform_font_nuklear(const FormaPlatformFont *font) {
	return font && font->font ? font->font : NULL;
}

/*
 * Q8: устройство backend окна (struct nk_sdl3_device*) для чтения
 * переносимых счётчиков кадра nk_sdl3_device_stats_get в замерах (vqlab).
 * NULL - окно или устройство не созданы.
 */
void *forma_platform_nk_device(const FormaPlatformWindow *window) {
	return window ? window->nksdl : NULL;
}

/*
 * Загружает image из файла и создаёт OpenGL texture.
 *
 * stb_image декодирует source в RGBA8 независимо от исходного числа
 * channels. Pixel buffer существует только во время upload и сразу после
 * glTexImage2D() освобождается.
 *
 * OpenGL texture принадлежит FormaPlatformImage.
 */
FormaPlatformImage *forma_platform_image_load(FormaPlatformWindow *window, const char *path) {
	if (!window || !window->handle || !window->context || !path || !path[0]) return NULL;
	if (!forma_platform_make_context_current(window)) return NULL;

	GLint max_texture_size = 0;
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture_size);
	if (max_texture_size <= 0) return NULL;

	int width, height;
	stbi_uc *pixels = stbi_load(path, &width, &height, NULL, STBI_rgb_alpha);
	if (!pixels || width <= 0 || height <= 0 || width > max_texture_size || height > max_texture_size) {
		stbi_image_free(pixels);
		return NULL;
	}

	if (!forma_platform_make_context_current(window)) { stbi_image_free(pixels); return NULL; }

	GLint old_active_texture = 0, old_texture = 0;
	FormaGLUnpackState unpack;
	glGetIntegerv(GL_ACTIVE_TEXTURE, &old_active_texture);
	glActiveTexture(GL_TEXTURE0);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &old_texture);
	forma_gl_unpack_begin(&unpack);

	GLuint texture = 0;
	glGenTextures(1, &texture);
	bool success = texture != 0 && texture <= INT_MAX;
	if (success) {
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		while (glGetError() != GL_NO_ERROR) {} /* Ошибки предыдущих GL-вызовов не относятся к upload. */
		/* RD-08 (§5.2 п.5, вариант A): пиксели stb_load — sRGB-байты,
		 * хранятся в SRGB8_ALPHA8; сэмплинг декодирует в линейный свет HW.
		 * Widget-цвет вершины тоже декодируется в VS — tint применяется в
		 * линейном домене. Альфа не кодируется (sRGB затрагивает только RGB). */
		glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, (GLsizei)width, (GLsizei)height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
		success = glGetError() == GL_NO_ERROR;
	}

	forma_gl_unpack_end(&unpack);
	glBindTexture(GL_TEXTURE_2D, (GLuint)old_texture);
	glActiveTexture((GLenum)old_active_texture);
	stbi_image_free(pixels);

	if (!success) {
		if (texture) glDeleteTextures(1, &texture);
		return NULL;
	}

	GLsync image_fence = NULL;
	/* §3.1.1: неизменяемый image публикуется один раз - fence гарантирует
	 * завершение upload до bind в любом потребляющем device. Удаляется при
	 * уничтожении ресурса, не по концу кадра. */
	image_fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	glFlush();

	FormaPlatformImage *image = calloc(1, sizeof(*image));
	if (!image) {
		if (image_fence) glDeleteSync(image_fence);
		glDeleteTextures(1, &texture);
		return NULL;
	}
	image->texture = texture;
	image->width = width;
	image->height = height;
	image->image = nk_image_id((int)texture);
	image->publish_fence = image_fence;
	image->publish_generation = 1;
	return image;
}

/*
 * Уничтожает backend image resource.
 *
 * Вызывается пока OpenGL context owning Window ещё существует. Этап 2:
 * перед удалением shared texture ожидается frame-fence всех устройств
 * группы (GPU-side wait, мгновенно) - опасность переиспользования GL-имени
 * следующей texture при незавершённых семплах (§3.1.1 п.6); adoption-
 * записи image снимаются во всех окнах реестра.
 */
void forma_platform_image_destroy(FormaPlatformWindow *window, FormaPlatformImage *image) {
	if (!window || !image) return;
	if (forma_platform_make_context_current(window)) {
		nk_sdl3_group_wait_all_frame_fences(forma_platform_window_group(window));
		if (image->publish_fence) {
			glDeleteSync(image->publish_fence);
			image->publish_fence = NULL;
		}
		if (image->texture) glDeleteTextures(1, &image->texture);
	} else {
		/* GFX-03: контекст недоступен - немедленное удаление (wait-all +
		 * glDelete) не исполнить; пара откладывается в share group и
		 * исполняется drain'ом при первом успешном make-current любого
		 * устройства группы (тот же wait-all протокол внутри). free(image)
		 * ниже безопасен: heap-свип adoption от GL не зависит. */
		nk_sdl3_group_defer_object_delete(forma_platform_window_group(window),
			image->texture, image->publish_fence);
	}
	for (size_t w = 0; w < g_forma_window_count; w++) {
		FormaPlatformWindow *win = g_forma_windows[w].window;
		for (size_t i = 0; i < win->image_adopt_count; i++) {
			if (win->image_adoptions[i] == image) {
				win->image_adoptions[i] = win->image_adoptions[--win->image_adopt_count];
				break;
			}
		}
	}
	free(image);
}

/*
 * Этап 2: adoption shared image окном, отличным от окна-владельца.
 * GFX-01: первое adoption ставит glWaitSync publish-fence в текущем
 * контексте потребителя (контекст активен между frame_begin/frame_end) -
 * upload производителя завершается до первого семпла кадра потребителя.
 * Fence неизменяемого image переиспользуется всеми потребителями share
 * group и снимается только при уничтожении ресурса; повторные adoption
 * того же image тем же окном - no-op. Запись хранится для снятия при
 * destroy image.
 */
bool forma_platform_image_adopt(FormaPlatformWindow *window, FormaPlatformImage *image) {
	if (!window || !image) return false;
	for (size_t i = 0; i < window->image_adopt_count; i++)
		if (window->image_adoptions[i] == image) return true;

	if (window->image_adopt_count == window->image_adopt_capacity) {
		size_t new_capacity = window->image_adopt_capacity ? window->image_adopt_capacity * 2 : 8;
		if (new_capacity > SIZE_MAX / sizeof(*window->image_adoptions)) return false;
		FormaPlatformImage **grown = realloc(window->image_adoptions, new_capacity * sizeof(*window->image_adoptions));
		if (!grown) return false;
		window->image_adoptions = grown;
		window->image_adopt_capacity = new_capacity;
	}
	if (image->publish_fence) glWaitSync(image->publish_fence, 0, GL_TIMEOUT_IGNORED);
	window->image_adoptions[window->image_adopt_count++] = image;
	return true;
}

/* Возвращает натуральный размер decoded image. */
int forma_platform_image_width(const FormaPlatformImage *image) { return image ? image->width : 0; }

int forma_platform_image_height(const FormaPlatformImage *image) { return image ? image->height : 0; }

/* Возвращает Nuklear image handle для drawing commands. */
const struct nk_image *forma_platform_image_nuklear(const FormaPlatformImage *image) { return image ? &image->image : NULL; }

bool forma_platform_window_size(const FormaPlatformWindow *window, int *width, int *height) {
	if (!window || !window->handle) return false;

	int current_width;
	int current_height;

	if (!SDL_GetWindowSize(window->handle, &current_width, &current_height)) return false;

	if (width) *width = current_width;
	if (height) *height = current_height;
	return true;
}

bool forma_platform_window_logical_size(const FormaPlatformWindow *window, float *width, float *height) {
	if (!window || !window->handle || window->ui_scale <= 0.0f) return false;

	int current_width;
	int current_height;

	if (!SDL_GetWindowSize(window->handle, &current_width, &current_height)) return false;

	if (width) *width = (float)current_width / window->ui_scale;
	if (height) *height = (float)current_height / window->ui_scale;
	return true;
}

float forma_platform_window_scale(const FormaPlatformWindow *window) {
	return window ? window->ui_scale : 0.0f;
}

bool forma_platform_window_set_position(FormaPlatformWindow *window, int rel_x, int rel_y) {
	if (!window || !window->handle) return false;
	if (window->position_applied && window->position_x == rel_x && window->position_y == rel_y) return true;
	if (!SDL_SetWindowPosition(window->handle, rel_x, rel_y)) return false;
	window->position_x = rel_x;
	window->position_y = rel_y;
	window->position_applied = true;
	return true;
}

bool forma_platform_window_position(const FormaPlatformWindow *window, int *rel_x, int *rel_y) {
	if (!window || !window->handle || !window->position_applied) return false;
	if (rel_x) *rel_x = window->position_x;
	if (rel_y) *rel_y = window->position_y;
	return true;
}

bool forma_platform_window_set_logical_size(FormaPlatformWindow *window, int width, int height) {
	if (!window || !window->handle || window->ui_scale <= 0.0f) return false;
	if (width < 1 || height < 1) return false;
	int native_width = forma_platform_scale_dimension(width, window->ui_scale);
	int native_height = forma_platform_scale_dimension(height, window->ui_scale);
	int current_width, current_height;
	if (!SDL_GetWindowSize(window->handle, &current_width, &current_height)) return false;
	if (native_width == current_width && native_height == current_height) return true;
	return SDL_SetWindowSize(window->handle, native_width, native_height);
}

void forma_platform_window_set_title(FormaPlatformWindow *window, const char *title) {
	if (!window || !window->handle) return;
	SDL_SetWindowTitle(window->handle, title);
}

bool forma_platform_window_set_progress_state(FormaPlatformWindow *window, FormaProgressState state) {
	if (!window || !window->handle) return false;
	SDL_ProgressState sdl_state;
	switch (state) {
		case FORMA_PROGRESS_NONE: sdl_state = SDL_PROGRESS_STATE_NONE; break;
		case FORMA_PROGRESS_INDETERMINATE: sdl_state = SDL_PROGRESS_STATE_INDETERMINATE; break;
		case FORMA_PROGRESS_NORMAL: sdl_state = SDL_PROGRESS_STATE_NORMAL; break;
		case FORMA_PROGRESS_PAUSED: sdl_state = SDL_PROGRESS_STATE_PAUSED; break;
		case FORMA_PROGRESS_ERROR: sdl_state = SDL_PROGRESS_STATE_ERROR; break;
		default: return false;
	}
	return SDL_SetWindowProgressState(window->handle, sdl_state);
}

bool forma_platform_window_set_progress_value(FormaPlatformWindow *window, float value) {
	if (!window || !window->handle) return false;
	return SDL_SetWindowProgressValue(window->handle, value);
}

bool forma_platform_window_set_icon(FormaPlatformWindow *window, const char *path) {
	if (!window || !window->handle || !path || !path[0]) return false;

	int width, height;
	stbi_uc *pixels = stbi_load(path, &width, &height, NULL, STBI_rgb_alpha);
	if (!pixels || width <= 0 || height <= 0) {
		stbi_image_free(pixels);
		return false;
	}

	SDL_Surface *surface = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32, pixels, width * 4);
	if (!surface) {
		stbi_image_free(pixels);
		return false;
	}

	bool ok = SDL_SetWindowIcon(window->handle, surface);
	SDL_DestroySurface(surface);
	stbi_image_free(pixels);
	return ok;
}

bool forma_platform_window_flash(FormaPlatformWindow *window, FormaFlashOperation operation) {
	if (!window || !window->handle) return false;
	SDL_FlashOperation sdl_operation;
	switch (operation) {
		case FORMA_FLASH_CANCEL: sdl_operation = SDL_FLASH_CANCEL; break;
		case FORMA_FLASH_BRIEFLY: sdl_operation = SDL_FLASH_BRIEFLY; break;
		case FORMA_FLASH_UNTIL_FOCUSED: sdl_operation = SDL_FLASH_UNTIL_FOCUSED; break;
		default: return false;
	}
	return SDL_FlashWindow(window->handle, sdl_operation);
}

bool forma_platform_window_get_visible(const FormaPlatformWindow *window) {
	if (!window || !window->handle) return false;
	return !(SDL_GetWindowFlags(window->handle) & SDL_WINDOW_HIDDEN);
}

bool forma_platform_window_set_visible(FormaPlatformWindow *window, bool visible) {
	if (!window || !window->handle) return false;
	bool ok = visible ? SDL_ShowWindow(window->handle) : SDL_HideWindow(window->handle);
	return ok;
}

/*
 * 2.0: запросы состояния окна — request/ack SDL: вызов асинхронен, WM может
 * отказать; true означает, что запрос принят, а не «состояние изменилось».
 * Фактический переход доставляется SDL_EVENT_WINDOW_MINIMIZED/MAXIMIZED/
 * RESTORED (в raw-поток) в одном из следующих frame_begin.
 */
bool forma_platform_window_set_state(FormaPlatformWindow *window, FormaWindowState state) {
	if (!window || !window->handle) return false;
	switch (state) {
		case FORMA_WINDOW_STATE_MINIMIZED:
			return SDL_MinimizeWindow(window->handle);
		case FORMA_WINDOW_STATE_MAXIMIZED:
			/* SDL: без SDL_WINDOW_RESIZABLE maximize «не имеет эффекта» —
			 * guard до вызова, чтобы отказ был явным. */
			if (!window->resizable) return false;
			return SDL_MaximizeWindow(window->handle);
		case FORMA_WINDOW_STATE_NORMAL:
			return SDL_RestoreWindow(window->handle);
		default:
			return false;
	}
}

FormaWindowState forma_platform_window_get_state(const FormaPlatformWindow *window) {
	if (!window || !window->handle) return FORMA_WINDOW_STATE_NORMAL;
	SDL_WindowFlags flags = SDL_GetWindowFlags(window->handle);
	/* MINIMIZED|MAXIMIZED одновременно (Windows: минимизированное
	 * максимизированное окно): минимизация старше. */
	if (flags & SDL_WINDOW_MINIMIZED) return FORMA_WINDOW_STATE_MINIMIZED;
	if (flags & SDL_WINDOW_MAXIMIZED) return FORMA_WINDOW_STATE_MAXIMIZED;
	return FORMA_WINDOW_STATE_NORMAL;
}

/* Этап 5: SDL_WINDOW_TRANSPARENT подтверждён созданием (ядро пишет
 * INFO-предупреждение один раз на окно, если запрошенная прозрачность не
 * состоялась). */
bool forma_platform_window_is_transparent(const FormaPlatformWindow *window) {
	return window && window->transparent_active;
}

void forma_platform_window_request_close(FormaPlatformWindow *window) {
	if (!window) return;
	window->close_request_pending = true;
	/* Пробуждение блокирующего wait_event (как forma_window_post), чтобы
	 * pending-флаг был потреблён ближайшим frame_begin, а не по таймауту. */
	forma_platform_wakeup(window);
}

/* Системное окружение: SDL-owned строки отдаются наружу без копий
 * (контракт public API - освобождать запрещено). */
const char *forma_platform_app_dir(void) { return SDL_GetBasePath(); }

char *forma_platform_pref_dir(const char *org, const char *app) { return SDL_GetPrefPath(org, app); }

const char *forma_platform_user_folder(FormaUserFolder folder) {
	SDL_Folder sdl_folder;
	switch (folder) {
		case FORMA_USER_FOLDER_HOME: sdl_folder = SDL_FOLDER_HOME; break;
		case FORMA_USER_FOLDER_DESKTOP: sdl_folder = SDL_FOLDER_DESKTOP; break;
		case FORMA_USER_FOLDER_DOCUMENTS: sdl_folder = SDL_FOLDER_DOCUMENTS; break;
		case FORMA_USER_FOLDER_DOWNLOADS: sdl_folder = SDL_FOLDER_DOWNLOADS; break;
		case FORMA_USER_FOLDER_MUSIC: sdl_folder = SDL_FOLDER_MUSIC; break;
		case FORMA_USER_FOLDER_PICTURES: sdl_folder = SDL_FOLDER_PICTURES; break;
		case FORMA_USER_FOLDER_PUBLIC_SHARE: sdl_folder = SDL_FOLDER_PUBLICSHARE; break;
		case FORMA_USER_FOLDER_SCREENSHOTS: sdl_folder = SDL_FOLDER_SCREENSHOTS; break;
		case FORMA_USER_FOLDER_TEMPLATES: sdl_folder = SDL_FOLDER_TEMPLATES; break;
		case FORMA_USER_FOLDER_VIDEOS: sdl_folder = SDL_FOLDER_VIDEOS; break;
		default: return NULL;
	}
	return SDL_GetUserFolder(sdl_folder);
}

bool forma_platform_open_url(const char *url) { return url && url[0] && SDL_OpenURL(url); }

bool forma_platform_window_set_custom_titlebar(FormaPlatformWindow *window, bool enabled) {
	if (!window || !window->handle) return false;
	if (window->custom_titlebar == enabled) return true;

	if (enabled) {
		if (!SDL_SetWindowHitTest(window->handle, forma_platform_hit_test, window)) return false;

		if (!SDL_SetWindowBordered(window->handle, false)) {
			SDL_SetWindowHitTest(window->handle, NULL, NULL);
			return false;
		}

		window->custom_titlebar = true;
		/* Rounding-контракт: скругление стало применимым. Прозрачность
		 * доступна только если была запрошена при создании
		 * (SDL_WINDOW_TRANSPARENT после create включить нельзя) — при
		 * transparent_active маска применяется немедленно, дальше её
		 * пере-применяет frame_end; без прозрачности скругление остаётся
		 * неактивным (диаг при создании окна). Повторной записи в журнал
		 * нет: одна запись на окно. */
		if (window->rounding > 0.0f && window->transparent_active)
			forma_platform_window_apply_shape(window);
		return true;
	}

	if (!SDL_SetWindowBordered(window->handle, true)) return false;

	/* Rounding-контракт: скругление снова неприменимо — возвращаем окну
	 * прямоугольную форму (полностью непрозрачная маска), erase-пасс
	 * выключается гейтом frame_end. Best-effort: неудача не отменяет
	 * включение системного титлбара. */
	window->custom_titlebar = false;
	if (window->shaped) forma_platform_window_unshape(window);

	/*
	 * Сначала делаем callback логически неактивным. Даже если SDL не сможет
	 * снять callback, он больше не читает hit-region snapshot.
	 */
	window->hit_region_count = 0;
	SDL_SetWindowHitTest(window->handle, NULL, NULL);
	return true;
}

bool forma_platform_window_set_hit_regions(FormaPlatformWindow *window, const FormaPlatformHitRegion *regions, size_t count) {
	if (!window) return false;
	if (count && !regions) return false;

	if (count > window->hit_region_capacity) {
		size_t new_capacity = window->hit_region_capacity ? window->hit_region_capacity : 16;

		while (new_capacity < count) {
			if (new_capacity > SIZE_MAX / 2) {
				new_capacity = count;
				break;
			}
			new_capacity *= 2;
		}

		if (new_capacity > SIZE_MAX / sizeof(*window->hit_regions)) return false;

		FormaPlatformHitRegion *new_regions = realloc(window->hit_regions, new_capacity * sizeof(*new_regions));
		if (!new_regions) return false;

		window->hit_regions = new_regions;
		window->hit_region_capacity = new_capacity;
	}

	if (count) memcpy(window->hit_regions, regions, count * sizeof(*regions));

	window->hit_region_count = count;
	return true;
}

bool forma_platform_window_set_clip_records(FormaPlatformWindow *window, const struct FormaClipRecord *records, size_t count) {
	if (!window) return false;
	if (count && !records) return false;

	unsigned seq = atomic_load_explicit(&window->clip_seq, memory_order_relaxed);
	unsigned slot = ((seq >> 1) & 1u) ^ 1u;

	if (count > window->clip_record_capacity[slot]) {
		/* Рост - только новым блоком: прежний блок этого слота переезжает в
		 * retire-список и удерживается до разрушения окна - читатель WM
		 * вне блокировки может держать указатель на него до конца попытки. */
		size_t new_capacity = window->clip_record_capacity[slot] ? window->clip_record_capacity[slot] : 16;
		while (new_capacity < count) {
			if (new_capacity > SIZE_MAX / 2) {
				new_capacity = count;
				break;
			}
			new_capacity *= 2;
		}

		if (new_capacity > SIZE_MAX / sizeof(FormaClipRecord)) return false;

		if (window->clip_retired_count == window->clip_retired_capacity) {
			size_t retired_capacity = window->clip_retired_capacity ? window->clip_retired_capacity * 2 : 4;
			FormaClipRecord **retired;

			if (retired_capacity > SIZE_MAX / sizeof(*window->clip_retired)) return false;
			retired = realloc(window->clip_retired, retired_capacity * sizeof(*retired));
			if (!retired) return false;
			window->clip_retired = retired;
			window->clip_retired_capacity = retired_capacity;
		}

		FormaClipRecord *grown = malloc(new_capacity * sizeof(*grown));
		if (!grown) return false;
		if (count) memcpy(grown, records, count * sizeof(*records));
		if (window->clip_records[slot]) window->clip_retired[window->clip_retired_count++] = window->clip_records[slot];
		window->clip_records[slot] = grown;
		window->clip_record_capacity[slot] = new_capacity;
	} else if (count) {
		memcpy(window->clip_records[slot], records, count * sizeof(*records));
	}

	window->clip_record_count[slot] = count;
	/* Перевод счётчика на следующий чётный номер делает слот активным
	 * (release: записи данных выше видны читателю после acquire-нагрузки). */
	atomic_store_explicit(&window->clip_seq, seq + 2, memory_order_release);
	return true;
}

static void forma_platform_update_ui_scale(FormaPlatformWindow *window) {
	/* Этап 7 (FloatWin): масштаб разморожен - спутник читает его с
	 * собственной поверхности. Растеризация: приватный набор шрифтов
	 * спутника пере-печётся в новом масштабе (adopt держит копию конфигов);
	 * логический размер set_size пере-применяется ядром в каскаде
	 * (floatwin_applied_scale). Отказ перестроения оставляет прежний
	 * масштаб до следующего кадра. */
	float scale = forma_platform_get_ui_scale(window->handle);
	float raster_scale = forma_platform_font_raster_scale(window->handle);
	bool geometry_changed = fabsf(scale - window->ui_scale) >= 0.0001f;
	bool fonts_changed = fabsf(raster_scale - window->font_raster_scale) >= 0.0001f;
	if (!geometry_changed && !fonts_changed) return;
	/* GFX-11: пачка атомарна относительно коммита масштаба. Fallible шаги
	 * (limits, перепечка шрифтов) идут до коммита и откатываются при неудаче
	 * последующего шага: прежнее «шрифты уже в новой шкале, ui_scale старый»
	 * оставляло поверхность в смешанном состоянии до самой смены шкалы.
	 * Откат limits идемпотентен (пере-применение прежней шкалы); неудача
	 * отката - отдельная запись (value=2). */
	float old_scale = window->ui_scale;
	if (geometry_changed) {
		if (!forma_platform_apply_window_limits(window, scale)) {
			(void)forma_platform_apply_window_limits(window, old_scale);
			forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_RENDER,
				FORMA_DIAG_REASON_DPI_UPDATE_FAILED, 0, 1);
			return;
		}
	}
	if (fonts_changed) {
		/* GFX-10: отказ перепечения латчится по шкале: детерминированный
		 * отказ (потолок глифов, битый файл) не превращает каждый кадр в
		 * полную перепечку. Первая неудача - как раньше: выход до
		 * geometry-обновления, следующий кадр не ретраит ту же шкалу.
		 * Латч снят при смене шкалы; запись диагностики - одна на латч.
		 * Под латчем geometry-обновление проходит: иначе отказ заморозил бы
		 * и масштаб поверхности до самой смены raster_scale. */
		bool latched = window->font_raster_fail_latched &&
			fabsf(raster_scale - window->font_raster_fail_scale) < 0.0001f;
		if (!latched) {
			if (!forma_platform_fonts_rebuild_dpi(window, raster_scale)) {
				window->font_raster_fail_latched = true;
				window->font_raster_fail_scale = raster_scale;
				forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_RENDER,
					FORMA_DIAG_REASON_GENERIC_FAILED, 0, 0);
				if (geometry_changed && !forma_platform_apply_window_limits(window, old_scale)) {
					forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_RENDER,
						FORMA_DIAG_REASON_DPI_UPDATE_FAILED, 0, 2);
				}
				return;
			}
			window->font_raster_fail_latched = false;
		}
	}
	if (geometry_changed) {
		window->ui_scale = scale;
		nk_sdl3_set_ui_scale(window->nksdl, scale);
	}
}

/*
 * Рост буфера raw-событий вдвое; capacity живёт между кадрами, поэтому
 * в установившемся режиме аллокаций нет. Отказ роста не вытесняет события:
 * кадр помечается неполным (raw_event_oom), recovery - сброс на следующем
 * frame_begin.
 */
void *(*forma_platform_raw_event_alloc_hook)(void *old_ptr, size_t size) = NULL;

static bool forma_platform_raw_event_grow(FormaPlatformWindow *window) {
	size_t new_capacity = window->raw_event_capacity ? window->raw_event_capacity * 2 : 64;
	if (new_capacity > SIZE_MAX / sizeof(*window->raw_events)) return false;

	void *(*alloc)(void *, size_t) = forma_platform_raw_event_alloc_hook ? forma_platform_raw_event_alloc_hook : realloc;
	FormaRawEvent *events = alloc(window->raw_events, new_capacity * sizeof(*window->raw_events));
	if (!events) return false;

	window->raw_events = events;
	window->raw_event_capacity = new_capacity;
	return true;
}

/*
 * Подряд идущие motion схлопываются в последнее положение: позиция к моменту
 * следующего немоушен события сохраняется, а объём памяти не зависит от
 * частоты опроса мыши. Нажатия, отпускания, wheel и фокус не объединяются.
 *
 * Серия разрывается любым другим SDL-событием, включая незаписываемые
 * (TEXT_INPUT, события окна): позиция мыши между ними семантически значима,
 * и промежуточное наблюдение не теряется из-за отсутствия типа в
 * FormaRawEvent.
 */
static bool forma_platform_raw_event_push(FormaPlatformWindow *window, const FormaRawEvent *event) {
	if (window->raw_event_stream_last_move && window->raw_event_count &&
		event->type == FORMA_RAW_EVENT_MOUSE_MOVE &&
		window->raw_events[window->raw_event_count - 1].type == FORMA_RAW_EVENT_MOUSE_MOVE) {
		window->raw_events[window->raw_event_count - 1] = *event;
		return true;
	}

	if (window->raw_event_count == window->raw_event_capacity && !forma_platform_raw_event_grow(window)) {
		window->raw_event_oom = true;
		return false;
	}

	window->raw_events[window->raw_event_count++] = *event;
	return true;
}

/*
 * Записывает raw-событие запроса закрытия. Флаг close_requested остаётся
 * единственным фактическим механизмом закрытия; raw-событие нужно только
 * подписчикам WINDOW_CLOSE_REQUESTED (0.9.1). Вызывается для обоих
 * источников: SDL_EVENT_WINDOW_CLOSE_REQUESTED (свой windowID) и
 * глобального SDL_EVENT_QUIT.
 */
static void forma_platform_raw_event_push_close(FormaPlatformWindow *window) {
	FormaRawEvent raw;
	SDL_zero(raw);
	raw.type = FORMA_RAW_EVENT_WINDOW_CLOSE_REQUESTED;
	(void)forma_platform_raw_event_push(window, &raw);
}

/*
 * Кадровый staging текстового события (0.9.1 §1): полный текст целиком,
 * независимо от raw-снапшота. captured - результат capture (запись вошла
 * в снапшот и потому подвержена prevent); записи вне снапшота вставляются
 * всегда.
 * R04: коммит длиннее буфера усекается строго по границе UTF-8 - разрыв
 * codepoint портит последний символ; усечение и вытеснение при полном
 * staging учитываются в staged_text_overflow (переполнение явно, не молча).
 */
static void forma_platform_input_text_stage(FormaPlatformWindow *window, const SDL_Event *event, bool captured) {
	if (event->type != SDL_EVENT_TEXT_INPUT) return;
	const char *text = event->text.text;
	size_t length = text ? strlen(text) : 0;
	if (!length) return;

	if (window->staged_text_count == FORMA_TEXT_STAGE_MAX) {
		window->staged_text_overflow++;
		return;
	}

	/* EVT-07: единый кап с raw-снапшотом (forma_text_utf8_prefix); усечение
	 * считается и в R04-счётчик неполных записей кадра, и в кадровый
	 * journal-сигнал. */
	size_t kept = forma_text_utf8_prefix(text, length, FORMA_TEXT_STAGE_BYTES,
		&window->text_truncated_bytes);
	if (kept < length) window->staged_text_overflow++;
	if (!kept) return;

	FormaStagedText *staged = &window->staged_texts[window->staged_text_count++];
	memcpy(staged->text, text, kept);
	staged->text[kept] = '\0';
	staged->length = (unsigned)kept;
	staged->captured = captured;
}

/*
 * Копирует drop-строку SDL (temporary string, валидна только во время
 * PollEvent) в кадровое хранилище окна. Возвращает индекс записи либо
 * (size_t)-1 при OOM - вызывающий помечает кадр неполным.
 */
static size_t forma_platform_drop_store(FormaPlatformWindow *window, const char *data) {
	if (window->drop_count == window->drop_capacity) {
		size_t new_capacity = window->drop_capacity ? window->drop_capacity * 2 : 4;
		if (new_capacity > SIZE_MAX / sizeof(*window->drop_items)) return (size_t)-1;
		char **items = realloc(window->drop_items, new_capacity * sizeof(*items));
		if (!items) return (size_t)-1;
		window->drop_items = items;
		window->drop_capacity = new_capacity;
	}
	size_t length = strlen(data);
	char *copy = malloc(length + 1);
	if (!copy) return (size_t)-1;
	memcpy(copy, data, length + 1);
	window->drop_items[window->drop_count] = copy;
	return window->drop_count++;
}

/*
 * Наблюдает SDL-события до передачи Nuklear и ничего не меняет в обработке.
 * Сохраняется только то, что несёт сам event (у мыши SDL3 модификаторов нет).
 * TEXT_INPUT копируется в ограниченный inline-буфер raw-события единым
 * префиксом по границе UTF-8 (EVT-07): подписчики 0.9.1 читают тот же
 * префикс, что получает Nuklear; усечение журналируется в EVENT_TEXT_TRUNCATED.
 * Nuklear-бэкенд продолжает штатно декодировать сам SDL-event.
 */
static bool forma_platform_raw_event_capture(FormaPlatformWindow *window, const SDL_Event *event) {
	float scale = window->ui_scale;
	if (!isfinite(scale) || scale <= 0.0f) scale = 1.0f;

	FormaRawEvent raw;
	SDL_zero(raw);

	switch (event->type) {
		case SDL_EVENT_MOUSE_MOTION:
			raw.type = FORMA_RAW_EVENT_MOUSE_MOVE;
			raw.as.mouse_move.x = event->motion.x / scale;
			raw.as.mouse_move.y = event->motion.y / scale;
			break;

		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
			raw.type = FORMA_RAW_EVENT_MOUSE_BUTTON;
			raw.as.mouse_button.button = (int)event->button.button;
			raw.as.mouse_button.down = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN;
			raw.as.mouse_button.x = event->button.x / scale;
			raw.as.mouse_button.y = event->button.y / scale;
			raw.as.mouse_button.clicks = event->button.clicks;
			break;

		case SDL_EVENT_MOUSE_WHEEL:
			raw.type = FORMA_RAW_EVENT_MOUSE_WHEEL;
			raw.as.mouse_wheel.x = event->wheel.x;
			raw.as.mouse_wheel.y = event->wheel.y;
			raw.as.mouse_wheel.flipped = event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED;
			/* EVT-16: SDL несёт позицию курсора на момент колеса; делим её
			 * на scale, как остальные координаты. (0,0) - конвенция
			 * «позиция недоступна» (синтетические события, corner-pixel
			 * неразличим): has_position=false, потребитель использует
			 * последнюю известную позицию. */
			raw.as.mouse_wheel.mouse_x = event->wheel.mouse_x / scale;
			raw.as.mouse_wheel.mouse_y = event->wheel.mouse_y / scale;
			raw.as.mouse_wheel.has_position =
				event->wheel.mouse_x != 0.0f || event->wheel.mouse_y != 0.0f;
			break;

		case SDL_EVENT_KEY_DOWN:
		case SDL_EVENT_KEY_UP:
			raw.type = FORMA_RAW_EVENT_KEY;
			raw.as.key.keycode = (unsigned)event->key.key;
			raw.as.key.scancode = (int)event->key.scancode;
			raw.as.key.mods = (unsigned)event->key.mod;
			raw.as.key.down = event->type == SDL_EVENT_KEY_DOWN;
			raw.as.key.repeat = event->key.repeat;
			break;

		case SDL_EVENT_WINDOW_FOCUS_GAINED:
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			raw.type = FORMA_RAW_EVENT_WINDOW_FOCUS;
			raw.as.window_focus.gained = event->type == SDL_EVENT_WINDOW_FOCUS_GAINED;
			break;

		case SDL_EVENT_TEXT_INPUT: {
			const char *text = event->text.text;
			size_t length = text ? strlen(text) : 0;
			if (!length) return false;
			/* EVT-07: единый кап - длинный TEXT_INPUT усекается по границе
			 * UTF-8 в снапшот (тот же префикс, что staging), а не выпадает
			 * из него молча. Signal' ведёт staging-путь (forma_text_apply),
			 * чтобы один SDL-текст не считался усечённым дважды. */
			size_t kept = forma_text_utf8_prefix(text, length, FORMA_RAW_EVENT_TEXT_MAX, NULL);
			if (!kept) return false;
			raw.type = FORMA_RAW_EVENT_TEXT_INPUT;
			memcpy(raw.as.text_input.text, text, kept);
			raw.as.text_input.text[kept] = '\0';
			raw.as.text_input.length = (unsigned)kept;
			break;
		}

		case SDL_EVENT_WINDOW_RESIZED:
			raw.type = FORMA_RAW_EVENT_WINDOW_RESIZED;
			raw.as.window_resized.width = (float)event->window.data1 / scale;
			raw.as.window_resized.height = (float)event->window.data2 / scale;
			break;

		case SDL_EVENT_DROP_FILE:
		case SDL_EVENT_DROP_TEXT: {
			size_t index = forma_platform_drop_store(window, event->drop.data ? event->drop.data : "");
			if (index == (size_t)-1) {
				window->raw_event_oom = true;
				return false;
			}
			raw.type = event->type == SDL_EVENT_DROP_FILE ? FORMA_RAW_EVENT_DROP_FILE : FORMA_RAW_EVENT_DROP_TEXT;
			raw.as.drop.data = window->drop_items[index];
			raw.as.drop.x = event->drop.x / scale;
			raw.as.drop.y = event->drop.y / scale;
			break;
		}

		/* 2.0: SDL шлёт их только после фактического применения WM. */
		case SDL_EVENT_WINDOW_MINIMIZED:
			raw.type = FORMA_RAW_EVENT_WINDOW_MINIMIZED;
			break;

		case SDL_EVENT_WINDOW_MAXIMIZED:
			raw.type = FORMA_RAW_EVENT_WINDOW_MAXIMIZED;
			break;

		case SDL_EVENT_WINDOW_RESTORED:
			raw.type = FORMA_RAW_EVENT_WINDOW_RESTORED;
			break;

		/* WIN-16: уход курсора с поверхности (не совпадает с FOCUS_LOST:
		 * NOT_FOCUSABLE-спутники не двигают фокус). */
		case SDL_EVENT_WINDOW_MOUSE_LEAVE:
			raw.type = FORMA_RAW_EVENT_WINDOW_MOUSE_LEAVE;
			break;

		default:
			return false;
	}

	return forma_platform_raw_event_push(window, &raw);
}

/*
 * K6: собственное состояние ввода Forma. Ведётся на тех же SDL-событиях и в
 * том же порядке, что кормит фид Nuklear, поэтому покадрово совпадает с ним
 * без отдельной синхронизации.
 *
 * Переход = смена удержания: повторный DOWN при уже нажатой кнопке перехода
 * не создаёт (press_edge/release_edge несут фактические переходы кадра, а не
 * события). press_edge живёт до конца кадра и переживает отпускание - это
 * latch «в этом кадре было нажатие», как fork-овский pressed; release_edge
 * описывает последний переход кадра. Точка перехода = позиция последнего
 * перехода, как clicked_pos фида.
 *
 * Синтетические снятия удержания (потеря фокуса, EVT-13 WINDOW_HIT_TEST)
 * исполняются тем же моментом pump, что и nk_sdl3_release_input; latch
 * нажатия не сбрасывается, потому что фид его тоже не сбрасывает. Точка при
 * этом остаётся последней реальной: событие снятия позиции не несёт, а второе
 * представление курсора в Forma не вводится.
 */
static void forma_platform_input_release_all(FormaPlatformWindow *window) {
	for (size_t i = 0; i < FORMA_PLATFORM_INPUT_BUTTON_COUNT; i++) {
		FormaInputButtonState *btn = &window->input.button[i];
		if (!btn->down) continue;
		btn->down = false;
		btn->release_edge = true;
	}
}

static void forma_platform_input_track(FormaPlatformWindow *window, const SDL_Event *event) {
	switch (event->type) {
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP: {
			int slot = (int)event->button.button - FORMA_PLATFORM_INPUT_BUTTON_FIRST;
			if (slot < 0 || slot >= FORMA_PLATFORM_INPUT_BUTTON_COUNT) return;
			bool down = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN;
			FormaInputButtonState *btn = &window->input.button[slot];
			if (btn->down == down) return;
			float scale = window->ui_scale;
			if (!isfinite(scale) || scale <= 0.0f) scale = 1.0f;
			btn->down = down;
			if (down) {
				btn->press_edge = true;
				btn->release_edge = false;
			} else {
				btn->release_edge = true;
			}
			btn->edge_x = event->button.x / scale;
			btn->edge_y = event->button.y / scale;
			return;
		}
		case SDL_EVENT_KEY_DOWN:
		case SDL_EVENT_KEY_UP: {
			FormaKeyClass key = forma_platform_key_class(event->key.key);
			if (key < FORMA_KEY_CLASS_SCROLL_START || key > FORMA_KEY_CLASS_SCROLL_DOWN) return;
			unsigned char bit = (unsigned char)(1u << (key - FORMA_KEY_CLASS_SCROLL_START));
			if (event->key.down) {
				/* Нажатие ставится по KEY_DOWN-событию, а не по переходу:
				 * автоповтор удержания - отдельное событие, и прокрутка
				 * повторяется на каждый повтор (то же наблюдает слой виджетов
				 * через фид). Без событий удержание прокрутку не повторяет.
				 * KEY_UP состояния не трогает: pressed живёт до конца кадра,
				 * а удержания клавиш как отдельного авторитета здесь нет. */
				window->input.scroll_key_pressed |= bit;
			}
			return;
		}
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			forma_platform_input_release_all(window);
			return;
		case SDL_EVENT_WINDOW_HIT_TEST: {
			/* EVT-13: WM перехватил ввод при удерживаемой кнопке - то же
			 * условие, что у фида (любая из трёх кнопок). */
			for (size_t i = 0; i < FORMA_PLATFORM_INPUT_BUTTON_COUNT; i++) {
				if (!window->input.button[i].down) continue;
				forma_platform_input_release_all(window);
				return;
			}
			return;
		}
		default:
			return;
	}
}

/*
 * windowID события FormaGUI (этап E3): mouse/keyboard/text и все
 * SDL_EVENT_WINDOW_* (focus, resize, close, DPI) адресуют окно явно.
 * События без windowID (SDL_EVENT_QUIT и прочие глобальные, а также
 * синтетические события с нулевым id из инъекций) возвращают 0 и
 * фильтруются как прежде.
 */
static Uint32 forma_platform_event_window_id(const SDL_Event *event) {
	switch (event->type) {
		case SDL_EVENT_MOUSE_MOTION: return event->motion.windowID;
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP: return event->button.windowID;
		case SDL_EVENT_MOUSE_WHEEL: return event->wheel.windowID;
		case SDL_EVENT_KEY_DOWN:
		case SDL_EVENT_KEY_UP: return event->key.windowID;
		case SDL_EVENT_TEXT_INPUT: return event->text.windowID;
		case SDL_EVENT_TEXT_EDITING: return event->edit.windowID;
		case SDL_EVENT_DROP_FILE:
		case SDL_EVENT_DROP_TEXT:
		case SDL_EVENT_DROP_BEGIN:
		case SDL_EVENT_DROP_COMPLETE:
		case SDL_EVENT_DROP_POSITION: return event->drop.windowID;
		default:
			if (event->type >= SDL_EVENT_WINDOW_FIRST && event->type <= SDL_EVENT_WINDOW_LAST)
				return event->window.windowID;
			return 0;
	}
}

/* Этап 1 (S7): запись события в очередь окна. Хвостовая коалесценция
 * motion: промежуточные позиции в кадре не наблюдаемы (input_end видит
 * последнюю), raw-поток коалесцирует смежные motion тем же правилом. */
static bool forma_platform_sdl_queue_push(FormaPlatformWindow *window, const SDL_Event *event) {
	if (event->type == SDL_EVENT_MOUSE_MOTION && window->sdl_queue_count > 0 &&
		window->sdl_queue[window->sdl_queue_count - 1].type == SDL_EVENT_MOUSE_MOTION) {
		window->sdl_queue[window->sdl_queue_count - 1] = *event;
		return true;
	}
	if (window->sdl_queue_count == window->sdl_queue_capacity) {
		size_t new_capacity = window->sdl_queue_capacity ? window->sdl_queue_capacity * 2 : 16;
		if (new_capacity > SIZE_MAX / sizeof(*window->sdl_queue)) return false;
		SDL_Event *grown = realloc(window->sdl_queue, new_capacity * sizeof(*window->sdl_queue));
		if (!grown) return false;
		window->sdl_queue = grown;
		window->sdl_queue_capacity = new_capacity;
	}
	SDL_Event *queued = &window->sdl_queue[window->sdl_queue_count++];
	*queued = *event;
	forma_platform_sdl_event_own_strings(queued);
	return true;
}

/* Этап 1 (S7): диспетчеризация одного события единого pump. События с
 * windowID — только владельцу из реестра; чужие windowID — drop; QUIT и
 * без-оконные глобальные события — всем зарегистрированным окнам (сохраняет
 * семантику per-window pump одноконного режима). wakeup-события
 * forma_platform_wakeup — чистый сигнал пробуждения wait_event, в очереди
 * не хранятся. */
static bool forma_platform_window_holds_capture(FormaPlatformWindow *window) {
	if (!window || !window->capture_query) return false;
	return window->capture_query(window->capture_query_userdata);
}

/* EVT-01: SDL3 посылает zero-id mouse-события с глобальными экранными
 * координатами (SDL_mouse.c: mouse->x/y без вычитания позиции окна). */
static bool forma_platform_zero_mouse_event(const SDL_Event *event) {
	return event->type == SDL_EVENT_MOUSE_MOTION ||
	       event->type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
	       event->type == SDL_EVENT_MOUSE_BUTTON_UP;
}

/* Перепроекция zero-id mouse-события в локальные координаты окна-держателя
 * захвата; windowID=0 проходит фильтр чужих окон в frame_process_event. */
static SDL_Event forma_platform_reproject_zero_mouse(const SDL_Event *event, FormaPlatformWindow *window) {
	SDL_Event copy = *event;
	int wx = 0, wy = 0;
	SDL_GetWindowPosition(window->handle, &wx, &wy);
	if (event->type == SDL_EVENT_MOUSE_MOTION) {
		copy.motion.x = event->motion.x - (float)wx;
		copy.motion.y = event->motion.y - (float)wy;
	} else {
		copy.button.x = event->button.x - (float)wx;
		copy.button.y = event->button.y - (float)wy;
		copy.button.windowID = 0;
	}
	return copy;
}

/* EVT-02: BUTTON_UP с чужим windowID несёт локальные координаты чужого
 * окна; переводим их в глобальные, далее каждый держатель захвата получает
 * свою перепроекцию. windowID=0 проходит фильтр чужих окон. */
static SDL_Event forma_platform_button_up_global(const SDL_Event *event) {
	SDL_Event copy = *event;
	int fx = 0, fy = 0;
	FormaPlatformWindow *foreign = forma_platform_registry_find(event->button.windowID);
	if (foreign) SDL_GetWindowPosition(foreign->handle, &fx, &fy);
	copy.button.windowID = 0;
	copy.button.x = event->button.x + (float)fx;
	copy.button.y = event->button.y + (float)fy;
	return copy;
}

/*
 * EVT-01 (уточнение): окно с этим windowID уничтожено или не зарегистриро-
 * вано - локальные координаты события относятся к исчезнувшему кадру,
 * перепроекция от (0,0) породила бы ложный телепорт курсора и ложный клик.
 * Поэтому: MOTION/BUTTON_DOWN отбрасываются (владельца нет, захват не
 * задействован; sintez press недопустим). BUTTON_UP обязан завершить чужой
 * drag-захват: отпускание физически состоялось, позиция берётся из
 * фактического глобального положения курсора - оно выводится из потока
 * событий (g_mouse_global_*), без опроса бэкенда (SDL_GetGlobalMouseState
 * на unsupported-бэкендах отдаёт relative-координаты без отличимого
 * признака). Держателю - своя перепроекция global - holder_pos. Курсор
 * не наблюдался ни разу - событие отбрасывается: следующий штатный
 * mouse-поток (zero-id или живой windowID) разовьёт захват сам.
 */
static void forma_platform_track_mouse_global(const SDL_Event *event) {
	float ex, ey;
	if (event->type == SDL_EVENT_MOUSE_MOTION) {
		ex = event->motion.x;
		ey = event->motion.y;
	} else {
		ex = event->button.x;
		ey = event->button.y;
	}
	Uint32 id = forma_platform_event_window_id(event);
	float gx = ex, gy = ey;
	if (id != 0) {
		/* nonzero-id: локальные координаты живого окна; zero-id: уже
		 * глобальные (SDL_mouse.c не вычитает позицию). */
		FormaPlatformWindow *owner = forma_platform_registry_find(id);
		if (!owner) return;
		int px = 0, py = 0;
		SDL_GetWindowPosition(owner->handle, &px, &py);
		gx = ex + (float)px;
		gy = ey + (float)py;
	}
	g_mouse_global_x = gx;
	g_mouse_global_y = gy;
	g_mouse_global_valid = true;
}

static void forma_platform_deliver_unknown_up(const SDL_Event *event) {
	if (event->type != SDL_EVENT_MOUSE_BUTTON_UP || !g_mouse_global_valid) return;
	SDL_Event global = *event;
	global.button.windowID = 0;
	global.button.x = g_mouse_global_x;
	global.button.y = g_mouse_global_y;
	for (size_t i = 0; i < g_forma_window_count; i++) {
		FormaPlatformWindow *w = g_forma_windows[i].window;
		if (!forma_platform_window_holds_capture(w)) continue;
		SDL_Event local = forma_platform_reproject_zero_mouse(&global, w);
		if (!forma_platform_sdl_queue_push(w, &local)) w->sdl_queue_oom = true;
	}
}

static void forma_platform_dispatch_event(const SDL_Event *event) {
	for (size_t i = 0; i < g_forma_window_count; i++) {
		Uint32 wakeup = g_forma_windows[i].window->wakeup_event_type;
		if (wakeup && event->type == wakeup) return;
	}
	if (event->type == SDL_EVENT_MOUSE_MOTION ||
		event->type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
		event->type == SDL_EVENT_MOUSE_BUTTON_UP)
		forma_platform_track_mouse_global(event);
	SDL_WindowID id = forma_platform_event_window_id(event);
	if (id != 0) {
		FormaPlatformWindow *owner = forma_platform_registry_find(id);
		if (!owner) {
			forma_platform_deliver_unknown_up(event);
			return;
		}
		if (!forma_platform_sdl_queue_push(owner, event))
			owner->sdl_queue_oom = true;
		/* EVT-02: BUTTON_UP, атрибутированный одному окну, завершает
		 * drag-захват в каждом окне, держащем захват; владелец события
		 * уже получил оригинал. В одноконном режиме копий нет — чужой
		 * windowID отбрасывается фильтром кадра (прежнее поведение). */
		if (event->type == SDL_EVENT_MOUSE_BUTTON_UP && g_forma_window_count > 1) {
			SDL_Event global = forma_platform_button_up_global(event);
			for (size_t i = 0; i < g_forma_window_count; i++) {
				FormaPlatformWindow *w = g_forma_windows[i].window;
				if (w == owner) continue;
				if (!forma_platform_window_holds_capture(w)) continue;
				SDL_Event local = forma_platform_reproject_zero_mouse(&global, w);
				if (!forma_platform_sdl_queue_push(w, &local)) w->sdl_queue_oom = true;
			}
		}
		return;
	}
	/* EVT-01: в многококонной группе zero-id mouse-события (глобальные
	 * координаты) маршрутизируются только окнам, держащим захват мыши,
	 * с переэкранированием в локальные координаты; держателей нет —
	 * событие отбрасывается (раньше оно уходило во все очереди,
	 * портя hover/cursor-состояние каждого окна). В одноконном режиме
	 * сохраняется прежняя доставка в единственное окно: контракт
	 * синтетической инъекции тестов/бенчей (локальные координаты,
	 * переэкранирование исказило бы их). Zero-id KEY/TEXT/WHEEL координатной
	 * порчи не несут и диспетчируются во все очереди как прежде. */
	if (forma_platform_zero_mouse_event(event)) {
		if (g_forma_window_count > 1) {
			for (size_t i = 0; i < g_forma_window_count; i++) {
				FormaPlatformWindow *w = g_forma_windows[i].window;
				if (!forma_platform_window_holds_capture(w)) continue;
				SDL_Event local = forma_platform_reproject_zero_mouse(event, w);
				if (!forma_platform_sdl_queue_push(w, &local)) w->sdl_queue_oom = true;
			}
			return;
		}
	}
	for (size_t i = 0; i < g_forma_window_count; i++) {
		FormaPlatformWindow *w = g_forma_windows[i].window;
		if (!forma_platform_sdl_queue_push(w, event)) w->sdl_queue_oom = true;
	}
}

/* Тело обработки одного SDL-события кадра (E1: общее для pending-слота и
 * poll-цикла, чтобы потреблённое wait_event событие шло первым без
 * пере-постановки). */
static void forma_platform_frame_process_event(FormaPlatformWindow *window, SDL_Event *event, SDL_WindowID window_id) {
	/* SDL_EVENT_QUIT — глобальное событие приложения без windowID:
	 * тот же флаг, что и WINDOW_CLOSE_REQUESTED. Флаг идемпотентен,
	 * поэтому QUIT и close-request в одной пачке дают одно закрытие
	 * без дублей. Подписчикам WINDOW_CLOSE_REQUESTED (0.9.1) пишется
	 * raw-событие для каждого источника запроса. */
	if (event->type == SDL_EVENT_QUIT) {
		window->close_requested = true;
		forma_platform_raw_event_push_close(window);
		return;
	}
	/* Чужие окна не обрабатываются: события с ненулевым windowID,
	 * не совпадающим с нашим окном, не доходят ни до raw-потока,
	 * ни до Nuklear. */
	Uint32 event_window_id = forma_platform_event_window_id(event);
	if (event_window_id != 0 && event_window_id != window_id) return;

	if (event->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
		window->close_requested = true;
		forma_platform_raw_event_push_close(window);
	}

	/* EVT-05: смена масштаба посреди пакета. Шкала коммитится на границе
	 * edge (не только в хвосте pump): события до DPI остаются в старой
	 * шкале, после - в новой; серия motion-коалесценции разрывается, и
	 * трансформация координат рестартует со следующего edge (хвост
	 * старой шкалы не впитывает новые позиции). Хвостовой
	 * update_ui_scale остаётся fallback для бэкендов без события. */
	if (event->type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED ||
		event->type == SDL_EVENT_WINDOW_DISPLAY_CHANGED) {
		window->raw_event_stream_last_move = false;
		forma_platform_update_ui_scale(window);
		return;
	}

	bool stream_motion = event->type == SDL_EVENT_MOUSE_MOTION;
	bool captured = forma_platform_raw_event_capture(window, event);
	forma_platform_input_text_stage(window, event, captured);
	forma_platform_input_track(window, event);
	nk_sdl3_handle_event(window->nksdl, event);
	window->raw_event_stream_last_move = stream_motion;
}

struct nk_context *forma_platform_frame_begin(FormaPlatformWindow *window) {
	if (!window || !window->nk) return NULL;

	/* X11: SDL_SetWindowSize/SetWindowPosition асинхронны — запрос уходит на
	 * сервер без flush и применяется лишь когда очередь вывода сбросится
	 * (обычно при следующей отрисовке), поэтому первый после изменения
	 * размера кадр строится по старой геометрии. Sync до pump применяет
	 * ожидающие геометрические операции: layout читает актуальный размер
	 * уже в этом кадре. На бэкендах без SyncWindow (Windows) SDL_SyncWindow
	 * — мгновенный no-op. */
	SDL_SyncWindow(window->handle);

	Uint64 current_ticks = SDL_GetTicks();
	Uint64 elapsed_ticks = current_ticks - window->last_frame_ticks;
	window->last_frame_ticks = current_ticks;
	window->nk->delta_time_seconds = (float)elapsed_ticks / 1000.0f;

	nk_input_begin(window->nk);

	SDL_Event event;
	SDL_WindowID window_id = SDL_GetWindowID(window->handle);

	window->raw_event_count = 0;
	window->raw_event_oom = false;
	window->raw_event_stream_last_move = false;
	window->staged_text_count = 0;
	window->staged_text_overflow = 0;
	window->text_truncated_bytes = 0;
	/* K6: граница кадра кадровых переходов (удержание и точка перехода живут
	 * между кадрами - то же, что down/clicked_pos у фида). */
	for (size_t i = 0; i < FORMA_PLATFORM_INPUT_BUTTON_COUNT; i++) {
		window->input.button[i].press_edge = false;
		window->input.button[i].release_edge = false;
	}
	window->input.scroll_key_pressed = 0;
	/* Drop-строки прошлого кадра освобождаются: raw-снапшот с указателями
	 * на них валиден ровно до frame_begin (контракт снапшота). */
	for (size_t i = 0; i < window->drop_count; i++) free(window->drop_items[i]);
	window->drop_count = 0;

	/* E1: pending-событие блокирующего wait_event обрабатывается первым —
	 * относительный порядок очереди SDL не меняется. */
	if (window->pending_valid) {
		SDL_Event pending = window->pending_event;
		window->pending_valid = false;
		if (!window->wakeup_event_type || pending.type != window->wakeup_event_type)
			forma_platform_frame_process_event(window, &pending, window_id);
		forma_platform_sdl_event_free_strings(&pending);
	}

	/* Этап 1 (S7): единый pump. События диспетчится по реестру в очереди
	 * владельцев — в том числе других окон; чужие windowID отбрасываются.
	 * wakeup-события — только сигнал пробуждения. */
	while (SDL_PollEvent(&event)) forma_platform_dispatch_event(&event);

	/* Своя очередь: события этого окна, собранные этим и предыдущими pump
	 * (в том числе чужими frame_begin), обрабатываются внутри input-скобки
	 * окна. В одноконном режиме все события pump уходят в единственную
	 * очередь и дренируются здесь же — поведение идентично прежнему. */
	if (window->sdl_queue_oom) {
		window->sdl_queue_oom = false;
		window->raw_event_oom = true;
	}
	for (size_t i = 0; i < window->sdl_queue_count; i++) {
		forma_platform_frame_process_event(window, &window->sdl_queue[i], window_id);
		forma_platform_sdl_event_free_strings(&window->sdl_queue[i]);
	}
	window->sdl_queue_count = 0;

	/* 2.0: программный запрос закрытия (forma_window_request_close) — после
	 * poll: нативные запросы этого pump уже выставили close_requested, и
	 * дедуп не даёт двойной доставки одного логического запроса за кадр.
	 * Потребление флага без записи (close_requested уже стоял, например
	 * при prevent-отмене нативного запроса) согласовано: «отмены одного
	 * достаточно». OOM записи не влияет на флаг закрытия — окно закрывается
	 * штатно (контракт потери raw-событий). */
	if (window->close_request_pending) {
		window->close_request_pending = false;
		if (!window->close_requested) {
			window->close_requested = true;
			forma_platform_raw_event_push_close(window);
		}
	}

	forma_platform_update_ui_scale(window);

	/* EVT-07: усечение текста на едином капе — кадровый сигнал, одна запись
	 * на кадр (streak-шторм не нужен: счётчик уже агрегированный). */
	if (window->text_truncated_bytes) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_CAT_EVENT,
			FORMA_DIAG_REASON_EVENT_TEXT_TRUNCATED, 0, window->text_truncated_bytes);
		window->text_truncated_bytes = 0;
	}

	nk_input_end(window->nk);
	nk_sdl3_handle_grab(window->nksdl);
	return window->nk;
}

struct nk_context *forma_platform_nuklear(FormaPlatformWindow *window) {
	return window ? window->nk : NULL;
}

/* P12/E1: дежурное ожидание. Блокирующий SDL_WaitEvent(Timeout) вместо
 * опроса SDL_Delay(2): CPU простаивающего окна падает до нуля. Потреблённое
 * событие сохраняется в pending-слот и обрабатывается frame_begin первым —
 * порядок очереди сохраняется без пере-постановки (старое ограничение
 * WaitEventTimeout снято). Этап 1 (S7): в multi-window runtime чужие
 * windowID маршрутизируются в очереди владельцев, глобальные — всем окнам;
 * pending-слот занимает только событие этого окна. */
/* WIN-10 тестовые швы (production NULL): dead-hook имитирует «зарегистрирован,
 * но канал мёртв» (SDL_RegisterEvents успешен, доставка не приходит) —
 * кламп polling-интервала для WAIT_FOREVER должен сработать и там;
 * push-fail hook имитирует отказ SDL_PushEvent в forma_platform_wakeup. */
bool (*forma_platform_wakeup_dead_hook)(FormaPlatformWindow *window) = NULL;
bool (*forma_platform_wakeup_push_fail_hook)(void) = NULL;

bool forma_platform_wait_event(FormaPlatformWindow *window, uint32_t timeout_ms) {
	if (!window || !window->handle) return false;
	if (window->pending_valid) return true;
	/* WIN-10: канал wakeup недоступен (отказ SDL_RegisterEvents - тип 0;
	 * отказ push журналируется в forma_platform_wakeup). Блокирующий
	 * WAIT_FOREVER нечем будить из post_task: для такого окна сон
	 * ограничивается polling-интервалом - вечный hang превращается в
	 * задержку не больше этого капа (core-рескан после таймаута забирает
	 * поставленную задачу). */
	if ((!window->wakeup_event_type || (forma_platform_wakeup_dead_hook && forma_platform_wakeup_dead_hook(window)))
		&& timeout_ms == UINT32_MAX) timeout_ms = 250;
	Uint64 deadline = timeout_ms == UINT32_MAX ? UINT64_MAX : (Uint64)SDL_GetTicks() + timeout_ms;
	for (;;) {
		SDL_PumpEvents();
		if (SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST)) return true;
		Uint64 now = SDL_GetTicks();
		if (now >= deadline) return false;
		SDL_Event event;
		bool got;
		if (timeout_ms == UINT32_MAX) {
			got = SDL_WaitEvent(&event) != 0;
		} else {
			/* PLAT-06: дедлайн - Uint64; remaining сужается к int только с
			 * капом (SDL_WaitEventTimeout принимает int мс). Без капа остаток
			 * > INT_MAX превращался в отрицательный и ожидание не
			 * таймаутилось корректно. */
			Uint64 rem64 = deadline - now;
			int remaining = rem64 > (Uint64)INT_MAX ? INT_MAX : (int)rem64;
			got = remaining > 0 && SDL_WaitEventTimeout(&event, remaining) != 0;
		}
		if (got) {
			/* Этап 1 (S7): дежурство одного окна в multi-window runtime.
			 * Без-оконные глобальные (QUIT, display) диспетчируются всем
			 * очередям — иначе потребление wait'ом одного окна скрывает
			 * событие от остальных; wakeup-события dispatch пропускает.
			 * Чужое windowID уходит в очередь владельца и не занимает
			 * pending-слот этого окна. Только своё событие ждёт обработки
			 * первым в frame_begin. */
			SDL_WindowID id = forma_platform_event_window_id(&event);
			if (id == 0) {
				forma_platform_dispatch_event(&event);
				return true;
			}
			FormaPlatformWindow *owner = forma_platform_registry_find(id);
			if (owner != window) {
				if (owner && !forma_platform_sdl_queue_push(owner, &event))
					owner->sdl_queue_oom = true;
				/* Этап 3 (FloatWin): чужая активность будит дежурное окно
				 * немедленно - дежурный root обязан открыть цикл рендера,
				 * чтобы каскад дёрнул обработку очереди владельца; ожидание
				 * deadline подвесило бы спутник до таймаута. */
				return true;
			}
			window->pending_event = event;
			forma_platform_sdl_event_own_strings(&window->pending_event);
			window->pending_valid = true;
			return true;
		}
		/* WaitEvent вернулся без события (прерывание/ошибка): короткая
		 * пауза против спин-цикла и повтор до дедлайна. */
		SDL_Delay(1);
		if (SDL_GetTicks() >= deadline) return false;
	}
}

/* E1/T1: пробуждение блокирующего wait_event из любого потока. WIN-10:
 * молчаливая потеря wakeup = вешает event-driven приложение до deadline,
 * поэтому неудача поста journals-ся (канал недоступен: нет регистра или
 * отказ SDL_PushEvent). Retry-политика — на вызывающей стороне (core
 * пере-пробует перед сном и деградирует до poll-режима). */
void forma_platform_wakeup(FormaPlatformWindow *window) {
	if (!window) return;
	if (!window->wakeup_event_type) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_EVENT,
			FORMA_DIAG_REASON_WINDOW_WAKEUP_UNAVAILABLE, 0, FORMA_DIAG_CAUSE_LIFECYCLE);
		return;
	}
	SDL_Event event;
	SDL_zero(event);
	event.type = window->wakeup_event_type;
	if (!SDL_PushEvent(&event) || (forma_platform_wakeup_push_fail_hook && forma_platform_wakeup_push_fail_hook())) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_EVENT,
			FORMA_DIAG_REASON_WINDOW_WAKEUP_UNAVAILABLE, 0, FORMA_DIAG_CAUSE_OOM);
	}
}

void forma_platform_set_capture_query(
	FormaPlatformWindow *window,
	FormaPlatformCaptureQueryFn query,
	void *userdata
) {
	if (!window) return;
	window->capture_query = query;
	window->capture_query_userdata = userdata;
}

FormaPlatformLock *forma_platform_lock_create(void) {
	SDL_Mutex *mutex = SDL_CreateMutex();
	if (!mutex) return NULL;
	FormaPlatformLock *lock = malloc(sizeof(*lock));
	if (!lock) {
		SDL_DestroyMutex(mutex);
		return NULL;
	}
	lock->mutex = mutex;
	return lock;
}

void forma_platform_lock_destroy(FormaPlatformLock *lock) {
	if (!lock) return;
	SDL_DestroyMutex(lock->mutex);
	free(lock);
}

void forma_platform_lock_acquire(FormaPlatformLock *lock) {
	if (lock) SDL_LockMutex(lock->mutex);
}

void forma_platform_lock_release(FormaPlatformLock *lock) {
	if (lock) SDL_UnlockMutex(lock->mutex);
}

/* Тестовый шов GFX-04: вызывается в frame_end после всех пассов, но до
 * SDL_GL_SwapWindow (контекст активен) - позволяет читать содержимое
 * представленного кадра детерминированно. NULL - вызова нет. */
void (*forma_platform_test_pre_swap_hook)(FormaPlatformWindow *window) = NULL;

void forma_platform_frame_end(FormaPlatformWindow *window) {
	if (!window || !window->nk) return;
	/* GFX-21: минимальный контракт потери контекста — кадр не рисуется и не
	 * представляется, но отказ не должен быть невидимым: одна ERROR-запись
	 * на streak до первого успешного make-current (rebuild пути — зона
	 * вендоренного SDL, формат-ретрай в этом проходе не вводится). */
	if (!forma_platform_make_context_current(window)) {
		if (!window->context_lost_reported) {
			window->context_lost_reported = true;
			forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_RENDER,
				FORMA_DIAG_REASON_GL_CONTEXT_LOST, 0, 0);
		}
		return;
	}
	window->context_lost_reported = false;

	/* RD-08 (§5.2 п.1 + §5.6): целевой кадровый буфер. Основной путь
	 * (sRGB backbuffer) — no-op; фоллбек — ленивое создание линейного
	 * RGBA16F FBO и бинд: весь кадр (UI, blur, shape) живёт в линейном
	 * premul-домене, encode — на frame_target_end. Отказ ёмкости — кадр
	 * пропускается (транзитный OOM — следующим успешным кадром).
	 * Q1: прозрачное окно всегда идёт через линейный FBO; представление —
	 * sRGB-доменный premul на финальном blit. */
	nk_sdl3_device_set_transparent_present(window->nksdl, window->transparent_active);
	if (!nk_sdl3_device_frame_target_begin(window->nksdl)) return;
	if (!nk_sdl3_device_srgb_pipeline(window->nksdl) && !window->pipeline_fallback_reported) {
		window->pipeline_fallback_reported = true;
		forma_diag_record(0, 0, FORMA_DIAG_KIND_INFO, FORMA_DIAG_CAT_RENDER,
			FORMA_DIAG_REASON_PIPELINE_LINEAR_FALLBACK, 0, 0);
	}

	/* GFX-04: кадр стартует с определённой базы. Без glClear незакрытая
	 * геометрия пиксели сохраняет из прошлых кадров: прозрачные окна
	 * конвергируют alpha к 1 (blending копит остаток), первое содержимое
	 * после resize не определено, отказ convert показывает прошлый буфер
	 * без сигнала. База: прозрачные поверхности - полный transparent,
	 * непрозрачные - black alpha=1 (тот же цвет, что даёт пустой
	 * свежесозданный swapchain, - визуально стабильно на первом кадре).
	 * Scissor на входе неизвестен (state-chain между пассами) - глушится
	 * явно, nk_sdl3_render и shape-пасс ставят свои состояния сами.
	 * encode(0)=0, поэтому clear-цвет одинаков в обоих доменах. */
	glDisable(GL_SCISSOR_TEST);
	if (window->transparent_active)
		glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
	else
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);

	/* GFX-13: отказ nk_convert — кадр эмитирован не целиком, представление
	 * пропускается (на экране остаётся предыдущий полный кадр), отказ —
	 * одна ERROR-запись на streak (значения: биты nk_convert_result).
	 * Init-time OOM буферов восстанавливается ленивым перевыделением в
	 * бэкенде; транзитный OOM — следующим успешным кадром. */
	if (!nk_sdl3_render(window->nksdl, NK_ANTI_ALIASING_ON)) {
		unsigned res = 0;
		int cause = 0;
		nk_sdl3_render_fail_info(window->nksdl, &res, &cause);
		if (window->render_fail_streak == 0) {
			FormaDiagReason reason = cause == 2
				? FORMA_DIAG_REASON_RENDER_BUFFER_OOM
				: (res == 1u ? FORMA_DIAG_REASON_RENDER_CONVERT_PARAM
				             : FORMA_DIAG_REASON_RENDER_BUFFER_LIMIT);
			forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_RENDER,
				reason, 0, res);
		}
		window->render_fail_streak++;
		return;
	}
	window->render_fail_streak = 0;
	/* Этап 5: erase-пасс визуального скругления поверх готового кадра, до
	 * представления. Гейт: прозрачность + rounding > 0 + применимость
	 * (безрамочное окно: спутник либо активный кастомный титлбар). Регион
	 * shape при изменившемся пиксельном размере пере-применяется с точным
	 * радиусом до пасса: SDL между кадрами растягивает сохранённую маску. */
	if (window->transparent_active && window->rounding > 0.0f &&
		forma_platform_rounding_applicable(window)) {
		int px_w = 0, px_h = 0;
		if (SDL_GetWindowSizeInPixels(window->handle, &px_w, &px_h) && px_w > 0 && px_h > 0) {
			if (window->shaped && (px_w != window->shape_px_w || px_h != window->shape_px_h))
				forma_platform_window_apply_shape(window);
			forma_window_shape_gl_render(&window->shape_gl, px_w, px_h,
				forma_platform_shape_radius_px(window, px_w, px_h));
		}
	}
	/* RD-08 (§5.6): фоллбек — encode-blit 16F → backbuffer (после shape-
	 * пасса, до pre_swap hook); основной путь — no-op. */
	nk_sdl3_device_frame_target_end(window->nksdl);
	if (forma_platform_test_pre_swap_hook)
		forma_platform_test_pre_swap_hook(window);
	SDL_GL_SwapWindow(window->handle);
}

FormaRawEventBatch forma_platform_raw_events(const FormaPlatformWindow *window) {
	FormaRawEventBatch batch = {window ? window->raw_events : NULL, 0, true, 1.0f};
	if (!window) return batch;
	batch.count = window->raw_event_count;
	batch.complete = !window->raw_event_oom;
	batch.ui_scale = window->ui_scale;
	return batch;
}

FormaKeyClass forma_platform_key_class(uint32_t keycode) {
	switch (keycode) {
		case SDLK_TAB: return FORMA_KEY_CLASS_TAB;
		case SDLK_RETURN:
		case SDLK_KP_ENTER: return FORMA_KEY_CLASS_ENTER;
		case SDLK_SPACE: return FORMA_KEY_CLASS_SPACE;
		case SDLK_HOME: return FORMA_KEY_CLASS_SCROLL_START;
		case SDLK_END: return FORMA_KEY_CLASS_SCROLL_END;
		case SDLK_PAGEUP: return FORMA_KEY_CLASS_SCROLL_UP;
		case SDLK_PAGEDOWN: return FORMA_KEY_CLASS_SCROLL_DOWN;
		case SDLK_LEFT: return FORMA_KEY_CLASS_NAV_LEFT;
		case SDLK_RIGHT: return FORMA_KEY_CLASS_NAV_RIGHT;
		case SDLK_UP: return FORMA_KEY_CLASS_NAV_UP;
		case SDLK_DOWN: return FORMA_KEY_CLASS_NAV_DOWN;
		default: return FORMA_KEY_CLASS_OTHER;
	}
}

bool forma_platform_key_mod_shift(uint32_t mods) {
	return (mods & SDL_KMOD_SHIFT) != 0;
}

/* K6: чтение состояния ввода (FormaPlatformInput) - см. контракт в platform.h. */
static const FormaInputButtonState *forma_platform_input_button_slot(const FormaPlatformWindow *window, int button) {
	if (!window) return NULL;
	int slot = button - FORMA_PLATFORM_INPUT_BUTTON_FIRST;
	if (slot < 0 || slot >= FORMA_PLATFORM_INPUT_BUTTON_COUNT) return NULL;
	return &window->input.button[slot];
}

bool forma_platform_input_button_down(const FormaPlatformWindow *window, int button) {
	const FormaInputButtonState *btn = forma_platform_input_button_slot(window, button);
	return btn && btn->down;
}

bool forma_platform_input_button_pressed(const FormaPlatformWindow *window, int button) {
	const FormaInputButtonState *btn = forma_platform_input_button_slot(window, button);
	return btn && btn->press_edge;
}

bool forma_platform_input_button_released(const FormaPlatformWindow *window, int button) {
	const FormaInputButtonState *btn = forma_platform_input_button_slot(window, button);
	return btn && btn->release_edge;
}

bool forma_platform_input_button_clicked(const FormaPlatformWindow *window, int button) {
	const FormaInputButtonState *btn = forma_platform_input_button_slot(window, button);
	return btn && (btn->press_edge || btn->release_edge);
}

void forma_platform_input_button_edge_point(const FormaPlatformWindow *window, int button, float *x, float *y) {
	const FormaInputButtonState *btn = forma_platform_input_button_slot(window, button);
	if (x) *x = btn ? btn->edge_x : 0.0f;
	if (y) *y = btn ? btn->edge_y : 0.0f;
}

bool forma_platform_input_scroll_key_pressed(const FormaPlatformWindow *window, FormaKeyClass key) {
	if (!window) return false;
	if (key < FORMA_KEY_CLASS_SCROLL_START || key > FORMA_KEY_CLASS_SCROLL_START + FORMA_PLATFORM_INPUT_SCROLL_KEY_COUNT - 1)
		return false;
	return (window->input.scroll_key_pressed & (unsigned char)(1u << (key - FORMA_KEY_CLASS_SCROLL_START))) != 0;
}

bool forma_platform_window_should_close(const FormaPlatformWindow *window) { return window && window->close_requested; }

void forma_platform_window_cancel_close(FormaPlatformWindow *window) {
	if (window) window->close_requested = false;
}

size_t forma_platform_input_text_stage_count(FormaPlatformWindow *window) {
	return window ? window->staged_text_count : 0;
}

/*
 * R04: число записей кадра, не поместившихся в staging целиком - вытеснен-
 * ные сверх FORMA_TEXT_STAGE_MAX и усечённые по границе буфера. Счётчик
 * кадра; 0 в установившемся кадре означает, что staged-текст полон.
 */
unsigned forma_platform_input_text_overflow(const FormaPlatformWindow *window) {
	return window ? window->staged_text_overflow : 0;
}

/*
 * Пересобирает очередь текста Nuklear кадра (0.9.1 §1): prevented captured-
 * записи пропускаются, остальные вставляются в исходном порядке; кап
 * NK_INPUT_MAX применяет nk_input_glyph. Записи вне raw-снапшота вставляются
 * всегда - prevent на них не распространяется. captured_allowed индексирует
 * captured-записи в их порядке; NULL - все разрешены.
 */
void forma_platform_input_text_apply(FormaPlatformWindow *window,
	const unsigned char *captured_allowed) {
	if (!window || !window->nk || !window->staged_text_count) return;
	struct nk_context *nk = window->nk;

	nk->input.keyboard.text_len = 0;
	size_t captured_seen = 0;
	for (size_t i = 0; i < window->staged_text_count; i++) {
		const FormaStagedText *staged = &window->staged_texts[i];
		if (staged->captured) {
			if (captured_seen >= FORMA_TEXT_STAGE_MAX) break; /* расхождение: safety backstop */
			bool allowed = !captured_allowed || captured_allowed[captured_seen] != 0;
			captured_seen++;
			if (!allowed) continue;
		}

		int offset = 0;
		while (offset < (int)staged->length) {
			nk_rune rune;
			int consumed = nk_utf_decode(staged->text + offset, &rune, (int)staged->length - offset);
			if (consumed <= 0) break;
			nk_input_unicode(nk, rune);
			offset += consumed;
		}
	}
}

/*
 * Карта SDL-клавиши в ключи Nuklear для маскирования предотвращённого
 * KEY_DOWN (0.9.1 §1): та же таблица, что кормит бэкенд (nk_sdl3_key_map),
 * поэтому расхождение невозможно. Исключения политики: Tab (фокус-семантика,
 * 0.9.1 §2), Enter (commit-семантика Input), Shift (модификатор состояния
 * Nuklear - маскирование ломало бы последующие комбинации). Ctrl собственного
 * ключа Nuklear не имеет - таблица вернёт 0 сама.
 */
size_t forma_platform_key_nk_mask(uint32_t keycode, uint32_t mods, int *out_keys) {
	switch ((SDL_Keycode)keycode) {
		case SDLK_TAB:
		case SDLK_RETURN:
		case SDLK_KP_ENTER:
		case SDLK_LSHIFT:
		case SDLK_RSHIFT:
			return 0;
	}
	int downs[2];
	int count = nk_sdl3_key_map((int)keycode, (unsigned)mods, 1, out_keys, downs);
	return (size_t)count;
}

/* Clipboard: passthrough SDL3. Владение возвращённых буферов - контракт
 * forma_clipboard.h; forma_free - SDL_free, поэтому SDL-аллокации и
 * forma_free() совместимы. */
bool forma_platform_clipboard_set_text(const char *text) { return text && SDL_SetClipboardText(text); }

char *forma_platform_clipboard_get_text(void) { return SDL_GetClipboardText(); }

bool forma_platform_clipboard_has_text(void) { return SDL_HasClipboardText(); }

bool forma_platform_clipboard_set_data(FormaClipboardDataFn callback,
	FormaClipboardCleanupFn cleanup, void *userdata,
	const char *const *mime_types, size_t mime_type_count) {
	if (!callback || !mime_types || !mime_type_count) return false;
	return SDL_SetClipboardData(callback, cleanup, userdata, mime_types, mime_type_count);
}

bool forma_platform_clipboard_clear_data(void) { return SDL_ClearClipboardData(); }

void *forma_platform_clipboard_get_data(const char *mime_type, size_t *size) {
	return mime_type && mime_type[0] ? SDL_GetClipboardData(mime_type, size) : NULL;
}

bool forma_platform_clipboard_has_data(const char *mime_type) {
	return mime_type && mime_type[0] && SDL_HasClipboardData(mime_type);
}

char **forma_platform_clipboard_get_mime_types(size_t *count) {
	return SDL_GetClipboardMimeTypes(count);
}

void forma_platform_free(void *memory) { SDL_free(memory); }

/* File dialog: bridge освобождается в SDL callback (вызывается ровно один
 * раз, включая синхронные отказы валидации - src/dialog/SDL_dialog.c). */
typedef struct FormaPlatformDialogBridge {
	FormaPlatformDialogCallbackFn callback;
	void *userdata;
	SDL_DialogFileFilter *filters;
} FormaPlatformDialogBridge;

static void SDLCALL forma_platform_dialog_bridge_callback(void *userdata, const char *const *filelist, int filter) {
	FormaPlatformDialogBridge *bridge = userdata;
	if (!bridge) return;
	(void)filter;
	bridge->callback(bridge->userdata, filelist);
	free(bridge->filters);
	free(bridge);
}

bool forma_platform_show_file_dialog(FormaFileDialogKind kind, FormaPlatformWindow *window,
	const char *title, const char *accept, const char *cancel, const char *location,
	const FormaFileDialogFilter *filters, size_t filter_count, bool many,
	FormaPlatformDialogCallbackFn callback, void *userdata) {
	if (!window || !window->handle || !callback) return false;

	SDL_FileDialogType sdl_kind;
	switch (kind) {
		case FORMA_FILE_DIALOG_OPEN: sdl_kind = SDL_FILEDIALOG_OPENFILE; break;
		case FORMA_FILE_DIALOG_SAVE: sdl_kind = SDL_FILEDIALOG_SAVEFILE; break;
		case FORMA_FILE_DIALOG_OPEN_FOLDER: sdl_kind = SDL_FILEDIALOG_OPENFOLDER; break;
		default: return false;
	}

	SDL_PropertiesID props = SDL_CreateProperties();
	if (!props) return false;

	SDL_DialogFileFilter *sdl_filters = NULL;
	FormaPlatformDialogBridge *bridge = calloc(1, sizeof(*bridge));
	if (!bridge) { SDL_DestroyProperties(props); return false; }

	if (filter_count) {
		/* Копия массива принадлежит bridge и живёт до callback; строки - в
		 * core-контексте (dialog-ref). Форма-фильтр копируется по полям:
		 * чтение через SDL_DialogFileFilter* нарушило бы strict-aliasing. */
		sdl_filters = malloc(filter_count * sizeof(*sdl_filters));
		if (!sdl_filters) { free(bridge); SDL_DestroyProperties(props); return false; }
		for (size_t i = 0; i < filter_count; i++) {
			sdl_filters[i].name = filters[i].name;
			sdl_filters[i].pattern = filters[i].pattern;
		}
	}

	bridge->callback = callback;
	bridge->userdata = userdata;
	bridge->filters = sdl_filters;

	SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, title);
	SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_ACCEPT_STRING, accept);
	SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_CANCEL_STRING, cancel);
	SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, location);
	SDL_SetBooleanProperty(props, SDL_PROP_FILE_DIALOG_MANY_BOOLEAN, many);
	if (sdl_filters) {
		SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, sdl_filters);
		SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, (Sint64)filter_count);
	}
	SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, window->handle);

	SDL_ShowFileDialogWithProperties(sdl_kind, forma_platform_dialog_bridge_callback, bridge, props);
	SDL_DestroyProperties(props);
	return true;
}

/* System Tray: SDL копирует строковые данные и surface при create (windows:
 * label_cache + escaped wide string, icon -> HICON, tooltip -> szTip;
 * gtk: *_new_with_label), конфигурацию можно освободить сразу после возврата.
 * Platform владеет SDL_Tray и картой entry_id -> SDL_TrayEntry до destroy;
 * callback SDL срабатывает в pump потоке create. */
typedef struct FormaPlatformTray {
	SDL_Tray *tray;
	SDL_TrayEntry **entries;
	FormaTrayEntryType *types;
	size_t entry_count;
	FormaPlatformTrayCallbackFn callback;
	void *userdata;
} FormaPlatformTray;

static void SDLCALL forma_platform_tray_sdl_callback(void *userdata, SDL_TrayEntry *entry) {
	FormaPlatformTray *tray = userdata;
	for (size_t i = 0; i < tray->entry_count; i++) {
		if (tray->entries[i] == entry) {
			bool checked = tray->types[i] == FORMA_TRAY_CHECKBOX && SDL_GetTrayEntryChecked(entry);
			tray->callback(tray->userdata, (uint32_t)i, checked);
			return;
		}
	}
}

static SDL_Surface *forma_platform_tray_load_icon(const char *path) {
	if (!path || !path[0]) return NULL;
	int width, height;
	stbi_uc *pixels = stbi_load(path, &width, &height, NULL, STBI_rgb_alpha);
	if (!pixels || width <= 0 || height <= 0) {
		stbi_image_free(pixels);
		return NULL;
	}
	/* Поверхность обязана владеть пикселями: SDL_CreateSurfaceFrom не
	 * копирует буфер, а SDL_CreateTray читает surface после возврата
	 * (windows backend строит HICON из pixels). */
	SDL_Surface *surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
	if (!surface) {
		stbi_image_free(pixels);
		return NULL;
	}
	memcpy(surface->pixels, pixels, (size_t)surface->pitch * (size_t)height);
	stbi_image_free(pixels);
	return surface;
}

FormaPlatformTray *forma_platform_tray_create(FormaPlatformWindow *window,
	const char *icon_path, const char *tooltip,
	const FormaTrayEntryConfig *entries, size_t entry_count,
	FormaPlatformTrayCallbackFn callback, void *userdata) {
	(void)window;
	if (!callback) return NULL;

	SDL_Surface *icon = forma_platform_tray_load_icon(icon_path);
	/* SDL header разрешает NULL tooltip, но windows backend делает
	 * SDL_strlen(tooltip) без проверки (src/tray/windows/SDL_tray.c) -
	 * нормализуем NULL в пустую строку. */
	SDL_Tray *sdl_tray = SDL_CreateTray(icon, tooltip ? tooltip : "");
	SDL_DestroySurface(icon);
	if (!sdl_tray) return NULL;

	SDL_TrayMenu *menu = SDL_CreateTrayMenu(sdl_tray);
	if (!menu) {
		SDL_DestroyTray(sdl_tray);
		return NULL;
	}

	FormaPlatformTray *tray = calloc(1, sizeof(*tray));
	if (!tray) {
		SDL_DestroyTray(sdl_tray);
		return NULL;
	}
	if (entry_count) {
		tray->entries = calloc(entry_count, sizeof(*tray->entries));
		tray->types = calloc(entry_count, sizeof(*tray->types));
	}
	tray->tray = sdl_tray;
	tray->entry_count = entry_count;
	tray->callback = callback;
	tray->userdata = userdata;

	for (size_t i = 0; i < entry_count; i++) {
		const FormaTrayEntryConfig *entry = &entries[i];
		SDL_TrayEntryFlags flags;
		const char *label = entry->label.value;
		bool disabled = forma_bool_is_set(entry->disabled) && entry->disabled.value;
		bool checked = forma_bool_is_set(entry->checked) && entry->checked.value;
		switch (entry->type) {
			case FORMA_TRAY_BUTTON: flags = SDL_TRAYENTRY_BUTTON; break;
			case FORMA_TRAY_CHECKBOX: flags = SDL_TRAYENTRY_CHECKBOX; break;
			case FORMA_TRAY_SEPARATOR: flags = SDL_TRAYENTRY_BUTTON; label = NULL; break;
			default:
				forma_platform_tray_destroy(tray);
				return NULL;
		}
		if (label && disabled) flags |= SDL_TRAYENTRY_DISABLED;
		if (entry->type == FORMA_TRAY_CHECKBOX && checked) flags |= SDL_TRAYENTRY_CHECKED;

		SDL_TrayEntry *sdl_entry = SDL_InsertTrayEntryAt(menu, -1, label, flags);
		if (!sdl_entry) {
			forma_platform_tray_destroy(tray);
			return NULL;
		}
		tray->entries[i] = sdl_entry;
		tray->types[i] = entry->type;
		if (entry->type != FORMA_TRAY_SEPARATOR)
			SDL_SetTrayEntryCallback(sdl_entry, forma_platform_tray_sdl_callback, tray);
	}
	return tray;
}

void forma_platform_tray_destroy(FormaPlatformTray *tray) {
	if (!tray) return;
	SDL_DestroyTray(tray->tray);
	free(tray->entries);
	free(tray->types);
	free(tray);
}

bool forma_platform_tray_entry_set_checked(FormaPlatformTray *tray, uint32_t entry_id, bool checked) {
	if (!tray || entry_id >= tray->entry_count || tray->types[entry_id] != FORMA_TRAY_CHECKBOX) return false;
	SDL_SetTrayEntryChecked(tray->entries[entry_id], checked);
	return true;
}

bool forma_platform_tray_entry_set_enabled(FormaPlatformTray *tray, uint32_t entry_id, bool enabled) {
	if (!tray || entry_id >= tray->entry_count || tray->types[entry_id] == FORMA_TRAY_SEPARATOR) return false;
	SDL_SetTrayEntryEnabled(tray->entries[entry_id], enabled);
	return true;
}