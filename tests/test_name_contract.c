#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <forma/forma.h>
#include <forma/forma_ui.h>

#include "core/window/forma_window_internal.h"
#include "core/widgets/forma_widget_internal.h"

/*
 * Регрессия KD-01: контракт уникальности имён в пределах Window на
 * двухфазном пути forma_recycler_set.
 *
 * Контракт (src/includes/forma/forma_widget.h, forma_window_find_widget): имя
 * уникально в пределах owning Window, дубликат имени другого виджета
 * отклоняется, освобождённое имя разрешается переиспользовать, область
 * видимости — окно. Одновременное существование двух живых носителей одного
 * имени — дефект ядра (уточнение владельца к §4 брифа этапа IV).
 *
 * Опасное окно: forma_recycler_set stage-ит имя до перестройки префикса
 * (forma_recycler.c: stage → prefix_rebuild с пользовательским height_fn →
 * commit). Если height_fn занимает то же имя другим виджетом, commit
 * попадает в forma_namemap_insert, который на равном ключе перезаписывает
 * только значение, оставляя чужой указатель ключа: два живых носителя одного
 * имени, а освобождение имени захватчиком убирает из индекса запись
 * законного владельца.
 *
 * Восстановление: K2 — сверка владельца в forma_widget_name_commit (чужая
 * запись → имя не применяется), K3 — forma_widget_name_clear удаляет только
 * запись этого виджета. K2 закрывает единственное известное окно, через
 * которое алиас возникал, поэтому после правки состояние «два носителя одного
 * имени» через публичный API недостижимо; K3 — инвариант, снимающий
 * следствие (чужое освобождение имени убирает запись владельца) для любой
 * будущей двухфазной ветки. Оба — внутри ядра, публичные сигнатуры и
 * раскладки не затронуты.
 *
 * Проверка нетривиальности: с отключёнными K2/K3 сценарий
 * test_recycler_two_phase_single_owner даёт «COLLISION … у 2 живых виджетов» и
 * код 11 (проверено локальной сборкой ядра без этих стражей).
 *
 * Сценарий suite_widget (окна тестов скрыты: FORMA_TEST_WINDOWS_HIDDEN).
 */

#define CHECK(cond, code, msg) do { if (!(cond)) { fprintf(stderr, "%s: %s [%d]\n", __func__, (msg), (code)); return (code); } } while (0)

#define NC_MAX_TRACKED 8

static FormaWindow *g_win;
static FormaWidget *g_alias_label;
static FormaWidget *g_tracked[NC_MAX_TRACKED];
static int g_tracked_count;

/*
 * Дисциплина отслеживания: в g_tracked лежат только живые указатели. ASan на
 * suite_widget это и поймал — освобождённый виджет, оставшийся в списке,
 * читался через forma_widget_get_name (heap-use-after-free в check_unique_names
 * после forma_widget_delete). Поэтому удаление обязано снимать запись.
 */
static void track(FormaWidget *widget) {
	if (g_tracked_count < NC_MAX_TRACKED) g_tracked[g_tracked_count++] = widget;
}

static void untrack(FormaWidget *widget) {
	for (int i = 0; i < g_tracked_count; ++i) {
		if (g_tracked[i] != widget) continue;
		g_tracked[i] = g_tracked[g_tracked_count - 1];
		g_tracked[--g_tracked_count] = NULL;
		return;
	}
}

static void forget_all(void) {
	for (int i = 0; i < NC_MAX_TRACKED; ++i) g_tracked[i] = NULL;
	g_tracked_count = 0;
	g_alias_label = NULL;
}

/* Жив ли виджет как объект этого дерева. */
static int alive(FormaWidget *widget) {
	return widget && forma_widget_resolve(g_win, forma_widget_get_id(widget)) == widget;
}

static const char *name_of(FormaWidget *widget) { return widget ? forma_widget_get_name(widget) : NULL; }

/*
 * Инвариант контракта: у каждого непустого имени ровно один живой владелец,
 * и именно он возвращается из forma_window_find_widget.
 */
static int check_unique_names(const char *stage) {
	for (int i = 0; i < g_tracked_count; ++i) {
		FormaWidget *a = g_tracked[i];
		const char *an = name_of(a);
		if (!an || !alive(a)) continue;
		int owners = 1;
		for (int j = i + 1; j < g_tracked_count; ++j) {
			FormaWidget *b = g_tracked[j];
			const char *bn = name_of(b);
			if (!bn || !alive(b) || strcmp(an, bn) != 0) continue;
			owners++;
			fprintf(stderr, "COLLISION %s: имя \"%s\" у %d живых виджетов\n", stage, an, owners);
			return 1;
		}
		if (forma_window_find_widget(g_win, an) != a) {
			fprintf(stderr, "OWNER MISMATCH %s: имя \"%s\" резолвится не в живого владельца\n", stage, an);
			return 2;
		}
	}
	return 0;
}

/* --- кандидат на нарушение: двухфазный forma_recycler_set -----------------
 * height_fn вызывается внутри prefix_rebuild, то есть между stage и commit
 * имени рециклера. forma_widget_set_name из callback разрешён (forma_widget.h),
 * и на момент вызова имя рециклера ещё свободно — дубликат-гейт stage его не
 * отклоняет. */

static long long g_height_fn_calls;
static long long g_steal_accepted;

static float cb_steal_name(uint64_t index, void *userdata) {
	(void)userdata;
	if (index == 0 && g_alias_label)
		g_steal_accepted = forma_widget_set_name(g_alias_label, "nc_rec") ? 1 : 0;
	g_height_fn_calls++;
	return 24.0f;
}

static FormaWidget *alias_tpl_create(unsigned template_id, void *userdata) {
	(void)template_id;
	(void)userdata;
	return forma_label_create(g_win, forma_label_config(.text = forma_string("nc_item")));
}

static void alias_tpl_bind(FormaWidget *item, uint64_t index, void *userdata) {
	(void)item;
	(void)index;
	(void)userdata;
}

static FormaWindow *nc_window(const char *title) {
	FormaWindow *window = forma_window_create(forma_window_config(
		.title = forma_string(title), .width = 640, .height = 480));
	if (!window) return NULL;
	FormaFont *font = forma_font_load(window, "fonts/sharetech.otf", 18.0f);
	if (!font || !forma_window_set_font(window, font)) {
		forma_window_destroy(window);
		return NULL;
	}
	return window;
}

static FormaWidget *nc_root(FormaWindow *window) {
	return forma_box_create(window, forma_box_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fill()));
}

/*
 * 1. Двухфазный set: имя не переходит к второму живому носителю (K2), а
 *    отказ не оставляет рециклер в рассогласованном состоянии.
 */
static int test_recycler_two_phase_single_owner(void) {
	g_win = nc_window("name contract two-phase");
	CHECK(g_win != NULL, 1, "create window");
	FormaWidget *root = nc_root(g_win);
	CHECK(root != NULL && forma_window_set_root(g_win, root), 2, "root box");

	FormaWidget *label = forma_label_create(g_win, forma_label_config(.text = forma_string("nc_plain")));
	FormaWidget *rec = forma_recycler_create(g_win, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(120.0f)));
	CHECK(label != NULL && rec != NULL, 3, "создание виджетов");
	track(label);
	track(rec);
	CHECK(forma_widget_add(root, label), 4, "attach label");
	CHECK(forma_widget_add(root, rec), 5, "attach recycler");

	FormaRecyclerTemplate t = {
		.template_id = 1, .create = alias_tpl_create, .bind = alias_tpl_bind, .userdata = NULL
	};
	CHECK(forma_recycler_add_template(rec, &t), 6, "шаблон добавлен");
	/* Обязательное условие hazard-окна: prefix_rebuild (и height_fn)
	 * выполняется только при nonzero item_count. */
	CHECK(forma_recycler_set_count(rec, 3), 7, "set_count");

	g_alias_label = label;
	g_height_fn_calls = 0;
	g_steal_accepted = -1;
	(void)forma_recycler_set(rec, forma_recycler_config(
		.name = forma_string("nc_rec"), .height_fn = cb_steal_name));
	CHECK(g_height_fn_calls > 0, 8, "height_fn выполнен в опасном окне (иначе проверка ложная)");
	CHECK(g_steal_accepted == 1, 9, "set_name из callback принят: имя было свободно");
	CHECK(alive(label) && alive(rec), 10, "оба виджета живы после отказа commit");

	/* Ровно один живой владелец имени. */
	CHECK(check_unique_names("recycler-two-phase") == 0, 11, "инвариант уникальности имени");

	/* Владелец — тот, кто имени достиг (label); рециклер отказ не применяет. */
	FormaWidget *found = forma_window_find_widget(g_win, "nc_rec");
	CHECK(found == label, 12, "имя осталось за законным владельцем");
	CHECK(name_of(rec) == NULL, 13, "отказавший commit имя не применил");
	CHECK(strcmp(name_of(label), "nc_rec") == 0, 14, "именующий вызов применён");

	/* Согласованность после отказа: рециклер именовается свободным именем,
	 * повторный двухфазный set с тем же занятым именем снова отказывает. */
	CHECK(forma_widget_set_name(rec, "nc_free"), 15, "именование рециклера свободным именем");
	(void)forma_recycler_set(rec, forma_recycler_config(.name = forma_string("nc_rec")));
	CHECK(strcmp(name_of(rec), "nc_free") == 0, 16, "занятое имя не применено повторно");
	CHECK(check_unique_names("recycler-repeat") == 0, 17, "инвариант после повторного set");

	forma_window_destroy(g_win);
	g_win = NULL;
	forget_all();
	return 0;
}

/*
 * 2. Освобождение имени снимает только запись освобождающего виджета (K3):
 *    уничтожение не-владельца не убирает из индекса запись владельца, а
 *    освобождение владельца имя освобождает.
 */
static int test_name_release_scoped_to_owner(void) {
	g_win = nc_window("name contract release");
	CHECK(g_win != NULL, 1, "create window");
	FormaWidget *root = nc_root(g_win);
	CHECK(root != NULL && forma_window_set_root(g_win, root), 2, "root box");

	FormaWidget *label = forma_label_create(g_win, forma_label_config(.text = forma_string("nc_plain")));
	FormaWidget *rec = forma_recycler_create(g_win, forma_recycler_config(
		.size.width = forma_size_fill(), .size.height = forma_size_fixed(120.0f)));
	CHECK(label != NULL && rec != NULL, 3, "создание виджетов");
	track(label);
	track(rec);
	CHECK(forma_widget_add(root, label), 4, "attach label");
	CHECK(forma_widget_add(root, rec), 5, "attach recycler");

	FormaRecyclerTemplate t = {
		.template_id = 1, .create = alias_tpl_create, .bind = alias_tpl_bind, .userdata = NULL
	};
	CHECK(forma_recycler_add_template(rec, &t), 6, "шаблон добавлен");
	CHECK(forma_recycler_set_count(rec, 3), 7, "set_count");

	g_alias_label = label;
	g_height_fn_calls = 0;
	g_steal_accepted = -1;
	(void)forma_recycler_set(rec, forma_recycler_config(
		.name = forma_string("nc_rec"), .height_fn = cb_steal_name));
	CHECK(g_steal_accepted == 1, 8, "label стал владельцем имени в опасном окне");
	FormaObjectId label_id = forma_widget_get_id(label);

	/* Уничтожение не-владельца (рециклера) запись владельца не трогает. */
	CHECK(forma_widget_delete(rec), 9, "delete не-владельца");
	untrack(rec);	/* указатель освобождён — дальше читать его нельзя */
	CHECK(forma_window_find_widget(g_win, "nc_rec") == label, 10, "запись владельца уцелела");
	CHECK(alive(label) && forma_widget_resolve(g_win, label_id) == label, 11, "владелец жив");
	CHECK(check_unique_names("after-foreign-destroy") == 0, 12, "инвариант после чужого destroy");

	/* Освобождение имени владельцем: имя снято (set_name NULL) и свободно. */
	CHECK(forma_widget_set_name(label, NULL), 13, "явное снятие имени");
	CHECK(forma_window_find_widget(g_win, "nc_rec") == NULL, 14, "имя освобождено владельцем");
	FormaWidget *third = forma_label_create(g_win, forma_label_config(.text = forma_string("nc_third")));
	CHECK(third != NULL, 15, "третий виджет");
	track(third);
	CHECK(forma_widget_add(root, third), 16, "attach третьего");
	CHECK(forma_widget_set_name(third, "nc_rec"), 17, "переиспользование освобождённого имени");
	CHECK(forma_widget_get_id(third) != label_id, 18, "новый носитель имени имеет свой id");
	CHECK(forma_window_find_widget(g_win, "nc_rec") == third, 19, "новый владелец находится");
	CHECK(forma_widget_resolve(g_win, label_id) == label, 20, "старый дескриптор жив, но не является владельцем");
	CHECK(forma_widget_resolve(g_win, label_id) != third, 21, "старый id не резолвится в нового носителя");
	CHECK(check_unique_names("after-reuse") == 0, 22, "инвариант после переиспользования");

	forma_window_destroy(g_win);
	g_win = NULL;
	forget_all();
	return 0;
}

int forma_test_entry_test_name_contract(int argc, char **argv) {
	(void)argc; (void)argv;
	int codes[] = {
		test_recycler_two_phase_single_owner(),
		test_name_release_scoped_to_owner()
	};
	for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); ++i) {
		if (codes[i] != 0) return codes[i];
	}
	printf("[OK] name contract (KD-01) tests passed\n");
	return 0;
}
