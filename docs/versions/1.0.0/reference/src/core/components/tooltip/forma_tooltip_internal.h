#ifndef FORMA_TOOLTIP_INTERNAL_H
#define FORMA_TOOLTIP_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include <forma/forma_event.h>

#include "core/overlay/forma_overlay_internal.h"

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;
struct nk_context;

/*
 * Состояние tooltip-компонента Window (один экземпляр, создаётся лениво при
 * первом forma_widget_set_tooltip с непустым текстом либо при первом tick,
 * увидевшем hover-кандидата). Панель — один переиспользуемый overlay,
 * созданный лениво при первом показе.
 *
 * Машина состояний (владеет forma_tooltip_tick, вызов из render после
 * dispatch): owner_id==0 — Idle; pending — Pending (hover на владельце,
 * ждём deadline); visible — Visible (панель открыта). Подавленный кадр
 * (клик/drag/потеря фокуса) возвращается в Idle с сохранением owner_id:
 * повторное расписание — только после смены hover.
 *
 * Identity хранится по id: ни одного указателя на виджет между кадрами.
 */
typedef struct FormaTooltip {
	FormaWindow *window;
	FormaOverlayId overlay_id; /* 0 — панель не создана (lazy) */
	FormaObjectId content_id;  /* Box-хост контента; отдельный корень леса */
	FormaObjectId label_id;
	FormaObjectId owner_id;    /* текущий hover-владелец (0 — нет) */
	bool pending;
	bool visible;
	/* Флаг кадра: observers (MOUSE_DOWN / DRAG_START / потеря WINDOW_FOCUS)
	 * требуют подавления — закрыть панель и отменить pending. Ставится во
	 * время dispatch, читается и сбрасывается tick'ом того же кадра. */
	bool suppress_frame;
	bool text_changed;  /* set_tooltip на активном владельце: обновить панель */
	bool style_changed; /* set_tooltip_style: переapply стиль + re-measure */
	uint64_t deadline_ms;
} FormaTooltip;

/*
 * Кадровый tick: после dispatch, до traversal. Читает Event Core hover,
 * ведёт машину состояний и создаёт/показывает/закрывает панель. Скрытое
 * окно tick не получает (traversal-ветка forma_window_render).
 */
void forma_tooltip_tick(FormaWindow *window, struct nk_context *nk);

/*
 * Deadline ожидающего показа (monotonic ms) либо 0 — пробуждать нечего.
 * Читается forma_window_wait_event для deadline-clamped ожидания.
 */
uint64_t forma_tooltip_next_wake_ms(FormaWindow *window);

/*
 * Освобождение при destroy окна: overlay снимается, структура освобождается.
 * Content Box/Label как отдельные корни леса доуничтожаются общим
 * sweep'ом виджетов forma_window_cleanup.
 */
void forma_tooltip_window_cleanup(FormaWindow *window);

/*
 * Владелец уничтожен (forma_widget_destroy_unchecked до освобождения
 * widget->tooltip): закрыть панель и снять pending, если уничтожается
 * активный владелец.
 */
void forma_tooltip_on_widget_destroy(FormaWindow *window, FormaObjectId widget_id);

/*
 * Текст tooltip владельца изменился (forma_widget_set_tooltip, вызов после
 * фактической замены widget->tooltip). Активный владелец: пометить
 * text_changed — tick того же кадра (callback) либо ближайшего render
 * обновит панель; пустой текст/NULL закрывает панель и отменяет pending.
 */
void forma_tooltip_on_widget_tooltip_changed(FormaWindow *window, const FormaWidget *widget);

#endif
