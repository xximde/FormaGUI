#include <stdlib.h>
#include <string.h>

#include <forma/forma_screen.h>

#include "core/screen/forma_screen_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"

#include "core/forma_internal.h"

static FormaScreenEntry *forma_screen_manager_find(const FormaScreenManager *manager, const char *name) {
	if (!manager || !name || !*name) return NULL;
	for (FormaScreenEntry *entry = manager->screens_head; entry; entry = entry->next)
		if (strcmp(entry->name, name) == 0) return entry;
	return NULL;
}

static FormaScreenEntry *forma_screen_manager_find_root(const FormaScreenManager *manager, FormaObjectId id) {
	if (!manager || !id) return NULL;
	for (FormaScreenEntry *entry = manager->screens_head; entry; entry = entry->next)
		if (entry->root_id == id) return entry;
	return NULL;
}

static void forma_screen_manager_register_owner(FormaWindow *window, FormaScreenManager *manager) {
	manager->owner_prev = window->screen_managers_tail;
	if (window->screen_managers_tail) window->screen_managers_tail->owner_next = manager;
	else window->screen_managers_head = manager;
	window->screen_managers_tail = manager;
}

static void forma_screen_manager_unregister_owner(FormaScreenManager *manager) {
	FormaWindow *window = manager->window;
	if (manager->owner_prev) manager->owner_prev->owner_next = manager->owner_next;
	else window->screen_managers_head = manager->owner_next;
	if (manager->owner_next) manager->owner_next->owner_prev = manager->owner_prev;
	else window->screen_managers_tail = manager->owner_prev;
}

static bool forma_screen_manager_same_parent(const FormaScreenManager *manager, FormaNodeIndex node) {
	if (!manager->screens_head) return true;
	FormaTree *tree = &manager->window->tree;
	FormaNodeIndex parent = forma_tree_parent(tree, node);
	/* LAY-30: сравниваем с КАЖДЫМ живым screen-узлом: проверка только
	 * головы пропускала страницу под другим родителем при >=2 записях.
	 * Мёртвый id (дерево рассинхронизировано разрушением виджета) не
	 * блокирует регистрацию — он не является экраном до reconcile. */
	for (FormaScreenEntry *entry = manager->screens_head; entry; entry = entry->next) {
		FormaNodeIndex existing = forma_tree_find(tree, entry->root_id);
		if (existing == FORMA_NODE_INVALID) continue;
		if (forma_tree_parent(tree, existing) != parent) return false;
	}
	return true;
}

static bool forma_screen_manager_contiguous_with(const FormaScreenManager *manager, FormaNodeIndex node) {
	if (!manager->screens_head) return true;
	FormaTree *tree = &manager->window->tree;
	FormaNodeIndex parent = forma_tree_parent(tree, node);
	FormaNodeIndex current = parent == FORMA_NODE_INVALID ? forma_tree_first(tree) : forma_tree_first_child(tree, parent);
	bool inside = false;
	bool gap = false;
	while (current != FORMA_NODE_INVALID) {
		FormaWidget *widget = forma_tree_widget(tree, current);
		FormaObjectId id = widget ? forma_object_id(&widget->object) : 0;
		bool member = current == node || forma_screen_manager_find_root(manager, id) != NULL;
		if (member) {
			if (gap) return false;
			inside = true;
		} else if (inside) gap = true;
		current = forma_tree_next_sibling(tree, current);
	}
	return true;
}

static bool forma_screen_manager_switch_now(FormaScreenManager *manager, FormaObjectId target_id) {
	if (!manager || !manager->window || !target_id || !forma_screen_manager_find_root(manager, target_id)) return false;
	FormaTree *tree = &manager->window->tree;
	FormaNodeIndex target = forma_tree_find(tree, target_id);
	if (target == FORMA_NODE_INVALID) return false;
	if (manager->active_root_id == target_id) {
		/* LAY-30: id совпадает, но узел могли отцепить в обход менеджера
		 * (ручной detach/разрушение пережившее on_widget_destroy). Без
		 * reconcile ранний возврат оставлял экран невидимым при active. */
		if (forma_tree_node_active(tree, target)) return true;
		return forma_tree_attach_node(tree, target);
	}
	/* LAY-29: detach+attach — атомарная пара; без mutation scope отложенные
	 * освобождения дерева могли вклиниться между ними из callback'а. */
	forma_tree_mutation_scope_begin(tree);
	FormaNodeIndex active = forma_tree_find(tree, manager->active_root_id);
	bool ok = true;
	if (active != FORMA_NODE_INVALID && !forma_tree_detach(tree, active)) ok = false;
	if (ok && !forma_tree_attach_node(tree, target)) {
		if (active != FORMA_NODE_INVALID) (void)forma_tree_attach_node(tree, active);
		ok = false;
	}
	forma_tree_mutation_scope_end(tree);
	if (ok) manager->active_root_id = target_id;
	return ok;
}

static void forma_screen_manager_release_entries(FormaScreenManager *manager) {
	FormaScreenEntry *entry = manager->screens_head;
	while (entry) {
		FormaScreenEntry *next = entry->next;
		free(entry->name);
		free(entry);
		entry = next;
	}
	manager->screens_head = NULL;
	manager->screens_tail = NULL;
}

static void forma_screen_manager_remove_entry(FormaScreenManager *manager, FormaScreenEntry *entry, FormaScreenEntry *previous, bool restore_visibility) {
	FormaTree *tree = &manager->window->tree;
	bool was_active = manager->active_root_id == entry->root_id;
	FormaObjectId replacement = entry->next ? entry->next->root_id : previous ? previous->root_id : 0;
	/* LAY-29: возврат видимости удалённой страницы и выбор замены — одна
	 * атомарная последовательность; callback-мутации дерева не вправе
	 * вклиниться между снятием active-флага и переключением. */
	forma_tree_mutation_scope_begin(tree);
	if (previous) previous->next = entry->next;
	else manager->screens_head = entry->next;
	if (manager->screens_tail == entry) manager->screens_tail = previous;
	if (manager->pending_root_id == entry->root_id) { manager->pending_root_id = 0; manager->switch_pending = false; }
	if (was_active) manager->active_root_id = 0;
	if (restore_visibility) {
		FormaNodeIndex node = forma_tree_find(tree, entry->root_id);
		if (node != FORMA_NODE_INVALID) (void)forma_tree_attach_node(tree, node);
	}
	free(entry->name);
	free(entry);
	if (was_active && replacement) (void)forma_screen_manager_switch_now(manager, replacement);
	forma_tree_mutation_scope_end(tree);
}

FormaScreenManager *forma_screen_manager_create(FormaWindow *window) {
	FORMA_THREAD_REJECT(NULL);
	if (!window || window->render_depth || window->destroy_pending) return NULL;
	FormaScreenManager *manager = calloc(1, sizeof(*manager));
	if (!manager) return NULL;
	manager->window = window;
	forma_screen_manager_register_owner(window, manager);
	return manager;
}

bool forma_screen_manager_destroy(FormaScreenManager *manager) {
	FORMA_THREAD_REJECT(false);
	if (!manager || !manager->window || manager->window->render_depth || manager->window->destroy_pending) return false;
	FormaTree *tree = &manager->window->tree;
	forma_tree_mutation_scope_begin(tree); /* LAY-29: возврат всех страниц — одна атомарная серия */
	for (FormaScreenEntry *entry = manager->screens_head; entry; entry = entry->next) {
		FormaNodeIndex node = forma_tree_find(tree, entry->root_id);
		if (node != FORMA_NODE_INVALID) (void)forma_tree_attach_node(tree, node);
	}
	forma_tree_mutation_scope_end(tree);
	forma_screen_manager_unregister_owner(manager);
	forma_screen_manager_release_entries(manager);
	free(manager);
	return true;
}

bool forma_screen_manager_register(FormaScreenManager *manager, const char *name, FormaWidget *layout_root) {
	FORMA_THREAD_REJECT(false);
	if (!manager || !manager->window || !name || !*name || !layout_root) return false;
	FormaWindow *window = manager->window;
	if (window->render_depth || window->destroy_pending || layout_root->window != window) return false;
	if (!forma_widget_has_capability(layout_root, FORMA_WIDGET_CAP_LAYOUT_ROOT) || forma_screen_manager_find(manager, name)) return false;
	FormaObjectId id = forma_object_id(&layout_root->object);
	if (!id || window->root_id == id || forma_screen_manager_owns_root(window, id)) return false;
	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, id);
	/* A1: screen-корень обязан состоять в active topology; staged-верх и
	 * linked-узел недостижимого staged-дерева отклоняются. Проверка linked
	 * пропускала первый screen: без существующих страниц same_parent/
	 * contiguous не проверяются, и member недостижимого staged-дерева
	 * регистрировался в manager, оставаясь невидимым. */
	if (node == FORMA_NODE_INVALID || !forma_tree_node_active(tree, node) ||
		!forma_screen_manager_same_parent(manager, node) || !forma_screen_manager_contiguous_with(manager, node)) return false;
	FormaScreenEntry *entry = calloc(1, sizeof(*entry));
	if (!entry) return false;
	size_t name_length = strlen(name) + 1;
	entry->name = malloc(name_length);
	if (!entry->name) { free(entry); return false; }
	memcpy(entry->name, name, name_length);
	entry->root_id = id;
	if (manager->screens_tail) manager->screens_tail->next = entry;
	else manager->screens_head = entry;
	manager->screens_tail = entry;
	/* LAY-29: активация первой страницы и спрята остальных — одна атомарная
	 * пара attach/detach; отложенные освобождения дерева не вправе
	 * вклиниться между регистрацией записи и её видимым состоянием. */
	forma_tree_mutation_scope_begin(tree);
	bool ok;
	if (!manager->active_root_id) {
		ok = forma_tree_attach_node(tree, node);
		if (ok) manager->active_root_id = id;
	} else {
		ok = forma_tree_detach(tree, node);
	}
	forma_tree_mutation_scope_end(tree);
	if (!ok) goto rollback;
	return true;
rollback:
	if (manager->screens_head == entry) manager->screens_head = NULL;
	else {
		FormaScreenEntry *previous = manager->screens_head;
		while (previous && previous->next != entry) previous = previous->next;
		if (previous) previous->next = NULL;
	}
	manager->screens_tail = manager->screens_head;
	while (manager->screens_tail && manager->screens_tail->next) manager->screens_tail = manager->screens_tail->next;
	free(entry->name);
	free(entry);
	return false;
}

bool forma_screen_manager_unregister(FormaScreenManager *manager, const char *name) {
	FORMA_THREAD_REJECT(false);
	if (!manager || !manager->window || !name || !*name || manager->window->render_depth || manager->window->destroy_pending) return false;
	FormaScreenEntry *previous = NULL;
	FormaScreenEntry *entry = manager->screens_head;
	while (entry && strcmp(entry->name, name) != 0) { previous = entry; entry = entry->next; }
	if (!entry) return false;
	forma_screen_manager_remove_entry(manager, entry, previous, true);
	return true;
}

bool forma_screen_manager_switch(FormaScreenManager *manager, const char *name) {
	FORMA_THREAD_REJECT(false);
	if (!manager || !manager->window || !name || !*name || manager->window->destroy_pending) return false;
	FormaScreenEntry *entry = forma_screen_manager_find(manager, name);
	if (!entry) return false;
	if (manager->window->render_depth || manager->window->event_core.dispatching) {
		/* LAY-29: switch из callback'а внутри dispatch (клик → активация
		 * экрана) переносится на commit_pending_all после кадра — прямая
		 * мутация дерева во время обхода событий недопустима. Возврат
		 * true = «запланировано», как уже принято для render_depth. */
		manager->pending_root_id = entry->root_id;
		manager->switch_pending = true;
		return true;
	}
	return forma_screen_manager_switch_now(manager, entry->root_id);
}

const char *forma_screen_manager_get_active(const FormaScreenManager *manager) {
	FORMA_THREAD_REJECT(NULL);
	if (!manager || !manager->active_root_id) return NULL;
	FormaScreenEntry *entry = forma_screen_manager_find_root(manager, manager->active_root_id);
	return entry ? entry->name : NULL;
}

bool forma_screen_manager_owns_root(const FormaWindow *window, FormaObjectId id) {
	if (!window || !id) return false;
	for (FormaScreenManager *manager = window->screen_managers_head; manager; manager = manager->owner_next)
		if (forma_screen_manager_find_root(manager, id)) return true;
	return false;
}

void forma_screen_manager_on_widget_destroy(FormaWindow *window, FormaObjectId id) {
	if (!window || !id) return;
	for (FormaScreenManager *manager = window->screen_managers_head; manager; manager = manager->owner_next) {
		FormaScreenEntry *previous = NULL;
		FormaScreenEntry *entry = manager->screens_head;
		while (entry && entry->root_id != id) { previous = entry; entry = entry->next; }
		if (!entry) continue;
		forma_screen_manager_remove_entry(manager, entry, previous, false);
		return;
	}
}

void forma_screen_manager_commit_pending_all(FormaWindow *window) {
	if (!window || window->destroy_pending) return;
	for (FormaScreenManager *manager = window->screen_managers_head; manager; manager = manager->owner_next) {
		if (!manager->switch_pending) continue;
		FormaObjectId target_id = manager->pending_root_id;
		manager->pending_root_id = 0;
		manager->switch_pending = false;
		if (target_id && forma_screen_manager_find_root(manager, target_id)) (void)forma_screen_manager_switch_now(manager, target_id);
	}
}

void forma_screen_manager_destroy_all(FormaWindow *window) {
	if (!window) return;
	FormaScreenManager *manager = window->screen_managers_head;
	while (manager) {
		FormaScreenManager *next = manager->owner_next;
		forma_screen_manager_release_entries(manager);
		free(manager);
		manager = next;
	}
	window->screen_managers_head = NULL;
	window->screen_managers_tail = NULL;
}
