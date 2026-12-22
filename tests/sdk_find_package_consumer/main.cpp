#include <stddef.h>

#include <forma/forma.h>

/*
 * C++20-потребитель SDK: проверяет компилируемость и линковку полной
 * C++-поверхности публичного API — config-фабрики (&static_cast<const T&>),
 * forma_effects/FormaTempArray, Fui-узлы и FuiChildren — против
 * Shared/Static вариантов установленного пакета.
 *
 * Окно не создаётся: тест проверяет сборку и запуск потребителя, а не
 * runtime-графику; детерминированность важнее покрытия.
 *
 * Временные объекты config-фабрик/Fui-макросов живут до конца полного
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
			.title = forma_string("cpp"), .width = 1280, .height = 720, .resizable = true);
		return wc.width == 1280 && wc.title.set && wc.title.value != NULL;
	}()) return false;

	if (![] {
		/* C++20 не допускает вложенных дизайнаторов (.size.width): оси
		 * собираются в FormaDimensions обычным инициализатором. */
		const FormaDimensions dims = {
			.width = forma_size_fill(), .height = forma_size_fixed(64.0f)};
		return forma_box_config(
			.direction = FORMA_DIRECTION_VERTICAL,
			.size = dims,
			.spacing = forma_spacing(8.0f)) != NULL;
	}()) return false;

	if (![] {
		const FormaDimensions dims = {
			.width = forma_size_fill(), .height = forma_size_fixed(40.0f)};
		const FormaInputConfig ic = *forma_input_config(
			.text = forma_string("hello"), .placeholder = forma_string("ph"),
			.size = dims);
		return ic.text.set && ic.text.value != NULL;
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
	 * const-объектом (обычный паттерн FuiComponent — static const). */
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
		}(FuiBox(
				.direction = FORMA_DIRECTION_VERTICAL,
				.size = FormaDimensions{
					.width = forma_size_fill(), .height = forma_size_fill()},
			FuiChildren(
				FuiLabel(.text = forma_string("Hello")),
				FuiInput(
					.text = forma_string(""),
					.size = FormaDimensions{
						.width = forma_size_fill(),
						.height = forma_size_fixed(40.0f)}),
				FuiComponent(&k_component))));
		return snap.node.kind == FORMA_UI_BOX &&
			snap.box.direction == FORMA_DIRECTION_VERTICAL &&
			snap.children.count == 3;
	}()) return false;

	if (![] {
		const FormaUINode single = *FuiLabel(
			.text = forma_string("Solo"),
			.pos_x = forma_pos_center(0.5f), .weight = 1.0f);
		return single.kind == FORMA_UI_LABEL;
	}()) return false;
	return true;
}

void probe_events_cb(FormaEvent *event, void *userdata) {
	(void)event; (void)userdata;
}

bool check_fui_events_injector() {
	/* FuiEvents — дизайнатор-инжектор .events: ведущий D13-поле
	 * forma_reserved делает пустой вызов легальным, в C++20 дизайнаторы
	 * аргументов идут в порядке объявления членов FormaUIEvents
	 * (колбэки до userdata). Временный дескриптор живёт до конца полного
	 * выражения (контракт FUI-12), поэтому чтение — та же немедленно
	 * вызываемая лямбда, что и в check_fui_macros. */
	if (![](const FormaUINode *n) {
		const FormaUIEvents *ev = n->box->events;
		return ev != NULL && ev->forma_reserved &&
			ev->on_down == probe_events_cb && ev->userdata == nullptr;
	}(FuiBox(FuiEvents(.on_down = probe_events_cb, .userdata = nullptr)))) return false;
	if (![](const FormaUINode *n) {
		const FormaUIEvents *ev = n->box->events;
		return ev != NULL && ev->forma_reserved && ev->on_down == NULL &&
			ev->userdata == nullptr;
	}(FuiBox(FuiEvents()))) return false;
	return true;
}

bool check_fui_children_single_evaluation() {
	/* A5: C++20-ветка FuiChildren передаёт __VA_ARGS__ в FormaTempArray
	 * ровно один раз (sizeof-повтора в этой ветке нет вовсе). Проба со
	 * счётчиком фиксирует контракт: двойное вычисление дало бы 2 на аргумент.
	 * FormaUIChildren и её items живут до конца полного выражения (см.
	 * forma_ui.h), поэтому содержимое читается тем же выражением, которое
	 * строит узел: временные-аргументы вызова живут до конца вызова. */
	static const FormaUILabelNode k_probe_label = {.text = {.value = "probe", .set = true}};
	static const FormaUINode k_probe_node = {.kind = FORMA_UI_LABEL, .label = &k_probe_label};
	int calls = 0;
	const auto probe = [&calls] { ++calls; return &k_probe_node; };
	const auto read_children = [](const FormaUINode *n, const FormaUINode *expect) {
		const FormaUIChildren *ch = n->box->children;
		return ch->count == 2 && ch->items[0] == expect && ch->items[1] == expect;
	};
	const bool items_ok = read_children(
		FuiBox(FuiChildren(probe(), probe())), &k_probe_node);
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
	if (!check_fui_events_injector()) return 7;
	return 0;
}
