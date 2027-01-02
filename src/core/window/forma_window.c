#include <math.h>
#include <stdlib.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>
#include <forma/forma_popup.h>
#include <forma/forma_window.h>
#include <forma/forma_floatwin.h>

#include "core/resources/forma_font_internal.h"
#include "core/widgets/image/forma_image_internal.h"
#include "core/components/recycler/forma_recycler_internal.h"
#include "core/components/tooltip/forma_tooltip_internal.h"
#include "core/components/popup/forma_popup_internal.h"
#include "core/diag/forma_diag_internal.h"
#include "core/forma_internal.h"
#include "core/scroll/forma_scroll_internal.h"
#include "core/widgets/forma_nuklear_internal.h"
#include "core/overlay/forma_overlay_internal.h"
#include "core/screen/forma_screen_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"
#include "core/widgets/forma_measure_cache_internal.h"
#include "platform/platform.h"

#define FORMA_WINDOW_DEFAULT_BACKGROUND forma_color_rgb(24, 24, 24)

static bool forma_window_config_valid(const FormaWindowConfig *config) {
	if (!config || config->width <= 0 || config->height <= 0) return false;
	if (config->min_width < 0 || config->min_height < 0 || config->max_width < 0 || config->max_height < 0) return false;
	if (config->max_width && config->min_width > config->max_width) return false;
	if (config->max_height && config->min_height > config->max_height) return false;
	if (config->min_width && config->width < config->min_width) return false;
	if (config->min_height && config->height < config->min_height) return false;
	if (config->max_width && config->width > config->max_width) return false;
	if (config->max_height && config->height > config->max_height) return false;
	/* Этап 5: rounding — конечное значение >= 0; невалидный отвергает
	 * конфигурацию целиком (как отрицательные размеры). */
	if (config->rounding.set && (!isfinite(config->rounding.value) || config->rounding.value < 0.0f)) return false;
	return true;
}

static void forma_window_destroy_remaining_widgets(FormaWindow *window) { while (window->widgets_head) forma_widget_destroy_unchecked(window->widgets_head); }

/* Этап 5: запрошенная прозрачность не состоялась (платформа не дала
 * SDL_WINDOW_TRANSPARENT) — окно остаётся прямоугольным. Предупреждение
 * один раз на окно: записывается при создании, других путей записи нет.
 * KIND_INFO: создание и рендер не прерваны. Запрос прозрачности (и потому
 * гейт диагностики) различен для root и спутника: у root это только явный
 * config->transparent (rounding не применим к окну с системным титлбаром
 * и прозрачность из-за него не запрашивается), у безрамочного спутника —
 * transparent либо rounding > 0. */
static void forma_window_transparency_diag(const FormaWindow *window, const FormaWindowConfig *config) {
	if (!window || !window->platform) return;
	bool transparency_requested = forma_window_is_floatwin(window)
		? (forma_bool_is_set(config->transparent) && config->transparent.value)
			|| (config->rounding.set && config->rounding.value > 0.0f)
		: forma_bool_is_set(config->transparent) && config->transparent.value;
	if (!transparency_requested) return;
	if (forma_platform_window_is_transparent(window->platform)) return;
	forma_diag_record(0, 0, FORMA_DIAG_KIND_INFO, FORMA_DIAG_CAT_LIFECYCLE,
		FORMA_DIAG_REASON_WINDOW_TRANSPARENCY_UNAVAILABLE, 0, 0);
}

/* Rounding-контракт: скругление применимо безрамочным окнам — спутникам
 * (popup-класс) и основному окну с активным кастомным титлбаром. Основное
 * окно создаётся с системным титлбаром (кастомный устанавливается только
 * после создания), поэтому rounding при создании неприменим: INFO один
 * раз на окно. Переключение титлбара позже пере-применяет скругление
 * молча — повторных записей нет. */
static void forma_window_rounding_diag(const FormaWindow *window, const FormaWindowConfig *config) {
	if (!window || forma_window_is_floatwin(window)) return;
	if (!(config->rounding.set && config->rounding.value > 0.0f)) return;
	forma_diag_record(0, 0, FORMA_DIAG_KIND_INFO, FORMA_DIAG_CAT_LIFECYCLE,
		FORMA_DIAG_REASON_WINDOW_ROUNDING_IGNORED, 0, 0);
}

/* T1: снятие очереди без выполнения — window уничтожается. D07: задачи,
 * владеющие userdata, освобождают его через dtor - тело задачи не
 * выполнится никогда. Отброшенные задачи получают POST_TASK_DROPPED
 * (STEP, FULL) с op-контекстом постановщика из узла; journal ещё активен —
 * forma_runtime_stop выполняется позже в forma_window_cleanup. */
static void forma_window_tasks_drop(FormaWindow *window) {
	FormaWindowTask *task = window->task_head;
	while (task) {
		FormaWindowTask *next = task->next;
		forma_diag_record(task->diag_op, task->diag_parent, FORMA_DIAG_KIND_STEP,
			FORMA_DIAG_CAT_LIFECYCLE, FORMA_DIAG_REASON_POST_TASK_DROPPED, 0, 0);
		if (task->dtor) task->dtor(task->userdata);
		free(task);
		task = next;
	}
	window->task_head = NULL;
	window->task_tail = NULL;
}

static void forma_window_cleanup(FormaWindow *window);

/* Этап 3 (FloatWin): резолвер владельца группового ресурсного реестра.
 * Ресурсы share group (шрифты, кэш size-вариантов) принадлежат root -
 * producer атласа; forma_font_load через любое окно группы регистрирует
 * ресурс у root. Единственная точка обобщения ресурсной архитектуры. */
FormaWindow *forma_window_resource_owner(FormaWindow *window) {
	return window && window->floatwin_owner ? window->floatwin_owner : window;
}

/* WIN-14: см. forma_window_internal.h. */
bool forma_window_is_floatwin(const FormaWindow *window) {
	return window && window->floatwin_owner != NULL;
}

bool forma_window_group_rendering(const FormaWindow *window) {
	if (!window) return false;
	const FormaWindow *root = window->floatwin_owner ? window->floatwin_owner : window;
	if (root->render_depth) return true;
	for (const FormaWindow *sat = root->floatwins_head; sat; sat = sat->floatwin_next)
		if (sat->render_depth) return true;
	return false;
}

/* Этап 3 (FloatWin): root эффективен для спутников - не скрыт forma_window_hide
 * и не свёрнут (состояние читается с SDL-флагов на момент вызова: переходы
 * minimize/restore асинхронны и подхватываются ближайшим каскадным проходом). */
bool forma_window_root_effectively_visible(FormaWindow *root) {
	if (!root || !root->platform || root->hidden) return false;
	return forma_platform_window_get_state(root->platform) != FORMA_WINDOW_STATE_MINIMIZED;
}

/* WIN-15: см. forma_window_internal.h. Спутник скрыт вместе с root:
 * floatwin_effective_visible обновляется sync_visible каждого каскада,
 * здесь читается без пересчёта (минимум один каскад уже прогнался после
 * любого перехода root). */
bool forma_window_effectively_visible(FormaWindow *window) {
	if (!window) return false;
	if (forma_window_is_floatwin(window))
		return window->floatwin_effective_visible;
	return forma_window_root_effectively_visible(window);
}

/* WIN-08: пересчёт геометрии до нативного показа на переходе false→true;
 * определение ниже (этап 7). */
static void forma_window_floatwin_sync_scaled_size(FormaWindow *sat);

/* Этап 3 (FloatWin): библиотека - единственный авторитет нативной видимости
 * спутника; SDL сам рекурсивно скрывает/восстанавливает popups с parent
 * (SDL_video.c HideWindow/ShowWindow), но minimize root нативно не покрывает
 * все платформы. Синхронизация идемпотентна: SDL_ShowWindow/HideWindow
 * no-op для уже установленных состояний. */
void forma_window_floatwin_sync_visible(FormaWindow *root, FormaWindow *sat) {
	if (!root || !sat || !sat->platform) return;
	bool effective = !sat->hidden && forma_window_root_effectively_visible(root);
	/* WIN-05: закрытый или уничтожаемый спутник не может быть видим;
	 * ledger-переход в false уводит нативную поверхность с экрана до
	 * освобождения (destroy). */
	if (!sat->open || sat->destroy_pending) effective = false;
	/* Этап 7: скрытие/закрытие anchor-виджета временно скрывает спутник;
	 * восстановление anchor восстанавливает запрошенную приложением
	 * видимость (§6.5 API-DRAFT: запрошенная vs эффективная). Лес-принадлежность
	 * (widget_effectively_visible) не видит detach-флаги - они проверяются
	 * цепочкой предков, как в forma_widget_get_bounds. */
	if (effective && sat->floatwin_anchor) {
		FormaObjectId anchor_id = forma_object_id(&sat->floatwin_anchor->object);
		effective = forma_window_widget_effectively_visible(root, anchor_id);
		if (effective) {
			const FormaTree *anchor_tree = &root->tree;
			FormaNodeIndex anchor_node = forma_tree_find(anchor_tree, anchor_id);
			effective = anchor_node != FORMA_NODE_INVALID &&
				forma_tree_is_visible(anchor_tree, anchor_node);
		}
	}
	/* WIN-06: ранний выход только по равенству ledger сверял книжную
	 * видимость; WM/ОС скрывает и показывает owned-поверхности помимо
	 * приложения (Win+D, ShowOwnedPopups, workspace-переключения), и тогда
	 * каскад никогда не reconciles'ил натив - пропавшие/фантомные
	 * поверхности. Сверка обязательна: ledger-переход ИЛИ рассогласование
	 * с фактическим флагом SDL применяются; совпадение обоих - no-op. */
	bool native_visible = forma_platform_window_get_visible(sat->platform);
	if (sat->floatwin_effective_visible == effective && native_visible == effective) return;
	sat->floatwin_effective_visible = effective;
	/* WIN-08: переход к видимости обязан наносить геометрию ДО нативного
	 * show - иначе surface всплывает на последней применённой позиции
	 * (root мог resize-нуться или anchor сместиться, пока окно было
	 * скрыто) минимум на кадр. Кадр root к этому моменту каскада уже
	 * выполнен - bounds anchor актуальны; функции идемпотентны и
	 * дёшевы. Тот же порядок нужен и при reconciled-show без ledger-
	 * перехода (WM показал/скрыл поверхность сам). */
	if (effective) {
		forma_window_floatwin_resolve_geometry(root, sat);
		forma_window_floatwin_sync_scaled_size(sat);
	}
	/* Нативное состояние может уже совпадать: ОС сама скрывает/показывает
	 * owned popup при minimize/restore root, а SDL_HideWindow(root) сам
	 * скрывает детей (restore_on_show). Лишний set_visible гонится с
	 * WM_SHOWWINDOW и портит Win32-книгу ShowOwnedPopups - при следующих
	 * циклах popup остаётся видимым. Нативный вызов только при расхождении
	 * (свежий show, явный hide/show спутника, WIN-06-рассогласование). */
	if (native_visible != effective)
		forma_platform_window_set_visible(sat->platform, effective);
	/* Переход к видимости требует кадра: после OS-hide/restore presented-буфер
	 * прозрачного окна не гарантирован, а dirty-gate кадра спутника иначе
	 * пропустит traversal/swap — окно видимо, но без present до ввода. */
	if (effective) sat->needs_render = true;
}

/* Этап 7 (FloatWin): DPI-смена поверхности спутника меняет нативный размер
 * при прежнем логическом; запрошенный set_size пере-применяется в масштабе
 * новой поверхности (пере-применение идентифемпотентно по кэшу масштаба). */
static void forma_window_floatwin_sync_scaled_size(FormaWindow *sat) {
	if (!sat->floatwin_size_w) return;
	float scale = forma_platform_window_scale(sat->platform);
	if (!(scale > 0.0f) || sat->floatwin_applied_scale == scale) return;
	if (!forma_platform_window_set_logical_size(sat->platform,
			sat->floatwin_size_w, sat->floatwin_size_h)) return;
	sat->floatwin_applied_scale = scale;
	sat->needs_render = true;
}

/* Этап 2: снятие спутника из интрузивного списка владения root. */
static void forma_window_floatwin_unlink(FormaWindow *window) {
	FormaWindow *owner = window->floatwin_owner;
	if (!owner) return;
	FormaWindow **link = &owner->floatwins_head;
	FormaWindow *prev = NULL;
	while (*link && *link != window) {
		prev = *link;
		link = &(*link)->floatwin_next;
	}
	if (*link) {
		*link = window->floatwin_next;
		if (owner->floatwins_tail == window) owner->floatwins_tail = prev;
	}
	window->floatwin_owner = NULL;
	window->floatwin_next = NULL;
}

/*
 * Этап 2: root каскадит спутников ДО собственного teardown (иначе platform
 * destroy root уничтожил бы share group при живых устройствах спутников).
 * Ссылки next/owner снимаются заранее - cleanup спутника не мутирует
 * уничтожаемый список.
 */
static void forma_window_floatwins_cascade(FormaWindow *window) {
	FormaWindow *sat = window->floatwins_head;
	window->floatwins_head = NULL;
	window->floatwins_tail = NULL;
	while (sat) {
		FormaWindow *next = sat->floatwin_next;
		sat->floatwin_next = NULL;
		/* floatwin_owner НЕ снимается: forma_window_cleanup различает
		 * спутника по is_floatwin (owner != NULL), и сброс до cleanup
		 * уводил teardown спутника в root-путь - forma_runtime_stop
		 * обнулял владельца при живом root, и следующий же
		 * FORMA_THREAD_REJECT (forma_popup_destroy в цикле cleanup)
		 * переставал убирать панель из popups_head, зацикливая teardown.
		 * Unlink спутника в cleanup безопасен: список владельца уже
		 * пуст (head/tail сняты выше). */
		forma_window_cleanup(sat);
		sat = next;
	}
}

/* Р-4: процессный реестр живых окон (root и спутники) для forma_window_resolve.
 * Однопоточный UI-путь: регистрация в конце успешного создания, снятие первым
 * действием forma_window_cleanup (путь каскада спутников и fail-путь создания
 * проходят через тот же cleanup; снятие незарегистрированного окна — no-op). */
static FormaWindow *forma_windows_registry_head = NULL;

static void forma_windows_registry_push(FormaWindow *window) {
	window->next_window = forma_windows_registry_head;
	forma_windows_registry_head = window;
}

static void forma_windows_registry_remove(FormaWindow *window) {
	FormaWindow **link = &forma_windows_registry_head;
	while (*link && *link != window) link = &(*link)->next_window;
	if (*link) *link = window->next_window;
	window->next_window = NULL;
}

static void forma_window_cleanup(FormaWindow *window) {
	if (!window) return;
	bool satellite = forma_window_is_floatwin(window);
	forma_windows_registry_remove(window);
	/* Порядок: сначала destroyed-метки диалогов (SDL callback перестаёт
	 * постить), затем drop очереди - поставленная доставка снимается, а
	 * pending-ref'ы уже отпущены forma_dialog_window_cleanup. */
	if (satellite) forma_window_floatwin_unlink(window);
	else forma_window_floatwins_cascade(window);
	forma_dialog_window_cleanup(window);
	if (window->task_lock) {
		forma_platform_lock_acquire(window->task_lock);
		forma_window_tasks_drop(window);
		forma_platform_lock_release(window->task_lock);
		forma_platform_lock_destroy(window->task_lock);
		window->task_lock = NULL;
	}
	/* После drop очереди: отброшенные доставочные задачи tray не выполнятся,
	 * pump внутри cleanup отсутствует - принудительное уничтожение безопасно. */
	forma_tray_window_cleanup(window);
	/* Popup-компоненты уничтожаются штатным forma_popup_destroy до
	 * overlays/tree/event-очистки: он снимает overlay, content-поддерево
	 * (дерево вне кадра удаляет немедленно), mouse-observer и window-подписку,
	 * освобождая записи реестра popups_head. Окно уничтожается вне render -
	 * overlays.rendering false, deferred-путь не задействуется, структура
	 * popup освобождается сразу. */
	while (window->popups_head) (void)forma_popup_destroy(window->popups_head);
	/* Tooltip до forma_overlay_destroy: overlay компонента ссылается на его
	 * структуру; Box/Label доуничтожаются общим sweep'ом виджетов ниже. */
	forma_tooltip_window_cleanup(window);
	forma_overlay_destroy(&window->overlays);
	forma_tree_destroy(&window->tree);
	forma_screen_manager_destroy_all(window);
	forma_window_destroy_remaining_widgets(window);
	forma_image_destroy_all(window);
	forma_font_destroy_all(window);
	forma_namemap_destroy(&window->name_index);
	free(window->hit_regions);
	/* Клип-арена funnel'а групп (растёт realloc'ом в forma_nuklear_clip_reserve):
	 * ядро владеет источником, платформенная копия освобождается своим
	 * forma_platform_clip_records_free. Без освобождения destroyed-окно
	 * уносило арену с собой (LSan CI 26.12: прямой leak на окно с
	 * clip-контейнером). */
	free(window->clip_records);
	window->clip_records = NULL;
	window->clip_record_count = 0;
	window->clip_record_capacity = 0;
	free(window->event_core.dirty_widgets);
	/* FUI-05 (V-A): журнал out-слотов живёт только внутри сессии; destroy
	 * вне сессии застает его пустым, destroy из колбэка — освобождает
	 * массив без обнуления слотов (внешняя сессия уже отказала по
	 * destroy_pending; слоты более не разыменовываются). */
	free(window->ui_out_slots);
	window->ui_out_slots = NULL;
	window->ui_out_count = 0;
	window->ui_out_cap = 0;
	forma_event_window_clear(window);
	forma_focus_cleanup(&window->focus);
	/* Этап 2: хранилище measure-кэша глобально - сбрасывает teardown root
	 * (спутники каскадом раньше него); forma_runtime_stop также один. */
	if (!satellite) {
		forma_widget_measure_cache_reset();
	}
	/* K1: носитель корневого скоупа освобождается до уничтожения контекста —
	 * список кадрового обхода ещё жив, и запись обязана быть из него снята. */
	forma_scope_dispose(window, window->platform ? forma_platform_nuklear(window->platform) : NULL,
		&window->root_scope);
	if (window->platform) forma_platform_window_destroy(window->platform);
	if (!satellite) forma_runtime_stop();
	free(window);
}

/* Точка входа runtime: единственный публичный вызов без FORMA_THREAD_REJECT.
 * Op-контекст диагностики создаётся до impl и восстанавливается в
 * единственной точке выхода — ранние возвраты impl гарантированно не
 * оставляют ambient. */
static FormaWindow *forma_window_create_impl(const FormaWindowConfig *config);

FormaWindow *forma_window_create(const FormaWindowConfig *config) {
	FormaDiagOpCtx saved_op = forma_diag_op_ctx();
	(void)forma_diag_op_begin();
	FormaWindow *window = forma_window_create_impl(config);
	forma_diag_op_ctx_restore(saved_op);
	return window;
}

/*
 * EVT-01/EVT-02: предикат «окно держит захват мыши» (platform.h). Захват
 * drag-семантики Event Core означает, что окно ждёт mouse-события за своими
 * границами: платформенный routing доставляет туда zero-id mouse-события и
 * чужие BUTTON_UP с перепроекцией координат.
 */
static bool forma_window_capture_query_cb(void *userdata) {
	FormaWindow *window = userdata;
	for (int b = 0; b < FORMA_EVENT_MOUSE_BUTTON_COUNT; b++) {
		if (window->event_core.press_capture[b] != 0) return true;
	}
	return false;
}

static FormaWindow *forma_window_create_impl(const FormaWindowConfig *config) {
	if (!forma_window_config_valid(config)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_WINDOW_CONFIG_INVALID, 0, 0);
		return NULL;
	}
	FormaWindow *window = calloc(1, sizeof(*window));
	if (!window) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_WINDOW_ALLOC_FAILED, 0, 0);
		return NULL;
	}
	/* Р-4: идентичность до первого отказа-пути — насыщение счётчика id
	 * отклоняет создание целиком. */
	if (!forma_object_init(&window->object)) {
		free(window);
		return NULL;
	}
	/* BEGIN пишется, когда журнал способен принять запись: на первом
	 * запуске кольцо поднимается внутри forma_runtime_start, поэтому до
	 * него BEGIN отклоняется (остаются курсоры ошибки); на ALREADY_ACTIVE
	 * пути журнал уже жив и BEGIN предшествует терминальной ошибке. */
	if (!forma_runtime_start(window)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN, 0, 0);
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			forma_runtime_is_active() ? FORMA_DIAG_REASON_WINDOW_RUNTIME_ALREADY_ACTIVE
				: FORMA_DIAG_REASON_WINDOW_RUNTIME_START_FAILED, 0, 0);
		free(window);
		return NULL;
	}
	forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_LIFECYCLE,
		FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN, 0, 0);
	window->task_lock = forma_platform_lock_create();
	if (!window->task_lock) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_WINDOW_LOCK_FAILED, 0, 0);
		forma_runtime_stop();
		free(window);
		return NULL;
	}
	forma_overlay_init(&window->overlays);
	window->overlays.window = window;
	forma_event_core_init(&window->event_core);
	forma_focus_init(&window->focus);
	if (!forma_tree_init(&window->tree)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_WINDOW_TREE_INIT_FAILED, 0, 0);
		goto fail;
	}
	window->root_color = forma_color_is_set(config->root_color) ? config->root_color : FORMA_WINDOW_DEFAULT_BACKGROUND;
	window->platform = forma_platform_window_create(config);
	if (!window->platform) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_WINDOW_PLATFORM_FAILED, 0, 0);
		goto fail;
	}
	forma_platform_set_capture_query(window->platform, forma_window_capture_query_cb, window);
	forma_window_transparency_diag(window, config);
	forma_window_rounding_diag(window, config);
	window->open = true;
	forma_windows_registry_push(window);
	return window;
fail:
	/* SECONDARY до forma_window_cleanup: cleanup останавливает runtime и
	 * journal — после него запись уже не принимается. */
	forma_diag_record(0, 0, FORMA_DIAG_KIND_SECONDARY, FORMA_DIAG_CAT_LIFECYCLE,
		FORMA_DIAG_REASON_WINDOW_CLEANUP_SECONDARY, 0, 0);
	forma_window_cleanup(window);
	return NULL;
}

/*
 * Этап 3 (FloatWin): публичный API создания спутникового окна (v2 §1-§2).
 * Owner - живое root-окно активного runtime (у owner нет floatwin_owner);
 * UI-поток. Спутник получает собственные tree/overlay/event_core/focus/
 * task-очередь, platform-окно в share group root и шрифты root (adopt).
 * Рендер, ввод, destroy - те же публичные пути, что у root. Клавиатурная
 * политика фиксируется на создание (R-SDL-1).
 */
FormaWindow *forma_floatwin_create(FormaWindow *owner, const FormaFloatWinConfig *config) {
	FORMA_THREAD_REJECT(NULL);
	if (!owner || !config) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, FORMA_DIAG_CAUSE_INVALID_ARGS);
		return NULL;
	}
	if (forma_window_is_floatwin(owner)) {
		/* CAUSE_LIFECYCLE: owner - спутник; состояние не изменяется. */
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, FORMA_DIAG_CAUSE_LIFECYCLE);
		return NULL;
	}
	if (!forma_window_config_valid(&config->window)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_WINDOW_CONFIG_INVALID, 0, 0);
		return NULL;
	}
	if (!forma_runtime_is_active() || owner->destroy_pending) return NULL;
	/* WIN-13: owner - живое root-окно активного runtime (контракт
	 * forma_floatwin.h). Закрытый root (close-request потреблён, open=false)
	 * каскадом спутников больше не занимается - создание породило бы
	 * невидимый zombie window; отказ с диагностикой. */
	if (!owner->open) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, FORMA_DIAG_CAUSE_LIFECYCLE);
		return NULL;
	}

	FormaWindow *window = calloc(1, sizeof(*window));
	if (!window) return NULL;
	if (!forma_object_init(&window->object)) {
		free(window);
		return NULL;
	}
	window->frame_cycle = UINT64_MAX;
	window->floatwin_owner = owner;
	window->task_lock = forma_platform_lock_create();
	if (!window->task_lock) {
		free(window);
		return NULL;
	}
	forma_overlay_init(&window->overlays);
	window->overlays.window = window;
	forma_event_core_init(&window->event_core);
	forma_focus_init(&window->focus);
	if (!forma_tree_init(&window->tree)) goto fail;
	window->root_color = forma_color_is_set(config->window.root_color) ? config->window.root_color : FORMA_WINDOW_DEFAULT_BACKGROUND;
	/* unset/true - фокусируемый; false - SDL_WINDOW_NOT_FOCUSABLE (R-SDL-1:
	 * политика задаётся только на создание). */
	bool focusable = !forma_bool_is_set(config->focusable) || config->focusable.value;
	window->platform = forma_platform_window_create_satellite(owner->platform, &config->window, focusable);
	if (!window->platform) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_WINDOW_PLATFORM_FAILED, 0, 0);
		goto fail;
	}
	forma_platform_set_capture_query(window->platform, forma_window_capture_query_cb, window);
	forma_window_transparency_diag(window, &config->window);
	/* Запрошенная видимость согласована с нативной: popup создаётся
	 * SDL-скрытым (HIDDEN в create_satellite), forma-состояние обязано
	 * совпадать, иначе forma_window_show до первого каскада - no-op
	 * (ранний выход по !hidden) и первый переход видимости делает
	 * sync_visible, а не show(). */
	window->hidden = true;
	/* Владение root (список списку задним числом не восстановить при
	 * параллельных созданиях - однопоточный UI, порядок очереди устойчив). */
	if (owner->floatwins_tail) owner->floatwins_tail->floatwin_next = window;
	else owner->floatwins_head = window;
	owner->floatwins_tail = window;
	window->open = true;
	forma_windows_registry_push(window);
	return window;
fail:
	forma_window_cleanup(window);
	return NULL;
}

FormaWindow *forma_floatwin_get_owner(const FormaWindow *window) {
	FORMA_THREAD_REJECT(NULL);
	return window ? window->floatwin_owner : NULL;
}

/*
 * Этап 7 (FloatWin): геометрия спутника. Координаты — логические px
 * поверхности-источника: клиентская область root (set_position) либо bounds
 * anchor-виджета (set_anchor, смещение добавляется к origin bounds);
 * конверсия в native rel — масштаб root. CENTER/END учитывают логический
 * размер спутника (единый резолвер forma_pos_resolve с виджетами).
 */

static bool forma_floatwin_satellite_valid(FormaWindow *window) {
	return window && !window->destroy_pending && forma_window_is_floatwin(window);
}

bool forma_floatwin_set_position(FormaWindow *floatwin, FormaPos x, FormaPos y) {
	FORMA_THREAD_REJECT(false);
	if (!floatwin || floatwin->destroy_pending || !forma_widget_position_valid(x) ||
		!forma_widget_position_valid(y)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, FORMA_DIAG_CAUSE_INVALID_ARGS);
		return false;
	}
	if (!forma_floatwin_satellite_valid(floatwin)) {
		/* Строго для спутников: живое основное окно — состояние не меняется. */
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, FORMA_DIAG_CAUSE_LIFECYCLE);
		return false;
	}
	if (!forma_pos_is_set(x) && !forma_pos_is_set(y)) return true;
	if (forma_pos_is_set(x)) floatwin->floatwin_pos_x = x;
	if (forma_pos_is_set(y)) floatwin->floatwin_pos_y = y;
	/* Позиционные hints вытесняют anchor: пересчёт следующего каскада
	 * разрешает позицию от клиентской области root. */
	floatwin->floatwin_anchor = NULL;
	floatwin->floatwin_anchor_x = (FormaPos){0};
	floatwin->floatwin_anchor_y = (FormaPos){0};
	return true;
}

bool forma_floatwin_set_size(FormaWindow *floatwin, int width, int height) {
	FORMA_THREAD_REJECT(false);
	if (!floatwin || floatwin->destroy_pending || width < 1 || height < 1) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, FORMA_DIAG_CAUSE_INVALID_ARGS);
		return false;
	}
	if (!forma_floatwin_satellite_valid(floatwin)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, FORMA_DIAG_CAUSE_LIFECYCLE);
		return false;
	}
	floatwin->floatwin_size_w = width;
	floatwin->floatwin_size_h = height;
	/* Нативная клампа min/max (config.window) применяется SDL;
	 * FORMA_EVENT_WINDOW_RESIZED доставляется raw-потоком после фактического
	 * применения. Повтор при смене масштаба поверхности — per-surface DPI
	 * (forma_platform_update_ui_scale читает floatwin_size). */
	return forma_platform_window_set_logical_size(floatwin->platform, width, height);
}

bool forma_floatwin_set_anchor(FormaWindow *floatwin, const FormaWidget *anchor, FormaPos x, FormaPos y) {
	FORMA_THREAD_REJECT(false);
	if (!floatwin || floatwin->destroy_pending || !forma_widget_position_valid(x) ||
		!forma_widget_position_valid(y)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, FORMA_DIAG_CAUSE_INVALID_ARGS);
		return false;
	}
	if (!forma_floatwin_satellite_valid(floatwin)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, FORMA_DIAG_CAUSE_LIFECYCLE);
		return false;
	}
	if (!anchor) {
		/* Отвязка: спутник остаётся на последней эффективной позиции — hints
		 * очищаются, следующий каскад не двигает спутник. */
		floatwin->floatwin_anchor = NULL;
		floatwin->floatwin_anchor_x = (FormaPos){0};
		floatwin->floatwin_anchor_y = (FormaPos){0};
		return true;
	}
	if (anchor->window != floatwin->floatwin_owner) {
		/* anchor обязан быть виджетом дерева основного окна. */
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, FORMA_DIAG_CAUSE_LIFECYCLE);
		return false;
	}
	floatwin->floatwin_anchor = anchor;
	floatwin->floatwin_anchor_x = forma_pos_is_set(x) ? x : (FormaPos){0};
	floatwin->floatwin_anchor_y = forma_pos_is_set(y) ? y : (FormaPos){0};
	/* Anchor вытесняет позиционные hints: отвязка оставляет спутник на
	 * последней эффективной позиции, а не на давнем hint. */
	floatwin->floatwin_pos_x = (FormaPos){0};
	floatwin->floatwin_pos_y = (FormaPos){0};
	return true;
}

void forma_window_floatwin_on_widget_destroy(FormaWindow *window, const FormaWidget *widget) {
	if (!window || !widget) return;
	for (FormaWindow *sat = window->floatwins_head; sat; sat = sat->floatwin_next) {
		if (sat->floatwin_anchor != widget) continue;
		/* Уничтожение anchor: спутник открепляется с сохранением последней
		 * эффективной позиции; ссылка снимается до освобождения widget. */
		sat->floatwin_anchor = NULL;
		sat->floatwin_anchor_x = (FormaPos){0};
		sat->floatwin_anchor_y = (FormaPos){0};
	}
}

void forma_window_floatwin_resolve_geometry(FormaWindow *root, FormaWindow *sat) {
	if (!root || !sat || root->destroy_pending || sat->destroy_pending) return;
	if (!root->platform || !sat->platform) return;

	/* Источник области разрешения: bounds anchor-виджета (логическое
	 * пространство root) либо клиентская область root. Геометрия anchor
	 * недостоверна до первого layout — спутник остаётся на текущей позиции. */
	float area_x = 0.0f, area_y = 0.0f, area_w = 0.0f, area_h = 0.0f;
	if (sat->floatwin_anchor) {
		FormaRect bounds;
		if (!forma_widget_get_bounds(sat->floatwin_anchor, &bounds)) return;
		area_x = bounds.x;
		area_y = bounds.y;
		area_w = bounds.width;
		area_h = bounds.height;
	} else if (!forma_platform_window_logical_size(root->platform, &area_w, &area_h)) {
		return;
	}

	const FormaPos *pos_x = sat->floatwin_anchor ? &sat->floatwin_anchor_x : &sat->floatwin_pos_x;
	const FormaPos *pos_y = sat->floatwin_anchor ? &sat->floatwin_anchor_y : &sat->floatwin_pos_y;
	if (!forma_pos_is_set(*pos_x) && !forma_pos_is_set(*pos_y)) return;

	float scale = forma_platform_window_scale(root->platform);
	if (!(scale > 0.0f)) return;

	/* Логический размер спутника — для CENTER/END; неудача чтения даёт нули
	 * (спутник ещё без кадра) и разрешается заново следующим каскадом. */
	float sat_w = 0.0f, sat_h = 0.0f;
	(void)forma_platform_window_logical_size(sat->platform, &sat_w, &sat_h);

	int rel_x = 0, rel_y = 0;
	if (forma_pos_is_set(*pos_x)) {
		float offset = 0.0f;
		if (!forma_pos_resolve(*pos_x, area_w, sat_w, &offset)) return;
		rel_x = (int)lround(((double)area_x + (double)offset) * (double)scale);
	}
	if (forma_pos_is_set(*pos_y)) {
		float offset = 0.0f;
		if (!forma_pos_resolve(*pos_y, area_h, sat_h, &offset)) return;
		rel_y = (int)lround(((double)area_y + (double)offset) * (double)scale);
	}
	/* Unset-ось сохраняет последнее применённое значение; до первого
	 * позиционирования значения нет — спутник остаётся на позиции создания. */
	if (!forma_pos_is_set(*pos_x) || !forma_pos_is_set(*pos_y)) {
		int current_x = 0, current_y = 0;
		if (!forma_platform_window_position(sat->platform, &current_x, &current_y)) return;
		if (!forma_pos_is_set(*pos_x)) rel_x = current_x;
		if (!forma_pos_is_set(*pos_y)) rel_y = current_y;
	}
	(void)forma_platform_window_set_position(sat->platform, rel_x, rel_y);
}

/* WIN-01: кадр окна не завершён, если исполняется его кадр, обход дерева,
 * mutation scope или drain задач - тот же набор состояний, что откладывает
 * destroy штатно. */
static bool forma_window_frame_in_flight(const FormaWindow *window) {
	return window->render_depth || window->tree.visit_depth ||
		window->tree.mutation_scope_depth || window->task_drain_depth;
}

/*
 * WIN-01: teardown цели освобождает весь её контур владения - destroy root
 * каскадом снимает спутников, в том числе с живым кадром (кадр root
 * закрывается до каскада, поэтому гейт только целевого окна его не видит).
 * Контур читается из штатного root/owner-списка, без отдельного реестра
 * окон. Для спутника контур - он сам: cleanup спутника не освобождает
 * память других окон группы, поэтому чужой кадр его не задерживает
 * (destroy спутника из колбэка root остаётся немедленным).
 */
static bool forma_window_teardown_busy(const FormaWindow *window) {
	if (forma_window_frame_in_flight(window)) return true;
	for (const FormaWindow *sat = window->floatwins_head; sat; sat = sat->floatwin_next)
		if (forma_window_frame_in_flight(sat)) return true;
	return false;
}

void forma_window_destroy(FormaWindow *window) {
	FORMA_THREAD_REJECT_VOID();
	if (!window) return;
	if (forma_window_teardown_busy(window)) {
		/* T2: destroy_pending читается worker-потоками в forma_window_post
		 * под task_lock - запись синхронна с ним, иначе пост проскочит
		 * закрывающееся окно. T3: drain-фаза задач откладывает destroy так
		 * же - задача не освобождает окно под ногами flush. */
		forma_platform_lock_acquire(window->task_lock);
		window->destroy_pending = true;
		forma_platform_lock_release(window->task_lock);
		window->open = false;
		return;
	}
	forma_window_cleanup(window);
}

bool forma_window_is_open(const FormaWindow *window) { FORMA_THREAD_REJECT(false); return window && window->open; }
bool forma_window_is_rendering(const FormaWindow *window) { return window && window->render_depth != 0; }

/*
 * Р-4: Identity API окна. Идентичность живёт в ядре (FormaObject.id) и
 * выдаётся значением, а не ссылкой: идентификатор назначается при создании,
 * не переиспользуется и не меняется при show/hide, смене владельца
 * (у спутника владельца нет) и перестройке UI. NULL window возвращает 0.
 */
FORMA_API FormaObjectId forma_window_get_id(const FormaWindow *window) {
	FORMA_THREAD_REJECT(0);
	if (!window) return 0;
	return forma_object_id(&window->object);
}

/*
 * Р-4: разрешает идентификатор окна в живое окно процесса. Возвращает NULL,
 * если id равен 0 либо окно с таким идентификатором не живо: после
 * forma_window_destroy идентификатор перестаёт разрешаться, а новое окно
 * (даже по тому же адресу памяти) получает собственный идентификатор.
 * Реестр — только живые окна: root и спутники. Разрешение не выделяет
 * память; возвращаемый указатель подчиняется обычным правилам времени
 * жизни окна.
 */
FORMA_API FormaWindow *forma_window_resolve(FormaObjectId id) {
	FORMA_THREAD_REJECT(NULL);
	if (!id) return NULL;
	for (FormaWindow *window = forma_windows_registry_head; window; window = window->next_window) {
		if (forma_object_id(&window->object) == id) return window;
	}
	return NULL;
}

void forma_window_fonts_metrics_changed(FormaWindow *window) {
	if (!window) return;
	window->fonts_metrics_dirty = true;
	window->fonts_metrics_generation++;
	/* Этап 3 (FloatWin): групповые шрифты - метрики меняются у всех окон
	 * группы (пересчёт кэшированных метрик Recycler в drain каждого окна). */
	for (FormaWindow *sat = window->floatwins_head; sat; sat = sat->floatwin_next) {
		sat->fonts_metrics_dirty = true;
		sat->fonts_metrics_generation++;
	}
}

void *(*forma_window_hit_region_alloc_hook)(void *ptr, size_t size) = NULL;
void *(*forma_window_task_alloc_hook)(size_t size) = NULL;

bool forma_window_add_hit_region(FormaWindow *window, float x, float y, float width, float height, bool draggable, FormaObjectId id) {
	if (!window || window->destroy_pending) return false;
	if (window->hit_region_count == window->hit_region_capacity) {
		FormaPlatformHitRegion *regions = NULL;
		if (window->hit_region_capacity <= SIZE_MAX / 2) {
			size_t new_capacity = window->hit_region_capacity ? window->hit_region_capacity * 2 : 16;
			if (new_capacity <= SIZE_MAX / sizeof(*window->hit_regions)) {
				void *(*alloc_fn)(void *, size_t) = forma_window_hit_region_alloc_hook ? forma_window_hit_region_alloc_hook : realloc;
				regions = alloc_fn(window->hit_regions, new_capacity * sizeof(*regions));
				if (regions) {
					window->hit_regions = regions;
					window->hit_region_capacity = new_capacity;
				}
			}
		}
		/* EVT-24: отказ публикации кадра без сигнала молчаливо обесценивает
		 * hit-test (весь клиент NONE на кадр). Одна ERROR-запись на streak
		 * неудач; latch снимается первым успехом. */
		if (!regions) {
			if (!window->hit_region_fail_reported) {
				window->hit_region_fail_reported = true;
				forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_EVENT,
					FORMA_DIAG_REASON_HIT_REGION_PUBLISH_FAILED, 0, FORMA_DIAG_CAUSE_OOM);
			}
			return false;
		}
	}
	window->hit_regions[window->hit_region_count++] = (FormaPlatformHitRegion){.x = x, .y = y, .width = width, .height = height, .draggable = draggable, .id = id, .clip_id = window->clip_current_id};
	window->hit_region_fail_reported = false;
	return true;
}

/*
 * Гейт собственного региона клипующего контейнера собственной цепью
 * (контракт forma_box.h: hit-test учитывает ту же rounded-область). Регион
 * регистрируется в visit_enter до открытия цепи и несёт id предка; после
 * успешного begin контейнер вызывает это с self-id цепи. Регион ищется с
 * конца: один регион на виджет за кадр; отсутствие региона (culled,
 * вырезан скроллом) — допустимый no-op.
 */
void forma_window_patch_hit_region_clip(FormaWindow *window, FormaObjectId id, unsigned int clip_id) {
	if (!window || window->destroy_pending || !id) return;
	for (size_t i = window->hit_region_count; i > 0; i--) {
		if (window->hit_regions[i - 1].id == id) {
			window->hit_regions[i - 1].clip_id = clip_id;
			return;
		}
	}
}

/*
 * Публикация клип-арены кадра в платформенное окно (clipping §4.2 п.7):
 * seqlock-снимок для асинхронного системного hit-test. Отказ (OOM) ->
 * деградация к снимку «цепи нет» (unclipped, согласованно для рендера и
 * обоих hit-test'ов) с одной diag-записью на streak (latch до успеха).
 */
static void forma_window_clip_publish(FormaWindow *window) {
	bool ok = forma_platform_window_set_clip_records(window->platform, window->clip_records, window->clip_record_count);
	if (!ok) ok = forma_platform_window_set_clip_records(window->platform, NULL, 0);
	if (!ok) {
		if (!window->clip_fail_reported) {
			window->clip_fail_reported = true;
			forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_EVENT,
				FORMA_DIAG_REASON_CLIP_RECORD_PUBLISH_FAILED, 0, FORMA_DIAG_CAUSE_OOM);
		}
	} else {
		window->clip_fail_reported = false;
	}
}

/*
 * Порядок наложения: регионы регистрируются в visit_enter до отрисовки
 * виджета, то есть в порядке отрисовки дерева (parent раньше children,
 * ранний sibling раньше позднего). Обход массива с конца даёт верхний
 * регион, содержащий точку, - тот же конверт, что у platform hit-test
 * (SDL callback) и у выбора wheel-цели в scroll routing. Overlay-регионы
 * (id == 0) добавляются после traversal, поэтому перекрывают всё основное
 * дерево и возвращаются как BLOCKED без widget-цели.
 */
/* Точка внутри цепи региона (clipping §3): арена читается напрямую (тот же
 * поток, что и traversal, - авторитетный снимок кадра); draw list несёт
 * квант снапа последнего convert'а (между кадрами - <=1 кадр устаревания,
 * тот же класс, что у снапшота регионов). Единая реализация обхода с GPU
 * и платформенным hit-test'ом (D9). */
static bool forma_window_clip_point_inside(const FormaWindow *window, unsigned int clip_shape_id, float x, float y) {
	const struct nk_context *nk = window->platform ? forma_platform_nuklear(window->platform) : NULL;
	return forma_clip_chain_hit(window->clip_records, window->clip_record_count, clip_shape_id, nk ? &nk->draw_list : NULL, x, y);
}

FormaHitTestTarget forma_window_hit_test(const FormaWindow *window, float x, float y) {
	FormaHitTestTarget result = {FORMA_HIT_TEST_NONE, 0, true};
	if (!window || window->destroy_pending || !isfinite(x) || !isfinite(y)) return result;

	const FormaTree *tree = &window->tree;
	for (size_t i = window->hit_region_count; i > 0; i--) {
		const FormaPlatformHitRegion *region = &window->hit_regions[i - 1];
		if (x < region->x || y < region->y || x >= region->x + region->width || y >= region->y + region->height) continue;
		/* Регион под скруглённой цепью не матчится вне своей маски: рендер,
		 * внутренний и системный hit-test проходят одну реализацию обхода. */
		if (region->clip_id && !forma_window_clip_point_inside(window, region->clip_id, x, y)) continue;
		if (!region->id) {
			result.kind = FORMA_HIT_TEST_BLOCKED;
			return result;
		}

		/* Идентичность валидируется на момент вызова: регион прошлого кадра
		 * виджета, уничтоженного или отсоединённого после кадра, проваливается
		 * к нижележащему, а не возвращается наружу. */
		FormaNodeIndex node = forma_tree_find(tree, region->id);
		if (node == FORMA_NODE_INVALID || forma_tree_is_pending_delete(tree, node) || !forma_tree_is_visible(tree, node)) continue;

		FormaWidget *widget = forma_tree_widget(tree, node);
		if (!widget || !widget->klass) continue;

		result.kind = FORMA_HIT_TEST_WIDGET;
		result.id = region->id;
		result.enabled = !widget->klass->is_enabled || widget->klass->is_enabled(widget);
		return result;
	}
	return result;
}

bool forma_window_widget_valid(const FormaWindow *window, FormaObjectId id) {
	if (!window || !id) return false;
	FormaNodeIndex node = forma_tree_find(&window->tree, id);
	return node != FORMA_NODE_INVALID && !forma_tree_is_pending_delete(&window->tree, node) &&
		forma_tree_is_visible(&window->tree, node);
}

bool forma_window_widget_effectively_visible(const FormaWindow *window, FormaObjectId id) {
	if (!forma_window_widget_valid(window, id)) return false;
	FormaTree *tree = (FormaTree *)&window->tree;
	FormaNodeIndex root = forma_tree_find(tree, id);
	while (root != FORMA_NODE_INVALID) {
		FormaNodeIndex parent = forma_tree_parent(tree, root);
		if (parent == FORMA_NODE_INVALID) break;
		root = parent;
	}
	if (root == FORMA_NODE_INVALID) return false;
	FormaWidget *root_widget = forma_tree_widget(tree, root);
	if (!root_widget) return false;
	FormaObjectId root_id = forma_object_id(&root_widget->object);
	if (root_id == window->root_id) return true;
	/* Корень леса вне главного дерева — content-хост popup: фокус/клавиатура
	 * только пока его overlay открыт. */
	return forma_overlay_owner_open(&window->overlays, root_id);
}

bool forma_window_widget_alive(const FormaWindow *window, const FormaWidget *widget) {
	if (!window || !widget) return false;
	for (const FormaWidget *it = window->widgets_head; it; it = it->owner_next)
		if (it == widget) return true;
	return false;
}

static void forma_window_flush_tasks(FormaWindow *window);
static void forma_window_frame(FormaWindow *window);

/* Этап 3 (FloatWin): идентификатор цикла рендера. Инкрементируется на входе
 * forma_window_render(root) - граница цикла; кадр окна выполняется не чаще
 * одного раза на цикл (контракт §6.7 API-DRAFT v2). Статик переживает
 * перезапуск runtime; свежие окна стартуют с sentinel UINT64_MAX. */
static uint64_t forma_window_render_cycle = 0;

/*
 * K1/WP2d: z-порядок панелей окна меняет только ребро DOWN левой кнопки в
 * точке, принадлежащей интерактивной панели, которая ещё не вершина. Источник
 * координат и рёбер — Event Core этого окна (FormaEventCore::press_x /
 * press_edge_count), а не nk->input и не платформа: решение обязано брать
 * точку именно того события, ребром которого оно является. Наведение порядок
 * НЕ меняет — явное решение владельца (А8), а не следствие механики.
 * Пресс, отданный нативному оконному менеджеру (титлбар/resize) или
 * подавленный подписчиком (default_prevented), и панель вне модального
 * скоупа подъём не получают: модалка, захват и ограничения
 * неинтерактивных слоёв сохраняются (А7).
 */
static void forma_window_raise_overlay_on_press(FormaWindow *window) {
	FormaEventCore *core = &window->event_core;
	int slot = FORMA_EVENT_MOUSE_BUTTON_LEFT - 1;
	const FormaOverlay *target;
	if (slot < 0 || slot >= FORMA_EVENT_MOUSE_BUTTON_COUNT) return;
	if (!core->press_edge_count[slot] || core->prevent_press[slot]) return;
	target = forma_overlay_topmost_at(window, core->press_x[slot], core->press_y[slot]);
	if (!target) return;
	if (!forma_overlay_has_interactive_above(window, target->id)) return;
	if (!forma_popup_focus_scope_allows(window, target->owner_id)) return;
	(void)forma_overlay_promote(&window->overlays, target->id);
}

/*
 * Этап 3 (FloatWin): единая точка входа рендера группы.
 * - forma_window_render(root): открывает новый цикл, выполняет кадр root и
 *   каскадно кадры всех спутников - каждый с sync эффективной видимости
 *   (переходы hide/minimize/restore root) и dirty-gate (только изменённые
 *   спутники открывают traversal).
 * - forma_window_render(спутник): предвыполнение кадра upcoming-цикла;
 *   no-op, если кадр текущего цикла уже выполнен (каскадом или прямым
 *   вызовом). Повторный прямой вызов без промежуточного render(root) -
 *   no-op того же цикла: принудительный кадр группы делает render(root).
 */
void forma_window_render(FormaWindow *window) {
	FORMA_THREAD_REJECT_VOID();
	if (!window || !window->platform || !window->open || window->destroy_pending ||
		window->render_depth || window->task_drain_depth) return;
	/* WIN-02: перекрёстный render из колбэка/кадра другого окна группы
	 * выполнял полный кадр с переключением GL-контекста посреди чужого
	 * Nuklear-прохода. Групповой предикат root/owner тот же, что у шрифтовых
	 * и image-мутаций; задачи (drain-фаза, render_depth == 0) остаются
	 * разрешены - там GL-проход не открыт. */
	if (forma_window_group_rendering(window)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_RENDER,
			FORMA_DIAG_REASON_GENERIC_FAILED, 0, FORMA_DIAG_CAUSE_LIFECYCLE);
		return;
	}
	if (forma_window_is_floatwin(window)) {
		uint64_t cycle = forma_window_render_cycle;
		if (window->frame_cycle == cycle || window->frame_cycle == cycle + 1) return;
		window->frame_cycle = cycle + 1;
		forma_window_frame(window);
		return;
	}
	forma_window_render_cycle++;
	uint64_t cycle = forma_window_render_cycle;
	window->frame_cycle = cycle;
	forma_window_frame(window);
	for (FormaWindow *sat = window->floatwins_head; sat; sat = sat->floatwin_next) {
		forma_window_floatwin_sync_visible(window, sat);
		/* WIN-05: закрытый (close-request потреблён) или уничтожаемый
		 * спутник не обрабатывается каскадом - sync_visible выше уводит его
		 * эффективную видимость в false (нативное скрытие), геометрия и
		 * кадр не нужны: closed обязан значить "убран с экрана". */
		if (!sat->open || sat->destroy_pending) continue;
		/* Этап 7: пересчёт геометрии спутника каждый цикл, вне dirty-gate:
		 * resize/DPI root, движение anchor-виджета — спутник следует без
		 * изменений содержимого (кадр спутника при этом не нужен). */
		forma_window_floatwin_resolve_geometry(window, sat);
		forma_window_floatwin_sync_scaled_size(sat);
		if (sat->frame_cycle == cycle) continue;
		sat->frame_cycle = cycle;
		forma_window_frame(sat);
	}
}

static void forma_window_frame(FormaWindow *window) {
	/* T3: задачи forma_window_post исполняются в UI-потоке до открытия
	 * кадра: render_depth == 0 и mutation_scope не активен, поэтому
	 * структурные мутации из задач разрешены штатными гейтами
	 * (forma_widget_add/delete, forma_ui_add/build, forma_window_set_root),
	 * а guards внутри кадра остаются без изменений. Древовидные правки
	 * применяются немедленно, как между кадрами, и видны dispatch/traversal
	 * этого же кадра. Одна партия на render: задача, поставленная во время
	 * исполнения других задач, уходит на следующий кадр - непрерывный
	 * поток постов не превращает render в бесконечный drain; FIFO
	 * сохраняется, включая posted-из-posted. task_drain_depth отклоняет
	 * повторный render из задачи и откладывает forma_window_destroy. */
	window->task_drain_depth++;
	forma_window_flush_tasks(window);
	window->task_drain_depth--;
	/* WIN-05: close спутника потребляется глубже sync_visible каскада
	 * (dispatch/hidden/traversal-плечи); переход open true→false внутри
	 * кадра синхронизирует видимость в finish, не оставляя нативной
	 * поверхности спутника-зомби до следующего render(root). */
	bool was_open = window->open;
	if (window->destroy_pending) {
		/* Задача запросила destroy (deferred-контракт): кадр не открывается,
		 * фактическое освобождение выполняет повторный forma_window_destroy. */
		return;
	}
	/* Отложенное перестроение atlas после forma_font_destroy: один bake на
	 * партию удалений вместо bake на каждое удаление. Отказ bake оставляет
	 * fonts_stale — следующий кадр повторит попытку; приложение, удалившее
	 * шрифты и не рендерящее, держит прежнее поколение атласа до teardown. */
	if (window->fonts_stale) {
		(void)forma_font_apply_descriptions(window);
	}
	/* Отложенное применение set_size/set_spans (форма_font_apply_task) и
	 * синхронные перестроения между кадрами помечают метрики: компоненты
	 * с кэшированной метрикой пересчитываются до открытия кадра. */
	if (window->fonts_metrics_dirty) {
		window->fonts_metrics_dirty = false;
		forma_recycler_font_metrics_changed(window);
		/* Этап 3 (FloatWin): новый атлас требует перекадровки спутника —
		 * иначе dirty-gate пропустил бы окно со сменённым шрифтом группы. */
		window->needs_render = true;
	}
	window->render_depth++;
	forma_widget_measure_cache_begin();
	forma_tree_mutation_scope_begin(&window->tree);
	struct nk_context *nk = forma_platform_frame_begin(window->platform);
	if (!nk) goto finish;
	float width;
	float height;
	if (!forma_platform_window_logical_size(window->platform, &width, &height)) { forma_platform_frame_end(window->platform); goto finish; }
	/* Точка dispatch Event Core (этап 3): до traversal, по паре (hit-регионы
	 * кадра N-1, закоммиченное дерево на начало N). Target resolution не
	 * зависит от колбэков кадра N; их мутации видят разрешение с кадра N+1.
	 * Регионы кадра N ещё не сброшены - сброс следует сразу после dispatch. */
	forma_event_core_dispatch(window, nk);
	/* P12: кадр с вводом требует контрольного кадра - прямые config-колбэки
	 * (on_click/on_change) и подписки могли изменить состояние дерева. Для
	 * спутника контрольный кадр даёт dirty-флаг: мутации из колбэков проходят
	 * через central marks (measure cache touch/topology/visibility) и заново
	 * открывают traversal. */
	bool frame_had_input = forma_platform_raw_events(window->platform).count > 0;
	if (frame_had_input) window->needs_render = true;
	/* Этап 3 (FloatWin): dirty rendering видимого спутника. Pump, задачи и
	 * dispatch кадра выполнены; traversal/swap пропускаются, пока нет
	 * изменений (needs_render: мутации через touch/topology/visibility marks,
	 * invalidate, post, tooltip-deadline, ввод этого кадра, переход
	 * эффективной видимости из sync_visible). Флаг потребляется
	 * ЗДЕСЬ - в момент открытия traversal - а не на входе кадра: иначе сигнал,
	 * выставленный между кадрами, умирал до проверки. Hit-регионы прошлого
	 * кадра остаются активными для hit-test по неизменному layout;
	 * layout_frame и focus-состояние не двигаются - stamps виджетов остаются
	 * валидными. */
	if (forma_window_is_floatwin(window) && !window->needs_render) {
		if (forma_platform_window_should_close(window->platform)) {
			window->open = false;
			goto finish;
		}
		/* Tooltip-deadline спутника - работа кадра: pending показ с наступившим
		 * сроком требует тика и traversal, иначе панель не показывается без
		 * прочих изменений (wait_event пробуждает лишь event-driven цикл).
		 * Не наступивший deadline не будит - timed wake остаётся за wait_event. */
		uint64_t wake = forma_tooltip_next_wake_ms(window);
		if (!wake || wake > forma_platform_now_ms()) goto finish;
		window->needs_render = true;
	}
	window->needs_render = false;
	/* P12: потребление в момент открытия traversal не съедает марку
	 * контрольного кадра - кадр с вводом обязан быть повторён без ввода,
	 * иначе колбэки этого кадра рисуются по старому состоянию и серия
	 * завершается раньше contract'а (test_window_wait event_wake). */
	if (frame_had_input) window->needs_render = true;
	forma_focus_reset_frame(window);
	window->hit_region_count = 0;
	window->clip_record_count = 0;
	window->clip_current_id = 0;
	window->clip_open_depth = 0;
	window->scroll_routing = (FormaWindowScrollRouting){0};
	window->layout_frame++;
	if (window->hidden) {
		/* Скрытое окно: pump, задачи и dispatch кадра выполнены (посты и
		 * подписки живы); traversal, отрисовка и swap пропускаются - окно
		 * невидимо и GPU не тратится. Запрос закрытия штатный: QUIT без
		 * prevent закрывает окно так же, как у видимого. */
		forma_platform_window_set_hit_regions(window->platform, NULL, 0);
		forma_platform_window_set_clip_records(window->platform, NULL, 0);
		if (forma_platform_window_should_close(window->platform)) window->open = false;
		goto finish;
	}
	/* K1/WP2d: решение о z-порядке до tooltip-тика — подъём по клику не должен
	 * оставить панель поверх подсказки: tooltip, переживший кадр, переставит
	 * себя сам (forma_tooltip_present → promote). */
	forma_window_raise_overlay_on_press(window);
	/* Кадровый tick tooltip: после dispatch (hover/observers свежи), до
	 * traversal и forma_overlay_render — панель показывается в этом же
	 * кадре. */
	forma_tooltip_tick(window, nk);
	struct nk_style_item root_background = nk_style_item_color(forma_nuklear_color(window->root_color));
	bool background_pushed = nk_style_push_style_item(nk, &nk->style.window.fixed_background, root_background);
	bool padding_pushed = nk_style_push_vec2(nk, &nk->style.window.padding, nk_vec2(0.0f, 0.0f));
	bool scrollbar_press = false;
	/* K1: корневой скоуп окна открывается Forma и живёт в window->root_scope,
	 * а не в реестре Nuklear по имени "FormaGUI". ROM корня — решение кадра,
	 * принятое до его первой команды: панель выше по порядку отрисовки
	 * забирает ввод, и корень под ней обязан открыться читаемым с нулевым
	 * вводом (иначе виджеты под закрытой сверху панелью примут hover/press). */
	if (forma_scope_open(window, nk, &window->root_scope, 0.0f, 0.0f, width, height,
			FORMA_SCOPE_UNDERLAY | FORMA_SCOPE_NO_STRIP | FORMA_SCOPE_CHROME_SELF |
			(forma_overlay_has_interactive_input(window) ? (unsigned)FORMA_SCOPE_READ_ONLY : 0u))) {
		/* K1/WP2: подложку корня emit-ит Forma (см. FORMA_SCOPE_CHROME_SELF),
		 * а не nk_panel_begin; место в потоке — до первой виджетной
		 * команды, как было при панельном пути. */
		forma_scope_draw_background(window, nk);
		/* Свежий клик по scrollbar полосе перехватывается до traversal:
		 * виджеты окна подавляются на этот кадр (win->widgets_disabled),
		 * потому что Nuklear-виджеты под полосой реагируют на персистентный
		 * clicked_pos и не могут быть отписаны задним числом. Захват
		 * выполняется в forma_scroll_route_apply по полосе текущего кадра. */
		scrollbar_press = forma_scroll_route_press_intercept(window, nk);
		if (scrollbar_press) forma_scope_set_input_enabled(window, false);
		FormaWidget *root = forma_window_get_root(window);
		if (root && !window->destroy_pending) {
			FormaTree *tree = &window->tree;
			FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&root->object));
			if (node != FORMA_NODE_INVALID && forma_tree_is_visible(tree, node)) {
				FormaRect region = forma_scope_content_region(window);
				nk_layout_space_begin(nk, NK_STATIC, region.height, 1);
				nk_layout_space_push(nk, nk_rect(0.0f, 0.0f, region.width, region.height));
				forma_widget_visit_subtree(tree, root, nk);
				window->layout_frame_done = window->layout_frame;
				nk_layout_space_end(nk);
				/* Wheel/keyboard применяются после traversal: цели кадра
				 * зарегистрированы, геометрия контейнеров финальна. Курсор над
				 * overlay - dispatch пропускается, дельты уходят в overlay-проход
				 * (R01); нативные overlay (Spinner popup) отфильтрованы hit-тестом
				 * и не обработают их повторно после Forma. */
				forma_scroll_route_apply(window, nk);
			}
		}
	}
	if (scrollbar_press) forma_scope_set_input_enabled(window, true);
	forma_scope_close(window, nk, &window->root_scope);
	if (padding_pushed) nk_style_pop_vec2(nk);
	if (background_pushed) nk_style_pop_style_item(nk);
	if (!window->destroy_pending) forma_overlay_render(window, nk);
	/* Overlay-проход маршрутизации: scrollbar-фаза (полосы popup-контента
	 * регистрируются только здесь) и wheel/keyboard над overlay-панелями. */
	if (!window->destroy_pending) forma_scroll_route_overlay_apply(window, nk);
	if (!window->destroy_pending) {
		/* Публикация цепей ДО set_hit_regions: системный hit-test читает
		 * регион и его цепь из одного кадра. Публикация тонет при fail -
		 * как регионы, одна diag-запись на streak. */
		forma_window_clip_publish(window);
		if (!forma_platform_window_set_hit_regions(window->platform, window->hit_regions, window->hit_region_count)) forma_platform_window_set_hit_regions(window->platform, NULL, 0);
		if (forma_platform_window_should_close(window->platform)) window->open = false;
	}
	forma_platform_frame_end(window->platform);
finish:
	/* Несбалансированный funnel (begin без leave - защита traversal'а снята
	 * destroy'ем под traversal): глубина самовосстанавливается, иначе
	 * clip_current_id уходит в следующий кадр. Структурных путей нет -
	 * traversal всегда парный; проверка держит инвариант при будущих. */
	if (window->clip_open_depth) {
		window->clip_open_depth = 0;
		window->clip_current_id = 0;
	}
	forma_widget_measure_cache_end();
	forma_tree_mutation_scope_end(&window->tree);
	window->render_depth--;
	if (!window->destroy_pending && !window->render_depth) forma_screen_manager_commit_pending_all(window);
	if (was_open && !window->open && forma_window_is_floatwin(window) && !window->destroy_pending)
		forma_window_floatwin_sync_visible(window->floatwin_owner, window);
}

void forma_window_invalidate(FormaWindow *window) {
	FORMA_THREAD_REJECT_VOID();
	if (!window || window->destroy_pending) return;
	window->needs_render = true;
}

bool forma_window_post_with_dtor(FormaWindow *window, FormaWindowTaskFn task,
	void (*dtor)(void *userdata), void *userdata) {
	if (!window || !task || !window->task_lock) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_POST_SUBMIT_FAILED, 0, FORMA_DIAG_CAUSE_INVALID_ARGS);
		return false;
	}
	FormaWindowTask *node = forma_window_task_alloc_hook ? forma_window_task_alloc_hook(sizeof(*node)) : malloc(sizeof(*node));
	if (!node) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_POST_SUBMIT_FAILED, 0, FORMA_DIAG_CAUSE_OOM);
		return false;
	}
	node->fn = task;
	node->dtor = dtor;
	node->userdata = userdata;
	node->next = NULL;
	FormaDiagOpCtx diag_ctx = forma_diag_op_ctx();
	node->diag_op = diag_ctx.op;
	node->diag_parent = diag_ctx.parent;
	forma_platform_lock_acquire(window->task_lock);
	/* T2: destroy_pending пишется destroy() под тем же task_lock - проверка
	 * под блокировкой синхронна с записью; пост в закрывающееся окно
	 * отклоняется без гонки. */
	if (window->destroy_pending) {
		forma_platform_lock_release(window->task_lock);
		free(node);
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_POST_SUBMIT_FAILED, 0, FORMA_DIAG_CAUSE_LIFECYCLE);
		return false;
	}
	if (window->task_tail) window->task_tail->next = node;
	else window->task_head = node;
	window->task_tail = node;
	forma_platform_lock_release(window->task_lock);
	/* POST_SUBMITTED: ambient-контекст постановщика (op_id == 0 разрешает
	 * op/parent через per-thread состояние) — тот же, что сохранён в узле. */
	forma_diag_record(0, 0, FORMA_DIAG_KIND_STEP, FORMA_DIAG_CAT_LIFECYCLE,
		FORMA_DIAG_REASON_POST_SUBMITTED, 0, 0);
	/* E1: пробуждение блокирующего wait_event; push из worker-потока
	 * потокобезопасен. Отказ push не теряет задачу: wait_event проверяет
	 * очередь перед ожиданием. */
	forma_platform_wakeup(window->platform);
	return true;
}

bool forma_window_post(FormaWindow *window, FormaWindowTaskFn task, void *userdata) {
	return forma_window_post_with_dtor(window, task, NULL, userdata);
}

static bool forma_window_tasks_pending(FormaWindow *window) {
	if (!window || !window->task_lock) return false;
	forma_platform_lock_acquire(window->task_lock);
	bool pending = window->task_head != NULL;
	forma_platform_lock_release(window->task_lock);
	return pending;
}

/* T1/T3: flush task-очереди в UI-потоке. Задачи выполняются FIFO;
 * destroy_pending в середине очереди прекращает выполнение, остаток
 * освобождается. Вызывается из drain-фазы forma_window_render до
 * открытия кадра - структурные мутации из задач разрешены. */
static void forma_window_flush_tasks(FormaWindow *window) {
	if (!window->task_lock) return;
	forma_platform_lock_acquire(window->task_lock);
	FormaWindowTask *task = window->task_head;
	window->task_head = NULL;
	window->task_tail = NULL;
	forma_platform_lock_release(window->task_lock);
	if (!task) return;
	while (task) {
		FormaWindowTask *next = task->next;
		if (window->destroy_pending) {
			/* D07: отменённая задача освобождает userdata через dtor. */
			forma_diag_record(task->diag_op, task->diag_parent, FORMA_DIAG_KIND_STEP,
				FORMA_DIAG_CAT_LIFECYCLE, FORMA_DIAG_REASON_POST_TASK_DROPPED, 0, 0);
			if (task->dtor) task->dtor(task->userdata);
			free(task);
		} else {
			/* Корреляция post: дочерняя операция UI-потока с parent = op
			 * постановщика (форма 2.3: POST_SUBMITTED op=120 →
			 * POST_EXECUTION_BEGIN op=121 parent=120). Записи BEGIN/END
			 * используют явные op/parent — корреляция не зависит от того,
			 * удалось ли установить ambient; внутри callback'а ambient-записи
			 * наследуют дочернюю op (вложенные post вплетаются в цепочку). */
			FormaDiagOpCtx saved = forma_diag_op_ctx();
			uint64_t op = forma_diag_op_begin_child(task->diag_op);
			forma_diag_record(op, task->diag_op, FORMA_DIAG_KIND_STEP,
				FORMA_DIAG_CAT_LIFECYCLE, FORMA_DIAG_REASON_POST_EXECUTION_BEGIN, 0, 0);
			task->fn(window, task->userdata);
			forma_diag_record(op, task->diag_op, FORMA_DIAG_KIND_STEP,
				FORMA_DIAG_CAT_LIFECYCLE, FORMA_DIAG_REASON_POST_EXECUTION_END, 0, 0);
			/* Контракт post_with_dtor: dtor ровно один раз на успешный пост -
			 * здесь, после тела задачи (отмена - в D07-пути ниже и
			 * forma_window_tasks_drop). */
			if (task->dtor) task->dtor(task->userdata);
			forma_diag_op_ctx_restore(saved);
			free(task);
		}
		task = next;
	}
	window->needs_render = true;
}

/* WIN-11/WIN-10: групповой скан для wait_event. Готовность любого члена
 * группы (root + спутники, включая self) будит ожидание: раньше скан был
 * root-only, и wait на спутнике проспал dirty/задачи/дедлайн'ы
 * остальных. wake_min_io != NULL - кламп блокирующего таймаута по
 * минимуму tooltip-дедлайнов группы. Истёкший дедлайн помечает dirty
 * самого члена - иначе каскадный кадр не откроет traversal (dirty-gate),
 * tooltip-тик не исполнится и wait/render выродится в спин-цикл. */
static bool forma_window_group_ready_scan(FormaWindow *window, uint64_t *wake_min_io) {
	FormaWindow *grp = window->floatwin_owner ? window->floatwin_owner : window;
	uint64_t now = forma_platform_now_ms();
	uint64_t wake_min = 0;
	for (FormaWindow *g = grp; g; g = g == grp ? grp->floatwins_head : g->floatwin_next) {
		if (g->needs_render) return true;
		if (forma_window_tasks_pending(g)) return true;
		uint64_t g_wake = forma_tooltip_next_wake_ms(g);
		if (g_wake && g_wake <= now) {
			g->needs_render = true;
			return true;
		}
		if (g_wake && (!wake_min || g_wake < wake_min)) wake_min = g_wake;
	}
	if (wake_min_io) {
		if (wake_min && wake_min <= now) {
			window->needs_render = true;
			return true;
		}
		if (wake_min && wake_min - now < *wake_min_io) *wake_min_io = wake_min - now;
	}
	return false;
}

bool forma_window_wait_event(FormaWindow *window, uint32_t timeout_ms) {
	FORMA_THREAD_REJECT(false);
	if (!window || !window->platform || !window->open || window->destroy_pending) return false;
	/* EVT-12: блокирующий wait из callback кадра (render/traversal/задачи
	 * drain) реентерит pump - события доставляются посреди мутирующего
	 * состояния кадра. Ambient-guard тот же, что у render(): отказ с
	 * ERROR-журналом (WINDOW_PHASE_REFUSED, value=2), false, состояние не
	 * изменено; очередь дождётся следующего frame_begin. */
	if (window->render_depth || window->task_drain_depth || window->event_core.dispatching) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_WINDOW_PHASE_REFUSED, 0, 2);
		return false;
	}
	/* Этап 3 (FloatWin) / WIN-11: дежурство любого члена группы будится
	 * активностью всех - needs_render (invalidate/post/tooltip-deadline) и
	 * pending-задачи (wakeup post'а также будит глобальным событием SDL);
	 * ввод спутников будит через маршрутизацию platform wait_event
	 * (sdl3.c). Deadline tooltip'ов клампит блокирующее ожидание — панель
	 * появляется при неподвижной мыши без busy-wait, постоянных кадров и
	 * таймерных потоков. WAIT_FOREVER (UINT32_MAX) клампится так же. */
	uint64_t clamped = timeout_ms;
	if (forma_window_group_ready_scan(window, &clamped)) return true;
	if (clamped < (uint64_t)timeout_ms) timeout_ms = (uint32_t)clamped;
	if (forma_platform_wait_event(window->platform, timeout_ms)) return true;
	/* WIN-10: повторный скан после истечения. Wakeup-канал мог быть
	 * недоступен (отказ SDL_RegisterEvents/SDL_PushEvent журналирован на
	 * платформе): задача, поставленная между проверкой и сном, не
	 * разбудила ожидание - без рескана она проспала бы до следующего
	 * внешнего ввода. Рескан закрывает и гонку дедлайнов внутри сна. */
	return forma_window_group_ready_scan(window, NULL);
}

FormaWidget *forma_window_get_root(const FormaWindow *window) {
	FORMA_THREAD_REJECT(NULL);
	if (!window || !window->root_id || window->destroy_pending) return NULL;

	FormaTree *tree = (FormaTree *)&window->tree;
	FormaNodeIndex node = forma_tree_find(tree, window->root_id);
	if (node == FORMA_NODE_INVALID || forma_tree_is_pending_delete(tree, node)) return NULL;

	return forma_tree_widget(tree, node);
}

/*
 * Ищет виджет по имени; поиска в FormaTree и выделения памяти нет.
 * Находит и attached, и detached виджет — имя живёт до фактического
 * уничтожения виджета. Виджет, помеченный к удалению (forma_widget_delete
 * внутри mutation scope откладывает освобождение), не возвращается:
 * имя ещё занято, но сам объект уже не переживёт коммит (FUI-06,
 * паритет с forma_window_get_root). NULL, пустая строка или неизвестное
 * имя возвращают NULL.
 */
FormaWidget *forma_window_find_widget(FormaWindow *window, const char *name) {
	FORMA_THREAD_REJECT(NULL);
	if (!window || !name || !*name) return NULL;

	uintptr_t value = 0;
	if (!forma_namemap_get(&window->name_index, name, &value)) return NULL;
	FormaWidget *widget = (FormaWidget *)value;
	FormaTree *tree = &window->tree;
	FormaNodeIndex node = forma_tree_find(tree, forma_object_id(&widget->object));
	if (node == FORMA_NODE_INVALID || forma_tree_is_pending_delete(tree, node)) return NULL;
	return widget;
}

/* AUD-05: каждый отказ set_root сигнализирован (молчаливая потеря операции
 * запрещена, Q8). value = FormaDiagCause; kind ERROR, категория TREE;
 * object_id — root-виджет, если отказ относится к нему. */
static void forma_window_set_root_refused(FormaObjectId object_id, unsigned long long cause) {
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_TREE,
		FORMA_DIAG_REASON_WINDOW_SET_ROOT_REFUSED, object_id, cause);
}

bool forma_window_set_root(FormaWindow *window, FormaWidget *root) {
	FORMA_THREAD_REJECT(false);
	if (!window) {
		forma_window_set_root_refused(0, FORMA_DIAG_CAUSE_INVALID_ARGS);
		return false;
	}
	if (window->render_depth || window->destroy_pending || window->tree.visit_depth || window->tree.mutation_scope_depth) {
		forma_window_set_root_refused(0, FORMA_DIAG_CAUSE_LIFECYCLE);
		return false;
	}

	FormaTree *tree = &window->tree;
	if (root && window->root_id == forma_object_id(&root->object)) {
		FormaNodeIndex node = forma_tree_find(tree, window->root_id);
		if (node == FORMA_NODE_INVALID) {
			forma_window_set_root_refused(forma_object_id(&root->object), FORMA_DIAG_CAUSE_NOT_IN_TREE);
			return false;
		}
		if (forma_tree_is_pending_delete(tree, node)) {
			forma_window_set_root_refused(forma_object_id(&root->object), FORMA_DIAG_CAUSE_PENDING_DELETE);
			return false;
		}
		return true;
	}
	if (!root && !window->root_id) return true;

	if (root) {
		if (root->window != window) {
			forma_window_set_root_refused(forma_object_id(&root->object), FORMA_DIAG_CAUSE_PARENT_INVALID);
			return false;
		}
		if (!forma_widget_has_capability(root, FORMA_WIDGET_CAP_LAYOUT_ROOT)) {
			forma_window_set_root_refused(forma_object_id(&root->object), FORMA_DIAG_CAUSE_INVALID_ARGS);
			return false;
		}

		/* A1: узел root существует от init; новым корнем может стать только
		 * staged-верх (unlinked). Виджет из активной topology отклоняется —
		 * как и «уже в дереве» по старой семантике. */
		FormaObjectId id = forma_object_id(&root->object);
		FormaNodeIndex node = id ? forma_tree_find(tree, id) : FORMA_NODE_INVALID;
		if (node == FORMA_NODE_INVALID || forma_tree_node_linked(tree, node)) {
			forma_window_set_root_refused(id, FORMA_DIAG_CAUSE_LIFECYCLE);
			return false;
		}
	}

	FormaObjectId old_id = window->root_id;

	if (root) {
		FormaNodeIndex node = forma_tree_attach(tree, root, FORMA_NODE_INVALID);
		if (node == FORMA_NODE_INVALID) {
			forma_window_set_root_refused(forma_object_id(&root->object), FORMA_DIAG_CAUSE_OOM);
			return false;
		}
	}

	window->root_id = root ? forma_object_id(&root->object) : 0;

	if (old_id) {
		FormaNodeIndex old_node = forma_tree_find(tree, old_id);
		if (old_node != FORMA_NODE_INVALID) forma_tree_remove(tree, old_node);
	}

	return true;
}

bool forma_window_font_cross_group_allowed(const FormaWindow *window, const FormaFont *font) {
	return window && window->platform && font && font->window &&
		font->window->platform &&
		forma_platform_same_share_group(window->platform, font->window->platform);
}

bool forma_window_set_font(FormaWindow *window, FormaFont *font) {
	FORMA_THREAD_REJECT(false);
	if (!window || window->destroy_pending) return false;
	if (font && font->window != window &&
	    !forma_window_font_cross_group_allowed(window, font)) return false;
	window->font = font;
	forma_widget_measure_cache_invalidate();
	window->needs_render = true;
	return true;
}

FormaFont *forma_window_get_font(const FormaWindow *window) { FORMA_THREAD_REJECT(NULL); return window ? window->font : NULL; }

bool forma_window_set_custom_titlebar(FormaWindow *window, FormaWidget *widget) {
	FORMA_THREAD_REJECT(false);
	if (!window || !window->platform || window->render_depth || window->destroy_pending) return false;
	/* Этап 3 (FloatWin): popup-класс не предоставляет нативного титлбара
	 * [src: SDL_video.c CHECK_WINDOW_NOT_POPUP] - гейт с диагностикой. */
	if (forma_window_is_floatwin(window)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, FORMA_DIAG_CAUSE_LIFECYCLE);
		return false;
	}
	if (widget) {
		if (widget->window != window) return false;
		FormaNodeIndex node = forma_tree_find(&window->tree, forma_object_id(&widget->object));
		if (node == FORMA_NODE_INVALID || !forma_tree_is_visible(&window->tree, node)) return false;
	}
	if (window->custom_titlebar == widget) return true;
	bool enabled = widget != NULL;
	bool was_enabled = window->custom_titlebar != NULL;
	if (enabled != was_enabled && !forma_platform_window_set_custom_titlebar(window->platform, enabled)) return false;
	window->custom_titlebar = widget;
	return true;
}

FormaWidget *forma_window_get_custom_titlebar(const FormaWindow *window) { FORMA_THREAD_REJECT(NULL); return window ? window->custom_titlebar : NULL; }

bool forma_window_set_title(FormaWindow *window, const char *title) {
	FORMA_THREAD_REJECT(false);
	if (!window || !window->platform || window->destroy_pending) return false;
	/* Этап 3 (FloatWin): SDL_SetWindowTitle отвергает popup [src:
	 * SDL_video.c CHECK_WINDOW_NOT_POPUP] - форма не обещает поддержку,
	 * которую popup не предоставляет: false + диагностическая запись. */
	if (forma_window_is_floatwin(window)) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_INVALID_ARG, 0, FORMA_DIAG_CAUSE_LIFECYCLE);
		return false;
	}
	forma_platform_window_set_title(window->platform, title);
	return true;
}

/* WIN-21: taskbar-scoped запросы (progress/flash/icon) неприменимы
 * popup-классу — тот же явный отказ, что у set_title/set_custom_titlebar,
 * вместо ложного true при нативном no-op. WIN-28: тот же предикат гейтит
 * runtime-синглтоны per-surface (file dialog, tray) - на спутнике они
 * mis-parent'ятся к popup-поверхности. */
bool forma_window_floatwin_role_reject(FormaWindow *window) {
	if (!forma_window_is_floatwin(window)) return false;
	forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
		FORMA_DIAG_REASON_WINDOW_ROLE_UNSUPPORTED, 0, 0);
	return true;
}

bool forma_window_set_progress_state(FormaWindow *window, FormaProgressState state) {
	FORMA_THREAD_REJECT(false);
	if (!window || !window->platform || window->destroy_pending) return false;
	if (state < FORMA_PROGRESS_NONE || state > FORMA_PROGRESS_ERROR) return false;
	if (forma_window_floatwin_role_reject(window)) return false;
	return forma_platform_window_set_progress_state(window->platform, state);
}

bool forma_window_set_progress_value(FormaWindow *window, float value) {
	FORMA_THREAD_REJECT(false);
	if (!window || !window->platform || window->destroy_pending) return false;
	if (!isfinite(value) || value < 0.0f || value > 1.0f) return false;
	if (forma_window_floatwin_role_reject(window)) return false;
	return forma_platform_window_set_progress_value(window->platform, value);
}

bool forma_window_set_icon(FormaWindow *window, const char *path) {
	FORMA_THREAD_REJECT(false);
	if (!window || !window->platform || window->destroy_pending) return false;
	if (forma_window_floatwin_role_reject(window)) return false;
	return forma_platform_window_set_icon(window->platform, path);
}

bool forma_window_flash(FormaWindow *window, FormaFlashOperation operation) {
	FORMA_THREAD_REJECT(false);
	if (!window || !window->platform || window->destroy_pending) return false;
	if (operation < FORMA_FLASH_CANCEL || operation > FORMA_FLASH_UNTIL_FOCUSED) return false;
	if (forma_window_floatwin_role_reject(window)) return false;
	return forma_platform_window_flash(window->platform, operation);
}

void forma_window_hide(FormaWindow *window) {
	FORMA_THREAD_REJECT_VOID();
	if (!window || !window->platform || window->destroy_pending) return;
	/* WIN-09: show/hide внутри фазы кадра не применяются - API void, но
	 * тихий no-op запрещён (Q8): отказ журнализится ERROR
	 * (WINDOW_PHASE_REFUSED, value=1), состояние не изменено, повтор
	 * требуется вне кадра. */
	if (window->render_depth) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_WINDOW_PHASE_REFUSED, 0, 1);
		return;
	}
	if (window->hidden) return;
	if (!forma_platform_window_set_visible(window->platform, false)) return;
	window->hidden = true;
	window->needs_render = false;
	window->floatwin_effective_visible = false;
	/* Этап 3 (FloatWin): hide root немедленно синхронизирует спутников
	 * (SDL и сам рекурсивно скрывает popups с parent - sync идемпотентен,
	 * заодно фиксирует floatwin_effective_visible). */
	for (FormaWindow *sat = window->floatwins_head; sat; sat = sat->floatwin_next)
		forma_window_floatwin_sync_visible(window, sat);
}

void forma_window_show(FormaWindow *window) {
	FORMA_THREAD_REJECT_VOID();
	if (!window || !window->platform || window->destroy_pending) return;
	/* WIN-09: см. forma_window_hide - отказ внутри фазы кадра с журналом. */
	if (window->render_depth) {
		forma_diag_record(0, 0, FORMA_DIAG_KIND_ERROR, FORMA_DIAG_CAT_LIFECYCLE,
			FORMA_DIAG_REASON_WINDOW_PHASE_REFUSED, 0, 1);
		return;
	}
	if (!window->hidden) return;
	/* Этап 3 (FloatWin): show спутника под скрытым/свёрнутым root не делает
	 * поверхность видимой - запрошенная видимость примениется sync'ом
	 * (немедленно ниже либо в ближайшем каскадном проходе). */
	if (forma_window_is_floatwin(window)) {
		window->hidden = false;
		window->needs_render = true;
		forma_window_floatwin_sync_visible(window->floatwin_owner, window);
		return;
	}
	if (!forma_platform_window_set_visible(window->platform, true)) return;
	window->hidden = false;
	window->needs_render = true;
	for (FormaWindow *sat = window->floatwins_head; sat; sat = sat->floatwin_next)
		forma_window_floatwin_sync_visible(window, sat);
}

bool forma_window_is_hidden(const FormaWindow *window) { FORMA_THREAD_REJECT(false); return window && window->hidden; }

/* 2.0: request/ack SDL - true означает «запрос принят», факт перехода
 * доставляется событием состояния (SDL шлёт его только после применения
 * WM). Гейт как у set_title/flash: destroy_pending, без render_depth -
 * вызов из callback разрешён (уточнение контракта в forma_window.h). */
bool forma_window_minimize(FormaWindow *window) {
	FORMA_THREAD_REJECT(false);
	if (!window || !window->platform || window->destroy_pending) return false;
	return forma_platform_window_set_state(window->platform, FORMA_WINDOW_STATE_MINIMIZED);
}

bool forma_window_maximize(FormaWindow *window) {
	FORMA_THREAD_REJECT(false);
	if (!window || !window->platform || window->destroy_pending) return false;
	return forma_platform_window_set_state(window->platform, FORMA_WINDOW_STATE_MAXIMIZED);
}

bool forma_window_restore(FormaWindow *window) {
	FORMA_THREAD_REJECT(false);
	if (!window || !window->platform || window->destroy_pending) return false;
	return forma_platform_window_set_state(window->platform, FORMA_WINDOW_STATE_NORMAL);
}

FormaWindowState forma_window_get_state(const FormaWindow *window) {
	FORMA_THREAD_REJECT(FORMA_WINDOW_STATE_NORMAL);
	return window && window->platform
		? forma_platform_window_get_state(window->platform)
		: FORMA_WINDOW_STATE_NORMAL;
}

void forma_window_request_close(FormaWindow *window) {
	FORMA_THREAD_REJECT_VOID();
	if (!window || !window->platform || window->destroy_pending) return;
	forma_platform_window_request_close(window->platform);
}

bool forma_window_show_file_dialog(FormaWindow *window, const FormaFileDialogConfig *config) {
	FORMA_THREAD_REJECT(false);
	if (!window || !window->platform || window->destroy_pending) return false;
	return forma_dialog_show(window, config);
}

FORMA_API FormaSubscription forma_window_on(FormaWindow *window, FormaEventType type,
	FormaEventCallbackFn callback, void *userdata) {
	FORMA_THREAD_REJECT(0);
	FormaSubscription id = 0;
	if (!forma_event_window_on(window, type, callback, userdata, &id)) return 0;
	return id;
}

FORMA_API bool forma_window_off(FormaWindow *window, FormaSubscription id) {
	FORMA_THREAD_REJECT(false);
	return forma_event_window_off(window, id);
}

FORMA_API FormaWidget *forma_window_get_focused(FormaWindow *window) {
	FORMA_THREAD_REJECT(NULL);
	return forma_focus_get_widget(window);
}