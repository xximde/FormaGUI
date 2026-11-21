
#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <forma/forma_widget.h>

#include "core/forma_internal.h"
#include "core/diag/forma_diag_internal.h"
#include "core/forma_namemap.h"
#include "core/forma_validate_internal.h"
#include "core/components/popup/forma_popup_internal.h"
#include "core/components/tooltip/forma_tooltip_internal.h"
#include "core/resources/forma_font_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/screen/forma_screen_internal.h"
#include "core/tree/forma_tree_internal.h"
#include "core/window/forma_window_internal.h"
#include "platform/platform.h"

static void forma_widget_register(FormaWidget *widget) {
	FormaWindow *window = widget->window;

	widget->owner_prev = NULL;
	widget->owner_next = window->widgets_head;
	if (window->widgets_head) window->widgets_head->owner_prev = widget;
	window->widgets_head = widget;
}

static void forma_widget_unregister(FormaWidget *widget) {
	FormaWindow *window = widget->window;

	if (widget->owner_prev) widget->owner_prev->owner_next = widget->owner_next;
	else window->widgets_head = widget->owner_next;

	if (widget->owner_next) widget->owner_next->owner_prev = widget->owner_prev;

	widget->owner_prev = NULL;
	widget->owner_next = NULL;
}

/*
 * Эффективный шрифт виджета: собственный font либо default font Window,
 * при заданном font_size — size-вариант базового из кэша Window. Вариант
 * ищется без создания: отсутствующий (не загружен / создание отложено)
 * означает деградацию к базовому шрифту на этот проход measure/render.
 */
static FormaFont *forma_widget_effective_font(const FormaWidget *widget) {
	FormaFont *font = widget->font ? widget->font : widget->window->font;
	if (font && widget->font_size > 0.0f) {
		FormaFont *variant = forma_font_variant_lookup(widget->window, font, widget->font_size);
		if (variant) font = variant;
	}
	return font;
}

static bool forma_widget_apply_font(FormaWidget *widget) {
	if (!widget || !widget->window || !widget->window->platform) return false;

	FormaFont *font = forma_widget_effective_font(widget);
	return forma_platform_font_set(widget->window->platform, font ? font->platform : NULL);
}

/* Локальный record-хелпер структурных отказов: reason + FormaDiagCause в
 * value, obj — виджет-контекст. Успешные операции не записываются (ERRORS). */
static void forma_widget_diag_fail(FormaDiagReason reason, FormaDiagCause cause,
	uint64_t object_id) {
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TREE, reason,
		object_id, (uint32_t)cause);
}

bool forma_widget_init(FormaWidget *widget, FormaWindow *window, const FormaWidgetClass *klass) {
	if (!widget || !window || !klass || !klass->destroy || window->destroy_pending) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_INIT_FAILED,
			window && window->destroy_pending ? FORMA_DIAG_CAUSE_LIFECYCLE
				: FORMA_DIAG_CAUSE_INVALID_ARGS, 0);
		return false;
	}
	if (!forma_object_init(&widget->object)) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_INIT_FAILED,
			FORMA_DIAG_CAUSE_OBJECT_ID, 0);
		return false;
	}

	/* A1: узел дерева рождается вместе с виджетом и живёт ровно столько же.
	 * Виджет сразу существует в дереве как staged-верх (unlinked); включение
	 * в активную topology выполняет forma_tree_attach. OOM здесь оставляет
	 * объект без частичной регистрации: idmap_reserve идёт до выделения
	 * slot, отказ put возвращает slot в free-list. */
	{
		FormaNodeIndex registered;
		if (!forma_tree_register_widget(&window->tree, widget, &registered)) {
			forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_INIT_FAILED,
				FORMA_DIAG_CAUSE_OOM, forma_object_id(&widget->object));
			return false;
		}
	}

	widget->window = window;
	widget->klass = klass;
	widget->layout = (FormaLayout){
		.width = forma_size_auto(),
		.height = forma_size_auto()
	};
	widget->position_x = (FormaPos){0};
	widget->position_y = (FormaPos){0};
	widget->min_width = (FormaMetric){0};
	widget->max_width = (FormaMetric){0};
	widget->min_height = (FormaMetric){0};
	widget->max_height = (FormaMetric){0};
	widget->background = (FormaColor){0};
	widget->radius = 0.0f;
	widget->font = NULL;
	widget->font_size = 0.0f;
	widget->draggable = false;
	widget->name = NULL;
	widget->tooltip = NULL;
	widget->weight = 1.0f;
	widget->pivot_x = 0.0f;
	widget->pivot_y = 0.0f;
	widget->bounds_valid = false;
	widget->bounds_frame = 0;
	widget->bounds_x = 0.0f;
	widget->bounds_y = 0.0f;
	widget->bounds_w = 0.0f;
	widget->bounds_h = 0.0f;
	widget->owner_prev = NULL;
	widget->owner_next = NULL;

	forma_widget_register(widget);
	return true;
}

/*
 * Валидность пользовательского имени widget: непустая строка из ASCII
 * строчных букв, цифр и '_'. NULL недопустим как имя, но разрешён как
 * признак отсутствия имени в API.
 */
bool forma_widget_name_valid(const char *name) {
	if (!name || !*name) return false;
	for (const unsigned char *p = (const unsigned char *)name; *p; ++p)
		if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || (*p == '_'))) return false;
	return true;
}

/*
 * Stage-фаза смены имени: все отказы (формат, дубликат, OOM копии, OOM
 * резерва индекса) происходят здесь, до каких-либо изменений. NULL
 * означает "не менять имя" (семантика config-полей); имя widget,
 * совпадающее с новым, — no-op. Индекс Window содержательно не
 * модифицируется: reserve может перестроировать блок, но набор записей
 * остаётся прежним.
 *
 * Зарезервированный slot расходуется парным commit, поэтому тот не
 * аллоцирует. Между stage и commit в индекс не вставляется других
 * имён — все пути create/set_name делают это соседним вызовом.
 */
bool forma_widget_name_stage(FormaWidget *widget, const char *name, char **staged) {
	*staged = NULL;
	if (!widget || !widget->window || widget->window->destroy_pending) return false;
	if (!name) return true;
	if (!forma_widget_name_valid(name)) return false;
	if (widget->name && strcmp(widget->name, name) == 0) return true;

	uintptr_t owner = 0;
	if (forma_namemap_get(&widget->window->name_index, name, &owner) && (FormaWidget *)owner != widget) return false;

	size_t size = strlen(name) + 1;
	char *copy = malloc(size);
	if (!copy) return false;
	if (!forma_namemap_reserve(&widget->window->name_index, 1)) {
		free(copy);
		return false;
	}
	memcpy(copy, name, size);
	*staged = copy;
	return true;
}

/*
 * Commit-фаза: применяет подготовленную копию. Памяти не просит - slot
 * зарезервирован в stage. Новый ключ вставляется до удаления старой записи,
 * поэтому в индексе в любой момент указывают только на живые буферы.
 *
 * Отказ вставки возможен лишь при нарушении контракта двух фаз (между
 * stage и commit в индекс вставлено другое имя): тогда имя просто не
 * применяется, а согласованность индекса и widget сохраняется.
 */
void forma_widget_name_commit(FormaWidget *widget, char *staged) {
	if (!widget || !widget->window || !staged) return;

	if (!forma_namemap_insert(&widget->window->name_index, staged, (uintptr_t)widget)) {
		free(staged);
		return;
	}
	if (widget->name) {
		(void)forma_namemap_remove(&widget->window->name_index, widget->name);
		free(widget->name);
	}
	widget->name = staged;
}

/*
 * Снимает имя widget: запись индекса удаляется до освобождения буфера
 * (ключ индекса ссылается на этот буфер). Удаление не аллоцирует.
 */
void forma_widget_name_clear(FormaWidget *widget) {
	if (!widget || !widget->name) return;

	if (widget->window) (void)forma_namemap_remove(&widget->window->name_index, widget->name);
	free(widget->name);
	widget->name = NULL;
}

/*
 * Регистрирует имя только что созданного widget; последний шаг
 * конструктора. При дубликате или OOM копии возвращает false —
 * caller уничтожает widget и возвращает NULL.
 */
bool forma_widget_name_register(FormaWidget *widget, const char *name) {
	if (!name) return true;

	char *staged = NULL;
	if (!forma_widget_name_stage(widget, name, &staged)) return false;
	forma_widget_name_commit(widget, staged);
	return true;
}

void forma_widget_destroy_unchecked(FormaWidget *widget) {
	if (!widget || !widget->window || !widget->klass || !widget->klass->destroy) return;

	FormaWindow *window = widget->window;
	FormaObjectId id = forma_object_id(&widget->object);

	if (window->root_id == id) window->root_id = 0;

	forma_overlay_on_widget_destroy(&window->overlays, id);
	forma_screen_manager_on_widget_destroy(window, id);
	forma_focus_on_widget_destroy(window, id);

	if (window->custom_titlebar == widget) {
		window->custom_titlebar = NULL;
		if (window->platform) forma_platform_window_set_custom_titlebar(window->platform, false);
	}

	forma_widget_name_clear(widget);
	forma_widget_unregister(widget);
	forma_widget_events_clear(widget);
	/* Tooltip закрывается до освобождения текста: панель и pending-состояние
	 * ссылаются на владельца по id, но перечитывают widget->tooltip. */
	forma_tooltip_on_widget_destroy(window, id);
	free(widget->tooltip);
	widget->tooltip = NULL;

	/* A1: узел умирает вместе с виджетом; дети становятся самостоятельными
	 * staged-верхами. Как и в remove_subtree, к моменту concrete destructor
	 * topology больше не содержит widget: в путях remove_subtree/sweep узел
	 * уже освобождён вызывающим — release по невалидному node no-op. */
	forma_tree_release_node(&window->tree, forma_tree_find(&window->tree, id));

	widget->klass->destroy(widget);
}

bool forma_widget_has_capability(const FormaWidget *widget, FormaWidgetCapabilities capability) { return widget && widget->klass && (widget->klass->capabilities & (unsigned)capability) != 0; }

bool forma_widget_destroy(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED,
			FORMA_DIAG_CAUSE_INVALID_ARGS, 0);
		return false;
	}

	FormaWindow *window = widget->window;
	uint64_t id = forma_object_id(&widget->object);
	if (window->render_depth || window->destroy_pending) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED,
			FORMA_DIAG_CAUSE_LIFECYCLE, id);
		return false;
	}

	/* F1: декларативная сессия (walker forma_ui_build/add/popup) и traversal
	 * удерживают сырые parent-указатели в своих фреймах и передают их
	 * колбэкам. Освобождение staged-виджета под активной сессией рвёт эти
	 * ссылки: nonrecursive-отката у walker'а нет, а deferred-очередь дерева
	 * умеет только рекурсивное удаление. До конца сессии уничтожение
	 * отклоняется; повторный запрос после её завершения штатен. */
	if (window->ui_build_depth || window->tree.visit_depth) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED,
			FORMA_DIAG_CAUSE_LIFECYCLE, id);
		return false;
	}

	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, id);
	if (node != FORMA_NODE_INVALID && forma_tree_node_active(tree, node)) {
		/* A1: активный виджет (достижим из root forest) уничтожается через
		 * FormaTree (forma_widget_delete); staged-верх уничтожается здесь. */
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED,
			FORMA_DIAG_CAUSE_LIFECYCLE, id);
		return false;
	}

	/* Единый lifetime-протокол: компонент с активной операцией (Recycler в
	 * mutation-фазе) принимает запрос на себя — освобождение откладывается
	 * до конца операции, память не исчезает под колбэком. */
	if (widget->klass && widget->klass->request_destroy && widget->klass->request_destroy(widget)) return true;

	forma_widget_destroy_unchecked(widget);
	return true;
}

/* S05: отказ forma_widget_destroy в render-фазе оставлял свежесозданные
 * виджеты (create/attach упал внутри traversal) window-owned до закрытия
 * окна; повторные отказы накапливали их. Форма только для never-exposed:
 * виджет вне active topology (staged-верх), значит не участвует в текущем
 * traversal и не имеет ссылок overlay/screen/focus по построению. */
bool forma_widget_discard_unattached(FormaWidget *widget) {
	if (!widget || !widget->window || !widget->klass || !widget->klass->destroy) return false;
	if (widget->window->destroy_pending) return false;
	{
		FormaTree *tree = &widget->window->tree;
		FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&widget->object));
		if (node != FORMA_NODE_INVALID && forma_tree_node_active(tree, node)) return false;
	}
	if (widget->klass->request_destroy && widget->klass->request_destroy(widget)) return true;
	forma_widget_destroy_unchecked(widget);
	return true;
}

bool forma_widget_add(FormaWidget *parent, FormaWidget *child) {
	FORMA_THREAD_REJECT(false);
	if (!parent || !child || parent == child) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_ADD_FAILED,
			FORMA_DIAG_CAUSE_INVALID_ARGS, 0);
		return false;
	}
	if (!parent->window || parent->window != child->window) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_ADD_FAILED,
			FORMA_DIAG_CAUSE_PARENT_INVALID, forma_object_id(&parent->object));
		return false;
	}
	if (!parent->klass || !parent->klass->accepts_children) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_ADD_FAILED,
			FORMA_DIAG_CAUSE_PARENT_INVALID, forma_object_id(&parent->object));
		return false;
	}

	FormaWindow *window = parent->window;
	uint64_t parent_id = forma_object_id(&parent->object);
	if (window->destroy_pending) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_ADD_FAILED,
			FORMA_DIAG_CAUSE_LIFECYCLE, parent_id);
		return false;
	}

	FormaTree *tree = &window->tree;
	FormaNodeIndex parent_node = forma_tree_find(tree, parent_id);
	if (parent_node == FORMA_NODE_INVALID) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_ADD_FAILED,
			FORMA_DIAG_CAUSE_NOT_IN_TREE, parent_id);
		return false;
	}

	/* S2/R2/F2: в render-фазе запрещены только мутации active topology.
	 * Add под staged-дерево (parent linked, но не active — собранное в кадре
	 * staged-поддерево произвольной глубины) topology не меняет и в
	 * traversal этого кадра не участвует — разрешён. D02: внутри
	 * fill-колбэка Recycler (factory_depth > 0) attach разрешён и под
	 * активный recycler — fill вызывается вне traversal-итерации его
	 * поддерева. */
	if (window->render_depth && !window->factory_depth &&
		forma_tree_node_active(tree, parent_node)) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_ADD_FAILED,
			FORMA_DIAG_CAUSE_LIFECYCLE, parent_id);
		return false;
	}

	if (forma_tree_attach(tree, child, parent_node) == FORMA_NODE_INVALID) {
		/* attach отклоняет identity/depth/OOM — различение на уровне ядра. */
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_ADD_FAILED,
			FORMA_DIAG_CAUSE_TREE_REJECTED, forma_object_id(&child->object));
		return false;
	}
	return true;
}

/*
 * Перемещение attached widget под нового parent.
 *
 * Все отказы — до запроса к дереву: пустые/чужие Window аргументы, new_parent
 * без accepts_children, root-виджеты (root Window и корни ScreenManager),
 * отсутствие в дереве, pending-delete любой из сторон и цикл (новый parent
 * в поддереве widget). Вне render перемещение немедленно; из callback —
 * queued и применяется в commit кадра.
 */
bool forma_widget_reparent(FormaWidget *widget, FormaWidget *new_parent) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !new_parent || widget == new_parent) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED,
			FORMA_DIAG_CAUSE_INVALID_ARGS, 0);
		return false;
	}
	if (!widget->window || widget->window != new_parent->window) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED,
			FORMA_DIAG_CAUSE_PARENT_INVALID, forma_object_id(&widget->object));
		return false;
	}
	if (!new_parent->klass || !new_parent->klass->accepts_children) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED,
			FORMA_DIAG_CAUSE_PARENT_INVALID, forma_object_id(&new_parent->object));
		return false;
	}

	FormaWindow *window = widget->window;
	uint64_t id = forma_object_id(&widget->object);
	if (window->destroy_pending) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED,
			FORMA_DIAG_CAUSE_LIFECYCLE, id);
		return false;
	}

	FormaTree *tree = &window->tree;
	if (window->root_id == id || forma_screen_manager_owns_root(window, id)) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED,
			FORMA_DIAG_CAUSE_ROOT_FORBIDDEN, id);
		return false;
	}

	FormaNodeIndex node = forma_tree_find(tree, id);
	FormaNodeIndex parent_node = forma_tree_find(tree, forma_object_id(&new_parent->object));
	if (node == FORMA_NODE_INVALID) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED,
			FORMA_DIAG_CAUSE_NOT_IN_TREE, id);
		return false;
	}
	if (parent_node == FORMA_NODE_INVALID) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED,
			FORMA_DIAG_CAUSE_NOT_IN_TREE, forma_object_id(&new_parent->object));
		return false;
	}
	if (forma_tree_is_pending_delete(tree, node) || forma_tree_is_pending_delete(tree, parent_node)) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED,
			FORMA_DIAG_CAUSE_PENDING_DELETE, id);
		return false;
	}

	for (FormaNodeIndex walk = parent_node; walk != FORMA_NODE_INVALID; walk = forma_tree_parent(tree, walk))
		if (walk == node) {
			forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED,
				FORMA_DIAG_CAUSE_CYCLE, id);
			return false;
		}

	if (!forma_tree_request_reparent(tree, node, parent_node)) {
		/* request отклоняет глубину subtree/OOM резерва очереди. */
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED,
			FORMA_DIAG_CAUSE_TREE_REJECTED, id);
		return false;
	}

	/* Сохранённый rect от предыдущего прохода относится к прежнему месту:
	 * до следующего render getter вернёт false, как после add/detach. */
	widget->bounds_valid = false;
	return true;
}

bool forma_widget_detach(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DETACH_FAILED,
			FORMA_DIAG_CAUSE_INVALID_ARGS, 0);
		return false;
	}

	FormaWindow *window = widget->window;
	uint64_t id = forma_object_id(&widget->object);
	if (window->destroy_pending) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DETACH_FAILED,
			FORMA_DIAG_CAUSE_LIFECYCLE, id);
		return false;
	}

	FormaTree *tree = &window->tree;
	if (window->root_id == id || forma_screen_manager_owns_root(window, id)) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DETACH_FAILED,
			FORMA_DIAG_CAUSE_ROOT_FORBIDDEN, id);
		return false;
	}

	FormaNodeIndex node = forma_tree_find(tree, id);
	if (node == FORMA_NODE_INVALID || !forma_tree_node_linked(tree, node)) {
		/* A1: visibility-операции осмысленны только в active topology;
		 * staged-верх не имеет собственного detached-состояния. */
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DETACH_FAILED,
			FORMA_DIAG_CAUSE_NOT_IN_TREE, id);
		return false;
	}

	if (!forma_tree_request_detach(tree, node)) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DETACH_FAILED,
			FORMA_DIAG_CAUSE_PENDING_DELETE, id);
		return false;
	}

	/* Сохранённый rect с этого момента не отражает фактическое состояние
	 * layout: виджет покинул проход. До следующего render getter вернёт false. */
	widget->bounds_valid = false;
	return true;
}

bool forma_widget_attach(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED,
			FORMA_DIAG_CAUSE_INVALID_ARGS, 0);
		return false;
	}

	FormaWindow *window = widget->window;
	uint64_t id = forma_object_id(&widget->object);
	if (window->destroy_pending) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED,
			FORMA_DIAG_CAUSE_LIFECYCLE, id);
		return false;
	}

	FormaTree *tree = &window->tree;
	if (window->root_id == id || forma_screen_manager_owns_root(window, id)) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED,
			FORMA_DIAG_CAUSE_ROOT_FORBIDDEN, id);
		return false;
	}

	FormaNodeIndex node = forma_tree_find(tree, id);
	if (node == FORMA_NODE_INVALID || !forma_tree_node_linked(tree, node)) {
		/* A1: staged-верх не участвует в visibility-состоянии active topology. */
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED,
			FORMA_DIAG_CAUSE_NOT_IN_TREE, id);
		return false;
	}

	if (!forma_tree_request_attach(tree, node)) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED,
			FORMA_DIAG_CAUSE_PENDING_DELETE, id);
		return false;
	}

	/* Снятие detach не меняет сохранённый rect, но он остался от прохода, в
	 * котором виджет не участвовал (attach после detach). До следующего
	 * render getter вернёт false — как и после первого add. */
	widget->bounds_valid = false;
	return true;
}

bool forma_widget_is_detached(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window) return false;

	const FormaTree *tree = &widget->window->tree;
	FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&widget->object));
	return node != FORMA_NODE_INVALID && forma_tree_is_detached(tree, node);
}

bool forma_widget_delete(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DELETE_FAILED,
			FORMA_DIAG_CAUSE_INVALID_ARGS, 0);
		return false;
	}

	FormaWindow *window = widget->window;
	uint64_t id = forma_object_id(&widget->object);
	if (window->destroy_pending) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DELETE_FAILED,
			FORMA_DIAG_CAUSE_LIFECYCLE, id);
		return false;
	}

	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, id);
	if (node == FORMA_NODE_INVALID) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DELETE_FAILED,
			FORMA_DIAG_CAUSE_NOT_IN_TREE, id);
		return false;
	}
	if (!forma_tree_remove(tree, node)) {
		/* remove отклоняет OOM резерва очереди (deferred-путь). */
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_DELETE_FAILED,
			FORMA_DIAG_CAUSE_TREE_REJECTED, id);
		return false;
	}
	return true;
}

FormaSize forma_widget_resolve_size(FormaSize size) { return forma_size_is_set(size) ? size : forma_size_auto(); }

bool forma_widget_set_layout(FormaWidget *widget, FormaLayout layout) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !forma_required_size_valid(layout.width) || !forma_required_size_valid(layout.height)) return false;

	widget->layout = layout;
	forma_widget_measure_cache_invalidate();
	return true;
}

FormaLayout forma_widget_get_layout(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(((FormaLayout){.width = forma_size_auto(), .height = forma_size_auto()}));
	if (widget) return widget->layout;

	return (FormaLayout){
		.width = forma_size_auto(),
		.height = forma_size_auto()
	};
}

static bool forma_widget_position_valid(FormaPos pos) {
	if (!pos.set) return true;
	if (!isfinite(pos.value)) return false;
	switch (pos.mode) {
		case FORMA_POS_PX:
		case FORMA_POS_PERCENT:
		case FORMA_POS_CENTER:
		case FORMA_POS_END: return true;
		default: return false;
	}
}

bool forma_widget_set_position(FormaWidget *widget, FormaPos x, FormaPos y) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !forma_widget_position_valid(x) || !forma_widget_position_valid(y)) return false;
	widget->position_x = x;
	widget->position_y = y;
	return true;
}

bool forma_widget_get_position(const FormaWidget *widget, FormaPos *x, FormaPos *y) {
	FORMA_THREAD_REJECT(false);
	if (!widget || (!x && !y)) return false;
	if (x) *x = widget->position_x;
	if (y) *y = widget->position_y;
	return true;
}

bool forma_widget_set_weight(FormaWidget *widget, float weight) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;
	if (!isfinite(weight) || weight <= 0.0f) return false;
	widget->weight = weight;
	return true;
}

float forma_widget_get_weight(const FormaWidget *widget) { FORMA_THREAD_REJECT(1.0f); return widget ? widget->weight : 1.0f; }

bool forma_widget_set_pivot(FormaWidget *widget, float x, float y) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;
	if (!isfinite(x) || x < 0.0f || !isfinite(y) || y < 0.0f) return false;
	widget->pivot_x = x;
	widget->pivot_y = y;
	return true;
}

bool forma_widget_get_pivot(const FormaWidget *widget, float *x, float *y) {
	FORMA_THREAD_REJECT(false);
	if (!widget || (!x && !y)) return false;
	if (x) *x = widget->pivot_x;
	if (y) *y = widget->pivot_y;
	return true;
}

bool forma_widget_reorder(FormaWidget *widget, FormaWidgetReorder order) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REORDER_FAILED,
			widget && widget->window && widget->window->destroy_pending
				? FORMA_DIAG_CAUSE_LIFECYCLE : FORMA_DIAG_CAUSE_INVALID_ARGS, 0);
		return false;
	}

	FormaWindow *window = widget->window;
	if (window->render_depth) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REORDER_FAILED,
			FORMA_DIAG_CAUSE_LIFECYCLE, forma_object_id(&widget->object));
		return false;
	}

	FormaTreeSiblingPos pos;
	switch (order) {
		case FORMA_WIDGET_REORDER_TO_FRONT: pos = FORMA_TREE_SIBLING_LAST; break;
		case FORMA_WIDGET_REORDER_TO_BACK: pos = FORMA_TREE_SIBLING_FIRST; break;
		case FORMA_WIDGET_REORDER_FORWARD: pos = FORMA_TREE_SIBLING_NEXT; break;
		case FORMA_WIDGET_REORDER_BACKWARD: pos = FORMA_TREE_SIBLING_PREV; break;
		default:
			forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REORDER_FAILED,
				FORMA_DIAG_CAUSE_INVALID_ARGS, forma_object_id(&widget->object));
			return false;
	}

	FormaTree *tree = &window->tree;
	uint64_t id = forma_object_id(&widget->object);
	FormaNodeIndex node = forma_tree_find(tree, id);
	if (node == FORMA_NODE_INVALID) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REORDER_FAILED,
			FORMA_DIAG_CAUSE_NOT_IN_TREE, id);
		return false;
	}
	if (!forma_tree_reorder(tree, node, pos)) {
		forma_widget_diag_fail(FORMA_DIAG_REASON_WIDGET_REORDER_FAILED,
			FORMA_DIAG_CAUSE_TREE_REJECTED, id);
		return false;
	}
	return true;
}

bool forma_widget_get_bounds(const FormaWidget *widget, FormaRect *out_bounds) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !out_bounds || !widget->window || !widget->bounds_valid) return false;

	const FormaWindow *window = widget->window;
	/* Актуальность: stamp равен последнему завершённому проходу (штатное
	 * чтение между кадрами, а также внутри активного прохода для ещё не
	 * пере-разложенных виджетов) либо текущему проходу (свежий захват из
	 * callback во время traversal). Более старые stamp'ы означают, что
	 * виджет был пропущен последним завершённым layout (detached,
	 * SKIP_CHILDREN предка) — геометрия недостоверна. */
	if (widget->bounds_frame != window->layout_frame &&
		widget->bounds_frame != window->layout_frame_done) return false;

	/* Скрытый виджет (собственный detached или detached ancestor) не
	 * участвует в layout: его сохранённый rect не является фактическим.
	 * Проверяется закоммиченное состояние дерева, как в forma_widget_is_detached. */
	const FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&widget->object));
	if (node == FORMA_NODE_INVALID || !forma_tree_is_visible(tree, node)) return false;

	*out_bounds = (FormaRect){
		.x = widget->bounds_x,
		.y = widget->bounds_y,
		.width = widget->bounds_w,
		.height = widget->bounds_h
	};
	return true;
}

/*
 * Эффективная пара ограничений для проверки: set-поле config берётся как
 * значение, unset-поле — как сохранённое ранее ограничение. Отсутствие min
 * эквивалентно нулю, отсутствие max — отсутствию верхней границы.
 */
static float forma_widget_constraint_min_bound(FormaMetric candidate, FormaMetric stored) {
	if (candidate.set) return candidate.value;
	return stored.set ? stored.value : 0.0f;
}

static float forma_widget_constraint_max_bound(FormaMetric candidate, FormaMetric stored) {
	if (candidate.set) return candidate.value;
	return stored.set ? stored.value : FLT_MAX;
}

static bool forma_widget_constraint_pair_valid(float min_value, float max_value) {
	return isfinite(min_value) && isfinite(max_value) &&
		min_value >= 0.0f && max_value >= 0.0f && min_value <= max_value;
}

bool forma_widget_constraints_valid(const FormaWidget *widget, const FormaConstraints *constraints) {
	if (!widget || !constraints) return false;

	return forma_widget_constraint_pair_valid(
		forma_widget_constraint_min_bound(constraints->min_width, widget->min_width),
		forma_widget_constraint_max_bound(constraints->max_width, widget->max_width)) &&
		forma_widget_constraint_pair_valid(
			forma_widget_constraint_min_bound(constraints->min_height, widget->min_height),
			forma_widget_constraint_max_bound(constraints->max_height, widget->max_height));
}

void forma_widget_constraints_apply(FormaWidget *widget, const FormaConstraints *constraints) {
	if (!widget || !constraints) return;

	if (constraints->min_width.set) widget->min_width = constraints->min_width;
	if (constraints->max_width.set) widget->max_width = constraints->max_width;
	if (constraints->min_height.set) widget->min_height = constraints->min_height;
	if (constraints->max_height.set) widget->max_height = constraints->max_height;
}

bool forma_widget_apply_config_constraints(FormaWidget *widget, const FormaConstraints *constraints) {
	if (!forma_widget_constraints_valid(widget, constraints)) return false;
	forma_widget_constraints_apply(widget, constraints);
	return true;
}

bool forma_widget_set_constraints(FormaWidget *widget, const FormaConstraints *constraints) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;
	if (!forma_widget_apply_config_constraints(widget, constraints)) return false;
	forma_widget_measure_cache_invalidate();
	return true;
}

bool forma_widget_get_constraints(const FormaWidget *widget, FormaConstraints *constraints) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !constraints) return false;

	*constraints = (FormaConstraints){
		.min_width = widget->min_width,
		.max_width = widget->max_width,
		.min_height = widget->min_height,
		.max_height = widget->max_height
	};
	return true;
}

bool forma_widget_clear_constraints(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;

	widget->min_width = (FormaMetric){0};
	widget->max_width = (FormaMetric){0};
	widget->min_height = (FormaMetric){0};
	widget->max_height = (FormaMetric){0};
	forma_widget_measure_cache_invalidate();
	return true;
}

bool forma_widget_set_background(FormaWidget *widget, FormaColor color) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !forma_color_is_set(color)) return false;

	widget->background = color;
	return true;
}

bool forma_widget_clear_background(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	if (!widget) return false;

	widget->background = (FormaColor){0};
	return true;
}

bool forma_widget_set_radius(FormaWidget *widget, float radius) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !forma_float_nonnegative_valid(radius)) return false;

	widget->radius = radius;
	return true;
}

float forma_widget_get_radius(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(0.0f);
	return widget ? widget->radius : 0.0f;
}

bool forma_widget_set_font(FormaWidget *widget, FormaFont *font) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;
	if (font && font->window != widget->window) return false;

	widget->font = font;
	/* Size-override привязан к базовому шрифту: смена font сбрасывает его —
	 * новая база применяет собственный размер, вариант под неё не создаётся
	 * (создание во время render запрещено). FUI применяет .font раньше
	 * .font_size. */
	widget->font_size = 0.0f;
	forma_widget_measure_cache_invalidate();
	return true;
}

FormaFont *forma_widget_get_font(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(NULL);
	return widget ? widget->font : NULL;
}

/*
 * Локальное переопределение размера шрифта widget (0 — сброс).
 *
 * size > 0: виджет использует size-вариант базового шрифта (forma_widget_
 * get_font, либо default font Window, если font не задан) того же файла и
 * покрытия. Первый запрос варианта загружает его и перестраивает atlas
 * Window один раз; вариант кэшируется Window'ом (ключ: базовый font +
 * размер), освобождается вместе с Window и разделяется всеми виджетами с
 * тем же запросом. Базовый FormaFont и шрифты других виджетов не меняются.
 *
 * forma_widget_set_font сбрасывает переопределение (новая база применяет
 * собственный размер). Во время render вариант принимается из кэша сразу;
 * создание нового варианта откладывается в drain-фазу следующего кадра
 * (возврат true), до применения виджет метрики базового размера.
 *
 * false: NULL widget, destroy_pending, не-конечный или отрицательный size,
 * в окне нет ни одного шрифта, отказ загрузки варианта вне render.
 */
bool forma_widget_set_font_size(FormaWidget *widget, float size) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;
	if (!isfinite(size) || size < 0.0f) return false;
	FormaWindow *window = widget->window;
	if (size == 0.0f) {
		widget->font_size = 0.0f;
		forma_widget_measure_cache_invalidate();
		return true;
	}
	FormaFont *base = widget->font ? widget->font : window->font;
	if (!base) return false;
	if (!forma_window_is_rendering(window)) {
		if (!forma_font_variant_get(window, base, size)) return false;
	} else if (!forma_font_variant_lookup(window, base, size) &&
		!forma_font_variant_post(window, base, size)) {
		return false;
	}
	widget->font_size = size;
	forma_widget_measure_cache_invalidate();
	return true;
}

/* Заданное переопределение размера; 0 — виджет использует собственный
 * размер шрифта. Для NULL возвращается 0. */
float forma_widget_get_font_size(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(0.0f);
	return widget ? widget->font_size : 0.0f;
}

bool forma_widget_set_tooltip(FormaWidget *widget, const char *text) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;

	if (!text) {
		free(widget->tooltip);
		widget->tooltip = NULL;
		/* Hook после сброса: компонент перечитывает widget->tooltip и
		 * закрывает/отменяет панель по факту «текста больше нет». */
		forma_tooltip_on_widget_tooltip_changed(widget->window, widget);
		return true;
	}

	size_t size = strlen(text) + 1;
	char *copy = malloc(size);
	if (!copy) return false;
	memcpy(copy, text, size);
	free(widget->tooltip);
	widget->tooltip = copy;
	forma_tooltip_on_widget_tooltip_changed(widget->window, widget);
	return true;
}

const char *forma_widget_get_tooltip(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(NULL);
	return widget ? widget->tooltip : NULL;
}

bool forma_widget_set_draggable(FormaWidget *widget, bool draggable) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;

	widget->draggable = draggable;
	return true;
}

bool forma_widget_is_draggable(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	return widget ? widget->draggable : false;
}

/*
 * Устанавливает имя widget или снимает его.
 *
 * Имя уникально в пределах owning Window и должно соответствовать
 * ^[a-z0-9_]+$: непустая строка из ASCII строчных букв, цифр и '_'.
 * Нормализация не выполняется: недопустимое имя и дубликат — обычные
 * отказы, отличимые только через результат вызова.
 *
 * NULL снимает имя и возвращает true. Повторная установка текущего
 * имени — no-op с true. При отказе имя и прочие свойства widget
 * не изменяются.
 */
bool forma_widget_set_name(FormaWidget *widget, const char *name) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;

	if (!name) {
		forma_widget_name_clear(widget);
		return true;
	}

	char *staged = NULL;
	if (!forma_widget_name_stage(widget, name, &staged)) return false;
	if (staged) forma_widget_name_commit(widget, staged);
	return true;
}

/*
 * Возвращает имя widget; widget владеет строкой, указатель не надо
 * освобождать. Становится недействительным при смене имени widget
 * или его уничтожении. NULL — имени нет.
 */
const char *forma_widget_get_name(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(NULL);
	return widget ? widget->name : NULL;
}

/* Single-window, single-threaded runtime: a bounded memo table avoids allocations
 * and keeps measurements from escaping the current render pass. */
#define FORMA_MEASURE_CACHE_CAPACITY 4096u

typedef struct {
	unsigned generation;
	FormaWidget *widget;
	void *context;
	FormaFont *font;
	bool constrained;
	float available_width;
	FormaWidgetSize size;
} FormaMeasureCacheEntry;

static FormaMeasureCacheEntry forma_measure_cache[FORMA_MEASURE_CACHE_CAPACITY];
static bool forma_measure_cache_active;
static unsigned forma_measure_cache_generation = 1;
FormaMeasureCacheStats forma_measure_cache_stats;

void forma_widget_measure_cache_invalidate(void) {
	forma_measure_cache_generation++;
	if (!forma_measure_cache_generation) {
		memset(forma_measure_cache, 0, sizeof(forma_measure_cache));
		forma_measure_cache_generation = 1;
	}
}

void forma_widget_measure_cache_begin(void) {
	forma_widget_measure_cache_invalidate();
	forma_measure_cache_active = true;
}

void forma_widget_measure_cache_end(void) {
	forma_measure_cache_active = false;
	forma_widget_measure_cache_invalidate();
}

static size_t forma_measure_cache_index(const FormaWidget *widget, bool constrained, float available_width) {
	uintptr_t key = (uintptr_t)widget;
	key ^= key >> 17;
	key *= (uintptr_t)0xed5ad4bbU;
	if (constrained) {
		/* L1: ширина примешивается к ключу — constrained- и unconstrained-
		 * записи одного виджета не вытесняют друг друга; NaN в сравнении
		 * никогда не совпадает, поэтому явный флаг constrained различает
		 * режимы даже при одинаковых битах. */
		uint32_t bits;
		memcpy(&bits, &available_width, sizeof(bits));
		key ^= (uintptr_t)bits << 13;
		key *= (uintptr_t)0x85ebca6bU;
	}
	key ^= key >> 11;
	return (size_t)key & (FORMA_MEASURE_CACHE_CAPACITY - 1u);
}

/* P02: кэш прямого отображения — ровно один slot на ключ. Прежнее линейное
 * пробирование при заполнении таблицы живыми ключами вырождалось в полный
 * скан 4096 записей на каждый lookup и store дважды за измерение (клiff в
 * 11x на деревьях с >4096 измеряемыми узлами). Коллизия живого чужого ключа
 * вытесняет запись: memo оппортунистический, ограничение стоимости важнее
 * доли попаданий. */
static FormaMeasureCacheEntry *forma_measure_cache_entry(const FormaWidget *widget, bool constrained, float available_width) {
	return &forma_measure_cache[forma_measure_cache_index(widget, constrained, available_width)];
}

FormaWidgetSize forma_widget_measure(FormaWidget *widget, void *context) {
	if (!widget || !widget->klass || !widget->klass->measure) return (FormaWidgetSize){0};
	FormaFont *font = forma_widget_effective_font(widget);
	bool cached = forma_measure_cache_active;
	if (cached) {
		FormaMeasureCacheEntry *entry = forma_measure_cache_entry(widget, false, 0.0f);
		if (entry->generation == forma_measure_cache_generation &&
			entry->widget == widget && entry->context == context && entry->font == font &&
			!entry->constrained) {
			forma_measure_cache_stats.hits++;
			forma_widget_apply_font(widget);
			return entry->size;
		}
		forma_measure_cache_stats.misses++;
	}
	forma_widget_apply_font(widget);
	FormaWidgetSize result = widget->klass->measure(widget, context);
	if (cached) {
		/* Последний писатель wins: вложенное измерение чужого ключа с тем же
		 * индексом перезаписывается результатом внешнего ключа. */
		*forma_measure_cache_entry(widget, false, 0.0f) = (FormaMeasureCacheEntry){.generation = forma_measure_cache_generation, .widget = widget, .context = context, .font = font, .constrained = false, .size = result};
	}
	return result;
}

/* L1: измерение с ограничением доступной ширины; ключ кэша включает ширину. */
FormaWidgetSize forma_widget_measure_constrained(FormaWidget *widget, void *context, float available_width) {
	if (!widget || !widget->klass) return (FormaWidgetSize){0};
	bool usable = widget->klass->measure_constrained && isfinite(available_width) && available_width >= 0.0f;
	if (!usable) return forma_widget_measure(widget, context);
	FormaFont *font = forma_widget_effective_font(widget);
	bool cached = forma_measure_cache_active;
	if (cached) {
		FormaMeasureCacheEntry *entry = forma_measure_cache_entry(widget, true, available_width);
		if (entry->generation == forma_measure_cache_generation &&
			entry->widget == widget && entry->context == context && entry->font == font &&
			entry->constrained && entry->available_width == available_width) {
			forma_measure_cache_stats.hits++;
			forma_widget_apply_font(widget);
			return entry->size;
		}
		forma_measure_cache_stats.misses++;
	}
	forma_widget_apply_font(widget);
	FormaWidgetSize result = widget->klass->measure_constrained(widget, context, available_width);
	if (cached) {
		*forma_measure_cache_entry(widget, true, available_width) = (FormaMeasureCacheEntry){.generation = forma_measure_cache_generation, .widget = widget, .context = context, .font = font, .constrained = true, .available_width = available_width, .size = result};
	}
	return result;
}

/* L1: AUTO-ось при заданной доступной ширине; FIXED клампится, FILL вносит
 * собственный min — те же правила, что в forma_widget_resolve_intrinsic_axis. */
float forma_widget_resolve_intrinsic_axis_constrained(FormaWidget *widget, FormaWidgetAxis axis, float available_width, void *context) {
	if (!widget) return 0.0f;

	FormaSize size = axis == FORMA_WIDGET_AXIS_WIDTH ? widget->layout.width : widget->layout.height;
	FormaMetric min_metric = axis == FORMA_WIDGET_AXIS_WIDTH ? widget->min_width : widget->min_height;
	FormaMetric max_metric = axis == FORMA_WIDGET_AXIS_WIDTH ? widget->max_width : widget->max_height;

	switch (size.mode) {
		case FORMA_SIZE_FIXED: return forma_widget_clamp_axis(size.value, min_metric, max_metric);

		case FORMA_SIZE_AUTO: {
			FormaWidgetSize measured = forma_widget_measure_constrained(widget, context, available_width);
			return forma_widget_clamp_axis(axis == FORMA_WIDGET_AXIS_WIDTH ? measured.width : measured.height, min_metric, max_metric);
		}

		case FORMA_SIZE_FILL:
		default: return forma_widget_clamp_axis(0.0f, min_metric, max_metric);
	}
}

float forma_widget_resolve_intrinsic_axis(FormaWidget *widget, FormaWidgetAxis axis, void *context) {
	if (!widget) return 0.0f;

	FormaSize size = axis == FORMA_WIDGET_AXIS_WIDTH ? widget->layout.width : widget->layout.height;
	FormaMetric min_metric = axis == FORMA_WIDGET_AXIS_WIDTH ? widget->min_width : widget->min_height;
	FormaMetric max_metric = axis == FORMA_WIDGET_AXIS_WIDTH ? widget->max_width : widget->max_height;

	switch (size.mode) {
		case FORMA_SIZE_FIXED: return forma_widget_clamp_axis(size.value, min_metric, max_metric);

		case FORMA_SIZE_AUTO: {
			FormaWidgetSize measured = forma_widget_measure(widget, context);
			return forma_widget_clamp_axis(axis == FORMA_WIDGET_AXIS_WIDTH ? measured.width : measured.height, min_metric, max_metric);
		}

		case FORMA_SIZE_FILL:
		default: return forma_widget_clamp_axis(0.0f, min_metric, max_metric);
	}
}

/* Container-specific FILL extents are computed by Arrange and passed here. */
float forma_widget_resolve_axis(FormaWidget *widget, FormaWidgetAxis axis, float fill_size, void *context) {
	if (!widget) return 0.0f;

	FormaSize size = axis == FORMA_WIDGET_AXIS_WIDTH ? widget->layout.width : widget->layout.height;
	if (size.mode == FORMA_SIZE_FILL || size.mode == FORMA_SIZE_PERCENT) {
		FormaMetric min_metric = axis == FORMA_WIDGET_AXIS_WIDTH ? widget->min_width : widget->min_height;
		FormaMetric max_metric = axis == FORMA_WIDGET_AXIS_WIDTH ? widget->max_width : widget->max_height;
		float resolved = size.mode == FORMA_SIZE_FILL ? fill_size : size.value * fill_size;
		return forma_widget_clamp_axis(resolved > 0.0f ? resolved : 0.0f, min_metric, max_metric);
	}
	return forma_widget_resolve_intrinsic_axis(widget, axis, context);
}

bool forma_pos_resolve(FormaPos pos, float available, float child_size, float *offset) {
	if (!offset || !isfinite(available) || !isfinite(child_size) || available < 0.0f || child_size < 0.0f ||
		!forma_widget_position_valid(pos)) return false;
	if (!pos.set) {
		*offset = 0.0f;
		return true;
	}

	double value = (double)pos.value;
	double area = (double)available;
	double size = (double)child_size;
	double result;
	switch (pos.mode) {
		case FORMA_POS_PX: result = value; break;
		case FORMA_POS_PERCENT: result = value * area; break;
		case FORMA_POS_CENTER: result = value * area - size * 0.5; break;
		case FORMA_POS_END: result = area - value - size; break;
		default: return false;
	}
	if (!isfinite(result) || result > FLT_MAX || result < -FLT_MAX) return false;
	*offset = (float)result;
	return isfinite(*offset);
}

/*
 * PX/PERCENT ставят в разрешённую координату начальный край child; pivot
 * переносит эту точку внутрь child (pivot·S от края). CENTER и END уже
 * фиксируют центр/конец child, поэтому pivot не применяется.
 */
bool forma_pos_resolve_pivot(FormaPos pos, float available, float child_size, float pivot, float *offset) {
	if (!forma_pos_resolve(pos, available, child_size, offset)) return false;
	if (!pos.set) return true;
	if (!isfinite(pivot) || pivot < 0.0f) return false;
	switch (pos.mode) {
		case FORMA_POS_PX:
		case FORMA_POS_PERCENT: {
			double shifted = (double)*offset - (double)pivot * (double)child_size;
			if (!isfinite(shifted) || shifted > FLT_MAX || shifted < -FLT_MAX) return false;
			*offset = (float)shifted;
			return isfinite(*offset);
		}
		default: return true;
	}
}

/*
 * Пересекает widget bounds с текущим Nuklear clip.
 *
 * Hit-test должен описывать только реально видимую часть widget.
 * Nuklear самостоятельно clip'ит drawing при scroll и вложенных groups,
 * поэтому собственный SDL hit-test обязан применять тот же clip.
 */
static bool forma_widget_clip_hit_bounds(struct nk_context *nk, struct nk_rect *bounds) {
	if (!nk || !bounds) return false;

	struct nk_command_buffer *canvas = nk_window_get_canvas(nk);
	if (!canvas) return false;

	/* nk_widget() truncates both its slot and clip components to int before
	 * hit-testing. Apply the same boundary conversion to SDL hit regions. */
	bounds->x = (float)((int)bounds->x);
	bounds->y = (float)((int)bounds->y);
	bounds->w = (float)((int)bounds->w);
	bounds->h = (float)((int)bounds->h);
	struct nk_rect clip = canvas->clip;
	clip.x = (float)((int)clip.x);
	clip.y = (float)((int)clip.y);
	clip.w = (float)((int)clip.w);
	clip.h = (float)((int)clip.h);

	float left = bounds->x > clip.x ? bounds->x : clip.x;
	float top = bounds->y > clip.y ? bounds->y : clip.y;

	float bounds_right = bounds->x + bounds->w;
	float clip_right = clip.x + clip.w;
	float right = bounds_right < clip_right ? bounds_right : clip_right;

	float bounds_bottom = bounds->y + bounds->h;
	float clip_bottom = clip.y + clip.h;
	float bottom = bounds_bottom < clip_bottom ? bounds_bottom : clip_bottom;

	if (right <= left || bottom <= top) return false;

	*bounds = nk_rect(left, top, right - left, bottom - top);
	return true;
}

/* Nuklear truncates widget bounds to int, and its command headers narrow
 * them further to short/unsigned-short. Keep values outside that numeric
 * domain out of its casts without changing the saved FormaPos. */
static bool forma_widget_nuklear_bounds_safe(struct nk_rect bounds) {
	if (!isfinite(bounds.x) || !isfinite(bounds.y) || !isfinite(bounds.w) || !isfinite(bounds.h) ||
		bounds.w < 0.0f || bounds.h < 0.0f) return false;
	double x = bounds.x, y = bounds.y, width = bounds.w, height = bounds.h;
	return x >= SHRT_MIN && x <= SHRT_MAX && y >= SHRT_MIN && y <= SHRT_MAX &&
		width <= USHRT_MAX && height <= USHRT_MAX;
}

/*
 * Сохраняет полные bounds anchor, но учитывает clip при определении
 * его фактической видимости. Координаты не обрезаются: Overlay должен
 * позиционироваться относительно исходного slot, а не его видимой части.
 */
static void forma_widget_capture_overlay_anchor(FormaWidget *widget, struct nk_context *nk) {
	if (!widget || !widget->window || !nk) return;

	struct nk_rect bounds = nk_widget_bounds(nk);
	struct nk_rect visible = bounds;

	bool is_visible = bounds.w > 0.0f && bounds.h > 0.0f && forma_widget_clip_hit_bounds(nk, &visible);

	forma_overlay_capture_anchor(&widget->window->overlays, forma_object_id(&widget->object),
		(FormaOverlayBounds){bounds.x, bounds.y, bounds.w, bounds.h}, is_visible);
}

/*
 * Регистрирует видимую часть фактического layout slot widget до concrete enter.
 *
 * nk_widget_bounds() возвращает bounds следующего widget текущего Nuklear
 * layout. Concrete primitive затем потребляет именно этот slot.
 *
 * Bounds пересекаются с текущим Nuklear clip, поэтому скрытая при scroll
 * часть widget не участвует в SDL hit-test.
 *
 * Все видимые widgets публикуются независимо от draggable. Это необходимо,
 * чтобы non-draggable child перекрывал draggable parent.
 *
 * Назначенный Window custom titlebar всегда является draggable region.
 * Его children собственного draggable-состояния не наследуют.
 */
static void forma_widget_register_hit_region(FormaWidget *widget, struct nk_context *nk) {
	if (!widget || !widget->window || !nk) return;
	/* Tooltip-контент: панели положено быть полностью прозрачной для ввода,
	 * поэтому её виджеты не публикуют hit-регионы. Флаг scoped — стоит только
	 * вокруг traversal контента tooltip и не влияет на другие overlay. */
	if (widget->window->suppress_hit_regions) return;

	struct nk_rect bounds = nk_widget_bounds(nk);
	if (bounds.w <= 0.0f || bounds.h <= 0.0f) return;
	if (!forma_widget_clip_hit_bounds(nk, &bounds)) return;

	bool draggable = widget == widget->window->custom_titlebar || widget->draggable;
	(void)forma_window_add_hit_region(widget->window, bounds.x, bounds.y, bounds.w, bounds.h, draggable, forma_object_id(&widget->object));
}

/*
 * Сохраняет фактический layout slot widget на момент traversal.
 *
 * Вызывается из visit_enter до klass->enter: slot уже вытолкнут родителем
 * (before_child либо root push в forma_window_render), поэтому
 * nk_widget_bounds() возвращает rect именно этого виджета. Координаты —
 * клиентская область окна (Nuklear применяет scroll offset внутри placement,
 * см. NK_LAYOUT_STATIC_FREE), rect полный, до clipping предков. Небезопасный
 * slot (нечисловой/отрицательный/вне числового домена кастов Nuklear) не
 * сохраняется: forma_widget_get_bounds вернёт false, а не сомнительные значения.
 */
static void forma_widget_capture_bounds(FormaWidget *widget, struct nk_context *nk) {
	if (!widget || !widget->window || !nk || !nk->current) return;

	struct nk_rect bounds = nk_widget_bounds(nk);
	if (!forma_widget_nuklear_bounds_safe(bounds)) return;

	widget->bounds_x = bounds.x;
	widget->bounds_y = bounds.y;
	widget->bounds_w = bounds.w;
	widget->bounds_h = bounds.h;
	widget->bounds_frame = widget->window->layout_frame;
	widget->bounds_valid = true;
}

static FormaVisitResult forma_widget_visit_enter(FormaWidget *widget, void *context) {
	struct nk_context *nk = context;

	forma_widget_apply_font(widget);
	forma_widget_capture_bounds(widget, nk);
	forma_widget_capture_overlay_anchor(widget, nk);
	forma_widget_register_hit_region(widget, nk);
	/* Focus-порядок копится на том же проходе (pre-order, 0.9.1 §4):
	 * отдельного обхода дерева нет. */
	if (widget->klass->focusable && forma_event_widget_enabled(widget))
		forma_focus_order_append(widget->window, forma_object_id(&widget->object));
	/* OPT-02: blanket per-enter invalidation removed. Measurement-input
	 * mutations invalidate the cache at the mutator itself (property
	 * setters, structural APIs, recycler rebind/retire paths), so the
	 * contract "measures after a callback see fresh state" is preserved,
	 * while non-mutating passes keep the cache alive for the whole
	 * traversal — deep AUTO trees measure O(depth) instead of O(depth^2).
	 * Built-in enter/leave hooks do not change measurement inputs. */
	FormaVisitResult result = widget->klass->enter ? widget->klass->enter(widget, context) : FORMA_VISIT_CHILDREN;
	return result;
}

static void forma_widget_visit_children_begin(FormaWidget *widget, void *context) {
	forma_widget_apply_font(widget);
	if (widget->klass->children_begin) widget->klass->children_begin(widget, context);
}

static void forma_widget_visit_before_child(FormaWidget *parent, FormaWidget *child, void *context) {
	forma_widget_apply_font(parent);
	if (parent->klass->before_child) parent->klass->before_child(parent, child, context);
	struct nk_context *nk = context;
	if (nk && nk->current && nk->current->layout &&
		!forma_widget_nuklear_bounds_safe(nk_widget_bounds(nk))) {
		/* Consume this child as an empty slot so traversal remains balanced. */
		nk_layout_space_push(nk, nk_rect(0.0f, 0.0f, 0.0f, 0.0f));
	}
}

static void forma_widget_visit_leave(FormaWidget *widget, void *context) {
	forma_widget_apply_font(widget);
	if (widget->klass->leave) widget->klass->leave(widget, context);
}

static FormaTreeVisitor forma_widget_tree_visitor(void) {
	return (FormaTreeVisitor){
		.enter = forma_widget_visit_enter,
		.children_begin = forma_widget_visit_children_begin,
		.before_child = forma_widget_visit_before_child,
		.leave = forma_widget_visit_leave
	};
}

void forma_widget_visit_subtree(FormaTree *tree, FormaWidget *widget, void *context) {
	if (!tree || !widget) return;

	FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&widget->object));
	if (node == FORMA_NODE_INVALID) return;

	const FormaTreeVisitor visitor = forma_widget_tree_visitor();
	forma_tree_visit_subtree(tree, node, &visitor, context);
}

/*
 * Гейты built-in взаимодействий: контракт в forma_widget_internal.h.
 * Цели edge'ов заполняет dispatch (frame_press_target/frame_release_owner)
 * из тех же hit-тестов, что и доставку событий, поэтому сверка O(1) и без
 * отдельного поиска по дереву.
 */
static bool forma_widget_input_environment_allowed(FormaWidget *widget, struct nk_context *nk, bool disabled) {
	if (!widget || !widget->window || !nk || disabled) return false;
	if (nk->current && nk->current->widgets_disabled) return false;
	/* Контент собственной панели popup не блокируется ею (панели основного
	 * дерева блокируют как раньше); панель сверяется по поддереву owner. */
	FormaObjectId self = forma_object_id(&widget->object);
	if (forma_overlay_input_blocked_for(widget->window, self, nk->input.mouse.pos.x, nk->input.mouse.pos.y)) return false;
	const struct nk_mouse_button *left = &nk->input.mouse.buttons[NK_BUTTON_LEFT];
	/* clicked > 0 только в кадре edge'а: точка нажатия осмысленна тогда же,
	 * stale-позиция прошлого жеста визуал и hover не блокирует. */
	if (left->clicked && forma_overlay_input_blocked_for(widget->window, self, left->clicked_pos.x, left->clicked_pos.y)) return false;
	return true;
}

bool forma_widget_input_release_allowed(FormaWidget *widget, struct nk_context *nk, bool disabled) {
	if (!forma_widget_input_environment_allowed(widget, nk, disabled)) return false;
	/* default_prevented MOUSE_UP подписчиком отменяет release-пути built-in
	 * виджетов этого кадра (toggle activation, spinner click, 0.9.1 §3). */
	if (widget->window->event_core.prevent_release[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1]) return false;
	/* UP в BLOCKED-точке (щит модальности, подложка панели) не завершает
	 * взаимодействие ни для кого: цель delivery отсутствует. */
	if (widget->window->event_core.frame_release_blocked[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1]) return false;
	FormaObjectId release_owner = widget->window->event_core.frame_release_owner[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1];
	return !release_owner || release_owner == forma_object_id(&widget->object);
}

bool forma_widget_input_allowed(FormaWidget *widget, struct nk_context *nk, bool disabled) {
	if (!forma_widget_input_environment_allowed(widget, nk, disabled)) return false;
	/* default_prevented MOUSE_DOWN подписчиком отменяет press-пути built-in
	 * виджетов этого кадра (press кнопки, toggle-arm, drag start, 0.9.1 §3). */
	if (widget->window->event_core.prevent_press[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1]) return false;
	/* DOWN в BLOCKED-точке (щит модальности, подложка панели) не активирует
	 * ни для кого: при id==0 цели нет и пустая ветка ниже обязана
	 * сохраняться для нативных popup (Spinner) без регионов Forma. */
	if (widget->window->event_core.frame_press_blocked[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1]) return false;
	FormaObjectId press_target = widget->window->event_core.frame_press_target[FORMA_EVENT_MOUSE_BUTTON_LEFT - 1];
	return !press_target || press_target == forma_object_id(&widget->object);
}

/*
 * Focus API (0.9.1 §4). Программная передача фокуса валидирует кандидата
 * в момент вызова; хранится только identity, поэтому вызов из callback и
 * вне render безопасен. Соблюдение требований (focusable, enabled, жив)
 * проверяется здесь; последующие изменения состояния отслеживает
 * валидация начала dispatch.
 */
static bool forma_widget_focus_candidate_ok(const FormaWidget *widget) {
	if (!widget || !widget->window || widget->window->destroy_pending) return false;
	if (!widget->klass || !widget->klass->focusable) return false;
	FormaObjectId id = forma_object_id(&widget->object);
	/* F1: эффективная видимость (виджет закрытого popup не фокусируется)
	 * и modal-scope (виджет за открытой модалкой не фокусируется). */
	if (!forma_window_widget_effectively_visible(widget->window, id)) return false;
	if (!forma_event_widget_enabled(widget)) return false;
	return forma_popup_focus_scope_allows(widget->window, id);
}

FORMA_API bool forma_widget_set_focus(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	if (!forma_widget_focus_candidate_ok(widget)) return false;
	forma_focus_set(widget->window, forma_object_id(&widget->object));
	return true;
}

FORMA_API bool forma_widget_clear_focus(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;
	if (!forma_focus_is_focused(widget->window, forma_object_id(&widget->object))) return false;
	forma_focus_clear(widget->window, forma_object_id(&widget->object));
	return true;
}

FORMA_API bool forma_widget_is_focused(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;
	return forma_focus_is_focused(widget->window, forma_object_id(&widget->object));
}

void forma_widget_draw_focus_ring(struct nk_context *nk, struct nk_rect bounds, float radius, FormaColor color) {
	if (!nk) return;
	struct nk_command_buffer *canvas = nk_window_get_canvas(nk);
	if (!canvas) return;
	struct nk_rect ring = nk_rect(bounds.x + 0.5f, bounds.y + 0.5f, NK_MAX(bounds.w - 1.0f, 0.0f), NK_MAX(bounds.h - 1.0f, 0.0f));
	if (ring.w <= 0.0f || ring.h <= 0.0f) return;
	float ring_radius = radius > 0.0f ? radius + 0.5f : 0.0f;
	float max_radius = (ring.w < ring.h ? ring.w : ring.h) * 0.5f;
	if (ring_radius > max_radius) ring_radius = max_radius;
	nk_stroke_rect(canvas, ring, ring_radius, 1.0f, forma_nuklear_color(color));
}
