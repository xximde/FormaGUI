#ifndef FORMA_FONT_INTERNAL_H
#define FORMA_FONT_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>

#include <forma/forma_font.h>

typedef struct FormaWindow FormaWindow;
typedef struct FormaFont FormaFont;
typedef struct FormaPlatformFont FormaPlatformFont;

/*
 * Logical font resource FormaGUI.
 *
 * Описание (path, size, spans) — целевое состояние, которое пользователь
 * задал последним вызовом load/set_*; platform_size/platform_spans —
 * описание поколения platform font atlas, запечённого последним успешным
 * rebuild. Расхождение описаний означает отложенное применение (вызов
 * set_* во время render) либо неудавшуюся перестройку (тогда описания
 * откатываются к platform-описанию до возврата отказа).
 *
 * owner_prev/owner_next образуют intrusive ownership list Window.
 */
struct FormaFont {
	FormaWindow *window;

	char *path;
	float size;
	FormaFontRangeSpan *spans;   /* owned; целевое покрытие */
	size_t span_count;

	/* Описание последнего успешного bake (якоря отката). */
	float platform_size;
	FormaFontRangeSpan *platform_spans; /* owned */
	size_t platform_span_count;

	/* Целевое описание менялось с последнего успешного bake. Рядом с ним
	 * staleness определяется сравнением size/spans с platform-описанием:
	 * pending без расхождения (пользователь откатил set_*) снимается без
	 * перестроения atlas. */
	bool description_pending;

	FormaPlatformFont *platform;

	FormaFont *owner_prev;
	FormaFont *owner_next;
};

/*
 * Кэш size-вариантов шрифтов Window (forma_widget_set_font_size).
 *
 * Вариант — самостоятельный FormaFont, загруженный из файла базового шрифта
 * с его целевым покрытием (spans) в запрошенном размере и зарегистрированный
 * в общем ownership-списке Window: освобождается forma_font_destroy_all
 * вместе с окном, пользовательского handle не имеет. Ключ — (базовый font,
 * размер): виджеты с одинаковым запросом разделяют один экземпляр и один
 * bake; базовый шрифт может быть удалён независимо — варианты самодостаточны.
 * Покрытие варианта фиксируется на момент создания и не следует за
 * последующими set_ranges/set_spans базового шрифта.
 */
typedef struct FormaFontVariantEntry {
	FormaFont *base;
	float size;
	FormaFont *font; /* зарегистрирован в fonts_head Window */
	struct FormaFontVariantEntry *next;
} FormaFontVariantEntry;

/*
 * Вариант из кэша без создания (чистое чтение). NULL — варианта нет.
 * Вызывается из render-путей разрешения шрифта виджета: загрузка и bake
 * атласа в render-фазе запрещены, отсутствие варианта означает деградацию
 * к базовому шрифту на этот кадр.
 */
FormaFont *forma_font_variant_lookup(const FormaWindow *window, const FormaFont *base, float size);

/*
 * Вариант из кэша либо создание (load из файла базового шрифта + bake,
 * разрешено только вне render-фазы). NULL — отказ создания (OOM, отказ
 * bake, недоступный файл).
 */
FormaFont *forma_font_variant_get(FormaWindow *window, FormaFont *base, float size);

/*
 * Отложенное создание варианта: задача ставится в очередь Window и создаёт
 * вариант в drain-фазе следующего кадра (путь set_font_size во время
 * render). false — отказ постановки задачи (OOM); создание варианта может
 * и после успешного постановки не состояться, если базовый шрифт был
 * удалён до drain — задача снимается без эффекта.
 */
bool forma_font_variant_post(FormaWindow *window, FormaFont *base, float size);

/*
 * Перестраивает platform font atlas из полного набора fonts Window и
 * обновляет platform handles каждого FormaFont.
 *
 * force == true — перестроение безусловно (load/destroy пути). force ==
 * false — только при расхождении описаний с platform-описанием (пути
 * set_*): otherwise no-op с true.
 *
 * При успехе platform-описания всех fonts синхронизируются с целевыми.
 * При отказе целевые описания всех fonts с расхождением откатываются к
 * platform-описанию и возвращается false.
 *
 * Во время render rebuild запрещён: текущий command buffer может содержать
 * ссылки на handles активного поколения atlas.
 */
bool forma_font_rebuild_window(FormaWindow *window, bool force);

/*
 * Применяет отложенные описания fonts Window (вызовы set_* во время
 * render): перестроение при наличии расхождений, инвалидация измерений,
 * запрос пересчёта метрик-зависимых компонентов (recycler) и кадра.
 * Вызывается из drain-фазы следующего forma_window_render.
 */
bool forma_font_apply_descriptions(FormaWindow *window);

/*
 * Уничтожает все logical fonts Window.
 *
 * Вызывается только из Window destruction после уничтожения widgets и до
 * destruction platform Window.
 */
void forma_font_destroy_all(FormaWindow *window);

#endif
