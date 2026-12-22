#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include "core/widgets/forma_widget_internal.h"
#include "core/window/forma_window_internal.h"
#include "core/overlay/forma_overlay_internal.h"

/*
 * P10: индексация bookkeeping оверлеев. capture_anchor обязан помечать
 * только оверлеи, заинтересованные в данном widget_id (anchor или area),
 * гейтинг обязан идти по компактному списку открытых в порядке создания,
 * set_anchor/set_area обязаны отказывать транзакционно при нехватке
 * памяти, а remove/on_widget_destroy обязаны снимать индексные записи без
 * висячих ссылок.
 *
 * Белоящичные наблюдаемые: anchor_seen/area_seen на FormaOverlay,
 * open_head/open_count менеджера, счётчики FormaIdMap, OOM-инъекция
 * через forma_idmap_alloc_hook.
 */

extern void *(*forma_idmap_alloc_hook)(void *ptr, size_t size);

static void *test_oom_alloc(void *ptr, size_t size) {
	(void)ptr; (void)size;
	return NULL;
}

static void test_noop_overlay(FormaWindow *window, struct nk_context *nk, void *userdata) {
	(void)window; (void)nk; (void)userdata;
}

static FormaWindow *test_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 800, .height = 600
	));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static FormaWidget *test_root(FormaWindow *window) {
	FormaWidget *root = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill(),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!root || !forma_window_set_root(window, root)) return NULL;
	return root;
}

static FormaWidget *test_child(FormaWindow *window, FormaWidget *root, float w, float h) {
	FormaWidget *box = forma_box_create(window, forma_box_config(
		.size.width = forma_size_fixed(w), .size.height = forma_size_fixed(h),
		.padding = forma_padding(0.0f), .spacing = forma_spacing(0.0f)
	));
	if (!box || !forma_widget_add(root, box)) return NULL;
	return box;
}

static FormaOverlay *overlay_by_id(FormaWindow *window, FormaOverlayId id) {
	for (FormaOverlay *o = window->overlays.head; o; o = o->next)
		if (o->id == id) return o;
	return NULL;
}

static FormaOverlayId test_overlay(FormaWindow *window, FormaObjectId owner, FormaObjectId anchor,
	FormaOverlayBounds bounds) {
	FormaOverlayId id = forma_overlay_add(&window->overlays, owner, bounds, test_noop_overlay, NULL);
	if (!id) return 0;
	if (anchor && !forma_overlay_set_anchor(&window->overlays, id, anchor)) {
		forma_overlay_remove(&window->overlays, id);
		return 0;
	}
	return id;
}

static void reset_seen(FormaWindow *window) {
	for (FormaOverlay *o = window->overlays.head; o; o = o->next) {
		o->anchor_seen = false;
		o->area_seen = false;
	}
}

static int count_seen(FormaWindow *window, bool anchor, bool value) {
	int n = 0;
	for (FormaOverlay *o = window->overlays.head; o; o = o->next)
		if (anchor ? o->anchor_seen == value : o->area_seen == value) n++;
	return n;
}

/* Идёт ли по open_head до цели без обхода закрытых: возвращает позицию
 * цели (0 - нет) и проверяет монотонность order_seq. */
static int open_position(FormaWindow *window, FormaOverlayId id, bool *order_ok) {
	int position = 0;
	uint64_t previous = 0;
	*order_ok = true;
	for (FormaOverlay *o = window->overlays.open_head; o; o = o->open_next) {
		if (o->order_seq < previous) *order_ok = false;
		previous = o->order_seq;
		position++;
		if (o->id == id) return position;
	}
	return 0;
}

/* ---------- 1. Изоляция capture: помечаются только заинтересованные ---------- */

#define ISOL_WIDGETS 8
#define ISOL_OVERLAYS 24

static int test_capture_isolation(void) {
	FormaWindow *window = test_window("P10 overlay capture isolation");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	FormaWidget *children[ISOL_WIDGETS];
	FormaObjectId ids[ISOL_WIDGETS];
	for (int i = 0; i < ISOL_WIDGETS; i++) {
		children[i] = test_child(window, root, 60.0f, 30.0f);
		if (!children[i]) { forma_window_destroy(window); return 2; }
		ids[i] = forma_object_id(&children[i]->object);
	}
	FormaOverlayId overlays[ISOL_OVERLAYS];
	for (int i = 0; i < ISOL_OVERLAYS; i++) {
		overlays[i] = test_overlay(window, ids[i % ISOL_WIDGETS], ids[i % ISOL_WIDGETS],
			(FormaOverlayBounds){0.0f, 0.0f, 50.0f, 20.0f});
		if (!overlays[i]) { forma_window_destroy(window); return 3; }
	}
	forma_window_render(window);

	/* Видимая ветвь: capture(widget) помечает ровно якорные к нему. */
	for (int w = 0; w < ISOL_WIDGETS; w++) {
		reset_seen(window);
		forma_overlay_capture_anchor(&window->overlays, ids[w], (FormaOverlayBounds){5.0f, 5.0f, 10.0f, 10.0f}, true);
		for (int i = 0; i < ISOL_OVERLAYS; i++) {
			FormaOverlay *o = overlay_by_id(window, overlays[i]);
			if (!o) { forma_window_destroy(window); return 4; }
			bool expected = (i % ISOL_WIDGETS) == w;
			if (o->anchor_seen != expected) {
				fprintf(stderr, "visible capture w=%d overlay=%d seen=%d\n", w, i, o->anchor_seen);
				forma_window_destroy(window);
				return 4;
			}
		}
	}

	/* Невидимая ветвь: сброс видимости у якорных, нетронутые остаются. */
	for (FormaOverlay *o = window->overlays.head; o; o = o->next) o->anchor_seen = true;
	forma_overlay_capture_anchor(&window->overlays, ids[3], (FormaOverlayBounds){0.0f, 0.0f, 0.0f, 0.0f}, false);
	if (count_seen(window, true, false) != ISOL_OVERLAYS / ISOL_WIDGETS) {
		fprintf(stderr, "hidden capture cleared=%d\n", count_seen(window, true, false));
		forma_window_destroy(window);
		return 5;
	}

	/* Area-роль: та же карта, отдельный флаг; один widget в обеих ролях. */
	if (!forma_overlay_set_area(&window->overlays, overlays[0], ids[1]) ||
		!forma_overlay_set_area(&window->overlays, overlays[1], ids[2])) {
		forma_window_destroy(window);
		return 6;
	}
	reset_seen(window);
	forma_overlay_capture_anchor(&window->overlays, ids[1], (FormaOverlayBounds){5.0f, 5.0f, 10.0f, 10.0f}, true);
	FormaOverlay *o0 = overlay_by_id(window, overlays[0]);
	FormaOverlay *o1 = overlay_by_id(window, overlays[1]);
	if (!o0->area_seen || o0->anchor_seen || !o1->anchor_seen || o1->area_seen) {
		forma_window_destroy(window);
		return 7;
	}
	if (count_seen(window, true, true) != ISOL_OVERLAYS / ISOL_WIDGETS ||
		count_seen(window, false, true) != 1) {
		forma_window_destroy(window);
		return 7;
	}
	/* Снятие area: capture area-виджета больше не помечает o0; собственный
	 * anchor o0 (ids[0]) продолжает помечаться. */
	if (!forma_overlay_set_area(&window->overlays, overlays[0], 0)) { forma_window_destroy(window); return 8; }
	reset_seen(window);
	forma_overlay_capture_anchor(&window->overlays, ids[1], (FormaOverlayBounds){5.0f, 5.0f, 10.0f, 10.0f}, true);
	if (o0->area_seen || o0->anchor_seen) { forma_window_destroy(window); return 8; }
	forma_overlay_capture_anchor(&window->overlays, ids[0], (FormaOverlayBounds){5.0f, 5.0f, 10.0f, 10.0f}, true);
	if (o0->area_seen || !o0->anchor_seen) { forma_window_destroy(window); return 8; }

	/* Ключи карты - widget_id, а не ссылки: 8 якорных виджетов, area-ключи
	 * ids[1]/ids[2] уже присутствуют как якорные. */
	if (window->overlays.interest_map.count != ISOL_WIDGETS) {
		fprintf(stderr, "interest count=%u\n", window->overlays.interest_map.count);
		forma_window_destroy(window);
		return 9;
	}
	forma_window_destroy(window);
	return 0;
}

/* ---------- 2. Гейтинг: компактный список открытых, topmost по порядку создания ---------- */

static int test_open_list_gating(void) {
	FormaWindow *window = test_window("P10 overlay open list gating");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	FormaWidget *a = test_child(window, root, 100.0f, 40.0f);
	FormaWidget *b = test_child(window, root, 100.0f, 40.0f);
	if (!a || !b) { forma_window_destroy(window); return 2; }
	FormaObjectId id_a = forma_object_id(&a->object);
	FormaObjectId id_b = forma_object_id(&b->object);

	FormaOverlayId ov1 = test_overlay(window, id_a, id_a, (FormaOverlayBounds){0.0f, 0.0f, 200.0f, 100.0f});
	FormaOverlayId ov2 = test_overlay(window, id_b, id_b, (FormaOverlayBounds){0.0f, 0.0f, 200.0f, 100.0f});
	if (!ov1 || !ov2) { forma_window_destroy(window); return 3; }
	if (!forma_overlay_set_open(&window->overlays, ov1, true) ||
		!forma_overlay_set_open(&window->overlays, ov2, true)) { forma_window_destroy(window); return 4; }
	if (window->overlays.open_count != 2) { forma_window_destroy(window); return 4; }
	bool order_ok;
	if (open_position(window, ov1, &order_ok) != 1 || !order_ok ||
		open_position(window, ov2, &order_ok) != 2 || !order_ok) {
		forma_window_destroy(window);
		return 5;
	}
	forma_window_render(window);
	FormaOverlayBounds b1, b2;
	if (!forma_overlay_get_resolved_bounds(&window->overlays, ov1, &b1) ||
		!forma_overlay_get_resolved_bounds(&window->overlays, ov2, &b2)) {
		forma_window_destroy(window);
		return 6;
	}

	/* Точка в пересечении панелей: topmost - созданный позже (ov2), он не
	 * владеет A, поэтому A заблокирован. */
	float px = (b1.x > b2.x ? b1.x : b2.x) + 10.0f;
	float py = (b1.y > b2.y ? b1.y : b2.y) + 10.0f;
	if (!forma_overlay_pointer_blocked(window, px, py)) { forma_window_destroy(window); return 7; }
	if (!forma_overlay_input_blocked_for(window, id_a, px, py)) { forma_window_destroy(window); return 8; }

	/* Удаление topmost: владелец оставшейся панели владеет A - разблокирован. */
	if (!forma_overlay_remove(&window->overlays, ov2)) { forma_window_destroy(window); return 9; }
	if (window->overlays.open_count != 1 || open_position(window, ov2, &order_ok)) {
		forma_window_destroy(window);
		return 9;
	}
	if (forma_overlay_input_blocked_for(window, id_a, px, py)) { forma_window_destroy(window); return 10; }
	if (!forma_overlay_pointer_blocked(window, px, py)) { forma_window_destroy(window); return 11; }

	/* Закрытие последней панели снимает гейтинг иResolved bounds. */
	if (!forma_overlay_set_open(&window->overlays, ov1, false)) { forma_window_destroy(window); return 12; }
	if (window->overlays.open_count != 0 || window->overlays.open_head ||
		forma_overlay_pointer_blocked(window, px, py) ||
		forma_overlay_get_resolved_bounds(&window->overlays, ov1, &b1)) {
		forma_window_destroy(window);
		return 12;
	}

	forma_window_destroy(window);
	return 0;
}

/* ---------- 3. Переоткрытие сохраняет позицию порядка создания ---------- */

static int test_reopen_order(void) {
	FormaWindow *window = test_window("P10 overlay reopen order");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	FormaWidget *a = test_child(window, root, 80.0f, 30.0f);
	if (!a) { forma_window_destroy(window); return 2; }
	FormaObjectId id_a = forma_object_id(&a->object);

	FormaOverlayId ids[3];
	for (int i = 0; i < 3; i++) {
		ids[i] = test_overlay(window, id_a, id_a, (FormaOverlayBounds){0.0f, 0.0f, 40.0f, 20.0f});
		if (!ids[i]) { forma_window_destroy(window); return 3; }
	}
	for (int i = 0; i < 3; i++)
		if (!forma_overlay_set_open(&window->overlays, ids[i], true)) { forma_window_destroy(window); return 4; }
	if (!forma_overlay_set_open(&window->overlays, ids[1], false)) { forma_window_destroy(window); return 4; }
	if (!forma_overlay_set_open(&window->overlays, ids[1], true)) { forma_window_destroy(window); return 4; }

	bool order_ok;
	if (open_position(window, ids[0], &order_ok) != 1 || !order_ok ||
		open_position(window, ids[1], &order_ok) != 2 || !order_ok ||
		open_position(window, ids[2], &order_ok) != 3 || !order_ok) {
		forma_window_destroy(window);
		return 5;
	}
	forma_window_destroy(window);
	return 0;
}

/* ---------- 4. Удаление/перепривязка anchor: индекс чистится ---------- */

static int test_anchor_reparent_and_destroy(void) {
	FormaWindow *window = test_window("P10 overlay anchor reparent");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	FormaWidget *a = test_child(window, root, 80.0f, 30.0f);
	FormaWidget *b = test_child(window, root, 80.0f, 30.0f);
	if (!a || !b) { forma_window_destroy(window); return 2; }
	FormaObjectId id_a = forma_object_id(&a->object);
	FormaObjectId id_b = forma_object_id(&b->object);

	FormaOverlayId ov = test_overlay(window, id_a, id_a, (FormaOverlayBounds){0.0f, 0.0f, 40.0f, 20.0f});
	if (!ov) { forma_window_destroy(window); return 3; }

	/* Перепривязка: capture старого якоря не трогает, нового - помечает. */
	if (!forma_overlay_set_anchor(&window->overlays, ov, id_b)) { forma_window_destroy(window); return 4; }
	if (window->overlays.interest_map.count != 1) { forma_window_destroy(window); return 4; }
	reset_seen(window);
	forma_overlay_capture_anchor(&window->overlays, id_a, (FormaOverlayBounds){5.0f, 5.0f, 10.0f, 10.0f}, true);
	FormaOverlay *o = overlay_by_id(window, ov);
	if (o->anchor_seen) { forma_window_destroy(window); return 5; }
	forma_overlay_capture_anchor(&window->overlays, id_b, (FormaOverlayBounds){5.0f, 5.0f, 10.0f, 10.0f}, true);
	if (!o->anchor_seen) { forma_window_destroy(window); return 5; }

	/* Удаление якорного виджета снимает overlay целиком, индекс пуст. */
	forma_overlay_on_widget_destroy(&window->overlays, id_b);
	if (overlay_by_id(window, ov) || forma_overlay_is_open(&window->overlays, ov) ||
		window->overlays.interest_map.count || window->overlays.overlay_map.count) {
		forma_window_destroy(window);
		return 6;
	}

	/* Переиспользование якоря после удаления: цепочка не осталась висеть. */
	FormaOverlayId fresh = test_overlay(window, id_a, id_a, (FormaOverlayBounds){0.0f, 0.0f, 40.0f, 20.0f});
	if (!fresh) { forma_window_destroy(window); return 7; }
	reset_seen(window);
	forma_overlay_capture_anchor(&window->overlays, id_a, (FormaOverlayBounds){5.0f, 5.0f, 10.0f, 10.0f}, true);
	o = overlay_by_id(window, fresh);
	if (!o || !o->anchor_seen) { forma_window_destroy(window); return 7; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 5. OOM: set_anchor/set_area отказывают транзакционно ---------- */

static int test_oom_transactional(void) {
	FormaWindow *window = test_window("P10 overlay oom transactional");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	FormaWidget *children[5];
	FormaObjectId ids[5];
	for (int i = 0; i < 5; i++) {
		children[i] = test_child(window, root, 60.0f, 30.0f);
		if (!children[i]) { forma_window_destroy(window); return 2; }
		ids[i] = forma_object_id(&children[i]->object);
	}
	FormaOverlayId overlays[5];
	for (int i = 0; i < 5; i++) {
		overlays[i] = test_overlay(window, ids[i], i < 4 ? ids[i] : 0,
			(FormaOverlayBounds){0.0f, 0.0f, 40.0f, 20.0f});
		if (!overlays[i]) { forma_window_destroy(window); return 3; }
	}
	/* 4 занятых ключа => used == capacity/2, следующий новый ключ требует
	 * перестроения карты. */
	if (window->overlays.interest_map.used != 4 || window->overlays.interest_map.capacity != 8) {
		fprintf(stderr, "map used=%u capacity=%u\n", window->overlays.interest_map.used,
			window->overlays.interest_map.capacity);
		forma_window_destroy(window);
		return 4;
	}

	forma_idmap_alloc_hook = test_oom_alloc;

	/* Новый ключ: link отказывает, overlay и карта не меняются. */
	if (forma_overlay_set_anchor(&window->overlays, overlays[4], ids[4])) {
		forma_idmap_alloc_hook = NULL;
		forma_window_destroy(window);
		return 5;
	}
	/* Смена существующего якоря: отказ до снятия старой ссылки. */
	if (forma_overlay_set_anchor(&window->overlays, overlays[0], ids[4])) {
		forma_idmap_alloc_hook = NULL;
		forma_window_destroy(window);
		return 6;
	}
	/* Area-роль на новом ключе: тот же отказ. */
	if (forma_overlay_set_area(&window->overlays, overlays[4], ids[4])) {
		forma_idmap_alloc_hook = NULL;
		forma_window_destroy(window);
		return 7;
	}
	forma_idmap_alloc_hook = NULL;
	FormaOverlay *o0 = overlay_by_id(window, overlays[0]);
	if (!o0 || o0->anchor_id != ids[0]) { forma_window_destroy(window); return 8; }

	/* Карта не повреждена: старые якоря продолжают работать, новый ставится. */
	reset_seen(window);
	forma_overlay_capture_anchor(&window->overlays, ids[0], (FormaOverlayBounds){5.0f, 5.0f, 10.0f, 10.0f}, true);
	if (!o0->anchor_seen) { forma_window_destroy(window); return 9; }
	if (!forma_overlay_set_anchor(&window->overlays, overlays[4], ids[4])) { forma_window_destroy(window); return 10; }
	reset_seen(window);
	forma_overlay_capture_anchor(&window->overlays, ids[4], (FormaOverlayBounds){5.0f, 5.0f, 10.0f, 10.0f}, true);
	FormaOverlay *o4 = overlay_by_id(window, overlays[4]);
	if (!o4 || !o4->anchor_seen) { forma_window_destroy(window); return 10; }

	forma_window_destroy(window);
	return 0;
}

/* ---------- 6. Масштаб: закрытые/открытые вперемешку, очистка remove ---------- */

#define SCALE_WIDGETS 25
#define SCALE_OVERLAYS 200

static int test_scale_cleanup(void) {
	FormaWindow *window = test_window("P10 overlay scale cleanup");
	if (!window) return 1;
	FormaWidget *root = test_root(window);
	if (!root) { forma_window_destroy(window); return 2; }
	FormaWidget *children[SCALE_WIDGETS];
	FormaObjectId ids[SCALE_WIDGETS];
	for (int i = 0; i < SCALE_WIDGETS; i++) {
		/* 40 виджетов обязаны поместиться в окно: обрезанные capture
		 * видят invisible и авто-закрывают их открытые оверлеи. */
		children[i] = test_child(window, root, 15.0f, 20.0f);
		if (!children[i]) { forma_window_destroy(window); return 2; }
		ids[i] = forma_object_id(&children[i]->object);
	}
	FormaOverlayId overlays[SCALE_OVERLAYS];
	for (int i = 0; i < SCALE_OVERLAYS; i++) {
		overlays[i] = test_overlay(window, ids[i % SCALE_WIDGETS], ids[i % SCALE_WIDGETS],
			(FormaOverlayBounds){0.0f, 0.0f, 40.0f, 20.0f});
		if (!overlays[i]) { forma_window_destroy(window); return 3; }
		if (i % 10 == 0 && !forma_overlay_set_open(&window->overlays, overlays[i], true)) {
			forma_window_destroy(window);
			return 4;
		}
	}
	if (window->overlays.open_count != SCALE_OVERLAYS / 10) { forma_window_destroy(window); return 4; }
	forma_window_render(window);

	/* Открытые получили resolved bounds; capture traversal заполнил якоря. */
	int resolved = 0;
	for (int i = 0; i < SCALE_OVERLAYS; i += 10) {
		if (forma_overlay_get_resolved_bounds(&window->overlays, overlays[i], &(FormaOverlayBounds){0})) {
			resolved++;
			continue;
		}
		FormaOverlay *o = overlay_by_id(window, overlays[i]);
		fprintf(stderr, "unresolved overlay i=%d id=%llu o=%p open=%d seen=%d pending=%d rv=%d\n", i,
			(unsigned long long)overlays[i], (void *)o, o ? o->open : -1, o ? o->anchor_seen : -1,
			o ? o->pending_remove : -1, o ? o->resolved_valid : -1);
	}
	if (resolved != SCALE_OVERLAYS / 10) { forma_window_destroy(window); return 5; }

	bool order_ok = true;
	int opened = 0;
	uint64_t previous_seq = 0;
	for (FormaOverlay *o = window->overlays.open_head; o; o = o->open_next) {
		if (o->order_seq < previous_seq) order_ok = false;
		previous_seq = o->order_seq;
		opened++;
	}
	if (opened != SCALE_OVERLAYS / 10 || !order_ok) { forma_window_destroy(window); return 6; }

	/* Точечное удаление снимает обе роли и запись карты; ключ ids[0]
	 * остаётся - его держат якоря overlays 10,20,...,190. */
	if (!forma_overlay_remove(&window->overlays, overlays[0])) { forma_window_destroy(window); return 7; }
	if (window->overlays.overlay_map.count != SCALE_OVERLAYS - 1 ||
		window->overlays.interest_map.count != SCALE_WIDGETS) {
		fprintf(stderr, "after remove maps: overlay=%u interest=%u\n",
			window->overlays.overlay_map.count, window->overlays.interest_map.count);
		forma_window_destroy(window);
		return 7;
	}

	/* Полная очистка: удаление всех - карта интересов пуста. */
	for (int i = 1; i < SCALE_OVERLAYS; i++)
		if (!forma_overlay_remove(&window->overlays, overlays[i])) { forma_window_destroy(window); return 8; }
	if (window->overlays.overlay_map.count || window->overlays.interest_map.count ||
		window->overlays.open_count || window->overlays.head) {
		forma_window_destroy(window);
		return 8;
	}

	forma_window_destroy(window);
	return 0;
}

int forma_test_entry_test_overlay_bookkeeping(int argc, char **argv) {
    (void)argc; (void)argv;
	int rc = test_capture_isolation();
	if (rc) { fprintf(stderr, "overlay bookkeeping FAIL %d (capture_isolation)\n", rc); return rc; }
	rc = test_open_list_gating();
	if (rc) { fprintf(stderr, "overlay bookkeeping FAIL %d (open_list_gating)\n", rc); return 100 + rc; }
	rc = test_reopen_order();
	if (rc) { fprintf(stderr, "overlay bookkeeping FAIL %d (reopen_order)\n", rc); return 200 + rc; }
	rc = test_anchor_reparent_and_destroy();
	if (rc) { fprintf(stderr, "overlay bookkeeping FAIL %d (anchor_reparent_destroy)\n", rc); return 300 + rc; }
	rc = test_oom_transactional();
	if (rc) { fprintf(stderr, "overlay bookkeeping FAIL %d (oom_transactional)\n", rc); return 400 + rc; }
	rc = test_scale_cleanup();
	if (rc) { fprintf(stderr, "overlay bookkeeping FAIL %d (scale_cleanup)\n", rc); return 500 + rc; }

	puts("OK overlay bookkeeping: capture touches interested overlays only, gating walks compact open list in creation order, reparent/destroy/remove clean the index, set_anchor/set_area fail transactionally under OOM");
	return 0;
}
