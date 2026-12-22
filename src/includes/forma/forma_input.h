#ifndef FORMA_INPUT_H
#define FORMA_INPUT_H

#include <stdbool.h>
#include <stddef.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

typedef void (*FormaInputChangeFn)(FormaWidget *widget, void *userdata);
typedef void (*FormaInputSubmitFn)(FormaWidget *widget, void *userdata);

typedef enum {
	FORMA_INPUT_FILTER_UNSET,
	FORMA_INPUT_FILTER_TEXT,
	FORMA_INPUT_FILTER_ASCII,
	FORMA_INPUT_FILTER_INTEGER,
	FORMA_INPUT_FILTER_DECIMAL,
	FORMA_INPUT_FILTER_HEXADECIMAL
} FormaInputFilter;

/*
 * Визуальный стиль курсора (caret). Редактирование не зависит от стиля:
 * вставка/замена/выделение одинаковы в обоих режимах.
 *
 * FORMA_INPUT_CARET_UNSET — не менять (set) / стиль по умолчанию (create):
 * тонкая вертикальная линия шириной cursor_width и высотой строки текста.
 */
typedef enum {
	FORMA_INPUT_CARET_UNSET,
	FORMA_INPUT_CARET_LINE,
	FORMA_INPUT_CARET_BLOCK
} FormaInputCaret;

typedef struct {
	/* D13 (SONUS): служебный член макроса forma_input_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	/*
	 * Текст и placeholder (копируются виджетом). Unset — не менять (set) /
	 * пустые (create). forma_string(NULL) — явная установка пустой строки
	 * (set) / пустая строка (create).
	 */
	FormaString text;
	FormaString placeholder;

	/*
	 * Размеры по осям (агрегатная designated-инициализация:
	 * .size = { .width = forma_size_fill(), .height = ... } либо
	 * .size.width = ...). Unset-ось — AUTO / не менять (set).
	 */
	FormaDimensions size;

	/* Ограничения итогового размера (unset — не задано). */
	FormaConstraints constraints;

	FormaColor background;
	FormaColor hover_background;
	FormaColor focus_background;

	FormaColor text_color;
	FormaColor placeholder_color;

	FormaColor cursor_color;
	FormaColor selection_color;
	FormaColor selected_text_color;

	/*
	 * Граница поля (FormaBorder: цвет и толщина линии). Поля независимы;
	 * unset-поле не меняет соответствующую часть (set) / отсутствует (create).
	 */
	FormaBorder border;

	/*
	 * Отступы содержимого от краёв виджета по сторонам (px). Фабрики:
	 * forma_padding — все стороны, forma_padding_xy — left/right = x,
	 * top/bottom = y, forma_padding_trbl(top, right, bottom, left).
	 * Unset — не менять (set) / нулевые (create).
	 */
	FormaPadding padding;

	FormaMetric cursor_width;

	/* Стиль caret: LINE (по умолчанию) или BLOCK. Ширина линии — cursor_width. */
	FormaInputCaret caret;

	FormaRounding rounding;

	/*
	 * Максимальная длина текста в кодовых точках. Unset — не менять (set) /
	 * без ограничения (create). forma_count(0) — явное снятие ограничения
	 * (unlimited) и в create, и в set.
	 */
	FormaCount max_length;

	FormaBool read_only;
	FormaBool select_all_on_focus;

	/*
	 * Многострочный режим: Enter вставляет '\n', Tab вставляет '\t',
	 * избыток строк скроллится встроенным вертикальным scrollbar'ом.
	 * on_submit в этом режиме не вызывается (Enter не коммитит).
	 */
	FormaBool multiline;

	FormaInputFilter filter;

	FormaInputChangeFn on_change;
	FormaInputSubmitFn on_submit;
	void *userdata;

	/*
	 * Пользовательское имя: непустая строка из ASCII строчных букв,
	 * цифр и '_' (^[a-z0-9_]+$), уникальная в пределах Window.
	 *
	 * Unset — не менять имя (set) / не назначать имя (create).
	 * Имя также доступно через forma_widget_set_name()/get_name(),
	 * поиск по нему — forma_window_find_widget().
	 */
	FormaString name;
} FormaInputConfig;

#ifdef __cplusplus
#define forma_input_config(...) (&static_cast<const FormaInputConfig&>(FormaInputConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaInputConfig.forma_reserved): пустой
 * вызов forma_input_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_input_config(...) (&(FormaInputConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

FORMA_API FormaWidget *forma_input_create(
	FormaWindow *window,
	const FormaInputConfig *config
);

/*
 * Применяет только явно заданные поля config.
 *
 * unset FormaString      -> не менять (forma_string(NULL) — явная пустая строка)
 * unset FormaColor       -> не менять
 * unset FormaMetric      -> не менять
 * unset-ось FormaSize    -> не менять
 * unset FormaBool        -> не менять
 * unset FormaRounding    -> не менять
 * unset FormaCount       -> не менять (forma_count(0) — явное unlimited)
 * unset-поле FormaBorder -> не менять соответствующую часть
 * unset-сторона FormaPadding -> не менять соответствующую сторону
 * FILTER_UNSET / CARET_UNSET -> не менять
 *
 * Events через этот setter не изменяются.
 */
FORMA_API bool forma_input_set(
	FormaWidget *widget,
	const FormaInputConfig *config
);

/*
 * Возвращает полное текущее состояние Input.
 *
 * Все value-поля результата являются explicitly set.
 * text/placeholder принадлежат Input и не должны освобождаться.
 * Events в snapshot не возвращаются.
 */
FORMA_API bool forma_input_get(
	const FormaWidget *widget,
	FormaInputConfig *config
);

FORMA_API bool forma_input_set_on_change(
	FormaWidget *widget,
	FormaInputChangeFn callback,
	void *userdata
);

FORMA_API bool forma_input_set_on_submit(
	FormaWidget *widget,
	FormaInputSubmitFn callback,
	void *userdata
);

FORMA_EXTERN_C_END

#endif
