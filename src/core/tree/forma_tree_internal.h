#ifndef FORMA_TREE_INTERNAL_H
#define FORMA_TREE_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "core/forma_idmap.h"
#include "core/tree/forma_traversal_internal.h"
#include "core/widgets/forma_widget_internal.h"

typedef uint32_t FormaNodeIndex;

#define FORMA_NODE_INVALID ((FormaNodeIndex)0)

/*
 * A1 (трёх-осевая модель): node существует с момента инициализации виджета
 * и живёт ровно столько же. Топология выражается тремя независимыми осями:
 *
 *   - P: parent/first_child/next_sibling — принадлежность sibling chain;
 *   - L: linked — членство в sibling chain (false = staged-верх: node
 *     существует, но ни в одной chain не состоит, включая root forest);
 *   - V: detached — visibility-флаг, осмыслен только при linked == true.
 *
 * Активная топология = поддеревья, достижимые из root forest (linked-цепочка
 * от леса). Staged-деревья (linked == false у верха) не участвуют в render,
 * hit-test и routing: traversal начинается с first_child forest, а
 * forma_tree_is_visible отвергает unlinked узлы. Это отдельное понятие от
 * visibility-detach (V-ось).
 */
typedef struct {
	FormaNodeIndex parent;
	FormaNodeIndex first_child;
	FormaNodeIndex last_child;
	FormaNodeIndex next_sibling;
	FormaWidget *widget;
	bool linked;
	bool detached;
} FormaTreeNode;

typedef enum {
	FORMA_TREE_MUTATION_VISIBILITY,
	FORMA_TREE_MUTATION_DELETE,
	FORMA_TREE_MUTATION_REPARENT
} FormaTreeMutationType;

/*
 * Отложенная мутация одного node.
 *
 * Одна запись хранит итоговое решение кадра по node и потому композитна:
 * REPARENT несёт parent_id (0 - root forest) и detached-снапшот (для
 * свежей записи - текущий собственный флаг), поэтому последующий
 * visibility-запрос того же кадра лишь обновляет detached, не теряя
 * перемещение. DELETE перекрывает всё: subtree node умирает целиком.
 */
typedef struct {
	FormaObjectId target_id;
	FormaTreeMutationType type;
	bool detached;
	FormaObjectId parent_id;
	/* Ambient-контекст постановщика, снятый в момент queue (diag.h op_id);
	 * commit пишет записи с явными op/parent — одна корреляция на всю
	 * мутацию независимо от глубины scope вложенности. */
	uint64_t diag_op;
	uint64_t diag_parent;
} FormaTreeMutation;

typedef FormaVisitResult (*FormaTreeEnterFn)(FormaWidget *widget, void *userdata);
typedef void (*FormaTreeChildrenBeginFn)(FormaWidget *widget, void *userdata);
typedef void (*FormaTreeBeforeChildFn)(FormaWidget *parent, FormaWidget *child, void *userdata);
typedef void (*FormaTreeLeaveFn)(FormaWidget *widget, void *userdata);

/*
 * Набор callbacks depth-first traversal FormaTree.
 *
 * Для каждого фактически видимого node callbacks вызываются в следующем
 * порядке:
 *
 *   enter(widget)
 *
 *   если enter вернул FORMA_SKIP_CHILDREN:
 *       traversal этого node немедленно завершается;
 *
 *   children_begin(widget)
 *
 *   для каждого фактически видимого непосредственного child:
 *       before_child(widget, child)
 *       traversal(child)
 *
 *   leave(widget)
 *
 * Каждый node хранит только собственный detached-флаг. Detached node
 * скрывает всё своё subtree, не изменяя detached-состояние descendants.
 *
 * Поэтому attach/detach одного node никогда не меняет состояние его
 * родителей или children. Node фактически видим только тогда, когда
 * detached == false у него самого и у всех его ancestors.
 *
 * children_begin вызывается ровно один раз после успешного enter и до
 * обхода первого child. Callback вызывается и для node без фактически
 * видимых children: это отдельная фаза traversal, а не событие появления
 * первого child.
 *
 * Такая фаза позволяет container widgets заранее подготовить layout для
 * всего набора непосредственных children до начала их rendering.
 */
typedef struct {
	FormaTreeEnterFn enter;
	FormaTreeChildrenBeginFn children_begin;
	FormaTreeBeforeChildFn before_child;
	FormaTreeLeaveFn leave;
} FormaTreeVisitor;

/*
 * Массивы дерева владеют своей памятью явно: items указатель на блок
 * ёмкостью capacity, count - число занятых записей. Рост возможен только
 * через проверяемый резерв внутри forma_tree.c, поэтому каждая точка
 * вставки может отказать без побочных эффектов для остальных записей.
 *
 * Slot 0 вектора nodes зарезервирован под FORMA_NODE_INVALID и существует
 * сразу после успешного forma_tree_init.
 *
 * index - карта ObjectId -> NodeIndex (forma_idmap): id выдаётся процессным
 * счётчиком, поэтому прямого соответствия id и slot нет и индекс нужен.
 */
typedef struct FormaTree {
	FormaTreeNode *nodes;
	uint32_t nodes_capacity;
	uint32_t nodes_count;

	FormaIdMap index;

	FormaTreeMutation *pending_mutations;
	uint32_t mutations_capacity;
	uint32_t mutations_count;
	/* Сколько записей очереди имеют тип DELETE (новая запись и апгрейд
	 * существующей увеличивают, commit сбрасывает). Дешёвый детектор
	 * «изменилось ли pending-delete состояние» для O(N) циклов колбэков. */
	uint32_t deletes_pending;

	/* Sibling chain корневого леса; last_child - хвост для O(1) append. */
	FormaNodeIndex first_child;
	FormaNodeIndex last_child;
	FormaNodeIndex free_head;
	uint32_t count;
	uint32_t visit_depth;
	uint32_t mutation_scope_depth;
} FormaTree;

/*
 * S06: верхняя граница глубины дерева (root = 1).
 *
 * Граница проверяется в точках изменения topology (attach, reparent) и
 * делает глубину рекурсии forma_tree_visit_node заведомо безопасной для
 * стеков от 1 МБ (~64 КБ в худшем случае); разрушение subtree итеративно и
 * от глубины не зависит. Формирование более глубоких деревьев через
 * публичный API невозможно.
 */
#define FORMA_TREE_MAX_DEPTH 512

/* Тестовый хук аллокатора резерва массивов дерева (инъекция OOM);
 * NULL - realloc. Реализация обязана сохранять исходный блок при отказе,
 * как realloc: вызывающий код полагается на то, что после false
 * содержимое массива и его ёмкость не изменились. */
extern void *(*forma_tree_alloc_hook)(void *ptr, size_t size);

bool forma_tree_init(FormaTree *tree);
void forma_tree_destroy(FormaTree *tree);

/*
 * A1: регистрирует живой виджет в дереве при forma_widget_init — узел
 * создаётся unlinked (staged-верх), topology не изменяется. Отказ (OOM
 * резерва index либо вектора nodes) оставляет дерево неизменным.
 * Виджет обязан иметь валидный ObjectId (после forma_object_init).
 */
bool forma_tree_register_widget(FormaTree *tree, FormaWidget *widget, FormaNodeIndex *out_node);

/*
 * A1: освобождает узел при уничтожении виджета. Если узел линкован —
 * вынимается из sibling chain; дети становятся самостоятельными staged-верхами
 * (unlinked, parent = INVALID), память узла и запись index освобождаются.
 * Для невалидного узла (уже освобождён пути remove_subtree/sweep) — no-op.
 */
void forma_tree_release_node(FormaTree *tree, FormaNodeIndex node);

/*
 * A1: линкует готовый staged-верх виджета в topology под parent
 * (FORMA_NODE_INVALID - root forest). Узел уже существует, поэтому attach
 * не аллоцирует. Subtree линкуется одним узлом: потомки уже состоят в
 * chain под ним и не пересоздаются. ObjectId, NodeIndex и указатель виджета
 * сохраняются. Отказ (уже линкован, невалидный parent, превышение глубины
 * поддерева) оставляет topology неизменной.
 */
FormaNodeIndex forma_tree_attach(FormaTree *tree, FormaWidget *widget, FormaNodeIndex parent);

/*
 * Меняет только собственное detached-состояние node.
 *
 * Topology дерева, ObjectId, NodeIndex и detached-состояние descendants
 * остаются неизменными.
 */
bool forma_tree_detach(FormaTree *tree, FormaNodeIndex node);
bool forma_tree_attach_node(FormaTree *tree, FormaNodeIndex node);
bool forma_tree_request_detach(FormaTree *tree, FormaNodeIndex node);
bool forma_tree_request_attach(FormaTree *tree, FormaNodeIndex node);
bool forma_tree_request_reparent(FormaTree *tree, FormaNodeIndex node, FormaNodeIndex parent);
bool forma_tree_is_pending_delete(const FormaTree *tree, FormaNodeIndex node);

void forma_tree_mutation_scope_begin(FormaTree *tree);
void forma_tree_mutation_scope_end(FormaTree *tree);

/*
 * Проверяет собственный detached-флаг node без учёта ancestors.
 */
bool forma_tree_is_detached(const FormaTree *tree, FormaNodeIndex node);

/*
 * Проверяет фактическую видимость node.
 *
 * Node видим только если он линкован в active topology (linked == true у
 * него самого и всех его ancestors) и ни он сам, ни один из ancestors не
 * detached. Staged-узлы (вне active topology) невидимы. Эта проверка
 * предназначена в том числе для layout-кода, который может перечислять
 * topology напрямую вне обычного depth-first traversal.
 */
bool forma_tree_is_visible(const FormaTree *tree, FormaNodeIndex node);

/*
 * A1: запросы оси L. node_linked — членство узла в sibling chain;
 * node_active — достижимость из root forest (linked-цепочка до верха).
 * Для невалидного узла обе возвращают false.
 */
bool forma_tree_node_linked(const FormaTree *tree, FormaNodeIndex node);
bool forma_tree_node_active(const FormaTree *tree, FormaNodeIndex node);

bool forma_tree_remove(FormaTree *tree, FormaNodeIndex node);
FormaNodeIndex forma_tree_find(const FormaTree *tree, FormaObjectId id);

FormaNodeIndex forma_tree_first(const FormaTree *tree);
FormaNodeIndex forma_tree_parent(const FormaTree *tree, FormaNodeIndex node);
FormaNodeIndex forma_tree_first_child(const FormaTree *tree, FormaNodeIndex node);
FormaNodeIndex forma_tree_next_sibling(const FormaTree *tree, FormaNodeIndex node);

/*
 * Переставляет node внутри его sibling chain (children parent либо root
 * forest) без изменения parent и subtree.
 *
 * Порядок chain определяет отрисовку: голова рисуется первой (ниже), хвост —
 * последней (выше) и первым получает hit-test. PREV/NEXT двигают node на
 * одну позицию; у крайнего node chain не меняется и возвращается true.
 */
typedef enum {
	FORMA_TREE_SIBLING_FIRST,
	FORMA_TREE_SIBLING_LAST,
	FORMA_TREE_SIBLING_PREV,
	FORMA_TREE_SIBLING_NEXT
} FormaTreeSiblingPos;

bool forma_tree_reorder(FormaTree *tree, FormaNodeIndex node, FormaTreeSiblingPos pos);

/*
 * Перемещает node со всем его subtree под нового parent либо в root forest
 * (parent == FORMA_NODE_INVALID).
 *
 * Node дописывается в конец sibling chain нового parent; собственный
 * detached-флаг и detached-состояние descendants не изменяются. Отказ
 * (невалидный node/parent либо parent внутри поддерева node) оставляет
 * topology неизменной.
 */
bool forma_tree_reparent_now(FormaTree *tree, FormaNodeIndex node, FormaNodeIndex parent);

/*
 * Возвращает widget, принадлежащий указанному node.
 *
 * FormaTreeNode остаётся внутренней деталью tree implementation: остальной
 * core может перечислять topology через FormaNodeIndex, не получая прямого
 * доступа к storage дерева.
 *
 * Для FORMA_NODE_INVALID, освобождённого либо выходящего за границы node
 * возвращается NULL.
 */
FormaWidget *forma_tree_widget(const FormaTree *tree, FormaNodeIndex node);

/*
 * Выполняет depth-first traversal одного node и всего принадлежащего ему
 * subtree.
 *
 * Detached node и всё его subtree полностью пропускаются. Собственные
 * detached-флаги descendants при этом не изменяются.
 *
 * Siblings указанного node не обходятся. Это позволяет внешнему layout owner
 * самостоятельно обработать sibling, подготовить для него layout slot и
 * только затем запустить его traversal.
 *
 * Для invalid либо фактически скрытого node функция ничего не делает.
 */
void forma_tree_visit_subtree(FormaTree *tree, FormaNodeIndex node, const FormaTreeVisitor *visitor, void *userdata);

#endif