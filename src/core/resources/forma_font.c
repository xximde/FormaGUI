#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma_font.h>
#include <forma/forma_window.h>

#include "core/resources/forma_font_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

#include "core/forma_internal.h"

/* Верхняя граница Unicode (кодовые точки за ней не существуют). */
#define FORMA_FONT_UNICODE_MAX 0x10FFFFu
/* Минимальный first span: 0 завершает nk-список пар, 0x01-0x1F — control. */
#define FORMA_FONT_SPAN_MIN 0x20u

static bool forma_font_span_valid(uint32_t first, uint32_t last) {
	return first >= FORMA_FONT_SPAN_MIN && first <= last && last <= FORMA_FONT_UNICODE_MAX;
}

static char *forma_font_copy_path(const char *path) {
	if (!path || !path[0]) return NULL;
	size_t length = strlen(path);
	if (length == SIZE_MAX) return NULL;
	char *copy = malloc(length + 1);
	if (!copy) return NULL;
	memcpy(copy, path, length + 1);
	return copy;
}

static FormaFontRangeSpan *forma_font_spans_dup(const FormaFontRangeSpan *spans, size_t count) {
	if (!spans || !count) return NULL;
	FormaFontRangeSpan *copy = malloc(count * sizeof(*copy));
	if (!copy) return NULL;
	memcpy(copy, spans, count * sizeof(*copy));
	return copy;
}

static bool forma_font_spans_equal(const FormaFontRangeSpan *a, size_t a_count, const FormaFontRangeSpan *b, size_t b_count) {
	if (a_count != b_count) return false;
	if (!a_count) return a == b;
	return a && b && memcmp(a, b, a_count * sizeof(*a)) == 0;
}

static int forma_font_span_compare(const void *lhs, const void *rhs) {
	uint32_t l = ((const FormaFontRangeSpan *)lhs)->first;
	uint32_t r = ((const FormaFontRangeSpan *)rhs)->first;
	return l < r ? -1 : l > r ? 1 : 0;
}

/*
 * Валидирует span'ы, сортирует по first и объединяет перекрывающиеся либо
 * соприкасающиеся (last + 1 == next.first) — bake одинаковый, число глифов
 * и их индексация в nk_font_find_glyph консистентны переданному списку.
 * Возвращает owned-массив или NULL при невалидном вводе/отказе выделения.
 */
static FormaFontRangeSpan *forma_font_spans_normalize(const FormaFontRangeSpan *spans, size_t count, size_t *out_count) {
	if (!out_count) return NULL;
	*out_count = 0;
	if (!spans || !count) return NULL;
	if (count > SIZE_MAX / sizeof(FormaFontRangeSpan)) return NULL;
	FormaFontRangeSpan *sorted = malloc(count * sizeof(*sorted));
	if (!sorted) return NULL;
	memcpy(sorted, spans, count * sizeof(*sorted));
	for (size_t i = 0; i < count; i++) {
		if (!forma_font_span_valid(sorted[i].first, sorted[i].last)) {
			free(sorted);
			return NULL;
		}
	}
	qsort(sorted, count, sizeof(*sorted), forma_font_span_compare);
	size_t merged = 0;
	for (size_t i = 1; i < count; i++) {
		if (sorted[i].first <= sorted[merged].last + 1u) {
			if (sorted[i].last > sorted[merged].last) sorted[merged].last = sorted[i].last;
			continue;
		}
		sorted[++merged] = sorted[i];
	}
	*out_count = merged + 1;
	return sorted;
}

/* Битовая маска всех предустановленных диапазонов. */
#define FORMA_FONT_RANGE_ALL_MASK \
	(FORMA_FONT_RANGE_LATIN | FORMA_FONT_RANGE_LATIN_EXTENDED | FORMA_FONT_RANGE_GREEK | \
	 FORMA_FONT_RANGE_CYRILLIC | FORMA_FONT_RANGE_HEBREW | FORMA_FONT_RANGE_ARABIC | \
	 FORMA_FONT_RANGE_PUNCTUATION | FORMA_FONT_RANGE_SYMBOLS | FORMA_FONT_RANGE_CJK | \
	 FORMA_FONT_RANGE_CYRILLIC_EXTENDED | FORMA_FONT_RANGE_ICONS)

/* Пресеты диапазонов — источник истины для FormaFontGlyphs и масок. */
static const FormaFontRangeSpan forma_font_preset_latin[] = {{0x20u, 0xFFu}};
static const FormaFontRangeSpan forma_font_preset_latin_extended[] = {{0x100u, 0x24Fu}, {0x1E00u, 0x1EFFu}};
static const FormaFontRangeSpan forma_font_preset_greek[] = {{0x370u, 0x3FFu}, {0x1F00u, 0x1FFFu}};
static const FormaFontRangeSpan forma_font_preset_cyrillic[] = {{0x400u, 0x52Fu}};
static const FormaFontRangeSpan forma_font_preset_cyrillic_extended[] = {{0x2DE0u, 0x2DFFu}, {0xA640u, 0xA69Fu}};
static const FormaFontRangeSpan forma_font_preset_hebrew[] = {{0x590u, 0x5FFu}};
static const FormaFontRangeSpan forma_font_preset_arabic[] = {{0x600u, 0x6FFu}, {0x750u, 0x77Fu}};
static const FormaFontRangeSpan forma_font_preset_punctuation[] = {{0x2000u, 0x206Fu}};
static const FormaFontRangeSpan forma_font_preset_symbols[] = {
	{0x20A0u, 0x20CFu}, {0x2100u, 0x214Fu}, {0x2190u, 0x21FFu},
	{0x2200u, 0x22FFu}, {0x25A0u, 0x25FFu}, {0x2600u, 0x26FFu}
};
static const FormaFontRangeSpan forma_font_preset_cjk[] = {
	{0x3000u, 0x303Fu}, {0x3040u, 0x312Fu}, {0x3130u, 0x318Fu}, {0x31F0u, 0x31FFu},
	{0x3400u, 0x4DBFu}, {0x4E00u, 0x9FFFu}, {0xAC00u, 0xD7AFu}, {0xF900u, 0xFAFFu},
	{0xFF00u, 0xFFEFu}
};
static const FormaFontRangeSpan forma_font_preset_icons[] = {
	{0xE5FAu, 0xE6B7u}, {0xE700u, 0xE8EFu}, {0xEA60u, 0xEC1Eu}, {0xED00u, 0xF2FFu},
	{0xF300u, 0xF381u}, {0xF400u, 0xF533u}, {0xF0001u, 0xF1AF0u}
};

typedef struct {
	FormaFontRange bit;
	const FormaFontRangeSpan *spans;
	size_t count;
} FormaFontPreset;

static const FormaFontPreset forma_font_presets[] = {
	{FORMA_FONT_RANGE_LATIN, forma_font_preset_latin, sizeof(forma_font_preset_latin) / sizeof(forma_font_preset_latin[0])},
	{FORMA_FONT_RANGE_LATIN_EXTENDED, forma_font_preset_latin_extended, sizeof(forma_font_preset_latin_extended) / sizeof(forma_font_preset_latin_extended[0])},
	{FORMA_FONT_RANGE_GREEK, forma_font_preset_greek, sizeof(forma_font_preset_greek) / sizeof(forma_font_preset_greek[0])},
	{FORMA_FONT_RANGE_CYRILLIC, forma_font_preset_cyrillic, sizeof(forma_font_preset_cyrillic) / sizeof(forma_font_preset_cyrillic[0])},
	{FORMA_FONT_RANGE_HEBREW, forma_font_preset_hebrew, sizeof(forma_font_preset_hebrew) / sizeof(forma_font_preset_hebrew[0])},
	{FORMA_FONT_RANGE_ARABIC, forma_font_preset_arabic, sizeof(forma_font_preset_arabic) / sizeof(forma_font_preset_arabic[0])},
	{FORMA_FONT_RANGE_PUNCTUATION, forma_font_preset_punctuation, sizeof(forma_font_preset_punctuation) / sizeof(forma_font_preset_punctuation[0])},
	{FORMA_FONT_RANGE_SYMBOLS, forma_font_preset_symbols, sizeof(forma_font_preset_symbols) / sizeof(forma_font_preset_symbols[0])},
	{FORMA_FONT_RANGE_CJK, forma_font_preset_cjk, sizeof(forma_font_preset_cjk) / sizeof(forma_font_preset_cjk[0])},
	{FORMA_FONT_RANGE_CYRILLIC_EXTENDED, forma_font_preset_cyrillic_extended, sizeof(forma_font_preset_cyrillic_extended) / sizeof(forma_font_preset_cyrillic_extended[0])},
	{FORMA_FONT_RANGE_ICONS, forma_font_preset_icons, sizeof(forma_font_preset_icons) / sizeof(forma_font_preset_icons[0])}
};

/*
 * Раскрывает маску в объединение span'ов выбранных пресетов. Пересечения
 * между пресетами объединяются — маска описывает покрытие, а не список
 * запекаемых отрезков.
 */
static FormaFontRangeSpan *forma_font_spans_from_mask(unsigned ranges, size_t *out_count) {
	if (!out_count) return NULL;
	*out_count = 0;
	if (!ranges) return NULL;
	if (ranges & ~(unsigned)FORMA_FONT_RANGE_ALL_MASK) return NULL;
	size_t total = 0;
	for (size_t i = 0; i < sizeof(forma_font_presets) / sizeof(forma_font_presets[0]); i++) {
		if (!(ranges & (unsigned)forma_font_presets[i].bit)) continue;
		if (total > SIZE_MAX - forma_font_presets[i].count) return NULL;
		total += forma_font_presets[i].count;
	}
	if (!total) return NULL;
	FormaFontRangeSpan *all = malloc(total * sizeof(*all));
	if (!all) return NULL;
	size_t used = 0;
	for (size_t i = 0; i < sizeof(forma_font_presets) / sizeof(forma_font_presets[0]); i++) {
		if (!(ranges & (unsigned)forma_font_presets[i].bit)) continue;
		memcpy(all + used, forma_font_presets[i].spans, forma_font_presets[i].count * sizeof(*all));
		used += forma_font_presets[i].count;
	}
	FormaFontRangeSpan *merged = forma_font_spans_normalize(all, used, out_count);
	free(all);
	return merged;
}

/* Раскрывает описание (glyphs / mask / spans) в owned-список span'ов. */
static FormaFontRangeSpan *forma_font_desc_spans(FormaFontGlyphs glyphs, unsigned ranges, const FormaFontRangeSpan *spans, size_t span_count, size_t *out_count) {
	if (!out_count) return NULL;
	*out_count = 0;
	if (span_count) return forma_font_spans_normalize(spans, span_count, out_count);
	if (ranges) return forma_font_spans_from_mask(ranges, out_count);
	/* FormaFontGlyphs отображается на пресеты FormaFontRange. */
	unsigned mask = glyphs == FORMA_FONT_GLYPHS_ICONS ? (unsigned)FORMA_FONT_RANGE_ICONS_FULL : (unsigned)FORMA_FONT_RANGE_TEXT;
	return forma_font_spans_from_mask(mask, out_count);
}

/* Восстанавливает целевое описание из platform-описания (якоря отката). */
static void forma_font_description_restore(FormaFont *font) {
	if (!font->description_pending) return;
	FormaFontRangeSpan *restored = forma_font_spans_dup(font->platform_spans, font->platform_span_count);
	if (!restored && (font->platform_spans || font->platform_span_count)) return;
	free(font->spans);
	font->spans = restored;
	font->span_count = restored ? font->platform_span_count : 0;
	font->size = font->platform_size;
	font->description_pending = false;
}

/* Описание совпадает с запечённым поколением platform. */
static bool forma_font_description_current(const FormaFont *font) {
	return font->size == font->platform_size &&
		forma_font_spans_equal(font->spans, font->span_count, font->platform_spans, font->platform_span_count);
}

static void forma_font_register(FormaFont *font) {
	FormaWindow *window = font->window;
	font->owner_prev = NULL;
	font->owner_next = window->fonts_head;
	if (window->fonts_head) window->fonts_head->owner_prev = font;
	window->fonts_head = font;
}

static void forma_font_unregister(FormaFont *font) {
	FormaWindow *window = font->window;
	if (font->owner_prev) font->owner_prev->owner_next = font->owner_next;
	else window->fonts_head = font->owner_next;
	if (font->owner_next) font->owner_next->owner_prev = font->owner_prev;
	font->owner_prev = NULL;
	font->owner_next = NULL;
}

static size_t forma_font_count(const FormaWindow *window) {
	size_t count = 0;
	for (const FormaFont *font = window->fonts_head; font; font = font->owner_next) count++;
	return count;
}

bool forma_font_rebuild_window(FormaWindow *window, bool force) {
	/* MEM-02: atlas и реестр - групповые ресурсы producer-окна (root). Бейк
	 * освобождает глифы, которые читает кадр любой поверхности группы
	 * (share group), поэтому гейт - по группе, а не по одному окну.
	 * Drain-фаза окна (кадр ещё не открыт) остаётся разрешённой. */
	if (!window || !window->platform || window->destroy_pending || forma_window_group_rendering(window)) return false;
	bool stale = window->fonts_stale;
	for (FormaFont *font = window->fonts_head; font; font = font->owner_next) {
		if (font->description_pending && !forma_font_description_current(font)) stale = true;
	}
	if (!force && !stale) return true;

	size_t count = forma_font_count(window);
	if (!count) {
		/* Пустой атлас (все шрифты группы удалены): та же обработка, что в
		 * count>0 ветке — сброс fonts_stale (иначе каждый кадр повторяет bake)
		 * и каскад метрик группы (иначе dirty-gate никогда не откроет
		 * спутник после удаления последнего шрифта). */
		bool result = forma_platform_fonts_rebuild(window->platform, NULL, NULL, 0);
		if (result) {
			window->fonts_stale = false;
			forma_window_fonts_metrics_changed(window);
		}
		return result;
	}
	if (count > SIZE_MAX / sizeof(FormaPlatformFontConfig) || count > SIZE_MAX / sizeof(FormaPlatformFont *)) return false;
	/* Плоские пары (first, last, ..., 0) — nk-формат диапазонов; копируются
	 * платформой, pointer в конфигах доживает до конца rebuild. */
	size_t total_spans = 0;
	for (FormaFont *font = window->fonts_head; font; font = font->owner_next) total_spans += font->span_count;
	/* Каждый font получает собственный срез пар с терминатором: nk_range_count
	 * сканирует вперёд до 0, общий терминатор в конце массива заставил бы
	 * конфигу font'а вобрать диапазоны всех следующих font'ов. */
	if (total_spans > ((SIZE_MAX / sizeof(uint32_t)) - count) / 2) return false;
	uint32_t *pairs = malloc((total_spans * 2 + count) * sizeof(*pairs));
	FormaPlatformFontConfig *configs = calloc(count, sizeof(*configs));
	FormaPlatformFont **handles = calloc(count, sizeof(*handles));
	if (!pairs || !configs || !handles) { free(handles); free(configs); free(pairs); return false; }
	size_t index = 0, pair = 0;
	for (FormaFont *font = window->fonts_head; font; font = font->owner_next) {
		configs[index].path = font->path;
		configs[index].size = font->size;
		configs[index].ranges = pairs + pair;
		for (size_t i = 0; i < font->span_count; i++) {
			pairs[pair++] = font->spans[i].first;
			pairs[pair++] = font->spans[i].last;
		}
		pairs[pair++] = 0;
		index++;
	}
	bool result = forma_platform_fonts_rebuild(window->platform, configs, handles, count);
	if (result) {
		window->fonts_stale = false;
		index = 0;
		for (FormaFont *font = window->fonts_head; font; font = font->owner_next) {
			font->platform = handles[index++];
			/* OOM копии якоря оставляет description_pending: следующее
			 * применение повторит rebuild; bake текущего поколения уже
			 * соответствует целевому описанию. */
			FormaFontRangeSpan *anchor = forma_font_spans_dup(font->spans, font->span_count);
			if (anchor) {
				free(font->platform_spans);
				font->platform_spans = anchor;
				font->platform_span_count = font->span_count;
				font->platform_size = font->size;
			}
			font->description_pending = false;
		}
		/* Этап 3 (FloatWin): новый атлас - сигнал dirty-gate спутников и
		 * пересчёт Recycler-метрик всех окон группы (drain следующего кадра). */
		forma_window_fonts_metrics_changed(window);
	} else {
		for (FormaFont *font = window->fonts_head; font; font = font->owner_next) {
			forma_font_description_restore(font);
		}
	}
	free(handles);
	free(configs);
	free(pairs);
	return result;
}

bool forma_font_apply_descriptions(FormaWindow *window) {
	if (!window || !window->platform || window->destroy_pending || forma_window_group_rendering(window)) return false;
	bool rebuilt = window->fonts_stale;
	for (FormaFont *font = window->fonts_head; font && !rebuilt; font = font->owner_next) {
		rebuilt = font->description_pending && !forma_font_description_current(font);
	}
	if (rebuilt && !forma_font_rebuild_window(window, false)) return false;
	for (FormaFont *font = window->fonts_head; font; font = font->owner_next) {
		/* Отложенное описание отозвано пользователем (set_* вернул к
		 * platform-описанию): pending снимается без перестроения. */
		font->description_pending = false;
	}
	if (rebuilt) {
		/* Перестроение atlas обновило метрики: forma_window_fonts_metrics_
		 * changed выставляется в forma_font_rebuild_window (единая точка
		 * для sync-загрузок, deferred-apply и destroy-перестроения). */
		forma_widget_measure_cache_invalidate();
	}
	return true;
}

static void forma_font_apply_task(FormaWindow *window, void *userdata) {
	(void)userdata;
	(void)forma_font_apply_descriptions(window);
}

/* Отложенное применение: изменение описания уже внесено, откат при отказе
 * постановки задачи. */
static bool forma_font_apply_deferred(FormaWindow *window) {
	if (forma_window_post(window, forma_font_apply_task, NULL)) return true;
	for (FormaFont *font = window->fonts_head; font; font = font->owner_next) {
		forma_font_description_restore(font);
	}
	return false;
}

/* P11: выделяет и регистрирует logical font без перестроения atlas. */
static FormaFont *forma_font_stage(FormaWindow *window, const char *path, float size, FormaFontGlyphs glyphs, unsigned ranges, const FormaFontRangeSpan *spans, size_t span_count) {
	if (glyphs != FORMA_FONT_GLYPHS_TEXT && glyphs != FORMA_FONT_GLYPHS_ICONS) return NULL;
	if (!window || !path || !path[0] || !isfinite(size) || size <= 0.0f) return NULL;
	/* MEM-02: вызов из открытого кадра любого окна группы отклоняется до
	 * резолвера: bake на producer-контексте при живом чужом кадре невозможен. */
	if (forma_window_group_rendering(window)) return NULL;
	/* Этап 3 (FloatWin): групповые ресурсы - реестр шрифтов и bake живут
	 * у root группы (producer атласа); forma_font_load через любое окно
	 * группы (§6.2 API-DRAFT v2), без пер-окна параллельных реестров. */
	window = forma_window_resource_owner(window);
	if (!window->platform || window->destroy_pending) return NULL;
	size_t resolved_count = 0;
	FormaFontRangeSpan *resolved = forma_font_desc_spans(glyphs, ranges, spans, span_count, &resolved_count);
	if (!resolved) return NULL;
	FormaFont *font = calloc(1, sizeof(*font));
	if (!font) { free(resolved); return NULL; }
	font->path = forma_font_copy_path(path);
	if (!font->path) { free(resolved); free(font); return NULL; }
	font->window = window;
	font->size = size;
	font->spans = resolved;
	font->span_count = resolved_count;
	font->description_pending = true;
	forma_font_register(font);
	return font;
}

/* P11: снимает регистрацию staged font при откате. */
static void forma_font_unstage(FormaFont *font) {
	forma_font_unregister(font);
	free(font->spans);
	free(font->platform_spans);
	free(font->path);
	free(font);
}

FormaFont *forma_font_load_glyphs(FormaWindow *window, const char *path, float size, FormaFontGlyphs glyphs) {
	FORMA_THREAD_REJECT(NULL);
	FormaFont *font = forma_font_stage(window, path, size, glyphs, 0, NULL, 0);
	if (!font) return NULL;
	/* Этап 3 (FloatWin): bake на producer-контексте группы - font->window
	 * после резолвера stage всегда root группы. */
	if (!forma_font_rebuild_window(font->window, true)) {
		forma_font_unstage(font);
		return NULL;
	}
	return font;
}

FormaFont *forma_font_load_ranges(FormaWindow *window, const char *path, float size, unsigned ranges) {
	FORMA_THREAD_REJECT(NULL);
	if (!ranges) return NULL; /* пустая маска — отказ, а не фолбэк на glyphs */
	FormaFont *font = forma_font_stage(window, path, size, FORMA_FONT_GLYPHS_TEXT, ranges, NULL, 0);
	if (!font) return NULL;
	if (!forma_font_rebuild_window(font->window, true)) {
		forma_font_unstage(font);
		return NULL;
	}
	/* MC3: перестроение atlas может обновить метрики существующих шрифтов —
	 * глобальный сброс measure-кэша (font_revision++ в persistent-варианте). */
	forma_widget_measure_cache_invalidate();
	return font;
}

FormaFont *forma_font_load_spans(FormaWindow *window, const char *path, float size, const FormaFontRangeSpan *spans, size_t count) {
	FORMA_THREAD_REJECT(NULL);
	if (!spans || !count) return NULL;
	FormaFont *font = forma_font_stage(window, path, size, FORMA_FONT_GLYPHS_TEXT, 0, spans, count);
	if (!font) return NULL;
	if (!forma_font_rebuild_window(font->window, true)) {
		forma_font_unstage(font);
		return NULL;
	}
	forma_widget_measure_cache_invalidate();
	return font;
}

static void forma_font_variants_purge_font(FormaWindow *window, const FormaFont *font);

bool forma_font_load_many(FormaWindow *window, const FormaFontDesc *descs, size_t count, FormaFont **out_fonts) {
	FORMA_THREAD_REJECT(false);
	if (!window || forma_window_group_rendering(window)) return false;
	/* Этап 3 (FloatWin): групповые ресурсы - реестр и bake у root группы. */
	window = forma_window_resource_owner(window);
	if (!window || !window->platform || window->destroy_pending) return false;
	if (!count) return true;
	if (!descs || !out_fonts || count > SIZE_MAX / sizeof(FormaFont *)) return false;
	FormaFont **staged = calloc(count, sizeof(*staged));
	if (!staged) return false;
	size_t done = 0;
	for (; done < count; done++) {
		staged[done] = forma_font_stage(window, descs[done].path, descs[done].size, descs[done].glyphs, descs[done].ranges, descs[done].spans, descs[done].span_count);
		if (!staged[done]) break;
	}
	if (done < count || !forma_font_rebuild_window(window, true)) {
		while (done) forma_font_unstage(staged[--done]);
		free(staged);
		return false;
	}
	forma_widget_measure_cache_invalidate();
	for (size_t i = 0; i < count; i++) out_fonts[i] = staged[i];
	free(staged);
	return true;
}

FormaFont *forma_font_load(FormaWindow *window, const char *path, float size) {
	FORMA_THREAD_REJECT(NULL);
	return forma_font_load_glyphs(window, path, size, FORMA_FONT_GLYPHS_TEXT);
}

bool forma_font_destroy(FormaFont *font) {
	FORMA_THREAD_REJECT(false);
	if (!font || !font->window) return false;
	FormaWindow *window = font->window;
	if (!window->platform || window->destroy_pending || forma_window_group_rendering(window)) return false;
	forma_font_unregister(font);
	/* Перестроение отложено (window->fonts_stale): N удалений между кадрами
	 * стоят N unregister + один bake в начале следующего кадра, а не N полных
	 * bake. До перестроения текущее поколение atlas живо и рендер идентичен;
	 * отказ будущегo bake не удерживает font — он уже логически удалён,
	 * повторное перестроение выполнит следующий кадр. */
	window->fonts_stale = true;
	if (window->font == font) window->font = NULL;
	/* MEM-01: стиль tooltip хранит ссылку на шрифт наравне с окном и
	 * виджетами. Снимается только поле font: остальные свойства (размер,
	 * отступы, радиус, max_width, delay, цвета) и их set-флаги остаются
	 * заданными, а эффективный шрифт панели деградирует к window->font. */
	if (window->tooltip_style.font.value == font) window->tooltip_style.font = forma_font_ref(NULL);
	for (FormaWidget *widget = window->widgets_head; widget; widget = widget->owner_next) {
		if (widget->font == font) widget->font = NULL;
	}
	/* Этап 2 (FloatWin): шрифт root разрешён спутникам группы (общий atlas);
	 * ссылки спутников на удаляемый шрифт снимаются вместе с собственными. */
	for (FormaWindow *sat = window->floatwins_head; sat; sat = sat->floatwin_next) {
		if (sat->font == font) sat->font = NULL;
		if (sat->tooltip_style.font.value == font) sat->tooltip_style.font = forma_font_ref(NULL);
		for (FormaWidget *widget = sat->widgets_head; widget; widget = widget->owner_next) {
			if (widget->font == font) widget->font = NULL;
		}
	}
	/* MC3: font-identity события — глобальный measure-вход: сброс кэша
	 * закрывает и direct-NULLing указателей выше, и смену эффективного
	 * шрифта у владельцев удалённого шрифта (persistent-вариант:
	 * font_revision++; pass-варианты сбрасывают эпоху). */
	forma_widget_measure_cache_invalidate();
	forma_font_variants_purge_font(window, font);
	free(font->spans);
	free(font->platform_spans);
	free(font->path);
	free(font);
	return true;
}

void forma_font_destroy_all(FormaWindow *window) {
	if (!window) return;
	/* Записи кэша вариантов освобождаются до шрифтов: pointers вариантов и
	 * баз висячие после цикла ниже. */
	FormaFontVariantEntry *entry = window->font_variants;
	while (entry) {
		FormaFontVariantEntry *next = entry->next;
		free(entry);
		entry = next;
	}
	window->font_variants = NULL;
	FormaFont *font = window->fonts_head;
	while (font) {
		FormaFont *next = font->owner_next;
		free(font->spans);
		free(font->platform_spans);
		free(font->path);
		free(font);
		font = next;
	}
	window->fonts_head = NULL;
	window->font = NULL;
}

/* --- Кэш size-вариантов (forma_widget_set_font_size) --- */

/* Этап 3 (FloatWin): кэш вариантов - групповой ресурс; записи и создание
 * вариантов резолвятся к root группы (как forma_font_load). */
FormaFont *forma_font_variant_lookup(const FormaWindow *window, const FormaFont *base, float size) {
	if (!window || !base) return NULL;
	window = forma_window_resource_owner((FormaWindow *)window);
	for (const FormaFontVariantEntry *entry = window->font_variants; entry; entry = entry->next)
		if (entry->base == base && entry->size == size) return entry->font;
	return NULL;
}

FormaFont *forma_font_variant_get(FormaWindow *window, FormaFont *base, float size) {
	if (!window || !base || !isfinite(size) || size <= 0.0f) return NULL;
	window = forma_window_resource_owner(window);
	FormaFont *cached = forma_font_variant_lookup(window, base, size);
	if (cached) return cached;
	/* Вариант — самостоятельный load из файла базового шрифта с его текущим
	 * целевым покрытием; forma_font_load_spans выполняет полные проверки фазы
	 * и перестраивает atlas один раз (bake всего набора Window). */
	FormaFont *font = forma_font_load_spans(window, base->path, size, base->spans, base->span_count);
	if (!font) return NULL;
	FormaFontVariantEntry *entry = malloc(sizeof(*entry));
	if (!entry) {
		/* Регистрация варианта без записи кэша: следующий запрос того же
		 * размера создаст дубль вместо повторного использования — редкая
		 * OOM-деградация, корректность дерева шрифтов не нарушается. */
		return font;
	}
	entry->base = base;
	entry->size = size;
	entry->font = font;
	entry->next = window->font_variants;
	window->font_variants = entry;
	return font;
}

typedef struct {
	FormaFont *base;
	float size;
} FormaFontVariantRequest;

static void forma_font_variant_task(FormaWindow *window, void *userdata) {
	FormaFontVariantRequest *request = userdata;
	/* Базовый шрифт мог быть удалён, пока задача ждала drain: живость
	 * проверяется сканированием ownership-списка. */
	for (FormaFont *font = window->fonts_head; font; font = font->owner_next) {
		if (font == request->base) {
			(void)forma_font_variant_get(window, request->base, request->size);
			break;
		}
	}
	/* Освобождение request - в dtor: контракт post_with_dtor вызывает его
	 * ровно один раз (после тела либо на отмене). */
}

static void forma_font_variant_task_dtor(void *userdata) {
	free(userdata);
}

bool forma_font_variant_post(FormaWindow *window, FormaFont *base, float size) {
	if (!window || !base) return false;
	/* Этап 3 (FloatWin): задача резолвится к root группы - проверка живости
	 * base и кэш вариантов там же (см. forma_font_variant_get). */
	window = forma_window_resource_owner(window);
	FormaFontVariantRequest *request = malloc(sizeof(*request));
	if (!request) return false;
	request->base = base;
	request->size = size;
	if (!forma_window_post_with_dtor(window, forma_font_variant_task, forma_font_variant_task_dtor, request)) {
		free(request);
		return false;
	}
	return true;
}

/* Удаление шрифта снимает записи кэша с его участием: и как base, и как
 * variant (последний недостижим через публичный API — защита от прямых
 * forma_font_destroy по внутренним указателям). */
static void forma_font_variants_purge_font(FormaWindow *window, const FormaFont *font) {
	FormaFontVariantEntry **link = &window->font_variants;
	while (*link) {
		if ((*link)->base == font || (*link)->font == font) {
			FormaFontVariantEntry *dead = *link;
			*link = dead->next;
			free(dead);
		} else {
			link = &(*link)->next;
		}
	}
}

bool forma_font_set_size(FormaFont *font, float size) {
	FORMA_THREAD_REJECT(false);
	if (!font || !font->window || font->window->destroy_pending) return false;
	if (!isfinite(size) || size <= 0.0f) return false;
	FormaWindow *window = font->window;
	if (!window->platform || !forma_window_group_rendering(window)) {
		/* Синхронное применение. */
		if (!font->description_pending && size == font->platform_size) return true;
		font->size = size;
		font->description_pending = true;
		return forma_font_apply_descriptions(window);
	}
	/* Вызов во время render: отложенное применение в drain-фазе следующего
	 * кадра. До применения метрики прежнего размера. */
	font->size = size;
	font->description_pending = true;
	return forma_font_apply_deferred(window);
}

bool forma_font_set_ranges(FormaFont *font, unsigned ranges) {
	FORMA_THREAD_REJECT(false);
	if (!font || !font->window || font->window->destroy_pending) return false;
	size_t count = 0;
	FormaFontRangeSpan *resolved = forma_font_spans_from_mask(ranges, &count);
	if (!resolved) return false;
	FormaWindow *window = font->window;
	if (!window->platform || !forma_window_group_rendering(window)) {
		if (!font->description_pending && forma_font_spans_equal(resolved, count, font->platform_spans, font->platform_span_count)) {
			free(resolved);
			return true;
		}
		free(font->spans);
		font->spans = resolved;
		font->span_count = count;
		font->description_pending = true;
		return forma_font_apply_descriptions(window);
	}
	free(font->spans);
	font->spans = resolved;
	font->span_count = count;
	font->description_pending = true;
	return forma_font_apply_deferred(window);
}

bool forma_font_set_spans(FormaFont *font, const FormaFontRangeSpan *spans, size_t count) {
	FORMA_THREAD_REJECT(false);
	if (!font || !font->window || font->window->destroy_pending) return false;
	size_t resolved_count = 0;
	FormaFontRangeSpan *resolved = forma_font_spans_normalize(spans, count, &resolved_count);
	if (!resolved) return false;
	FormaWindow *window = font->window;
	if (!window->platform || !forma_window_group_rendering(window)) {
		if (!font->description_pending && forma_font_spans_equal(resolved, resolved_count, font->platform_spans, font->platform_span_count)) {
			free(resolved);
			return true;
		}
		free(font->spans);
		font->spans = resolved;
		font->span_count = resolved_count;
		font->description_pending = true;
		return forma_font_apply_descriptions(window);
	}
	free(font->spans);
	font->spans = resolved;
	font->span_count = resolved_count;
	font->description_pending = true;
	return forma_font_apply_deferred(window);
}
