#ifndef FORMA_SCOPE_INTERNAL_H
#define FORMA_SCOPE_INTERNAL_H

#include <stdbool.h>

#include <forma/forma_types.h>

struct FormaWindow;
struct nk_command_buffer;
struct nk_context;
struct nk_edit_state;
struct nk_panel;
struct nk_window;

/*
 * K1: оконный скоуп FormaGUI.
 *
 * Постоянная часть — владение и решения. Скоуп открывается и закрывается Forma,
 * запись живёт ровно столько, сколько её владелец: корневой скоуп принадлежит
 * FormaWindow, скоуп панели — FormaOverlay. Имя больше не идентификатор, реестр
 * Nuklear в жизненном цикле не участвует; z-порядок, публикация, input-режим и
 * ROM — решения Forma (K2). Адрес записи стабилен всё время жизни владельца,
 * поэтому состояние виджетов (caret/selection редактора) переживает кадр и
 * второй цикл отрисовки.
 *
 * Временная часть — поле carrier. Носителем раскладки пока остаётся
 * struct nk_window: виджетные хелперы форка конструктивно читают ctx->current и
 * win->layout, и заменить их в этом же прогоне означало бы оставить виджетный
 * слой без канвы. Носитель снимается в
 * K3/K5, и тогда тип удаляется вместе с ним — сигнатуры ниже при этом остаются,
 * потому что решения уже принадлежат Forma.
 *
 * Носителей не два и не стек: за кадр активен ровно один скоуп окна (root
 * закрывается до overlay-прохода, группы меняют панель, а не запись), поэтому
 * хранения достаточно одного указателя window->scope_current.
 */
/* Флаги скоупа — словарь Forma (K1, §4.3). Биты описывают решения владельца
 * скоупа; перевод в переходный контракт форка (NK_WINDOW_*) — одна точка,
 * forma_scope_open. Production-решения больше не формулируются константами
 * форка, а удаление носителя (K5) не меняет эти имена. */
typedef enum FormaScopeFlag {
	/* Панель обводится style.window.border / border_color. Обводка сужает
	 * регион контента, поэтому при ненулевом border регион остаётся у
	 * носителя до K5. */
	FORMA_SCOPE_BORDER       = 1u << 0,
	/* Панель прозрачна для ввода: не участвует в активации и не принимает
	 * мышь (tooltip, неинтерактивные панели). */
	FORMA_SCOPE_NO_INPUT     = 1u << 1,
	/* Нативные полосы не резервируются и не рисуются: смещения прокрутки
	 * скоупа форком не перезаписываются. */
	FORMA_SCOPE_NO_STRIP     = 1u << 2,
	/* Корневой скоуп окна: лежит под панелями и не поднимается при клике
	 * (решение о z-порядке — Forma). ROM — отдельное решение кадра, см.
	 * FORMA_SCOPE_READ_ONLY: корень уходит в него наравне с панелями. */
	FORMA_SCOPE_UNDERLAY     = 1u << 3,
	/* Подложку тела рисует владелец — forma_scope_draw_background, а не
	 * style.window.fixed_background форка. Действует только вместе с
	 * выполнимостью контракта zero-inset (см. FormaScope.region): при
	 * ненулевых инсатах геометрию подложки считает носитель до K5. */
	FORMA_SCOPE_CHROME_SELF  = 1u << 4,
	/* Скоуп лежит ниже получателя ввода кадра: его виджеты читают нулевой
	 * ввод (переходный контракт NK_WINDOW_ROM). Решение принадлежит Forma и
	 * обязано быть передано ДО открытия: nk_panel_begin сеет флаги панели из
	 * носителя, поэтому запись ROM после открытия на этот кадр уже не
	 * действует — нижний скоуп отрисовался бы живым под закрытым сверху. */
	FORMA_SCOPE_READ_ONLY    = 1u << 5
} FormaScopeFlag;

typedef struct FormaScope {
	struct nk_window *carrier;
	/* Регион контента скоупа — решение Forma (K1). Заполняется при открытии.
	 * region_is_bounds == true означает выполнимость несущего контракта
	 * zero-inset (§4.5): padding и border обнулены владельцем, полосы не
	 * резервируются, заголовка нет ⇒ регион = bounds, и ни одна величина не
	 * берётся из механики панели. Иначе (панель со style-инсатами, например
	 * popup spinner'а) регион до K5 считает носитель: compensation-математика
	 * инсетов относится к механике панели, а не к владению скоупом. */
	FormaRect region;
	bool region_is_bounds;
	/* Решения, с которыми скоуп открыт этим кадром (словарь FormaScopeFlag):
	 * по ним отвечаю forma_scope_scrollable и форма подложки, не читая
	 * переходные флаги носителя. */
	unsigned frame_flags;
	/* Подложку этого кадра рисует владелец (см. FORMA_SCOPE_CHROME_SELF). */
	bool chrome_self;
	/* Подача ввода виджетам скоупа подавлена этим кадром (перехват пресса
	 * полосы прокрутки). Forma — владелец значения и его жизни; поле
	 * носителя widgets_disabled — переходное зеркало, которое читает гейт
	 * форка (R6 закрывается владением, а не вторым состоянием). */
	bool input_suppressed;
	/* Редактор внутри скоупа принимает клавиатуру поверх ROM панели (§4.3):
	 * решение Forma, а не манипуляция чужими флагами. Зеркало в
	 * layout->flags ROM — переходное, до ухода нативного edit-пути (K3). */
	bool editor_override;
	/* Смещения прокрутки скоупа принадлежат Forma (K1): указатели на эти
	 * ячейки отдаются панели вместо win->scrollbar, поэтому значение
	 * переживает носителя и читается напрямую из скоупа. Пока полосы
	 * рисует форк (до K5), он пишет по тем же указателям. */
	unsigned scroll_x;
	unsigned scroll_y;
} FormaScope;

/* Открывает скоуп: при первом вызове выделяет носитель, публикует его в списке
 * кадрового обхода (идемпотентно) и занимает ctx->current. Флаги — словарь
 * Forma (FormaScopeFlag); перевод в переходный контракт форка — здесь же.
 * Возвращает false, если скоуп не открыт для рисования (скрыт, отказ аллокации
 * или повтор в этом же кадре); при скрытии ctx->current всё равно занят, и
 * освобождает его forma_scope_close.
 * window->scope_current устанавливается только если носитель действительно
 * занимает ctx->current — аксессоры ниже не должны отвечать на незакрытый
 * скоуп. */
bool forma_scope_open(struct FormaWindow *window, struct nk_context *nk, FormaScope *scope,
	float x, float y, float w, float h, unsigned flags);
/* Парный вызов к любому открытию (штатный и отвергнутый): снимает носителя с
 * ctx->current. Вне кадра (носитель не занимал ctx->current) — no-op. */
void forma_scope_close(struct FormaWindow *window, struct nk_context *nk, FormaScope *scope);
/* Снимает носитель со списка обхода и освобождает запись. Вызывается владельцем,
 * когда скоуп больше не откроется: закрытие панели, удаление оверлея, гибель
 * окна. nk передаётся NULL, если контекст уже уничтожен (список умирает вместе
 * с ним, снимать не с чего). Идемпотентен для не выделявшегося скоупа.
 * Возвращает false, если скоуп открыт прямо сейчас (window->scope_current ==
 * scope): освобождение невозможно, потому что носитель занимает ctx->current, и
 * владелец обязан повторить попытку после закрытия кадра (панель, закрытая
 * колбэком из собственного render, снимается collect'ом в конце того же обхода). */
bool forma_scope_dispose(struct FormaWindow *window, struct nk_context *nk, FormaScope *scope);

/* Ниже — аксессоры текущего скоупа (замена прямых чтений ctx->current и
 * nk_window_get_* в production). Возвращают NULL/false/нулевую геометрию, если
 * активный скоуп не открыт. Скрытие обращения к носителю за аксессором
 * зависимостью не считается: метрики K1 считают такие вызовы как обращения к
 * Nuklear, а не как отсутствие зависимости. */
bool forma_scope_is_open(const struct FormaWindow *window);
struct nk_command_buffer *forma_scope_canvas(const struct FormaWindow *window);
struct nk_panel *forma_scope_layout(const struct FormaWindow *window);
struct nk_edit_state *forma_scope_edit(const struct FormaWindow *window);

/* Регион контента активного скоупа (K1 — вычислитель Forma). Пока активен
 * верхний (оконный) уровень скоупа и выполнен несущий контракт zero-inset,
 * возвращается region, вычисленный при открытии, — без обращений к механике
 * панели. Внутри группы (panel->parent) и для панелей со style-инсатами
 * (popup spinner'а) значение остаётся у носителя до K5. */
FormaRect forma_scope_content_region(const struct FormaWindow *window);
/* Совпадает ли регион со всей областью скоупа (теорема §4.5): true ⇒ владелец
 * может рисовать подложку сам и считать hit-регионы по resolved bounds. */
bool forma_scope_region_is_bounds(const struct FormaWindow *window);
/* Рисует подложку тела активного скоупа (явная команда Forma вместо emit-а
 * nk_panel_begin). Эффект только для скоупов, открытых с
 * FORMA_SCOPE_CHROME_SELF при выполнимом контракте zero-inset; иначе подложку
 * рисует форк. Цвет и радиус читаются у style.window.fixed_background /
 * style.window.rounding — владелец скоупа по-прежнему приносит их style-push-ем
 * (носитель значения уходит в K5, вместе с ролью стиля как канала). */
void forma_scope_draw_background(struct FormaWindow *window, struct nk_context *nk);

/* Прокрутка скоупа (K1 — владение смещениями). Форма-носитель получает
 * указатели на scroll_x/scroll_y скоупа, поэтому сеттер скролла и чтение
 * panel->offset_* production-коду не нужны. Значения — nk_uint-домен форка
 * (сужение высоты контента остаётся до K5, вместе с нативными полосами). */
void forma_scope_set_scroll(const struct FormaWindow *window, unsigned offset_x, unsigned offset_y);
unsigned forma_scope_scroll_y(const struct FormaWindow *window);
/* Резервирует ли скоуп нативную полосу прокрутки (противоположность
 * FORMA_SCOPE_NO_STRIP): решение Forma, а не чтение panel->flags. */
bool forma_scope_scrollable(const struct FormaWindow *window);

/* Подавлены ли виджеты активного скоупа в этом кадре (перехват клика полосой
 * прокрутки). Без активного скоупа — false, как и прежний предикат по
 * ctx->current. */
bool forma_scope_widgets_disabled(const struct FormaWindow *window);
void forma_scope_set_input_enabled(const struct FormaWindow *window, bool enabled);
/* Право активного редактора на клавиатуру поверх ROM панели (§4.3): решение
 * Forma; переходное зеркало в флагах панели ставит/снимает этот вызов. */
void forma_scope_set_editor_override(const struct FormaWindow *window, bool enabled);
bool forma_scope_editor_override(const struct FormaWindow *window);

#endif /* FORMA_SCOPE_INTERNAL_H */
