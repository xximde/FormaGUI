#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "core/tree/forma_tree_internal.h"
#include "core/diag/forma_diag_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"

/*
 * Резерв ёмкости типизированного массива дерева.
 *
 * Единственная аллоцирующая операция для векторов nodes и
 * pending_mutations. Меняет только буфер и ёмкость: число записей и их
 * содержимое остаются нетронутыми, поэтому вызывающий код после false может
 * отказать безопасно, а согласованное состояние массива не требует отката.
 * При отказе исходный блок остаётся валидным (семантика realloc).
 *
 * Ёмкость растёт удвоением от FORMA_TREE_MIN_CAPACITY. Освободившийся хвост
 * блока не инициализируется: slot очищается в точке выделения.
 */
#define FORMA_TREE_MIN_CAPACITY 8u

void *(*forma_tree_alloc_hook)(void *ptr, size_t size) = NULL;

static bool forma_tree_reserve(void **items, uint32_t *capacity, uint32_t needed, size_t elem_size) {
	if (needed <= *capacity) return true;

	uint32_t next = *capacity ? *capacity : FORMA_TREE_MIN_CAPACITY;
	while (next < needed) {
		if (next > UINT32_MAX / 2) return false;
		next *= 2;
	}

	void *(*alloc_fn)(void *, size_t) = forma_tree_alloc_hook ? forma_tree_alloc_hook : realloc;
	void *grown = alloc_fn(*items, (size_t)next * elem_size);
	if (!grown) return false;

	*items = grown;
	*capacity = next;
	return true;
}

/* Проверяет, что node обозначает реально занятый slot дерева.
 *
 * Slot 0 зарезервирован под FORMA_NODE_INVALID. Освобождённые slots имеют
 * widget == NULL и поэтому также считаются недействительными.
 */
static bool forma_tree_node_valid(const FormaTree *tree, FormaNodeIndex node) {
	return tree && node != FORMA_NODE_INVALID && node < tree->nodes_count && tree->nodes[node].widget;
}

/* Выделяет slot для нового tree node.
 *
 * Сначала переиспользуются slots из free-list. Если свободных slots нет,
 * dynamic array расширяется. В освобождённом slot поле parent временно
 * используется как next pointer free-list.
 *
 * Отказ возможен только при нехватке памяти либо при исчерпании диапазона
 * FormaNodeIndex; в обоих случаях состояние дерева не меняется.
 */
static FormaNodeIndex forma_tree_alloc_node(FormaTree *tree) {
	if (tree->free_head != FORMA_NODE_INVALID) {
		FormaNodeIndex node = tree->free_head;
		tree->free_head = tree->nodes[node].parent;
		tree->nodes[node] = (FormaTreeNode){0};
		return node;
	}

	if (tree->nodes_count == UINT32_MAX) return FORMA_NODE_INVALID;
	if (!forma_tree_reserve((void **)&tree->nodes, &tree->nodes_capacity, tree->nodes_count + 1u, sizeof *tree->nodes)) return FORMA_NODE_INVALID;

	FormaNodeIndex node = tree->nodes_count++;
	tree->nodes[node] = (FormaTreeNode){0};
	return node;
}

/* Возвращает slot в free-list.
 *
 * После очистки node поле parent хранит индекс следующего свободного slot.
 */
static void forma_tree_free_node(FormaTree *tree, FormaNodeIndex node) {
	tree->nodes[node] = (FormaTreeNode){
		.parent = tree->free_head
	};

	tree->free_head = node;
}

/* A1: регистрация живого виджета при forma_widget_init.
 *
 * Последовательность аллокаций зеркальна старому forma_tree_attach: сначала
 * резерв index (после него put не аллоцирует), затем slot nodes; отказ
 * put возвращает slot в free-list. Узел создаётся unlinked: виджет сразу
 * существует в дереве как staged-верх, но topology не меняется.
 */
bool forma_tree_register_widget(FormaTree *tree, FormaWidget *widget, FormaNodeIndex *out_node) {
	if (!tree || !widget || !out_node) return false;

	FormaObjectId id = forma_object_id(&widget->object);
	if (!id || forma_tree_find(tree, id) != FORMA_NODE_INVALID) return false;
	if (!forma_idmap_reserve(&tree->index, 1)) return false;

	FormaNodeIndex node = forma_tree_alloc_node(tree);
	if (node == FORMA_NODE_INVALID) return FORMA_NODE_INVALID;

	if (!forma_idmap_put(&tree->index, id, node)) {
		forma_tree_free_node(tree, node);
		return false;
	}

	tree->nodes[node].widget = widget;
	tree->nodes[node].linked = false;
	tree->count++;
	*out_node = node;
	return true;
}

/* A1: node-дисциплина уничтожения виджета.
 *
 * Линкованный узел вынимается из sibling chain (P01: снятие хвоста обновляет
 * last_child). Дети переживают уничтожение parent: становятся самостоятельными
 * staged-верхами. Затем освобождаются запись index и slot узла. Для узла вне
 * валидного состояния (remove_subtree освободил его до destroy_unchecked,
 * pool дерева уничтожен) функция no-op. */
void forma_tree_release_node(FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree, node)) return;

	if (tree->nodes[node].linked) {
		FormaNodeIndex parent = tree->nodes[node].parent;
		/* Родитель теряет child из layout-набора: его cached measure и
		 * measure предков устаревают (persistent-вариант measure cache;
		 * pass-варианты игнорируют per-node хук). */
		forma_measure_cache_topology_changed(tree, parent);
		FormaNodeIndex *first_child = parent == FORMA_NODE_INVALID ? &tree->first_child : &tree->nodes[parent].first_child;
		FormaNodeIndex *last_child = parent == FORMA_NODE_INVALID ? &tree->last_child : &tree->nodes[parent].last_child;
		bool was_tail = tree->nodes[node].next_sibling == FORMA_NODE_INVALID;

		if (*first_child == node) {
			*first_child = tree->nodes[node].next_sibling;
			if (was_tail) *last_child = FORMA_NODE_INVALID;
		} else {
			FormaNodeIndex sibling = *first_child;
			while (sibling != FORMA_NODE_INVALID && tree->nodes[sibling].next_sibling != node) sibling = tree->nodes[sibling].next_sibling;
			/* Разрыв chain здесь невозможен (инвариант двусвязности), но
			 * молчаливый пропуск unlink при повреждении лучше записи в чужую
			 * память. */
			if (sibling != FORMA_NODE_INVALID) {
				tree->nodes[sibling].next_sibling = tree->nodes[node].next_sibling;
				if (was_tail) *last_child = sibling;
			}
		}
	}

	FormaNodeIndex child = tree->nodes[node].first_child;
	while (child != FORMA_NODE_INVALID) {
		FormaNodeIndex next = tree->nodes[child].next_sibling;
		tree->nodes[child].parent = FORMA_NODE_INVALID;
		tree->nodes[child].next_sibling = FORMA_NODE_INVALID;
		tree->nodes[child].linked = false;
		child = next;
	}

	FormaWidget *widget = tree->nodes[node].widget;
	FormaObjectId id = widget ? forma_object_id(&widget->object) : 0;
	if (id) (void)forma_idmap_remove(&tree->index, id);
	forma_tree_free_node(tree, node);
	tree->count--;
}

bool forma_tree_node_linked(const FormaTree *tree, FormaNodeIndex node) {
	return forma_tree_node_valid(tree, node) && tree->nodes[node].linked;
}

/* A1: достижимость из root forest — linked-цепочка от узла до верха. */
bool forma_tree_node_active(const FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree, node)) return false;
	while (forma_tree_node_valid(tree, node)) {
		if (!tree->nodes[node].linked) return false;
		node = tree->nodes[node].parent;
	}
	return true;
}

/* Рекурсивно уничтожает subtree в post-order.
 *
 * Сначала уничтожаются все children, затем текущий widget. До вызова
 * concrete destructor node удаляется из ID index и возвращается в
 * free-list, то есть topology больше не содержит уничтожаемый объект.
 *
 * Detached-состояние не влияет на destruction: скрытый subtree остаётся
 * обычной частью topology и уничтожается целиком.
 *
 * S06: обход итеративный, глубина стека от глубины дерева не зависит.
 * Инвариант: уничтожается всегда узел, являющийся текущим first_child
 * своего parent (спуск всегда идёт в first_child, уничтожение сдвигает
 * first_child на next_sibling), поэтому unlink через parent.first_child
 * корректен. Для корня subtree unlink делает вызывающий remove_now, его
 * собственный next_sibling уже не принадлежит subtree и не используется.
 */
static void forma_tree_remove_subtree(FormaTree *tree, FormaNodeIndex node) {
	FormaNodeIndex current = node;
	while (current != FORMA_NODE_INVALID) {
		FormaNodeIndex first_child = tree->nodes[current].first_child;
		if (first_child != FORMA_NODE_INVALID) {
			current = first_child;
			continue;
		}

		FormaWidget *widget = tree->nodes[current].widget;
		FormaNodeIndex parent = tree->nodes[current].parent;
		FormaNodeIndex next_sibling = tree->nodes[current].next_sibling;
		bool is_root = current == node;

		FormaObjectId id = forma_object_id(&widget->object);
		(void)forma_idmap_remove(&tree->index, id);

		forma_tree_free_node(tree, current);
		tree->count--;

		/* Tree больше не содержит widget, поэтому ownership объекта
		 * окончательно завершается вызовом concrete destructor. */
		forma_widget_destroy_unchecked(widget);

		if (is_root) return;
		if (parent != FORMA_NODE_INVALID) {
			tree->nodes[parent].first_child = next_sibling;
			/* Уничтожение идёт по first_child: хвост parent исчерпан тогда и
			 * только тогда, когда у последнего освобождённого ребёнка нет
			 * следующего. */
			if (next_sibling == FORMA_NODE_INVALID) tree->nodes[parent].last_child = FORMA_NODE_INVALID;
		}
		current = next_sibling != FORMA_NODE_INVALID ? next_sibling : parent;
	}
}

/* Немедленно удаляет node из sibling chain и уничтожает весь subtree.
 *
 * Используется напрямую вне traversal и при flush deferred removals после
 * завершения внешнего traversal.
 */
static bool forma_tree_remove_now(FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree, node)) return false;

	/* A1: staged-верх (unlinked) не состоит ни в одной sibling chain —
	 * unlink не нужен, subtree уничтожается напрямую. */
	if (!tree->nodes[node].linked) {
		forma_tree_remove_subtree(tree, node);
		return true;
	}

	FormaNodeIndex parent = tree->nodes[node].parent;
	FormaNodeIndex *first_child = parent == FORMA_NODE_INVALID ? &tree->first_child : &tree->nodes[parent].first_child;
	FormaNodeIndex *last_child = parent == FORMA_NODE_INVALID ? &tree->last_child : &tree->nodes[parent].last_child;

	/* P01: снятие хвоста обязано обновить last_child, иначе следующий append
	 * повиснет на устаревшем хвосте. */
	bool was_tail = tree->nodes[node].next_sibling == FORMA_NODE_INVALID;

	if (*first_child == node) {
		*first_child = tree->nodes[node].next_sibling;
		if (was_tail) *last_child = FORMA_NODE_INVALID;
	} else {
		FormaNodeIndex sibling = *first_child;

		while (sibling != FORMA_NODE_INVALID && tree->nodes[sibling].next_sibling != node) sibling = tree->nodes[sibling].next_sibling;

		if (sibling == FORMA_NODE_INVALID) return false;
		tree->nodes[sibling].next_sibling = tree->nodes[node].next_sibling;
		if (was_tail) *last_child = sibling;
	}

	forma_measure_cache_topology_changed(tree, parent);
	forma_tree_remove_subtree(tree, node);
	return true;
}

static bool forma_tree_reserve_mutation(FormaTree *tree, FormaTreeMutation mutation) {
	if (tree->mutations_count == UINT32_MAX) return false;
	if (!forma_tree_reserve((void **)&tree->pending_mutations, &tree->mutations_capacity, tree->mutations_count + 1u, sizeof *tree->pending_mutations)) return false;
	tree->pending_mutations[tree->mutations_count++] = mutation;
	return true;
}

static ptrdiff_t forma_tree_find_pending_mutation(const FormaTree *tree, FormaObjectId id) {
	for (ptrdiff_t i=0;i<(ptrdiff_t)tree->mutations_count;i++) if (tree->pending_mutations[i].target_id==id) return i;
	return -1;
}

static bool forma_tree_id_pending_delete(const FormaTree *tree, FormaObjectId id) {
	ptrdiff_t index=forma_tree_find_pending_mutation(tree,id);
	return index>=0&&tree->pending_mutations[index].type==FORMA_TREE_MUTATION_DELETE;
}

/* Диагностика отложенных мутаций (STEP — только FULL). Коды value:
 * 1=delete, 2=reparent, 3=detach, 4=attach. QUEUED пишется ambient-контекстом
 * постановщика (op_id == 0); commit использует сохранённые в записи мутации
 * diag_op/diag_parent — постановка и применение остаются одной операцией
 * независимо от того, где и когда commit выполнен. */
static void forma_tree_diag_queued(FormaObjectId id, uint32_t code) {
	forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_TREE,
		FORMA_DIAG_REASON_TREE_MUTATION_QUEUED, (uint64_t)id, code);
}

static void forma_tree_diag_applied(const FormaTreeMutation *mutation, uint32_t code) {
	forma_diag_record(mutation->diag_op, mutation->diag_parent, FORMA_DIAG_KIND_STEP,
		FORMA_DIAG_CAT_TREE, FORMA_DIAG_REASON_TREE_MUTATION_APPLIED,
		(uint64_t)mutation->target_id, code);
}

static void forma_tree_diag_apply_failed(const FormaTreeMutation *mutation) {
	forma_diag_record(mutation->diag_op, mutation->diag_parent, FORMA_DIAG_KIND_ERROR,
		FORMA_DIAG_CAT_TREE, FORMA_DIAG_REASON_TREE_MUTATION_APPLY_FAILED,
		(uint64_t)mutation->target_id, 0);
}

bool forma_tree_is_pending_delete(const FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree,node)) return false;
	while (node!=FORMA_NODE_INVALID) {
		FormaWidget *widget=tree->nodes[node].widget;
		if (widget&&forma_tree_id_pending_delete(tree,forma_object_id(&widget->object))) return true;
		node=tree->nodes[node].parent;
	}
	return false;
}

/* S06: глубина node (root = 1), итеративно по parent-цепочке. */
static uint32_t forma_tree_depth_of(const FormaTree *tree, FormaNodeIndex node) {
	uint32_t depth = 0;
	while (node != FORMA_NODE_INVALID && forma_tree_node_valid(tree, node)) {
		depth++;
		node = tree->nodes[node].parent;
	}
	return depth;
}

/* Максимальная глубина внутри subtree (сам node = 1). OOM инъекции хука
 * резерва невозможны: собственный heap-буфер, отказ -> UINT32_MAX, вызывающий
 * код обязан отвергнуть перенос. */
static uint32_t forma_tree_subtree_height(const FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree, node)) return 0;

	typedef struct { FormaNodeIndex node; uint32_t depth; } HeightEntry;
	uint32_t capacity = 16, count = 0, height = 0;
	HeightEntry *stack = malloc(capacity * sizeof *stack);
	if (!stack) return UINT32_MAX;

	stack[count++] = (HeightEntry){node, 1};
	while (count) {
		HeightEntry entry = stack[--count];
		if (entry.depth > height) height = entry.depth;
		for (FormaNodeIndex child = tree->nodes[entry.node].first_child; child != FORMA_NODE_INVALID; child = tree->nodes[child].next_sibling) {
			if (count == capacity) {
				uint32_t grown = capacity * 2u;
				HeightEntry *bigger = realloc(stack, (size_t)grown * sizeof *stack);
				if (!bigger) {
					free(stack);
					return UINT32_MAX;
				}
				stack = bigger;
				capacity = grown;
			}
			stack[count++] = (HeightEntry){child, entry.depth + 1};
		}
	}
	free(stack);
	return height;
}

static bool forma_tree_queue_visibility(FormaTree *tree, FormaNodeIndex node, bool detached) {
	if (!forma_tree_node_valid(tree,node)||forma_tree_is_pending_delete(tree,node)) return false;
	FormaObjectId id=forma_object_id(&tree->nodes[node].widget->object);
	ptrdiff_t index=forma_tree_find_pending_mutation(tree,id);
	if (index>=0) {
		if (tree->pending_mutations[index].type==FORMA_TREE_MUTATION_DELETE) return false;
		tree->pending_mutations[index].detached=detached;
		return true;
	}
	FormaDiagOpCtx ctx=forma_diag_op_ctx();
	bool queued=forma_tree_reserve_mutation(tree,(FormaTreeMutation){
		.target_id=id,.type=FORMA_TREE_MUTATION_VISIBILITY,.detached=detached,
		.diag_op=ctx.op,.diag_parent=ctx.parent});
	if (queued) forma_tree_diag_queued(id,detached?3u:4u);
	return queued;
}

static bool forma_tree_queue_delete(FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree,node)) return false;
	if (forma_tree_is_pending_delete(tree,node)) return true;
	FormaObjectId id=forma_object_id(&tree->nodes[node].widget->object);
	ptrdiff_t index=forma_tree_find_pending_mutation(tree,id);
	if (index>=0) {
		FormaDiagOpCtx ctx=forma_diag_op_ctx();
		tree->pending_mutations[index].type=FORMA_TREE_MUTATION_DELETE;
		tree->pending_mutations[index].diag_op=ctx.op;
		tree->pending_mutations[index].diag_parent=ctx.parent;
		tree->deletes_pending++;
		forma_tree_diag_queued(id,1u);
		return true;
	}
	FormaDiagOpCtx ctx=forma_diag_op_ctx();
	bool queued=forma_tree_reserve_mutation(tree,(FormaTreeMutation){
		.target_id=id,.type=FORMA_TREE_MUTATION_DELETE,
		.diag_op=ctx.op,.diag_parent=ctx.parent});
	if (queued) {
		tree->deletes_pending++;
		forma_tree_diag_queued(id,1u);
	}
	return queued;
}

static bool forma_tree_queue_reparent(FormaTree *tree, FormaNodeIndex node, FormaNodeIndex parent) {
	if (!forma_tree_node_valid(tree,node)||forma_tree_is_pending_delete(tree,node)) return false;
	if (parent!=FORMA_NODE_INVALID) {
		if (!forma_tree_node_valid(tree,parent)||forma_tree_is_pending_delete(tree,parent)) return false;
		for (FormaNodeIndex walk=parent;walk!=FORMA_NODE_INVALID;walk=tree->nodes[walk].parent)
			if (walk==node) return false;
	}
	/* parent_id == 0 кодирует root forest: id==0 не выдаётся живым объектам. */
	FormaObjectId id=forma_object_id(&tree->nodes[node].widget->object);
	FormaObjectId parent_id=parent==FORMA_NODE_INVALID?0:forma_object_id(&tree->nodes[parent].widget->object);
	ptrdiff_t index=forma_tree_find_pending_mutation(tree,id);
	if (index>=0) {
		if (tree->pending_mutations[index].type==FORMA_TREE_MUTATION_DELETE) return false;
		FormaDiagOpCtx ctx=forma_diag_op_ctx();
		tree->pending_mutations[index].type=FORMA_TREE_MUTATION_REPARENT;
		tree->pending_mutations[index].parent_id=parent_id;
		tree->pending_mutations[index].diag_op=ctx.op;
		tree->pending_mutations[index].diag_parent=ctx.parent;
		forma_tree_diag_queued(id,2u);
		return true;
	}
	/* detached-снапшот: между очередью и commit собственный флаг node может
	 * менять только эта же запись, поэтому применённое в commit значение
	 * совпадает с текущим. */
	FormaDiagOpCtx ctx=forma_diag_op_ctx();
	bool queued=forma_tree_reserve_mutation(tree,(FormaTreeMutation){
		.target_id=id,.type=FORMA_TREE_MUTATION_REPARENT,.parent_id=parent_id,
		.detached=forma_tree_is_detached(tree,node),
		.diag_op=ctx.op,.diag_parent=ctx.parent});
	if (queued) forma_tree_diag_queued(id,2u);
	return queued;
}

static void forma_tree_commit_mutations(FormaTree *tree) {
	/* REPARENT обрабатывается первым: перемещение спасает node из subtree
	 * предка, queued на удаление в этом же кадре, независимо от порядка
	 * пользовательских вызовов. */
	for (ptrdiff_t i=0;i<(ptrdiff_t)tree->mutations_count;i++) {
		FormaTreeMutation mutation=tree->pending_mutations[i];
		if (mutation.type!=FORMA_TREE_MUTATION_REPARENT) continue;
		FormaNodeIndex node=forma_tree_find(tree,mutation.target_id);
		if (node==FORMA_NODE_INVALID) continue;
		FormaNodeIndex parent=FORMA_NODE_INVALID;
		if (mutation.parent_id) {
			parent=forma_tree_find(tree,mutation.parent_id);
			if (parent==FORMA_NODE_INVALID) continue;
		}
		if (forma_tree_reparent_now(tree,node,parent)) {
			tree->nodes[node].detached=mutation.detached;
			forma_tree_diag_applied(&mutation,2u);
		} else {
			forma_tree_diag_apply_failed(&mutation);
		}
	}
	for (ptrdiff_t i=0;i<(ptrdiff_t)tree->mutations_count;i++) {
		FormaTreeMutation mutation=tree->pending_mutations[i];
		if (mutation.type!=FORMA_TREE_MUTATION_DELETE) continue;
		FormaNodeIndex node=forma_tree_find(tree,mutation.target_id);
		if (node!=FORMA_NODE_INVALID) {
			if (forma_tree_remove_now(tree,node)) forma_tree_diag_applied(&mutation,1u);
			else forma_tree_diag_apply_failed(&mutation);
		}
	}
	for (ptrdiff_t i=0;i<(ptrdiff_t)tree->mutations_count;i++) {
		FormaTreeMutation mutation=tree->pending_mutations[i];
		if (mutation.type!=FORMA_TREE_MUTATION_VISIBILITY) continue;
		FormaNodeIndex node=forma_tree_find(tree,mutation.target_id);
		if (node!=FORMA_NODE_INVALID) {
			tree->nodes[node].detached=mutation.detached;
			forma_measure_cache_visibility_changed(tree,node);
			forma_tree_diag_applied(&mutation,mutation.detached?3u:4u);
		}
	}
	/* Очистка очереди не освобождает память: ёмкость сохраняется, аллокаций
	 * здесь нет, поэтому commit не может ни отказаться, ни что-либо испортить. */
	tree->mutations_count = 0;
	tree->deletes_pending = 0;
}

static void forma_tree_commit_if_safe(FormaTree *tree) {
	if (tree&&!tree->visit_depth&&!tree->mutation_scope_depth) forma_tree_commit_mutations(tree);
}

void forma_tree_mutation_scope_begin(FormaTree *tree) { if (tree) tree->mutation_scope_depth++; }

void forma_tree_mutation_scope_end(FormaTree *tree) {
	if (!tree||!tree->mutation_scope_depth) return;
	tree->mutation_scope_depth--;
	forma_tree_commit_if_safe(tree);
}

/*
 * Обходит один node и его descendants depth-first.
 *
 * Detached node полностью пропускается вместе со всем subtree. Pending-delete
 * node пропускается так же: логически удалённый виджет не получает enter/
 * children_begin/before_child/leave, не выполняет встроенных действий и не
 * регистрирует hit-регионы до физического освобождения. При этом detached-
 * флаги и мутации descendants не изменяются: скрытие распространяется вниз
 * только как следствие traversal topology.
 *
 * Порядок фаз для видимого node:
 *
 *   enter
 *   children_begin
 *   before_child + traversal(child) для каждого видимого child
 *   leave
 *
 * FORMA_SKIP_CHILDREN, возвращённый enter, сохраняет прежнюю семантику:
 * обработка node завершается немедленно. children_begin, before_child,
 * children и leave для такого node не вызываются.
 *
 * children_begin вызывается даже для node без видимых children. Благодаря
 * этому callback имеет стабильную семантику отдельной traversal-фазы и
 * concrete widget не обязан определять наличие children косвенно.
 *
 * Через пользовательские callbacks не сохраняются указатели на FormaTreeNode:
 * callback может выполнить attach и тем самым realloc'нуть tree->nodes.
 * Стабильным идентификатором текущего node остаётся FormaNodeIndex, а widget
 * живёт до завершения traversal благодаря deferred removal.
 */
static void forma_tree_visit_node(const FormaTree *tree, FormaNodeIndex node, const FormaTreeVisitor *visitor, void *userdata) {
	if (tree->nodes[node].detached) return;

	FormaWidget *widget = tree->nodes[node].widget;
	/* Локальной проверки достаточно: до этой точки все предки уже прошли
	 * такой же контроль, поэтому предковая pending-delete цепочка сюда не
	 * доходит. */
	if (widget&&forma_tree_id_pending_delete(tree,forma_object_id(&widget->object))) return;

	FormaVisitResult result = FORMA_VISIT_CHILDREN;

	if (visitor->enter) result = visitor->enter(widget, userdata);
	if (result == FORMA_SKIP_CHILDREN) return;

	if (visitor->children_begin) visitor->children_begin(widget, userdata);

	FormaNodeIndex child = tree->nodes[node].first_child;
	while (child != FORMA_NODE_INVALID) {
		FormaNodeIndex next = tree->nodes[child].next_sibling;

		FormaWidget *child_widget = tree->nodes[child].widget;
		/* Pending-delete child пропускается до before_child: слот для него не
		 * выталкивается, как и для detached, - геометрия совпадает с той, что
		 * возникнет после физического освобождения. */
		if (!tree->nodes[child].detached &&
			!(child_widget&&forma_tree_id_pending_delete(tree,forma_object_id(&child_widget->object)))) {
			if (visitor->before_child) visitor->before_child(widget, child_widget, userdata);
			forma_tree_visit_node(tree, child, visitor, userdata);
		}

		child = next;
	}

	if (visitor->leave) visitor->leave(widget, userdata);
}

/* Инициализирует пустой owning forest.
 *
 * Slot 0 создаётся сразу и никогда не используется под реальный node,
 * благодаря чему значение 0 можно использовать как FORMA_NODE_INVALID.
 * Единственный отказ — OOM первого блока: дерево остаётся полностью
 * обнулённым и непригодным для использования, caller обязан его выбросить.
 */
bool forma_tree_init(FormaTree *tree) {
	if (!tree) return false;

	*tree = (FormaTree){0};

	/* Slot 0 навсегда зарезервирован под FORMA_NODE_INVALID. */
	if (!forma_tree_reserve((void **)&tree->nodes, &tree->nodes_capacity, 1, sizeof *tree->nodes)) return false;
	tree->nodes[0] = (FormaTreeNode){0};
	tree->nodes_count = 1;

	return true;
}

/* Уничтожает дерево и все принадлежащие ему linked-поддеревья.
 *
 * Каждый root леса удаляется обычным immediate destruction path, поэтому
 * сохраняются post-order destruction и единая ownership-семантика.
 *
 * A1: staged-верхы (unlinked) не состоят в лесе — их узлы освобождаются
 * вместе с пулом; сами виджеты подчищает sweep window-owned после
 * forma_tree_destroy (destroy_unchecked → release no-op).
 *
 * Detached roots также уничтожаются: detached влияет только на участие
 * widget в layout/render, но не на его существование в tree.
 */
void forma_tree_destroy(FormaTree *tree) {
	if (!tree) return;

	while (tree->first_child != FORMA_NODE_INVALID) (void)forma_tree_remove_now(tree, tree->first_child);

	free(tree->pending_mutations);
	free(tree->nodes);
	forma_idmap_destroy(&tree->index);

	*tree = (FormaTree){0};
}

/* Прикрепляет unattached widget к tree.
 *
 * Успешный attach является точкой передачи ownership от caller к дереву.
 * Widget получает node только после прохождения всех предварительных
 * проверок и успешного выделения slot.
 *
 * Обе аллоцирующие операции - резерв index и резерв вектора nodes -
 * выполняются до изменения topology. Отказ возможен только из-за нехватки
 * памяти (или недостижимого в рантайме переполнения кодировки ключа), и он
 * оставляет дерево ровно таким, каким оно было: ни slots, ни sibling chain,
 * ни счётчики не меняются.
 *
 * A1: линковка готового staged-верх; узел и весь его subtree существуют от
 * init потомков, поэтому attach не аллоцирует и потомки не пересоздаются.
 */
FormaNodeIndex forma_tree_attach(FormaTree *tree, FormaWidget *widget, FormaNodeIndex parent) {
	if (!tree || !widget) return FORMA_NODE_INVALID;

	FormaObjectId id = forma_object_id(&widget->object);
	FormaNodeIndex node = id ? forma_tree_find(tree, id) : FORMA_NODE_INVALID;
	if (node == FORMA_NODE_INVALID) return FORMA_NODE_INVALID;
	if (parent != FORMA_NODE_INVALID && !forma_tree_node_valid(tree, parent)) return FORMA_NODE_INVALID;
	if (tree->nodes[node].linked) return FORMA_NODE_INVALID;

	/* Цикл отсекается подъёмом от нового parent: попадание в node означает,
	 * что parent лежит в поддереве node. Существенно для staged-поддеревьев:
	 * forma_widget_add разрешает линковать staged-верх под staged-потомка,
	 * чья parent-цепочка проходит через attach-уемый узел. */
	if (parent != FORMA_NODE_INVALID) {
		for (FormaNodeIndex walk = parent; walk != FORMA_NODE_INVALID; walk = tree->nodes[walk].parent)
			if (walk == node) return FORMA_NODE_INVALID;
	}

	/* S06: глубочайший узел линкуемого subtree встаёт на глубину
	 * depth(new parent) + height(subtree); граница та же, что и у reparent. */
	{
		uint32_t new_base = parent == FORMA_NODE_INVALID ? 0u : forma_tree_depth_of(tree, parent);
		uint32_t height = forma_tree_subtree_height(tree, node);
		if (height == UINT32_MAX || new_base + height > FORMA_TREE_MAX_DEPTH) return FORMA_NODE_INVALID;
	}

	tree->nodes[node].parent = parent;
	tree->nodes[node].next_sibling = FORMA_NODE_INVALID;
	tree->nodes[node].linked = true;
	tree->nodes[node].detached = false;

	FormaNodeIndex *first_child = parent == FORMA_NODE_INVALID ? &tree->first_child : &tree->nodes[parent].first_child;
	FormaNodeIndex *last_child = parent == FORMA_NODE_INVALID ? &tree->last_child : &tree->nodes[parent].last_child;

	if (*first_child == FORMA_NODE_INVALID) {
		*first_child = node;
	} else {
		tree->nodes[*last_child].next_sibling = node;
	}
	*last_child = node;

	/* Новая цепочка предков получила видимого child; линкованное поддерево
	 * могло накапливать нулевые записи прямыми measure в staged-состоянии. */
	forma_measure_cache_visibility_changed(tree, node);
	return node;
}

/* Переставляет node внутри его sibling chain (children parent либо root
 * forest). Parent и subtree не изменяются. См. FormaTreeSiblingPos в
 * forma_tree_internal.h за семантикой позиций. */
bool forma_tree_reorder(FormaTree *tree, FormaNodeIndex node, FormaTreeSiblingPos pos) {
	if (!forma_tree_node_valid(tree, node)) return false;

	FormaNodeIndex parent = tree->nodes[node].parent;
	FormaNodeIndex *head = parent == FORMA_NODE_INVALID ? &tree->first_child : &tree->nodes[parent].first_child;
	FormaNodeIndex *last_child = parent == FORMA_NODE_INVALID ? &tree->last_child : &tree->nodes[parent].last_child;
	bool was_tail = tree->nodes[node].next_sibling == FORMA_NODE_INVALID;

	/* prev - предыдущий sibling node в chain (FORMA_NODE_INVALID для головы). */
	FormaNodeIndex prev = FORMA_NODE_INVALID;
	if (*head != node) {
		prev = *head;
		while (prev != FORMA_NODE_INVALID && tree->nodes[prev].next_sibling != node) prev = tree->nodes[prev].next_sibling;
		if (prev == FORMA_NODE_INVALID) return false;
	}

	if (pos == FORMA_TREE_SIBLING_PREV) {
		if (prev == FORMA_NODE_INVALID) return true;
		FormaNodeIndex before = FORMA_NODE_INVALID;
		if (*head != prev) {
			before = *head;
			while (tree->nodes[before].next_sibling != prev) before = tree->nodes[before].next_sibling;
		}
		if (before == FORMA_NODE_INVALID) *head = node; else tree->nodes[before].next_sibling = node;
		tree->nodes[prev].next_sibling = tree->nodes[node].next_sibling;
		tree->nodes[node].next_sibling = prev;
		if (was_tail) *last_child = prev;
		return true;
	}

	if (pos == FORMA_TREE_SIBLING_NEXT) {
		FormaNodeIndex next = tree->nodes[node].next_sibling;
		if (next == FORMA_NODE_INVALID) return true;
		if (prev == FORMA_NODE_INVALID) *head = next; else tree->nodes[prev].next_sibling = next;
		tree->nodes[node].next_sibling = tree->nodes[next].next_sibling;
		tree->nodes[next].next_sibling = node;
		/* node стал хвостом <=> старый next был хвостом. */
		if (tree->nodes[node].next_sibling == FORMA_NODE_INVALID) *last_child = node;
		return true;
	}

	/* FIRST / LAST: unlink node из chain, затем вставка в голову либо хвост. */
	if (prev == FORMA_NODE_INVALID) *head = tree->nodes[node].next_sibling;
	else tree->nodes[prev].next_sibling = tree->nodes[node].next_sibling;
	if (was_tail) *last_child = prev == FORMA_NODE_INVALID ? FORMA_NODE_INVALID : prev;

	if (pos == FORMA_TREE_SIBLING_FIRST) {
		tree->nodes[node].next_sibling = *head;
		*head = node;
		/* node был единственным ребёнком: после вставки он же и хвост. */
		if (tree->nodes[node].next_sibling == FORMA_NODE_INVALID) *last_child = node;
		return true;
	}

	tree->nodes[node].next_sibling = FORMA_NODE_INVALID;
	if (*head == FORMA_NODE_INVALID) {
		*head = node;
	} else {
		tree->nodes[*last_child].next_sibling = node;
	}
	*last_child = node;
	return true;
}

/* Перемещает node со всем subtree под нового parent либо в root forest.
 *
 * unlink из текущей sibling chain и append в хвост новой; parent, собственный
 * detached-флаг и descendants не меняются. Цикл отсекается подъёмом от
 * нового parent: попадание в node означает, что новый parent лежит в
 * поддереве node.
 */
bool forma_tree_reparent_now(FormaTree *tree, FormaNodeIndex node, FormaNodeIndex parent) {
	if (!forma_tree_node_valid(tree,node)) return false;
	if (parent!=FORMA_NODE_INVALID) {
		if (!forma_tree_node_valid(tree,parent)) return false;
		for (FormaNodeIndex walk=parent;walk!=FORMA_NODE_INVALID;walk=tree->nodes[walk].parent)
			if (walk==node) return false;
	}

	/* S06: глубочайший узел переносимого subtree встаёт на глубину
	 * depth(new parent) + height(subtree); граница та же, что и у attach. */
	{
		uint32_t new_base = parent == FORMA_NODE_INVALID ? 0u : forma_tree_depth_of(tree, parent);
		uint32_t height = forma_tree_subtree_height(tree, node);
		if (height == UINT32_MAX || new_base + height > FORMA_TREE_MAX_DEPTH) return false;
	}

	/* A1: unlinked узел (staged-верх) не состоит в sibling chain — unlink
	 * не нужен, линкуется напрямую; linked становится true. */
	FormaNodeIndex old_parent = tree->nodes[node].linked ? tree->nodes[node].parent : FORMA_NODE_INVALID;
	if (tree->nodes[node].linked) {
		FormaNodeIndex *old_head=old_parent==FORMA_NODE_INVALID?&tree->first_child:&tree->nodes[old_parent].first_child;
		FormaNodeIndex *old_last=old_parent==FORMA_NODE_INVALID?&tree->last_child:&tree->nodes[old_parent].last_child;
		bool was_tail=tree->nodes[node].next_sibling==FORMA_NODE_INVALID;

		if (*old_head==node) {
			*old_head=tree->nodes[node].next_sibling;
			if (was_tail) *old_last=FORMA_NODE_INVALID;
		} else {
			FormaNodeIndex sibling=*old_head;
			while (sibling!=FORMA_NODE_INVALID&&tree->nodes[sibling].next_sibling!=node) sibling=tree->nodes[sibling].next_sibling;
			if (sibling==FORMA_NODE_INVALID) return false;
			tree->nodes[sibling].next_sibling=tree->nodes[node].next_sibling;
			if (was_tail) *old_last=sibling;
		}
	}

	tree->nodes[node].parent=parent;
	tree->nodes[node].next_sibling=FORMA_NODE_INVALID;
	tree->nodes[node].linked=true;

	FormaNodeIndex *new_head=parent==FORMA_NODE_INVALID?&tree->first_child:&tree->nodes[parent].first_child;
	FormaNodeIndex *new_last=parent==FORMA_NODE_INVALID?&tree->last_child:&tree->nodes[parent].last_child;
	if (*new_head==FORMA_NODE_INVALID) {
		*new_head=node;
	} else {
		tree->nodes[*new_last].next_sibling=node;
	}
	*new_last=node;

	/* Обе chain изменили layout-набор: новая (child добавлен) — через node,
	 * старая (child удалён) — через old_parent (linked-случай). */
	forma_measure_cache_topology_changed(tree, node);
	if (old_parent != FORMA_NODE_INVALID) forma_measure_cache_topology_changed(tree, old_parent);
	return true;
}

/* Скрывает node вместе с его subtree без изменения topology.
 *
 * Меняется только собственный detached-флаг указанного node. Children
 * становятся фактически невидимыми через ancestor, но их собственные
 * detached-флаги остаются неизменными.
 */
bool forma_tree_detach(FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree, node)) return false;
	tree->nodes[node].detached = true;
	/* Видимость subtree изменилась: cached measure предков, агрегирующих
	 * набор видимых children, устаревает; записи поддерева — из-за нулевых
	 * measure скрытых потомков. */
	forma_measure_cache_visibility_changed(tree, node);
	return true;
}

/* Возвращает ранее detached node.
 *
 * Меняется только собственный detached-флаг указанного node. Если какой-либо
 * ancestor остаётся detached, node всё равно остаётся фактически невидимым.
 * Собственные detached-флаги children не изменяются.
 */
bool forma_tree_attach_node(FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree, node)) return false;
	tree->nodes[node].detached = false;
	forma_measure_cache_visibility_changed(tree, node);
	return true;
}

/* Проверяет только собственный detached-флаг node. */
bool forma_tree_request_detach(FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree,node)) return false;
	if (!tree->visit_depth&&!tree->mutation_scope_depth) return forma_tree_detach(tree,node);
	return forma_tree_queue_visibility(tree,node,true);
}

bool forma_tree_request_attach(FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree,node)) return false;
	if (!tree->visit_depth&&!tree->mutation_scope_depth) return forma_tree_attach_node(tree,node);
	return forma_tree_queue_visibility(tree,node,false);
}

/* Перемещение node под нового parent: вне traversal и mutation scope -
 * немедленно, иначе - очередь с commit после завершения внешнего прохода. */
bool forma_tree_request_reparent(FormaTree *tree, FormaNodeIndex node, FormaNodeIndex parent) {
	if (!forma_tree_node_valid(tree,node)) return false;
	if (parent!=FORMA_NODE_INVALID&&!forma_tree_node_valid(tree,parent)) return false;
	if (!tree->visit_depth&&!tree->mutation_scope_depth) return forma_tree_reparent_now(tree,node,parent);
	return forma_tree_queue_reparent(tree,node,parent);
}

bool forma_tree_is_detached(const FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree, node)) return false;
	return tree->nodes[node].detached;
}

/* Проверяет фактическую видимость node с учётом всех ancestors.
 *
 * A1: node видим только если он линкован в active topology (linked == true
 * у него самого и всей цепочки parents) и detached-флаги всей цепочки
 * сброшены. Staged-узлы (unlinked верх и его subtree) невидимы.
 */
bool forma_tree_is_visible(const FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree, node)) return false;

	while (node != FORMA_NODE_INVALID) {
		if (!forma_tree_node_valid(tree, node) || !tree->nodes[node].linked || tree->nodes[node].detached) return false;
		node = tree->nodes[node].parent;
	}

	return true;
}

/* Удаляет node и весь его subtree.
 *
 * Вне traversal удаление выполняется немедленно. Во время traversal
 * destruction откладывается до завершения самого внешнего обхода, чтобы
 * callbacks могли безопасно удалить текущий widget, ancestor или sibling.
 */
bool forma_tree_remove(FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree,node)) return false;
	if (!tree->visit_depth&&!tree->mutation_scope_depth) return forma_tree_remove_now(tree,node);
	return forma_tree_queue_delete(tree,node);
}

/* Находит node по стабильному ObjectId через внутреннюю карту индекса. */
FormaNodeIndex forma_tree_find(const FormaTree *tree, FormaObjectId id) {
	uintptr_t node = 0;
	if (!tree || !forma_idmap_get(&tree->index, id, &node)) return FORMA_NODE_INVALID;
	return (FormaNodeIndex)node;
}

/* Возвращает первый root forest независимо от detached-состояния. */
FormaNodeIndex forma_tree_first(const FormaTree *tree) { return tree ? tree->first_child : FORMA_NODE_INVALID; }

/* Возвращает parent node либо FORMA_NODE_INVALID для root/invalid node. */
FormaNodeIndex forma_tree_parent(const FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree, node)) return FORMA_NODE_INVALID;
	return tree->nodes[node].parent;
}

/* Возвращает первого child указанного node независимо от detached-состояния. */
FormaNodeIndex forma_tree_first_child(const FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree, node)) return FORMA_NODE_INVALID;
	return tree->nodes[node].first_child;
}

/* Возвращает следующего sibling указанного node независимо от detached-состояния. */
FormaNodeIndex forma_tree_next_sibling(const FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree, node)) return FORMA_NODE_INVALID;
	return tree->nodes[node].next_sibling;
}

/* Возвращает widget, принадлежащий указанному node.
 *
 * Наружу не передаётся FormaTreeNode *, поэтому caller не может случайно
 * изменить topology, ownership links или внутренний storage дерева.
 *
 * Detached node остаётся обычным существующим node, поэтому widget для него
 * возвращается так же, как для видимого.
 */
FormaWidget *forma_tree_widget(const FormaTree *tree, FormaNodeIndex node) {
	if (!forma_tree_node_valid(tree, node)) return NULL;
	return tree->nodes[node].widget;
}

/*
 * Выполняет depth-first traversal одного node и его descendants.
 *
 * Фактически скрытый node не обходится. Проверка ancestors нужна здесь,
 * поскольку caller может напрямую запросить traversal child скрытого parent,
 * минуя обычный traversal от root.
 *
 * Siblings node намеренно не обходятся: caller полностью контролирует,
 * когда должен начаться traversal следующего sibling.
 */
void forma_tree_visit_subtree(FormaTree *tree, FormaNodeIndex node, const FormaTreeVisitor *visitor, void *userdata) {
	if (!tree || !visitor || !forma_tree_node_valid(tree, node) || !forma_tree_is_visible(tree, node)) return;

	tree->visit_depth++;
	forma_tree_visit_node(tree, node, visitor, userdata);
	tree->visit_depth--;

	forma_tree_commit_if_safe(tree);
}