#include <forma/forma.h>

/* Минимальный SDK-потребитель для проверки линковки FormaGUI::Shared и
 * FormaGUI::Static. Ссылка на публичный символ протягивает зависимость
 * в образ, реального окна нет.
 *
 * BUILD-14 (аудит 2026-12-03): адрес-пробы по одной публичной функции на
 * каждый заголовок поставки (включая forma_floatwin.h/forma_ui.h/forma_diag.h
 * из поздних волн) — протухший экспорт в любом заголовке падает на линковке
 * потребителя, а не остаётся невидимым за единственным forma_widget_is_focused.
 * Адреса берутся, но не вызываются: эффект строго на разрешении символов. */

typedef void (*forma_probe_fn)(void);
static forma_probe_fn volatile g_forma_probes[] = {
	(forma_probe_fn)forma_window_create,
	(forma_probe_fn)forma_widget_name_valid,
	(forma_probe_fn)forma_box_create,
	(forma_probe_fn)forma_float_create,
	(forma_probe_fn)forma_label_create,
	(forma_probe_fn)forma_button_create,
	(forma_probe_fn)forma_checkbox_create,
	(forma_probe_fn)forma_switch_create,
	(forma_probe_fn)forma_slider_create,
	(forma_probe_fn)forma_spinner_create,
	(forma_probe_fn)forma_progress_create,
	(forma_probe_fn)forma_input_create,
	(forma_probe_fn)forma_image_load,
	(forma_probe_fn)forma_separator_create,
	(forma_probe_fn)forma_recycler_create,
	(forma_probe_fn)forma_popup_create,
	(forma_probe_fn)forma_window_set_tooltip_style,
	(forma_probe_fn)forma_font_load,
	(forma_probe_fn)forma_widget_on,
	(forma_probe_fn)forma_diag_set_level,
	(forma_probe_fn)forma_diag_journal_capacity,
	(forma_probe_fn)forma_diag_journal_set_capacity,
	(forma_probe_fn)forma_version_string,
	(forma_probe_fn)forma_app_dir,
	(forma_probe_fn)forma_screen_manager_create,
	(forma_probe_fn)forma_window_show_file_dialog,
	(forma_probe_fn)forma_window_tray_create,
	(forma_probe_fn)forma_clipboard_set_text,
	(forma_probe_fn)forma_floatwin_create,
	(forma_probe_fn)forma_ui_build,
};

int main(void) {
	/* Инлайн-фабрики заголовков эффектов/типов: компиляция в TU потребителя
	 * без pубличных символов (header-only контракт). */
	FormaEffects fx = forma_effects_clear();
	fx = forma_effects(forma_effect_gauss_backdrop(forma_metric(8.0f)));
	FormaBool b = forma_bool(true);
	int hits = 0;
	for (size_t i = 0; i < sizeof(g_forma_probes) / sizeof(g_forma_probes[0]); i++) {
		if (g_forma_probes[i]) hits++;
	}
	(void)fx;
	(void)b;
	if (!forma_bool_is_set(b) || !hits) return 1;
	return forma_widget_is_focused(NULL) ? 1 : 0;
}
