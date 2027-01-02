#ifndef FORMA_SCROLL_INTERNAL_H
#define FORMA_SCROLL_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

/*
 * Scroll core FormaGUI: собственное состояние прокрутки и чистая
 * математика геометрии.
 *
 * Состояние встраивается в контейнеры (FormaBox, FormaFloatLayout) и
 * умирает вместе с ними; глобального реестра нет, указателей на
 * контейнеры нет. Модуль не зависит от SDL3, типов layout и виджетов:
 * контейнеры измеряют детей сами и передают сюда уже рассчитанную
 * геометрию.
 *
 * Числовая модель. Разделены три слоя:
 *  - логическая геометрия FormaGUI (offset, scroll max, viewport,
 *    content) — float, px;
 *  - представление offset для Nuklear — nk_uint, обновляется
 *    forma_scroll_sync_native(); адреса полей предназначены для
 *    nk_group_scrolled_offset_begin();
 *  - ограничения точности rendering backend покрыты конвертацией:
 *    float гарантирует точное представление целых пикселей до 2^24
 *    (мантисса), nk_uint покрывает [0, 2^32). Конвертация насыщающая,
 *    результаты всегда конечны, каст float -> nk_uint не имеет UB ни
 *    при каком входе.
 *
 * Политики, зафиксированные здесь:
 *  - scroll_max = max(0, content - viewport) для каждой оси независимо;
 *  - не-конечная геометрия (viewport, content) трактуется как 0;
 *  - offset всегда в [0, scroll_max]; NaN offset трактуется как 0,
 *    бесконечности насыщаются к границам диапазона;
 *  - минимальная длина thumb — политика вызывающей стороны (параметр);
 *    thumb с любым не-конечным входом невидим.
 */

typedef enum {
	FORMA_SCROLL_X = 0,
	FORMA_SCROLL_Y = 1
} FormaScrollAxis;

typedef struct {
	float x, y;
} FormaScrollVec;

typedef struct {
	bool visible;  /* есть overflow и ненулевой track */
	float offset;  /* позиция thumb от начала track, px */
	float size;    /* длина thumb, px */
} FormaScrollbarThumb;

typedef struct FormaScrollState {
	/* Логическая геометрия (float, px). */
	FormaScrollVec offset;     /* текущая позиция прокрутки */
	FormaScrollVec scroll_max; /* предел прокрутки: max(0, content - viewport) */
	FormaScrollVec viewport;   /* видимая область */
	FormaScrollVec content;    /* полный extent контента */

	/*
	 * Представление offset для Nuklear: адреса этих полей передаются в
	 * nk_group_scrolled_offset_begin(), значения записывает
	 * forma_scroll_sync_native() до открытия group. При
	 * NK_WINDOW_NO_SCROLLBAR Nuklear эти ячейки не перезаписывает,
	 * поэтому единственный источник значения — forma_scroll_sync_native().
	 */
	nk_uint native_offset_x;
	nk_uint native_offset_y;

	/*
	 * Захват кадра (заполняет контейнер в traversal, сбрасывать не нужно —
	 * перезаписывается каждый кадр).
	 */
	struct nk_rect group_bounds; /* bounds group текущего кадра, screen space */
	struct nk_rect visible_rect; /* clip group: group_bounds ∩ clip родителя */
	/*
	 * Content area контейнера в screen space: viewport минус отступы
	 * контейнера (padding Box/FloatLayout, TRBL) без резерва полос — полосы
	 * вычитаются в forma_scrollbar_leave по флагам кадра. Заполняется в
	 * children_begin; при uniform padding совпадает с прежней геометрией
	 * group_bounds минус 2*padding.
	 */
	struct nk_rect content_rect;
	FormaScrollVec step;         /* шаг wheel-тика, px (native parity, см. forma_scroll_update_steps) */

	/*
	 * Scrollbar (этап 3): reserved-space полосы и захват мыши.
	 *
	 * bar_v/bar_h — флаги резервирования ТЕКУЩЕГО кадра: решаются в leave()
	 * предыдущего кадра тестом overflow против нерезервированного viewport
	 * минус резерв перпендикулярной полосы по флагам, применённым в layout
	 * этого кадра; инвариант "полоса <=> scroll_max > 0" выполняется в
	 * каждом кадре (см. forma_scrollbar_leave). При viewport-зависимом
	 * контенте (percent/wrap-связка) переходная функция перестаёт быть
	 * чистой функцией на решётке {0,1}^2 и возможны 2-циклы — их разрывает
	 * фиксация latch (ниже).
	 * track_* — полные strip-прямоугольники текущего кадра в screen space,
	 * вдоль оси прокрутки выровнены по области размещения детей (padding
	 * контейнера; горизонтальный уже запечён в group bounds), нижний
	 * правый угол при двух полосах не принадлежит ни одному track.
	 * thumb_* — геометрия бегунка в полной длине track вдоль оси (при
	 * offset 0 верх бегунка совпадает с верхом области детей); поперёк оси
	 * применяется inset стиля scrollbar при отрисовке.
	 */
	bool bar_v;
	bool bar_h;
	struct nk_rect track_v;
	struct nk_rect track_h;
	FormaScrollbarThumb thumb_v;
	FormaScrollbarThumb thumb_h;

	/* Scrollbar interaction (этап 3); действующий renderer не читает. */
	bool scrollbar_hovered;
	bool scrollbar_dragging;
	float drag_grab_offset;    /* позиция курсора внутри thumb при захвате, px */
	FormaScrollAxis drag_axis; /* ось активного захвата */

	/*
	 * SONUS B2: фиксация полос при обнаружении цикла переходной функции.
	 * История хранит 3 последних применённых состояния (решётка {0,1}^2:
	 * бит 0 — bar_v, бит 1 — bar_h); совпадение свежего состояния с любым
	 * из них ловит все циклы длины 2-4. При фиксации флаги застывают в
	 * более резервящем из {применённое, свежее} (контент полностью виден),
	 * пока не изменятся viewport (content_rect) или content extent; смена
	 * offset фиксацию не снимает — extent от offset не зависит.
	 */
	uint8_t bar_history[3];
	uint8_t bar_history_len;
	bool bar_latch_active;
	bool bar_latch_v;
	bool bar_latch_h;
	FormaScrollVec bar_latch_unreserved; /* viewport в момент фиксации */
	FormaScrollVec bar_latch_content;    /* content в момент фиксации */
	bool bar_latch_content_valid;        /* content измерен под зафиксированным резервом */
} FormaScrollState;

/* Не-конечное значение трактуется как 0. */
float forma_scroll_sanitize(float value);

/*
 * Обновляет viewport и content, пересчитывает scroll_max обеих осей и
 * пере-клампит offset. Единая точка входа для resize viewport и
 * изменения content extent; дополнительного состояния не требует.
 */
void forma_scroll_update_geometry(FormaScrollState *state, float viewport_width, float viewport_height, float content_width, float content_height);

/*
 * LAY-12: прокручиваемая overflow-область включает нижний/правый padding
 * контейнера (аналог CSS): extent увеличивается на trailing-паддинг только
 * когда контент уже выходит за viewport — иначе FILL-children давали бы
 * фантомный scroll_max. Вызывается в leave() ДО forma_scrollbar_leave.
 */
void forma_scroll_include_trailing_padding(FormaScrollState *state, float pad_right, float pad_bottom);

/* Overflow есть, если предел прокрутки оси положителен. */
bool forma_scroll_has_overflow(const FormaScrollState *state, FormaScrollAxis axis);

float forma_scroll_offset_px(const FormaScrollState *state, FormaScrollAxis axis);

/* Записывает offset, клампя в [0, scroll_max] оси. */
void forma_scroll_set_offset(FormaScrollState *state, FormaScrollAxis axis, float offset_px);

/*
 * Сдвигает offset на delta_px (знак — направление прокрутки) и возвращает
 * фактически потреблённое смещение, 0..|delta_px|. Основа chaining
 * остатка (этап 2): непотреблённая разность delta_px - consumed
 * передаётся родителям выбранного контейнера.
 */
float forma_scroll_apply_delta(FormaScrollState *state, FormaScrollAxis axis, float delta_px);

/* Насыщающая конвертация: кламп в [0, scroll_max_px], затем в nk_uint без UB. */
nk_uint forma_scroll_offset_to_native(float offset_px, float scroll_max_px);

/* Обратная конвертация: точна до 2^24, выше — до ближайшего представимого float. */
float forma_scroll_offset_from_native(nk_uint native_offset);

/* Пересчитывает native-представление offset из логического. */
void forma_scroll_sync_native(FormaScrollState *state);

/*
 * Геометрия thumb: длина пропорциональна viewport / (viewport + scroll_max),
 * позиция — offset / scroll_max. Thumb не короче min_thumb_size (политика
 * вызывающей стороны) и не длиннее track. Невидим при отсутствии
 * overflow по оси или нулевом track.
 */
FormaScrollbarThumb forma_scroll_thumb(float offset_px, float viewport, float scroll_max, float track_length, float min_thumb_size);

/*
 * Шаг wheel-тика, паритет с нативным Nuklear scrolling: вертикаль —
 * 0.10 высоты bounds group, горизонталь — 0.05 content extent (нативно
 * layout->max_x * 0.05). Вызывается контейнером после
 * forma_scroll_update_geometry() в том же кадре.
 */
static inline void forma_scroll_update_steps(FormaScrollState *state) {
	if (!state) return;
	state->step.y = 0.10f * forma_scroll_sanitize(state->group_bounds.h);
	state->step.x = 0.05f * forma_scroll_sanitize(state->content.x);
}

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

/*
 * Маршрутизация wheel/keyboard (этап 2, реализация в forma_scroll_route.c).
 *
 * apply — forma_window_render после traversal, до overlay-фазы. Цель
 * разрешается в момент применения: верхний hit-регион текущего кадра под
 * курсором, затем первый прокручиваемый контейнер по ancestor chain.
 * Разрешение выполняется по дереву текущего кадра, поэтому deferred
 * deletion не оставляет dangling указателей.
 */
void forma_scroll_route_apply(FormaWindow *window, struct nk_context *nk);

/*
 * Overlay-проход маршрутизации (R01): forma_window_render после
 * forma_overlay_render. Владелец scrollbar-фазы (полосы popup-контента
 * регистрируются только в overlay render) и wheel/keyboard над
 * overlay-панелями: main-apply при курсоре над overlay свой dispatch
 * пропускает, дельты остаются необработанными, и отсюда уходят в
 * FormaWidget-цели popup-контента. Нативные overlay-окна фильтруются
 * hit-тестом (подложка id==0 -> BLOCKED). Здесь же перенос hover scope
 * в персистентное состояние для перехвата следующего кадра.
 */
void forma_scroll_route_overlay_apply(FormaWindow *window, struct nk_context *nk);

/*
 * Scrollbar (этап 3, реализация в forma_scrollbar.c): reserved-space полосы
 * Box и FloatLayout. Резерв применяется контейнером в children_begin через
 * reserve_x/y; leave() пересчитывает geometry, флаги полос следующего кадра,
 * track/thumb, hover и рисует полосы до закрытия group.
 */
float forma_scrollbar_reserve_x(const FormaScrollState *state, const struct nk_context *nk);
float forma_scrollbar_reserve_y(const FormaScrollState *state, const struct nk_context *nk);

/* Курсор внутри видимой части track (track ∩ visible_rect) оси. */
bool forma_scrollbar_hit(const FormaScrollState *state, FormaScrollAxis axis, float x, float y);

/*
 * Обрабатывает свежий клик по track: захват thumb (true — захват начат,
 * drag_grab_offset/drag_axis записаны) либо постраничная прокрутка кликом
 * по пустому track (false). Обновляет логический offset.
 */
bool forma_scrollbar_press(FormaScrollState *state, const struct nk_context *nk, FormaScrollAxis axis, float x, float y);

/*
 * LAY-35: применение press по явным геометрии снимка last-presented кадра
 * (track из момента заявки press_intercept). press_track с track==NULL —
 * полоса состояния; захват thumb даёт true, постраничная прокрутка — false,
 * ось без ёмкости (scroll_max ~ 0) не захватывается (гейт LAY-36 общий).
 */
bool forma_scrollbar_press_track(FormaScrollState *state, const struct nk_context *nk,
	FormaScrollAxis axis, float x, float y, const struct nk_rect *track);

/* Продолжение активного захвата: логический offset из позиции курсора. */
void forma_scrollbar_drag(FormaScrollState *state, const struct nk_context *nk, float x, float y);

/*
 * Кадровое завершение прокручиваемого контейнера (вызывается layout'ом в
 * leave() до закрытия group): geometry от content_rect кадра (viewport
 * без отступов контейнера и без резерва полос), флаги полос следующего
 * кадра, track/thumb, hover-регистрация в routing, hit-regions полос и
 * отрисовка.
 */
void forma_scrollbar_leave(FormaWindow *window, struct nk_context *nk, const FormaWidget *widget, FormaScrollState *state);

/*
 * Перехват свежего клика по scrollbar ДО traversal (вызывается
 * forma_window_render сразу после открытия корневого скоупа): по геометрии полос
 * прошлого кадра (hover scope) решает, принадлежит ли клик полосе, и подавляет
 * виджеты окна на этот кадр (forma_scope_set_input_enabled). Возвращает true при
 * перехвате — вызывающая сторона обязана снять подавление после
 * apply-фазы. Сам захват выполняется в forma_scroll_route_overlay_apply по
 * полосе текущего кадра (topmost), поэтому z-order корректен даже при сдвиге
 * полос между кадрами.
 */
bool forma_scroll_route_press_intercept(FormaWindow *window, struct nk_context *nk);

/* Тестовые акцессоры хранилища прокрутки контейнеров (внутренние,
 * не публичный API; возвращают state независимо от scrollable). */
FormaScrollState *forma_box_scroll(FormaWidget *widget);
FormaScrollState *forma_float_scroll(FormaWidget *widget);

#endif
