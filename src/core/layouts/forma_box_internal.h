#ifndef FORMA_BOX_INTERNAL_H
#define FORMA_BOX_INTERNAL_H

#include <forma/forma_box.h>

#include "core/scroll/forma_scroll_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "rendering/forma_effect_state_internal.h"

/* Тестовый хук failure-injection: подмена calloc в forma_box_create.
 * NULL — отказ создания box (путь очистки до регистрации в дереве). */
extern void *(*forma_box_alloc_hook)(size_t size);

/* Парный хук освобождения блока box (forma_box_destroy и путь отказа
 * forma_widget_init). Позволяет тесту закрепить адрес блока — например
 * сценарий A4 (address reuse) в test_measure_cache_invalidation.
 * Семантика: вызывается для каждого блока, выданного alloc-хуком, ровно
 * один раз; при NULL — обычный free. */
extern void (*forma_box_free_hook)(void *ptr);

/*
 * Режим распределения main-axis остатка между FILL-children, выбранный в
 * solve-фазе по суммарным ограничениям. Значения существуют только на время
 * одного кадра и сбрасываются в enter().
 */
typedef enum {
	FORMA_BOX_FILL_NONE,
	FORMA_BOX_FILL_MIN_FLOOR,
	FORMA_BOX_FILL_MAX_CAP,
	/* Единственный FILL-child: весь остаток его целиком, решается точно. */
	FORMA_BOX_FILL_SINGLE,
	FORMA_BOX_FILL_LEVEL
} FormaBoxFillMode;

/*
 * Общее состояние layout-контейнера Box. Первым полем идёт FormaWidget:
 * контейнеры-наследники (RecyclerView) встраивают FormaBox первым полем и
 * наследуют весь traversal-протокол. Поля с кадра-локальным состоянием
 * (fill_*, cross_size, main_cursor, justify_*, layout_space_open)
 * сбрасываются в enter().
 */
typedef struct {
	FormaWidget widget;
	FormaDirection direction;
	FormaPadding padding;
	FormaSpacing spacing;
	bool scrollable;
	/* clip — потомки обрезаются rounded-областью контейнера (цепочка
	 * предков учитывается); false — только прямоугольный clip Nuklear. */
	bool clip;
	FormaEffectState effects;
	FormaJustify justify;
	/*
	 * Хранилище подсистемы прокрутки FormaGUI. Offset — источник истины,
	 * native-ячейки — представление для placement; прокрутка всегда
	 * NO_SCROLLBAR со стороны Nuklear. Обнуляется calloc'ом при создании.
	 */
	FormaScrollState scroll;
	/* Сдвиг детей в layout space по X: left - min(left, right) >= 0;
	 * Nuklear запекает group_padding.x = min(left, right), поэтому
	 * асимметрия left/right компенсируется координатами children. */
	float pad_offset_x;
	/* SONUS B3: уровень и остаток FILL-распределения в double — float-сумма
	 * конечных весов переполняется в inf (уровень 0), разность даёт NaN;
	 * subnormal-веса дают уровень > FLT_MAX (children получают FLT_MAX). */
	double fill_main_size;
	double fill_residual;
	uint32_t fill_mid_count;
	FormaBoxFillMode fill_mode;
	float cross_size;
	float main_cursor;
	/* Content-box размер главной оси кадра: база PERCENT-размеров children. */
	float main_available;
	/* Justify-состояние кадра: сдвиг перед первым child и дополнительный
	 * зазор после каждого child. Обнуляются в enter(). */
	float justify_shift;
	float justify_gap;
	bool layout_space_open;
	/* Идентификатор восстановления цепи от последнего forma_nuklear_group_begin
	 * этого кадра (родительский id либо CLIP_OFF - цепи группа не создала);
	 * group_end восстанавливает его после nk_group_end. Обнуляется calloc'ом. */
	unsigned int clip_restore_id;
	char name[64];
} FormaBox;

/* Применяет default+config состояние к свежесозданному box. false —
 * невалидная конфигурация; box остаётся в default-состоянии. */
bool forma_box_state_init(FormaBox *box, const FormaBoxConfig *config);

/* Частичное обновление состояния существующего box по config (unset-поля
 * сохраняют прежние значения). false — невалидная конфигурация, состояние
 * не меняется. */
bool forma_box_state_apply(FormaBox *box, const FormaBoxConfig *config);

/* Общий traversal-протокол Box. enter/leave/before_child подключаются в
 * vtable box-наследников напрямую; children_begin наследника обязан вызвать
 * prepare и при true — solve (между ними наследник выполняет свою
 * специализированную фазу). */
FormaVisitResult forma_box_enter(FormaWidget *widget, void *context);
bool forma_box_children_prepare(FormaWidget *widget, void *context);
void forma_box_children_solve(FormaWidget *widget, void *context);
void forma_box_before_child(FormaWidget *widget, FormaWidget *child, void *context);
void forma_box_leave(FormaWidget *widget, void *context);

#endif
