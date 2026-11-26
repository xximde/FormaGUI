#include <stddef.h>

#include <forma/forma.h>

/*
 * C++20-потребитель SDK: проверяет компилируемость и линковку полной
 * C++-поверхности публичного API — config-фабрики (&static_cast<const T&>),
 * forma_effects/FormaTempArray, FUI-узлы и FUI_CHILDREN — против
 * Shared/Static вариантов установленного пакета.
 *
 * Окно не создаётся: тест проверяет сборку и запуск потребителя, а не
 * runtime-графику; детерминированность важнее покрытия.
 *
 * Временные объекты config-фабрик/FUI-макросов живут до конца полного
 * выражения (contract заголовков). Поэтому каждое обращение к указателю
 * фабрики (.width/.text/.kind/.items/.children) выполняется в том же
 * полном выражении, где временный ещё жив; проверки сгруппированы в
 * немедленно вызываемых лямбдах, скопированные значения читаются после.
 */

namespace {

bool check_config_macros() {
	/* В C++ фабрики возвращают указатель на временный, живущий до конца
	 * полного выражения: копируем структуру в том же выражении
	 * (инициализаторе), значения читаем уже из копии. */
	if (![] {
		const FormaWindowConfig wc = *forma_window_config(
			.title = "cpp", .width = 1280, .height = 720, .resizable = true);
		return wc.width == 1280 && wc.title != NULL;
	}()) return false;

	if (!forma_box_config(
		.direction = forma_box_direction(FORMA_BOX_VERTICAL),
		.width = forma_size_fill(), .height = forma_size_fixed(64.0f),
		.spacing = forma_spacing(8.0f))) return false;

	if (![] {
		const FormaInputConfig ic = *forma_input_config(
			.text = "hello", .placeholder = "ph",
			.width = forma_size_fill(), .height = forma_size_fixed(40.0f));
		return ic.text != NULL;
	}()) return false;

	if (!forma_constraints(
		.min_width = forma_metric(10.0f), .max_width = forma_metric(100.0f))) return false;

	return true;
}

bool check_effects_macro() {
	/* forma_effects возвращает FormaEffects по значению; items указывает в
	 * временный FormaTempArray, живущий до конца полного выражения. Чтение
	 * через effects.items в отдельном statement'е было use-after-scope:
	 * разыменование выполняет лямбда в том же выражении, где временный ещё
	 * жив, значения читаются уже из копии элемента. */
	if (![](const FormaEffects &e) {
		const bool has_item = e.count == 1 && e.items != NULL;
		const FormaEffect item = has_item ? *e.items : FormaEffect{};
		return has_item && item.type == FORMA_EFFECT_GAUSS_BACKDROP;
	}(forma_effects(forma_effect_gauss_backdrop(forma_metric(8.0f))))) return false;

	const FormaEffects cleared = forma_effects_clear();
	if (cleared.count != 0 || !cleared.set) return false;
	return true;
}

bool check_fui_macros() {
	/* C++ не имеет compound literals: компонент задаётся именованным
	 * const-объектом (обычный паттерн FUI_COMPONENT — static const). */
	static const FormaUIComponent k_component = {NULL, NULL};
	if (![] {
		/* Временные FormaUINode и FormaUIChildren умирают в конце полного
		 * выражения: копируем узел и children одной лямбдой — вызов,
		 * разыменования и копии происходят в одном полном выражении. */
		struct Snapshot { FormaUINode node; FormaUIBoxNode box; FormaUIChildren children; };
		const Snapshot snap = [](const FormaUINode *n) {
			/* .children живёт в дескрипторе вида (FormaUIBoxNode), не на
			 * обёртке FormaUINode. */
			return Snapshot{*n, *n->box, *n->box->children};
		}(FUI_BOX(
				.direction = forma_box_direction(FORMA_BOX_VERTICAL),
				.width = forma_size_fill(), .height = forma_size_fill(),
			.children = FUI_CHILDREN(
				FUI_LABEL(.text = "Hello"),
				FUI_INPUT(
					.text = "", .width = forma_size_fill(),
					.height = forma_size_fixed(40.0f)),
				FUI_COMPONENT(&k_component))));
		return snap.node.kind == FORMA_UI_BOX &&
			snap.box.direction.value == FORMA_BOX_VERTICAL && snap.box.direction.set &&
			snap.children.count == 3;
	}()) return false;

	if (![] {
		const FormaUINode single = *FUI_LABEL(
			.text = "Solo",
			.pos_x = forma_pos_center(0.5f), .weight = 1.0f);
		return single.kind == FORMA_UI_LABEL;
	}()) return false;
	return true;
}

bool check_fui_children_single_evaluation() {
	/* A5: C++20-ветка FUI_CHILDREN передаёт __VA_ARGS__ в FormaTempArray
	 * ровно один раз (sizeof-повтора в этой ветке нет вовсе). Проба со
	 * счётчиком фиксирует контракт: двойное вычисление дало бы 2 на аргумент.
	 * FormaUIChildren и её items живут до конца полного выражения (см.
	 * forma_ui.h), поэтому содержимое читается тем же выражением, которое
	 * строит узел: временные-аргументы вызова живут до конца вызова. */
	static const FormaUILabelNode k_probe_label = {.text = "probe"};
	static const FormaUINode k_probe_node = {.kind = FORMA_UI_LABEL, .label = &k_probe_label};
	int calls = 0;
	const auto probe = [&calls] { ++calls; return &k_probe_node; };
	const auto read_children = [](const FormaUINode *n, const FormaUINode *expect) {
		const FormaUIChildren *ch = n->box->children;
		return ch->count == 2 && ch->items[0] == expect && ch->items[1] == expect;
	};
	const bool items_ok = read_children(
		FUI_BOX(.children = FUI_CHILDREN(probe(), probe())), &k_probe_node);
	return calls == 2 && items_ok;
}

}  // namespace

int main() {
	if (forma_version() != FORMA_VERSION) return 1;
	if (!forma_version_string()) return 2;
	if (!check_config_macros()) return 3;
	if (!check_effects_macro()) return 4;
	if (!check_fui_macros()) return 5;
	if (!check_fui_children_single_evaluation()) return 6;
	return 0;
}
