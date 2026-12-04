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

	const char *text;
	const char *placeholder;

	FormaSize width;
	FormaSize height;

	/* Ограничения итогового размера (unset — не задано). */
	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;

	FormaColor background;
	FormaColor hover_background;
	FormaColor focus_background;

	FormaColor text_color;
	FormaColor placeholder_color;

	FormaColor border_color;
	FormaColor cursor_color;
	FormaColor selection_color;
	FormaColor selected_text_color;

	FormaMetric border_width;
	FormaMetric padding_x;
	FormaMetric padding_y;
	FormaMetric cursor_width;

	/* Стиль caret: LINE (по умолчанию) или BLOCK. Ширина линии — cursor_width. */
	FormaInputCaret caret;

	FormaMetric radius;

	size_t max_length;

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
	 * NULL — не менять имя (set) / не назначать имя (create).
	 * Имя также доступно через forma_widget_set_name()/get_name(),
	 * поиск по нему — forma_window_find_widget().
	 */
	const char *name;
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
 * NULL string          -> не менять
 * unset FormaColor     -> не менять
 * unset FormaMetric    -> не менять
 * unset FormaSize      -> не менять
 * unset FormaBool      -> не менять
 * FILTER_UNSET         -> не менять
 * max_length == 0      -> не менять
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
