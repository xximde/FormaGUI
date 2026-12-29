#include <stdio.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "rendering/forma_nuklear_effect_bridge_internal.h"

/*
 * Регрессия пустого lookup индекса эффектов.
 *
 * Первый вызов forma_nuklear_effect_bridge_draw в процессе происходит
 * при forma_effect_index == NULL, forma_effect_index_count == 0,
 * forma_effect_index_sorted == false (статическая инициализация).
 * Старый код безусловно вызывал qsort(NULL, 0, ...), а base у qsort
 * объявлен nonnull (stdlib.h) - UBSan диагностика:
 * forma_nuklear_effect_bridge.c:55:15: null pointer passed as argument 1.
 *
 * Сценарий: свежий процесс, команда с непустым посторонним userdata
 * (не совпадает ни с одной меткой). draw обязан вернуть false и на
 * первом (путь сортировки), и на повторном (индекс уже отсортирован)
 * вызове; под UBSan диагностика не возникает.
 *
 * usage: test_effect_bridge_empty_lookup
 * exit: 0 = pass, >0 = номер упавшей проверки
 */

int forma_test_entry_test_effect_bridge_empty_lookup(int argc, char **argv) {
    (void)argc; (void)argv;
	static int dummy_marker;
	struct nk_draw_command cmd;

	cmd.elem_count = 0;
	cmd.clip_rect = nk_rect(0.0f, 0.0f, 100.0f, 100.0f);
	cmd.texture = nk_handle_id(0);
	cmd.userdata = nk_handle_ptr(&dummy_marker);

	/* Первый lookup: sorted == false, count == 0 - старый код вызывал
	 * qsort с NULL-базой. */
	if (forma_nuklear_effect_bridge_draw(NULL, &cmd, 1.0f, 1.0f, 100, 100, 0, 0, false)) return 1;
	/* Повторный lookup: sorted уже true, путь сортировки не проходит. */
	if (forma_nuklear_effect_bridge_draw(NULL, &cmd, 1.0f, 1.0f, 100, 100, 0, 0, false)) return 2;

	forma_nuklear_effect_bridge_destroy(NULL);
	printf("test_effect_bridge_empty_lookup: PASS\n");
	return 0;
}
