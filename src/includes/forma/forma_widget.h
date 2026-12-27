#ifndef FORMA_WIDGET_H
#define FORMA_WIDGET_H

#include <stdbool.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaFont FormaFont;
typedef struct FormaWidget FormaWidget;
typedef struct FormaWindow FormaWindow;

/*
 * Возвращает идентификатор виджета (FormaObjectId) — ту же идентичность, по
 * которой дерево Window находит узел и по которой работают focus, diag-журнал
 * и свойства, привязанные к объекту.
 *
 * Идентичность назначается при создании и не меняется при reparent, detach,
 * rename, перестройке и уничтожении Window; скрытие виджета её не затрагивает.
 * NULL widget возвращает 0 — нулевой идентификатор ядро не назначает ни одному
 * объекту.
 */
FORMA_API FormaObjectId forma_widget_get_id(const FormaWidget *widget);

/*
 * Разрешает идентификатор виджета в объект этого Window.
 *
 * Возвращает NULL, если id равен 0, window равен NULL, в дереве window нет
 * узла с таким идентификатором, либо узел находится в состоянии отложенного
 * удаления (коммит ещё не выполнен — объект не переживёт mutation scope; см.
 * forma_window_find_widget). Destroyed виджет разрешиться не может: его
 * идентификатор не переиспользуется, а новый объект с тем же именем получает
 * собственный идентификатор.
 *
 * Видимость проверяемой частью контракта не является: скрытый (detached)
 * виджет разрешается — скрытие меняет отрисовку, а не время жизни объекта.
 * Для проверки скрытости служит forma_widget_is_detached.
 *
 * Возвращаемый указатель принадлежит Window и подчиняется обычным правилам
 * времени жизни виджета. Разрешение не выделяет память.
 */
FORMA_API FormaWidget *forma_widget_resolve(FormaWindow *window, FormaObjectId id);

/*
 * Проверяет допустимость имени виджета.
 *
 * Допустимо непустое имя из ASCII строчных букв, цифр и '_' — регулярное
 * выражение ^[a-z0-9_]+$. Нормализация не выполняется. NULL и пустая
 * строка недопустимы как имена: NULL разрешён только как признак
 * отсутствия имени в API.
 */
FORMA_API bool forma_widget_name_valid(const char *name);

/*
 * Добавляет child к уже attached parent.
 *
 * При успешном attach ownership child не меняется: widget с момента
 * создания принадлежит owning Window.
 *
 * В render-фазе отклоняется. Единственное исключение — колбэк fill
 * шаблона Recycler (см. forma_recycler.h): RecyclerView вызывает его
 * сразу после attach корня экземпляра, и только внутри fill построение
 * поддерева строки публичным API разрешено.
 */
FORMA_API bool forma_widget_add(FormaWidget *parent, FormaWidget *child);

/*
 * Перемещает attached widget вместе со всем его subtree под нового parent.
 *
 * Widget дописывается последним child'ом new_parent; собственное
 * detached-состояние widget и его descendants не изменяется. ObjectId и
 * связи внутри subtree сохраняются, поэтому subtree переезжает целиком.
 *
 * Отказ: NULL, widget == new_parent, разные Window, new_parent без
 * accepts_children, widget либо new_parent отсутствуют в owning FormaTree,
 * widget является root (или root'ом, принадлежащим ScreenManager), новый
 * parent pending-delete либо находится в поддереве widget (цикл).
 * Повторный reparent под текущего parent переносит widget в конец его
 * children.
 *
 * Вызов разрешён из callback. Во время активного frame перемещение может
 * быть отложено; true означает, что запрос принят. Если предок widget
 * удалён в том же frame, перемещение спасает widget из его subtree; если
 * удалён новый parent, widget уничтожается вместе с ним.
 */
FORMA_API bool forma_widget_reparent(FormaWidget *widget, FormaWidget *new_parent);

/*
 * Скрывает attached widget вместе со всем его subtree.
 *
 * Widget остаётся в FormaTree: topology, ObjectId, NodeIndex и связи с
 * parent/children не изменяются. Собственное detached-состояние children
 * также не изменяется.
 *
 * Пока widget detached, он и всё его subtree не участвуют в layout/render.
 *
 * Вызов разрешён из callback. Во время активного frame изменение может быть
 * отложено; true означает, что запрос принят. До commit
 * forma_widget_is_detached() может возвращать прежнее физическое состояние.
 */
FORMA_API bool forma_widget_detach(FormaWidget *widget);

/*
 * Возвращает ранее detached widget.
 *
 * Меняется только собственное detached-состояние widget. Состояние children
 * не изменяется.
 *
 * Если какой-либо ancestor widget остаётся detached, widget продолжает быть
 * фактически скрытым до возвращения этого ancestor.
 *
 * Вызов разрешён из callback. Во время активного frame изменение может быть
 * отложено; true означает, что запрос принят. До commit
 * forma_widget_is_detached() может возвращать прежнее физическое состояние.
 */
FORMA_API bool forma_widget_attach(FormaWidget *widget);

/*
 * Возвращает собственное detached-состояние widget.
 *
 * Функция не учитывает состояние ancestors. Поэтому false не гарантирует,
 * что widget фактически участвует в layout/render: он может находиться
 * внутри subtree detached ancestor.
 *
 * Для NULL либо widget, отсутствующего в owning FormaTree, возвращает false.
 */
FORMA_API bool forma_widget_is_detached(const FormaWidget *widget);

/*
 * Удаляет attached widget вместе со всем его subtree.
 *
 * Вызов разрешён из callback. Во время активного frame удаление может быть
 * отложено; true означает, что запрос принят. До commit widget остаётся жив.
 */
FORMA_API bool forma_widget_delete(FormaWidget *widget);

/*
 * Уничтожает unattached widget.
 *
 * Для attached (active — достижимого из root forest) widget возвращает false,
 * поскольку его destruction должен проходить через FormaTree.
 *
 * Во время активного frame (render/traversal) и активной декларативной
 * сессии (forma_ui_build/forma_ui_add/forma_ui_popup, включая component-
 * колбэки) уничтожение отклоняется: защищённая операция удерживает сырые
 * указатели на виджеты, а отложенного nonrecursive-освобождения у дерева
 * нет. Повторный запрос после завершения операции штатен. Отказ попадает
 * в диагностический журнал (WIDGET_DESTROY_FAILED/LIFECYCLE).
 */
FORMA_API bool forma_widget_destroy(FormaWidget *widget);

/*
 * Задаёт dimensions (size hints) widget по обеим осям.
 *
 * Dimensions описывают запрашиваемое поведение по горизонтальной и
 * вертикальной оси. Фактическую интерпретацию выполняет parent container.
 * Операция тотальна: unset-ось в переданном FormaDimensions отклоняется
 * (частичное обновление осей выполняется через forma_*_set конфигураций).
 *
 * Возвращает false для NULL widget, unset-оси, неизвестного size mode либо
 * отрицательного FIXED-размера.
 */
FORMA_API bool forma_widget_set_dimensions(FormaWidget *widget, FormaDimensions dimensions);

/*
 * Возвращает текущие dimensions (size hints) widget.
 *
 * Для NULL возвращаются полностью AUTO dimensions.
 */
FORMA_API FormaDimensions forma_widget_get_dimensions(const FormaWidget *widget);

/*
 * Задаёт позиционные hints child относительно content area его родителя.
 *
 * PX — offset в logical GUI pixels, PERCENT — доля размера content area,
 * CENTER — позиция центра child как доля content area. Unset сохраняет
 * стандартное позиционирование родительского layout. Box использует только
 * hint по поперечной оси; FloatLayout использует обе оси. Position не меняет
 * размер child или intrinsic-размер родителя.
 */
FORMA_API bool forma_widget_set_position(FormaWidget *widget, FormaPos x, FormaPos y);

/* Возвращает сохранённые hints, а не разрешённые logical coordinates.
 * Для NULL widget или двух NULL outputs возвращает false. */
FORMA_API bool forma_widget_get_position(const FormaWidget *widget, FormaPos *x, FormaPos *y);

/*
 * Возвращает фактический прямоугольник widget после layout.
 *
 * Rect — это layout slot, вычисленный движком в последнем проходе, в котором
 * widget участвовал: разрешённые размеры (AUTO/FILL уже развернуты), а не
 * hints из forma_widget_get_dimensions. Координаты — logical space клиентской
 * области окна (те же единицы, что у событий FormaEvent), начало — левый
 * верхний угол; для детей прокручиваемых контейнеров позиция уже включает
 * scroll offset предков. Прямоугольник полный, до clipping родительских
 * контейнеров: часть, скрытая при прокрутке, в него входит.
 *
 * Семантика snapshot: функция не выполняет layout и не зависит от мыши —
 * она читает геометрию, зафиксированную во время forma_window_render.
 * Возврат true гарантирует, что widget участвовал в последнем завершённом
 * layout-проходе (или уже разложен в текущем незавершённом — чтение из
 * callback во время traversal). До первого прохода с участием widget
 * возвращается false.
 *
 * Detached widget (собственное detached-состояние или detached ancestor)
 * возвращает false: скрытый widget не участвует в layout, и его сохранённый
 * rect не является фактическим. После forma_widget_attach геометрия снова
 * станет доступна после следующего forma_window_render. Widget в состоянии
 * отложенного удаления возвращает геометрию текущего прохода; после
 * фактического удаления указатель недействителен по общим правилам.
 *
 * Изменения дерева, layout hints и параметров контейнеров становятся видны
 * в геометрии со следующего render — до него читается последний завершённый
 * snapshot.
 *
 * Чтение O(1), без аллокаций и без повторного layout. Вызов разрешён из
 * callback. false для NULL widget, NULL out_bounds, widget вне owning
 * FormaTree, отсутствия геометрии и недостоверного snapshot.
 *
 * LAY-38: причины false неразличимы в текущем контракте. Детерминированная
 * классификация без новой API: forma_widget_is_detached()==true — виджет
 * (или предок) detached; widget создан и в дереве, но false перед первым
 * завершённым render — геометрия ещё не построена; иначе — виджет пропущен
 * последним проходом layout (culled/невидимая ветвь/SKIP_CHILDREN предка).
 * Аддитивный API кодов состояния отложен до волны документирования API.
 */
FORMA_API bool forma_widget_get_bounds(const FormaWidget *widget, FormaRect *out_bounds);

/*
 * Задаёт ограничения размера widget по обеим осям.
 *
 * min_width/min_height ограничивают итоговый размер снизу, max_width/
 * max_height — сверху. Unset поле сохраняет предыдущее значение, поэтому
 * вызов является частичным обновлением. Ограничения действуют на любой
 * size mode: AUTO и FIXED клампятся после разрешения, FILL учитывается
 * родителем при распределении доступного пространства.
 *
 * Возвращает false для NULL widget, NULL constraints, destroy_pending
 * Window либо недопустимых значений: отрицательных, NaN, бесконечных или
 * min > max. min == max и max == 0 допустимы. Проверяется итоговое
 * состояние: set-поле рассматривается как значение, unset-поле — как
 * сохранённое ранее ограничение.
 */
FORMA_API bool forma_widget_set_constraints(FormaWidget *widget, const FormaConstraints *constraints);

/*
 * Возвращает сохранённые ограничения размера widget.
 *
 * Unset поля означают отсутствие ограничения. Для NULL widget или NULL
 * output возвращает false.
 */
FORMA_API bool forma_widget_get_constraints(const FormaWidget *widget, FormaConstraints *constraints);

/*
 * Сбрасывает все ограничения размера widget в unset-состояние.
 */
FORMA_API bool forma_widget_clear_constraints(FormaWidget *widget);

/*
 * Устанавливает собственный фон widget.
 *
 * Переданный FormaColor должен быть явно создан через color constructor.
 * Полностью прозрачный цвет является обычным допустимым значением.
 *
 * Concrete widget сам переводит общее свойство в backend primitive.
 */
FORMA_API bool forma_widget_set_background(FormaWidget *widget, FormaColor color);

/*
 * Убирает собственный фон widget.
 *
 * Background переводится в unset-состояние. После этого concrete widget
 * снова использует своё обычное поведение без explicit background.
 */
FORMA_API bool forma_widget_clear_background(FormaWidget *widget);

/*
 * Задаёт равномерное скругление углов widget в пикселях.
 *
 * Rounding является общим визуальным свойством widget, а не частью layout:
 * layout определяет размер и размещение, rounding — форму отображаемой
 * области.
 *
 * Ноль означает прямоугольные углы. Отрицательный rounding недопустим.
 */
FORMA_API bool forma_widget_set_rounding(FormaWidget *widget, float rounding);

/*
 * Возвращает текущее равномерное скругление widget.
 *
 * Для NULL возвращается 0.
 */
FORMA_API float forma_widget_get_rounding(const FormaWidget *widget);

/*
 * Устанавливает собственный font widget.
 *
 * Font и widget должны принадлежать одному Window.
 *
 * Font применяется как к rendering, так и к intrinsic measurement widget.
 * Свойство не наследуется от parent.
 *
 * Передача NULL возвращает widget к default font owning Window.
 */
FORMA_API bool forma_widget_set_font(FormaWidget *widget, FormaFont *font);

/*
 * Возвращает собственный font widget.
 *
 * NULL означает, что widget использует default font owning Window.
 * Для NULL widget также возвращается NULL.
 */
FORMA_API FormaFont *forma_widget_get_font(const FormaWidget *widget);

/*
 * Задаёт локальное переопределение размера шрифта widget.
 *
 * size > 0 (конечное): widget использует size-вариант базового шрифта —
 * forma_widget_get_font(widget), либо default font Window, если собственный
 * font не задан. Вариант загружается из файла базового шрифта с его
 * покрытием и перестраивает atlas Window один раз; вариант кэшируется
 * Window'ом (ключ: базовый font + размер), разделяется всеми виджетами с
 * тем же запросом и освобождается вместе с Window. Базовый FormaFont и
 * шрифты других виджетов не изменяются; измерения и отрисовка согласованы
 * (оба пути разрешают один и тот же эффективный шрифт).
 *
 * size == 0 — сброс: widget возвращается к собственному размеру своего
 * шрифта (без перестроения атласа).
 *
 * forma_widget_set_font сбрасывает переопределение: новая база применяет
 * собственный размер; для сочетания «шрифт + размер» задавайте set_font
 * раньше set_font_size.
 *
 * Во время render: вариант, уже находящийся в кэше, применяется сразу;
 * создание нового варианта откладывается в drain-фазу следующего кадра
 * (возврат true), до применения widget использует метрики базового размера.
 *
 * false: NULL widget, destroy_pending Window, не-конечный или отрицательный
 * size, отсутствие шрифтов в Window, отказ загрузки варианта вне render
 * (OOM/недоступный файл/отказ bake) — предыдущее значение не меняется.
 */
FORMA_API bool forma_widget_set_font_size(FormaWidget *widget, float size);

/*
 * Возвращает заданное переопределение размера шрифта widget.
 *
 * 0 означает, что widget использует собственный размер шрифта
 * (forma_widget_get_font либо default font Window). Для NULL — 0.
 */
FORMA_API float forma_widget_get_font_size(const FormaWidget *widget);

/*
 * Задаёт текст tooltip widget: при наведении курсора на widget и истечении
 * задержки (FormaTooltipStyle, стиль уровня Window) рядом с курсором
 * показывается плавающая неинтерактивная панель с этим текстом. Панель не
 * участвует в layout, не создаёт hit-регионов, не перехватывает мышь,
 * фокус и клавиатуру.
 *
 * text копируется и принадлежит widget; NULL удаляет tooltip. Пустая
 * строка хранится, но не отображается. Смена текста активного tooltip
 * обновляет показанную панель; NULL/пустая строка на активном владельце
 * закрывает её. Память освобождается при уничтожении widget; уничтожение
 * владельца закрывает активный tooltip.
 *
 * false: NULL widget, destroy_pending Window, OOM копии — прежнее значение
 * не меняется.
 */
FORMA_API bool forma_widget_set_tooltip(FormaWidget *widget, const char *text);

/*
 * Возвращает текст tooltip widget (указатель на внутренний буфер, жив до
 * следующего set/destroy). NULL означает, что tooltip не задан.
 */
FORMA_API const char *forma_widget_get_tooltip(const FormaWidget *widget);

/*
 * Определяет, может ли custom-titlebar Window использовать область этого
 * widget как native draggable region.
 *
 * Свойство относится только к перетаскиванию owning Window. Оно не делает
 * draggable сам widget, не меняет layout и не наследуется children.
 *
 * По умолчанию false.
 */
FORMA_API bool forma_widget_set_draggable(FormaWidget *widget, bool draggable);

/*
 * Возвращает собственное draggable-состояние widget.
 *
 * Для NULL возвращается false.
 */
FORMA_API bool forma_widget_is_draggable(const FormaWidget *widget);

/*
 * Устанавливает имя widget или снимает его.
 *
 * Имя уникально в пределах owning Window и должно проходить
 * forma_widget_name_valid(). Widget владеет собственной копией строки;
 * имя переживает detach/attach и существует до фактического уничтожения
 * widget, включая время в состоянии отложенного удаления.
 *
 * NULL снимает имя и возвращает true. Повторная установка текущего
 * имени — no-op с true. Недопустимый формат и дубликат имени другого
 * widget возвращают false, при этом имя и прочие свойства widget не
 * изменяются.
 *
 * Вызов разрешён из callback.
 */
FORMA_API bool forma_widget_set_name(FormaWidget *widget, const char *name);

/*
 * Возвращает имя widget или NULL, если имени нет.
 *
 * Указатель не подлежит освобождению и принадлежит widget: он
 * становится недействительным при смене имени widget, а также при его
 * уничтожении (в том числе замене root или уничтожении Window).
 * Для NULL widget возвращается NULL.
 */
FORMA_API const char *forma_widget_get_name(const FormaWidget *widget);

/*
 * Передаёт keyboard-фокус widget (0.9.1 §4). Единственный фокус на Window:
 * предыдущий focused виджет теряет его (Input-виджеты при этом деактивируют
 * caret на следующем кадре через reconcile с native edit).
 *
 * Требования к widget: жив (attached, видим, не pending delete), focusable,
 * enabled. Detached, скрытые, disabled и не-focusable виджеты фокус не
 * принимают.
 *
 * Вызов разрешён из callback (в том числе из подписки и on_change) и вне
 * render. Внутри callback предыдущий focused виджет мог уже получить
 * событие кадра; новый фокус действует с текущего кадра.
 *
 * Возврат: true - фокус передан; false - NULL widget, окно уничтожается
 * либо widget не удовлетворяет требованиям.
 */
FORMA_API bool forma_widget_set_focus(FormaWidget *widget);

/*
 * Снимает keyboard-фокус Window, если он находится на widget.
 *
 * Возврат: true - фокус был на widget и снят; false - NULL widget либо
 * фокус Window находится на другом виджете. Вызов разрешён из callback.
 */
FORMA_API bool forma_widget_clear_focus(FormaWidget *widget);

/*
 * Находится ли keyboard-фокус Window на widget.
 *
 * Возврат: false для NULL widget или виджета другого Window.
 */
FORMA_API bool forma_widget_is_focused(const FormaWidget *widget);

/*
 * Задаёт вес child в распределении FILL-пространства родительского Box по
 * главной оси.
 *
 * Остаток главной оси делится между FILL-children пропорционально весам:
 * child с весом 2 при равных ограничениях получает вдвое большую долю, чем
 * child с весом 1. Вес не влияет на AUTO/FIXED/PERCENT размеры и
 * игнорируется FloatLayout. Значение должно быть конечным и > 0.
 *
 * По умолчанию 1, что воспроизводит деление остатка поровну.
 */
FORMA_API bool forma_widget_set_weight(FormaWidget *widget, float weight);

/*
 * Возвращает вес child в Box. Для NULL возвращается 1.
 */
FORMA_API float forma_widget_get_weight(const FormaWidget *widget);

/*
 * Задаёт точку widget, которую позиционные anchor-режимы PX и PERCENT
 * ставят в разрешённую координату.
 *
 * (0,0) — левый верхний угол (по умолчанию): PX/PERCENT размещают начало
 * widget в разрешённой точке. (0.5,0.5) — центр. Значения > 1 выносят точку
 * за пределы widget. Режимы CENTER и END несут собственные фиксированные
 * pivot (0.5 и 1) и заданный pivot игнорируют; unset-позиция не
 * позиционируется вовсе. Оси независимы. Применяется и в Box (поперечная
 * ось), и в FloatLayout (обе оси).
 */
FORMA_API bool forma_widget_set_pivot(FormaWidget *widget, float x, float y);

/*
 * Возвращает сохранённый pivot widget. Для NULL widget или двух NULL
 * outputs возвращает false.
 */
FORMA_API bool forma_widget_get_pivot(const FormaWidget *widget, float *x, float *y);

typedef enum {
	FORMA_WIDGET_REORDER_TO_FRONT,
	FORMA_WIDGET_REORDER_TO_BACK,
	FORMA_WIDGET_REORDER_FORWARD,
	FORMA_WIDGET_REORDER_BACKWARD
} FormaWidgetReorder;

/*
 * Изменяет позицию widget в порядке отрисовки среди его siblings.
 *
 * Порядок sibling chain определяет и отрисовку, и приоритет hit-test:
 * последний sibling рисуется последним и первым получает ввод. TO_FRONT/
 * TO_BACK переносят widget в конец/начало chain, FORWARD/BACKWARD сдвигают
 * на одну позицию; у крайнего widget вызов — no-op с true. От порядка также
 * зависит порядок обхода клавиатурного фокуса. Parent и subtree widget не
 * изменяются.
 *
 * Не разрешено во время активного forma_window_render (включая callbacks):
 * изменение применяется немедленно и становится видно со следующего прохода
 * layout.
 */
FORMA_API bool forma_widget_reorder(FormaWidget *widget, FormaWidgetReorder order);

FORMA_EXTERN_C_END

#endif
