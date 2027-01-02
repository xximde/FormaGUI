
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
#include "rendering/forma_pixel_snap_internal.h"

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
	widget->measure_revision = 1;
	widget->dimensions = (FormaDimensions){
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
	widget->rounding = 0.0f;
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
 * аллоцирует. Между stage и commit в индекс не вставляется других имён — все
 * пути create/set_name делают это соседним вызовом; если правило нарушено
 * (двухфазный set стороннего виджета с пользовательским callback между
 * фазами), owner-сверка в commit отклоняет применение имени (KD-01, K2).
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
 * KD-01 (K2): сверка владельца перед вставкой. forma_namemap_insert на равном
 * ключе перезаписывает значение, оставляя чужой указатель ключа, поэтому
 * чужая запись означает, что контракт двух фаз нарушен (между stage и commit
 * имя занято другим виджетом): имя не применяется, staged освобождается, а
 * согласованность индекса и widget сохраняется - та же отказная ветка, что и
 * при отказе вставки.
 */
void forma_widget_name_commit(FormaWidget *widget, char *staged) {
	if (!widget || !widget->window || !staged) return;

	uintptr_t owner = 0;
	if (forma_namemap_get(&widget->window->name_index, staged, &owner)) {
		if ((FormaWidget *)owner != widget) {
			free(staged);
			return;
		}
		/* Своя запись: slot снимается, чтобы ключом стал новый буфер имени. */
		(void)forma_namemap_remove(&widget->window->name_index, staged);
	}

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
 *
 * KD-01 (K3): удаляется только запись, владелец которой - этот widget.
 * Иначе освобождение имени чужим виджетом снимало бы из индекса запись
 * законного владельца, и живой widget с корректным именем переставал
 * находиться.
 */
void forma_widget_name_clear(FormaWidget *widget) {
	if (!widget || !widget->name) return;

	if (widget->window) {
		uintptr_t owner = 0;
		if (forma_namemap_get(&widget->window->name_index, widget->name, &owner) && (FormaWidget *)owner == widget)
			(void)forma_namemap_remove(&widget->window->name_index, widget->name);
	}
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
	/* Этап 7 (FloatWin): anchor-ссылки спутников owner снимаются до
	 * освобождения widget — небезопасных указателей не остаётся. */
	forma_window_floatwin_on_widget_destroy(window, widget);

	if (window->custom_titlebar == widget) {
		window->custom_titlebar = NULL;
		if (window->platform) forma_platform_window_set_custom_titlebar(window->platform, false);
	}

	forma_widget_name_clear(widget);
	forma_widget_unregister(widget);
	forma_widget_events_release(widget);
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

bool forma_widget_set_dimensions(FormaWidget *widget, FormaDimensions dimensions) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !forma_required_size_valid(dimensions.width) || !forma_required_size_valid(dimensions.height)) return false;

	widget->dimensions = dimensions;
	forma_widget_measure_cache_touch(widget);
	return true;
}

FormaDimensions forma_widget_get_dimensions(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(((FormaDimensions){.width = forma_size_auto(), .height = forma_size_auto()}));
	if (widget) return widget->dimensions;

	return (FormaDimensions){
		.width = forma_size_auto(),
		.height = forma_size_auto()
	};
}

/* Nuklear's command narrowing keeps origins inside short and extents inside
 * unsigned short (see forma_widget_nuklear_bounds_safe). A geometry value
 * beyond that domain can never resolve to a renderable rect, so the setter
 * rejects it instead of reserving a hole in the parent's slot stream.
 * Correctly positioned off-screen widgets below the bound keep their slot. */
#define FORMA_WIDGET_COORD_LIMIT ((float)SHRT_MAX)

static bool forma_widget_coord_in_domain(float value) {
	return value >= (float)SHRT_MIN && value <= FORMA_WIDGET_COORD_LIMIT;
}

bool forma_widget_position_valid(FormaPos pos) {
	if (!pos.set) return true;
	if (!isfinite(pos.value)) return false;
	if (!forma_widget_coord_in_domain(pos.value)) return false;
	switch (pos.mode) {
		case FORMA_POS_PX:
		case FORMA_POS_PERCENT:
		case FORMA_POS_CENTER:
		case FORMA_POS_END:
		case FORMA_POS_OUTSET: return true;
		default: return false;
	}
}

bool forma_widget_set_position(FormaWidget *widget, FormaPos x, FormaPos y) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !forma_widget_position_valid(x) || !forma_widget_position_valid(y)) return false;
	widget->position_x = x;
	widget->position_y = y;
	forma_widget_measure_cache_touch(widget);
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
	forma_widget_measure_cache_touch(widget);
	return true;
}

float forma_widget_get_weight(const FormaWidget *widget) { FORMA_THREAD_REJECT(1.0f); return widget ? widget->weight : 1.0f; }

bool forma_widget_set_pivot(FormaWidget *widget, float x, float y) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;
	if (!isfinite(x) || x < 0.0f || x > FORMA_WIDGET_COORD_LIMIT ||
		!isfinite(y) || y < 0.0f || y > FORMA_WIDGET_COORD_LIMIT) return false;
	widget->pivot_x = x;
	widget->pivot_y = y;
	forma_widget_measure_cache_touch(widget);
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
	forma_widget_measure_cache_touch(widget);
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
	forma_widget_measure_cache_touch(widget);
	return true;
}

bool forma_widget_set_background(FormaWidget *widget, FormaColor color) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !forma_color_is_set(color)) return false;

	widget->background = color;
	if (widget->window) widget->window->needs_render = true;
	return true;
}

bool forma_widget_clear_background(FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	if (!widget) return false;

	widget->background = (FormaColor){0};
	if (widget->window) widget->window->needs_render = true;
	return true;
}

bool forma_widget_set_rounding(FormaWidget *widget, float rounding) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !forma_float_nonnegative_valid(rounding)) return false;

	widget->rounding = rounding;
	if (widget->window) widget->window->needs_render = true;
	return true;
}

float forma_widget_get_rounding(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(0.0f);
	return widget ? widget->rounding : 0.0f;
}

bool forma_widget_set_font(FormaWidget *widget, FormaFont *font) {
	FORMA_THREAD_REJECT(false);
	if (!widget || !widget->window || widget->window->destroy_pending) return false;
	if (font && font->window != widget->window &&
	    !forma_window_font_cross_group_allowed(widget->window, font)) return false;

	widget->font = font;
	/* Size-override привязан к базовому шрифту: смена font сбрасывает его —
	 * новая база применяет собственный размер, вариант под неё не создаётся
	 * (создание во время render запрещено). FUI применяет .font раньше
	 * .font_size. */
	widget->font_size = 0.0f;
	forma_widget_measure_cache_touch(widget);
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
		forma_widget_measure_cache_touch(widget);
		return true;
	}
	FormaFont *base = widget->font ? widget->font : window->font;
	if (!base) return false;
	/* MEM-02: вариант шрифта — групповой ресурс (кэш и bake у root): вне
	 * открытого кадра группы вариант создаётся синхронно, внутри — откладывается
	 * задачей в drain следующего кадра. Одиночная проверка окна цели пропускала
	 * чужой кадр группы и превращала вызов в отказ загрузки. */
	if (!forma_window_group_rendering(window)) {
		if (!forma_font_variant_get(window, base, size)) return false;
	} else if (!forma_font_variant_lookup(window, base, size) &&
		!forma_font_variant_post(window, base, size)) {
		return false;
	}
	widget->font_size = size;
	forma_widget_measure_cache_touch(widget);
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

/*
 * Measure-кэш: set-associative таблица с persistent-валидностью. Записи
 * переживают кадры; валидность — (widget->measure_revision,
 * forma_measure_font_revision, font, object_id, ctx, width). Модель — per-node
 * storage + leaf-to-root dirty propagation (Taffy/Yoga): каждый mutator
 * measure-входов повышает revision виджета и его ancestors, структурные
 * коммиты дерева — ancestors изменённого узла, font-события — глобальный
 * font_revision. Выбор по измерениям bench_measure_matrix (MC4, 18
 * сценариев × N=10..100000, варианты dm4096/adaptive/sidecar/persistent):
 * persistent доминирует по времени кадра (steady 20-35x, мутации 3-20x,
 * worst-case churn_50pct 1.9x) при той же памяти — per-pass варианты платят
 * полную пере-меру дерева каждый кадр. object_id входит в каждый ключ —
 * ABA-защита A4 сохранена; аллокации только на росте таблицы.
 */
static bool forma_measure_cache_active;
FormaMeasureCacheStats forma_measure_cache_stats;


/*
 * PERSISTENT-вариант: записи переживают кадры; валидность —
 * (widget->measure_revision, forma_measure_font_revision, font, object_id,
 * ctx, width). Все точки изменения measure-входов обязаны повышать revision
 * (touch: свойство виджета + ancestors; topology-хук: ancestors node;
 * font-события: глобальный font_revision) — закрытый список хуков из
 * MC1-аудита: property-мутаторы (set_layout/constraints/font/font_size,
 * set_* всех классов), traversal-внутренние (edit Input, select Spinner),
 * font-события (set_font Window, apply_descriptions, destroy/load font),
 * структурные коммиты дерева. Хранение — растущая 2-way set-associative
 * таблица: давление роста считают все вытеснения (записи не умирают по
 * эпохе, каждая — реальная коллизия текущей загрузки). Запись 56B (LAY-19
 * добавил nk_context в ключ).
 */
#ifndef FORMA_MEASURE_CACHE_CAPACITY
#define FORMA_MEASURE_CACHE_CAPACITY 4096u
#endif
/* WAYS — степень двойки ≥1: деление sets=slots/WAYS остаётся точным при
 * удвоении slots. */
#ifndef FORMA_MEASURE_CACHE_WAYS
#define FORMA_MEASURE_CACHE_WAYS 2
#endif
#if FORMA_MEASURE_CACHE_WAYS < 1 || (FORMA_MEASURE_CACHE_WAYS & (FORMA_MEASURE_CACHE_WAYS - 1)) != 0
#error "FORMA_MEASURE_CACHE_WAYS must be a power of two"
#endif

typedef struct {
	FormaWidget *widget;
	/* A4: object_id различает старый и новый объект по одному адресу. */
	FormaObjectId object_id;
	/* LAY-19: leaf-меры читают nk->style данного контекста — запись
	 * привязана к nk_context, кросс-контекстное aliasing исключено. */
	const void *ctx;
	FormaFont *font;
	bool constrained;
	float available_width;
	FormaWidgetSize size;
	uint32_t revision;
	uint32_t font_revision;
} FormaMeasureCacheEntry;

static FormaMeasureCacheEntry *forma_measure_cache_table;
static size_t forma_measure_cache_slots;
#define FORMA_MEASURE_CACHE_MAX_SLOTS (1u << 18)
static uint32_t forma_measure_font_revision = 1;
/* MC5: уникальный спрос прошлого окна (различные ключи, запрошенные между
 * begin/end) — триггер роста. Спрос — то, что таблица обязана вместить:
 * рабочий набор кадра. Перекупscription-каскад (ключей дерева больше слотов)
 * держит уникальный спрос порядка всего дерева — рост срабатывает в холодных
 * кадрах и каскад не застревает ниже пер-кадровых порогов вытеснений. Потоки
 * с повторными lookups одних и тех же ключей (пере-меры в layout) и широкие
 * популяции редко запрашиваемых ключей (варианты ширины) спрос не поднимают:
 * попадание по ключу считается один раз за окно, промахи — всегда. Ёмкость
 * следует за рабочим набором, не за популяцией ключей. */
static size_t forma_measure_cache_demand;
static uint8_t forma_measure_cache_window_seq;
/* MC5: тег окна per-way, вне записей таблицы. Запись тега в саму entry
 * делала каждую затронутую строку таблицы грязной — в горячем пути кадра
 * это давало постоянные writeback'и на всех уровнях кэша (steady +15-20%).
 * Плотный массив байт (байт на way) держит грязные строки в компактной
 * области, а строки таблицы остаются чистыми. Перестройка при росте
 * пере-копирует теги (см. forma_measure_cache_migrate); uint8 seq
 * заворачивается через 256 окон — разовый ограниченный недо/пересчёт
 * спроса, направление безопасно. */
static uint8_t forma_measure_cache_way_epoch[FORMA_MEASURE_CACHE_MAX_SLOTS];
static void forma_measure_cache_migrate(FormaMeasureCacheEntry *dst, size_t dst_slots);

size_t forma_measure_cache_memory_bytes(void) {
	return forma_measure_cache_slots * sizeof(FormaMeasureCacheEntry);
}

static void forma_measure_cache_kill_all(void) {
	if (forma_measure_cache_table)
		memset(forma_measure_cache_table, 0, forma_measure_cache_slots * sizeof(FormaMeasureCacheEntry));
}

void forma_widget_measure_cache_invalidate(void) {
	/* Глобальное font-событие: сброс всех записей через обёртку font_revision. */
	forma_measure_font_revision++;
	if (!forma_measure_font_revision) {
		forma_measure_cache_kill_all();
		forma_measure_font_revision = 1;
	}
}

void forma_widget_measure_cache_begin(void) {
	if (forma_measure_cache_slots == 0) {
		forma_measure_cache_slots = FORMA_MEASURE_CACHE_CAPACITY;
		forma_measure_cache_table = calloc(forma_measure_cache_slots, sizeof(FormaMeasureCacheEntry));
		if (!forma_measure_cache_table) forma_measure_cache_slots = 0;
	} else if (forma_measure_cache_demand * 4u > forma_measure_cache_slots * 3u &&
		forma_measure_cache_slots < FORMA_MEASURE_CACHE_MAX_SLOTS) {
		/* MC5: рост по уникальному спросу прошлого окна. Рабочий набор кадра
		 * занимает больше 3/4 ёмкости — инвариант: после роста загрузка
		 * (demand/slots) не превышает 0.75. Запас нужен 2-way наборам: при
		 * загрузке ~1.0 коллизии внутри набора дают вытеснения и каскады
		 * повторных промахов (per_row_lookup), при 0.75 вытеснения единичны.
		 * Холодный прогрев, смена ширины/шрифта, перекупscription-каскад
		 * поднимают спрос выше порога. OOM при росте сохраняет прежнюю
		 * таблицу; успешный рост переносит записи (см.
		 * forma_measure_cache_migrate) — рост больше не стирает кэш. */
		size_t grown = forma_measure_cache_slots * 2u;
		FormaMeasureCacheEntry *table = calloc(grown, sizeof(FormaMeasureCacheEntry));
		if (table) {
			forma_measure_cache_migrate(table, grown);
			free(forma_measure_cache_table);
			forma_measure_cache_table = table;
			forma_measure_cache_slots = grown;
		}
	}
	forma_measure_cache_demand = 0;
	forma_measure_cache_window_seq++;
	forma_measure_cache_active = true;
}

void forma_widget_measure_cache_end(void) {
	forma_measure_cache_active = false;
}

/* Teardown runtime: хранилище освобождается, счётчики сбрасываются;
 * повторный create начинает с базовой ёмкости и revision=1. */
void forma_widget_measure_cache_reset(void) {
	free(forma_measure_cache_table);
	forma_measure_cache_table = NULL;
	forma_measure_cache_slots = 0;
	forma_measure_cache_demand = 0;
	forma_measure_font_revision = 1;
	forma_measure_cache_active = false;
}

void forma_widget_measure_cache_touch(struct FormaWidget *widget) {
	if (!widget || !widget->window) return;
	/* Этап 3 (FloatWin): мутация конфигурации widget — сигнал dirty-gate
	 * спутников (forma_window_frame) и пробуждения wait_event(root). */
	widget->window->needs_render = true;
	if (widget->measure_revision == UINT32_MAX) {
		/* uint32-исчерпание revisions одного виджета — практическая
		 * недостижимость; страховка — полный сброс валидности. */
		forma_measure_cache_kill_all();
		forma_measure_font_revision++;
		widget->measure_revision = 1;
		return;
	}
	widget->measure_revision++;
	FormaTree *tree = &widget->window->tree;
	FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&widget->object));
	/* Родительская цепочка состоит только из живых узлов; граница — count. */
	for (FormaNodeIndex parent = node != FORMA_NODE_INVALID ? tree->nodes[node].parent : FORMA_NODE_INVALID;
		parent != FORMA_NODE_INVALID && parent < tree->nodes_count;
		parent = tree->nodes[parent].parent) {
		FormaWidget *ancestor = tree->nodes[parent].widget;
		if (ancestor && ancestor->measure_revision != UINT32_MAX)
			ancestor->measure_revision++;
	}
}

void forma_measure_cache_topology_changed(struct FormaTree *tree, uint32_t node) {
	if (!tree || node == FORMA_NODE_INVALID || node >= tree->nodes_count) return;
	/* Сам узел: его measure зависит от собственного detached-состояния
	 * (дети пропускаются по цепочке видимости предков) и от набора детей.
	 * Предки: их cached measure агрегирует набор/видимость детей. */
	FormaWidget *self = tree->nodes[node].widget;
	if (self && self->measure_revision != UINT32_MAX)
		self->measure_revision++;
	/* Этап 3 (FloatWin): структурная мутация — сигнал dirty-gate спутников. */
	if (self && self->window) self->window->needs_render = true;
	for (FormaNodeIndex parent = tree->nodes[node].parent;
		parent != FORMA_NODE_INVALID && parent < tree->nodes_count;
		parent = tree->nodes[parent].parent) {
		FormaWidget *ancestor = tree->nodes[parent].widget;
		if (ancestor && ancestor->measure_revision != UINT32_MAX)
			ancestor->measure_revision++;
	}
}

/* Итеративный preorder по поддереву node: bump revision каждого widget.
 * Стек хранит цепочку предков текущего узла строго ниже root-узла —
 * глубина ограничена инвариантом дерева FORMA_TREE_MAX_DEPTH, рекурсия и
 * аллокации не нужны. Backtrack идёт через sibling ЗАВЕРШЁННОГО узла и
 * только потом поднимается; sibling'ы root-узла не посещаются (walk не
 * покидает поддерево). */
static void forma_measure_cache_subtree_touch(struct FormaTree *tree, FormaNodeIndex node) {
	FormaNodeIndex stack[FORMA_TREE_MAX_DEPTH];
	uint32_t depth = 0;
	FormaNodeIndex current = node;
	for (;;) {
		FormaWidget *widget = tree->nodes[current].widget;
		if (widget && widget->measure_revision != UINT32_MAX)
			widget->measure_revision++;
		FormaNodeIndex child = tree->nodes[current].first_child;
		if (child != FORMA_NODE_INVALID && depth < FORMA_TREE_MAX_DEPTH) {
			stack[depth++] = current;
			current = child;
			continue;
		}
		for (;;) {
			if (depth == 0) return;
			FormaNodeIndex parent = stack[--depth];
			FormaNodeIndex sibling = tree->nodes[current].next_sibling;
			if (sibling != FORMA_NODE_INVALID) {
				stack[depth++] = parent;
				current = sibling;
				break;
			}
			current = parent;
		}
	}
}

void forma_measure_cache_visibility_changed(struct FormaTree *tree, uint32_t node) {
	if (!tree || node == FORMA_NODE_INVALID || node >= tree->nodes_count) return;
	/* Поддерево: пока узел скрыт, прямой measure скрытых потомков складывает
	 * в кэш нулевые записи (Box пропускает невидимых детей по цепочке
	 * предков); после возврата видимости такие записи запрещены. Каждый
	 * widget поддерева получает собственный bump — достаточно для
	 * инвалидации записей: предки потомков лежат внутри поддерева. */
	forma_measure_cache_subtree_touch(tree, (FormaNodeIndex)node);
	/* Этап 3 (FloatWin): мутация видимости — сигнал dirty-gate спутников. */
	FormaWidget *self = tree->nodes[node].widget;
	if (self && self->window) self->window->needs_render = true;
	/* Предки: агрегируют набор видимых children. */
	for (FormaNodeIndex parent = tree->nodes[node].parent;
		parent != FORMA_NODE_INVALID && parent < tree->nodes_count;
		parent = tree->nodes[parent].parent) {
		FormaWidget *ancestor = tree->nodes[parent].widget;
		if (ancestor && ancestor->measure_revision != UINT32_MAX)
			ancestor->measure_revision++;
	}
}

/* P02: хеширование содержимого ключа (адрес + флаг + ширина); остаток
 * берётся маской по степени двойки (slots/WAYS). L1: ширина примешивается
 * к ключу — constrained- и unconstrained-записи одного виджета не
 * вытесняют друг друга. MC5: финализатор — fmix64 (murmur3): прежний
 * хвост с 32-битными константами на 64-битных указателях оставлял
 * старшие байты адреса почти без влияния на младшие биты, и аллокации
 * идущих подряд виджетов кластеризовались в одних наборах — на части
 * размеров таблиц это давало устойчивые циклы вытеснений в наборах
 * (per_row_lookup: сотни рядов пере-мерялись каждый кадр при загрузке
 * 0.5). */
static size_t forma_measure_cache_hash(const FormaWidget *widget, const void *ctx, bool constrained, float available_width) {
	uint64_t key = (uint64_t)(uintptr_t)widget;
	key ^= (uint64_t)(uintptr_t)ctx * 0x9e3779b97f4a7c15ULL; /* LAY-19 */
	key ^= key >> 17;
	key *= 0xed5ad4bbULL;
	if (constrained) {
		/* NaN в сравнении никогда не совпадает, поэтому явный флаг
		 * constrained различает режимы даже при одинаковых битах. */
		uint32_t bits;
		memcpy(&bits, &available_width, sizeof(bits));
		key ^= (uint64_t)bits << 13;
		key *= 0x85ebca6bULL;
	}
	key ^= key >> 33;
	key *= 0xff51afd7ed558ccdULL;
	key ^= key >> 33;
	key *= 0xc4ceb9fe1a85ec53ULL;
	key ^= key >> 33;
	return (size_t)key;
}

/* MC5: перенос записей в удвоенную таблицу вместо обнуления. Рост без
 * миграции стирал весь кэш — каждый рост стоил один холодный кадр
 * (полная пересборка), а последовательность удвоений на растущем дереве
 * выжигала кэш многократно. Перенос пере-хеширует каждую запись в новую
 * маску наборов; порядок LRU внутри набора не сохраняется (обход
 * произволен), потеря допускается только при переполнении набора приёмника
 * (загрузка приёмника ≤0.5 — единицы записей, каждая лишь пере-меряется).
 * Теги окна per-way пере-копируются в индексацию приёмника — иначе первое
 * окно после роста пересчитало бы спрос по всем найденным ключам (ложный
 * пик — лишняя ступень роста). O(alive). */
static void forma_measure_cache_migrate(FormaMeasureCacheEntry *dst, size_t dst_slots) {
	for (size_t i = 0; i < forma_measure_cache_slots; i++) {
		FormaMeasureCacheEntry entry = forma_measure_cache_table[i];
		if (!entry.widget) continue;
		uint8_t epoch = forma_measure_cache_way_epoch[i];
		size_t set = forma_measure_cache_hash(entry.widget, entry.ctx, entry.constrained,
			entry.available_width) & (dst_slots / FORMA_MEASURE_CACHE_WAYS - 1u);
		FormaMeasureCacheEntry *slot = &dst[set * FORMA_MEASURE_CACHE_WAYS];
		for (unsigned way = 0; way < FORMA_MEASURE_CACHE_WAYS; ++way, ++slot) {
			if (!slot->widget) {
				*slot = entry;
				forma_measure_cache_way_epoch[set * FORMA_MEASURE_CACHE_WAYS + way] = epoch;
				break;
			}
		}
	}
}

static FormaMeasureCacheEntry *forma_measure_cache_lookup(FormaWidget *widget, const void *ctx, FormaFont *font,
	bool constrained, float available_width) {
	if (!forma_measure_cache_table) return NULL;
	size_t set = forma_measure_cache_hash(widget, ctx, constrained, available_width) &
		(forma_measure_cache_slots / FORMA_MEASURE_CACHE_WAYS - 1u);
	FormaMeasureCacheEntry *entry = &forma_measure_cache_table[set * FORMA_MEASURE_CACHE_WAYS];
	for (unsigned way = 0; way < FORMA_MEASURE_CACHE_WAYS; ++way, ++entry) {
		if (entry->widget == widget && entry->object_id == forma_object_id(&widget->object) &&
			entry->ctx == ctx &&
			entry->font == font &&
			entry->constrained == constrained &&
			(!constrained || entry->available_width == available_width) &&
			entry->revision == widget->measure_revision &&
			entry->font_revision == forma_measure_font_revision) {
			/* MC5: попадание считается в спросе окна один раз — по тегу
			 * окна way'а в плотном массиве. Повторные lookups того же ключа
			 * (пере-меры в layout) спрос не поднимают. Запись таблицы не
			 * трогаем — строки горячего пути остаются чистыми. */
			uint8_t *epoch = &forma_measure_cache_way_epoch[set * FORMA_MEASURE_CACHE_WAYS + way];
			if (*epoch != forma_measure_cache_window_seq) {
				forma_measure_cache_demand++;
				*epoch = forma_measure_cache_window_seq;
			}
			return entry;
		}
	}
	forma_measure_cache_demand++;
	return NULL;
}

/* Новая запись занимает way 0, остальные сдвигаются к старшему way (стек
 * LRU): при высокой загрузке наборов запись выживает, пока в её set не
 * пришли WAYS более свежих ключей. Давление роста — все вытеснения: записи
 * persistent-варианта не умирают по эпохе, каждое вытеснение — коллизия
 * живой загрузки. */
static void forma_measure_cache_store(FormaWidget *widget, const void *ctx, FormaFont *font,
	bool constrained, float available_width, FormaWidgetSize result) {
	if (!forma_measure_cache_table) return;
	size_t set = forma_measure_cache_hash(widget, ctx, constrained, available_width) &
		(forma_measure_cache_slots / FORMA_MEASURE_CACHE_WAYS - 1u);
	FormaMeasureCacheEntry *slot = &forma_measure_cache_table[set * FORMA_MEASURE_CACHE_WAYS];
	for (unsigned way = FORMA_MEASURE_CACHE_WAYS - 1u; way > 0u; --way)
		slot[way] = slot[way - 1];
	slot[0] = (FormaMeasureCacheEntry){
		.widget = widget,
		.object_id = forma_object_id(&widget->object),
		.ctx = ctx,
		.font = font,
		.constrained = constrained,
		.available_width = available_width,
		.size = result,
		.revision = widget->measure_revision,
		.font_revision = forma_measure_font_revision
	};
}



FormaWidgetSize forma_widget_measure(FormaWidget *widget, void *context) {
	if (!widget || !widget->klass || !widget->klass->measure) return (FormaWidgetSize){0};
	FormaFont *font = forma_widget_effective_font(widget);
	bool cached = forma_measure_cache_active;
	if (cached) {
		FormaMeasureCacheEntry *entry = forma_measure_cache_lookup(widget, context, font, false, 0.0f);
		if (entry) {
			forma_measure_cache_stats.hits++;
			forma_widget_apply_font(widget);
			return entry->size;
		}
		forma_measure_cache_stats.misses++;
	}
	forma_widget_apply_font(widget);
	FormaWidgetSize result = widget->klass->measure(widget, context);
	if (cached && font) {
		/* LAY-20: при отсутствующем effective-font leaf-меры вырождены
		 * ({0}) — такая запись переживёт бейк шрифта до следующего
		 * font_revision-бампа и зацементит невидимый текст. Неудачная
		 * мера в кэш не попадает. */
		/* Последний писатель wins: вложенное измерение чужого ключа с тем же
		 * набором перезаписывается результатом внешнего ключа. */
		forma_measure_cache_store(widget, context, font, false, 0.0f, result);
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
		FormaMeasureCacheEntry *entry = forma_measure_cache_lookup(widget, context, font, true, available_width);
		if (entry) {
			forma_measure_cache_stats.hits++;
			forma_widget_apply_font(widget);
			return entry->size;
		}
		forma_measure_cache_stats.misses++;
	}
	forma_widget_apply_font(widget);
	FormaWidgetSize result = widget->klass->measure_constrained(widget, context, available_width);
	if (cached && font) { /* LAY-20: см. forma_widget_measure */
		forma_measure_cache_store(widget, context, font, true, available_width, result);
	}
	return result;
}

/* L1: AUTO-ось при заданной доступной ширине; FIXED клампится, FILL вносит
 * собственный min — те же правила, что в forma_widget_resolve_intrinsic_axis. */
float forma_widget_resolve_intrinsic_axis_constrained(FormaWidget *widget, FormaWidgetAxis axis, float available_width, void *context) {
	if (!widget) return 0.0f;

	FormaSize size = axis == FORMA_WIDGET_AXIS_WIDTH ? widget->dimensions.width : widget->dimensions.height;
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

	FormaSize size = axis == FORMA_WIDGET_AXIS_WIDTH ? widget->dimensions.width : widget->dimensions.height;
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

	FormaSize size = axis == FORMA_WIDGET_AXIS_WIDTH ? widget->dimensions.width : widget->dimensions.height;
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
		/* OUTSET: начало child на value за концевым краем области;
		 * child_size не участвует — отступ сохраняется при resize child. */
		case FORMA_POS_OUTSET: result = area + value; break;
		default: return false;
	}
	if (!isfinite(result) || result > FLT_MAX || result < -FLT_MAX) return false;
	*offset = (float)result;
	return isfinite(*offset);
}

/*
 * PX/PERCENT/OUTSET ставят в разрешённую координату начальный край child;
 * pivot переносит эту точку внутрь child (pivot·S от края). CENTER и END
 * уже фиксируют центр/конец child, поэтому pivot не применяется.
 */
bool forma_pos_resolve_pivot(FormaPos pos, float available, float child_size, float pivot, float *offset) {
	if (!forma_pos_resolve(pos, available, child_size, offset)) return false;
	if (!pos.set) return true;
	if (!isfinite(pivot) || pivot < 0.0f) return false;
	switch (pos.mode) {
		case FORMA_POS_PX:
		case FORMA_POS_PERCENT:
		case FORMA_POS_OUTSET: {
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
static bool forma_widget_clip_hit_bounds(struct FormaWindow *window, struct nk_rect *bounds, float quantum) {
	if (!window || !bounds) return false;

	struct nk_command_buffer *canvas = forma_scope_canvas(window);
	if (!canvas) return false;

	struct nk_rect clip = canvas->clip;
	float left = bounds->x;
	float top = bounds->y;
	float right = bounds->x + bounds->w;
	float bottom = bounds->y + bounds->h;
	float clip_right = clip.x + clip.w;
	float clip_bottom = clip.y + clip.h;

	/* K3 (owner Q1): hit-clip mirrors the backend draw-list edge snap
	 * (forma_pixel_snap_edge), not the engine's int truncation: quantizing
	 * each shared edge with the same rounding on the same physical grid
	 * keeps neighbouring regions contiguous AND moves hit ownership at the
	 * exact pixel where painting flips. quantum <= 0 disables (root region,
	 * see forma_widget_register_hit_region). */
	if (quantum > 0.0f) {
		left = forma_pixel_snap_edge(left, quantum);
		top = forma_pixel_snap_edge(top, quantum);
		right = forma_pixel_snap_edge(right, quantum);
		bottom = forma_pixel_snap_edge(bottom, quantum);
		clip.x = forma_pixel_snap_edge(clip.x, quantum);
		clip.y = forma_pixel_snap_edge(clip.y, quantum);
		clip_right = forma_pixel_snap_edge(clip_right, quantum);
		clip_bottom = forma_pixel_snap_edge(clip_bottom, quantum);
	}

	if (clip.x > left) left = clip.x;
	if (clip.y > top) top = clip.y;
	if (clip_right < right) right = clip_right;
	if (clip_bottom < bottom) bottom = clip_bottom;

	if (right <= left || bottom <= top) return false;

	*bounds = nk_rect(left, top, right - left, bottom - top);
	return true;
}

/* Квант hit/clip-сетки окна (K3): логический размер одного физического
 * пикселя — тот же источник, что у draw-list config.pixel_round
 * (logical/display, platform/sdl3.c). Неизвестный scale даёт 1.0: сетка
 * 100% DPI совпадает с прежним int-зеркалом движка. Общий контракт
 * (LAY-15): переиспользуется регистрацией strip-регионов полосы
 * (forma_scrollbar.c) через forma_widget_internal.h.
 */
float forma_widget_hit_quantum(const FormaWindow *window) {
	float scale = window && window->platform ? forma_platform_window_scale(window->platform) : 0.0f;
	if (!(scale > 0.0f) || !isfinite(scale)) return 1.0f;
	return 1.0f / scale;
}

/* Nuklear truncates widget bounds to int, and its command headers narrow
 * them further to short/unsigned-short. Keep values outside that numeric
 * domain out of its casts without changing the saved FormaPos. */
bool forma_widget_nuklear_bounds_safe(struct nk_rect bounds) {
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

	bool is_visible = bounds.w > 0.0f && bounds.h > 0.0f &&
		forma_widget_clip_hit_bounds(widget->window, &visible, forma_widget_hit_quantum(widget->window));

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
	/* The root covers the whole client area; quantizing its edges would cut
	 * off the last device row/column whenever the logical size is fractional
	 * (any non-100% DPI), leaving painted pixels unclickable. */
	float quantum = forma_object_id(&widget->object) == widget->window->root_id
		? 0.0f : forma_widget_hit_quantum(widget->window);
	if (!forma_widget_clip_hit_bounds(widget->window, &bounds, quantum)) return;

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
	if (!widget || !widget->window || !nk || !forma_scope_is_open(widget->window)) return;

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
	/* LAY-42: контейнеры с собственным пушем (Box/Float/Recycler) сами
	 * санитизируют выталкиваемый rect и синхронизируют учёт (курсор/extent);
	 * для их слотов эта общая проверка не срабатывает (слот уже safe) и
	 * остаётся источником истины только для движковых слотов без пуша. */
	if (nk && forma_scope_layout(parent->window) &&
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
	if (forma_scope_widgets_disabled(widget->window)) return false;
	/* Контент собственной панели popup не блокируется ею (панели основного
	 * дерева блокируют как раньше); панель сверяется по поддереву owner. */
	FormaObjectId self = forma_object_id(&widget->object);
	const FormaEventCore *core = &widget->window->event_core;
	FormaPlatformWindow *pf = widget->window->platform;
	if (forma_overlay_input_blocked_for(widget->window, self, core->mouse_x, core->mouse_y)) return false;
	/* Переход этого кадра: точка нажатия осмысленна тогда же, stale-позиция
	 * прошлого жеста визуал и hover не блокирует. */
	if (forma_platform_input_button_clicked(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT)) {
		float ex, ey;
		forma_platform_input_button_edge_point(pf, FORMA_EVENT_MOUSE_BUTTON_LEFT, &ex, &ey);
		if (forma_overlay_input_blocked_for(widget->window, self, ex, ey)) return false;
	}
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

const FormaPlatformWindow *forma_widget_platform(const FormaWidget *widget) {
	if (!widget || !widget->window) return NULL;
	return widget->window->platform;
}

void forma_widget_cursor(const FormaWidget *widget, float *x, float *y) {
	if (!widget || !widget->window) {
		if (x) *x = 0.0f;
		if (y) *y = 0.0f;
		return;
	}
	if (x) *x = widget->window->event_core.mouse_x;
	if (y) *y = widget->window->event_core.mouse_y;
}

/*
 * Identity API. Идентичность виджета живёт в ядре (FormaObject.object.id);
 * наружу она отдаётся значением, а не ссылкой, и разрешается обратно только
 * через дерево конкретного Window — тот же контракт, что у
 * forma_window_find_widget по строке имени.
 */
FORMA_API FormaObjectId forma_widget_get_id(const FormaWidget *widget) {
	FORMA_THREAD_REJECT(0);
	if (!widget) return 0;
	return forma_object_id(&widget->object);
}

FORMA_API FormaWidget *forma_widget_resolve(FormaWindow *window, FormaObjectId id) {
	FORMA_THREAD_REJECT(NULL);
	if (!window || !id) return NULL;

	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, id);
	if (node == FORMA_NODE_INVALID) return NULL;
	if (forma_tree_is_pending_delete(tree, node)) return NULL;
	return forma_tree_widget(tree, node);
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

void forma_widget_draw_focus_ring(struct FormaWindow *window, struct nk_rect bounds, float radius, FormaColor color) {
	if (!window) return;
	struct nk_command_buffer *canvas = forma_scope_canvas(window);
	if (!canvas) return;
	/* LAY-15 (owner Q1): ручного +0.5f смещения нет — оно появилось до
	 * снапа рёбер в draw list (4786863) и после него только удваивало
	 * компенсацию на целочисленных началах (рамка уезжала на пиксель от
	 * границы виджета). nk_draw_list_snap_rect_edges квантует rect кольца
	 * тем же правилом, что заливку и hit-регионы. Радиус концентричен
	 * углу виджета (тот же rect), clamp по короткой стороне сохраняется. */
	if (bounds.w <= 0.0f || bounds.h <= 0.0f) return;
	float ring_radius = radius > 0.0f ? radius : 0.0f;
	float max_radius = (bounds.w < bounds.h ? bounds.w : bounds.h) * 0.5f;
	if (ring_radius > max_radius) ring_radius = max_radius;
	nk_stroke_rect(canvas, bounds, ring_radius, 1.0f, forma_nuklear_color(color));
}
