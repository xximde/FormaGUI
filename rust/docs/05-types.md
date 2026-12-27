# Типы и преобразования

Доменные значения C API — цвет, размеры, отступы, позиции, строки, ограничения
— имеют в безопасном слое отдельные Rust-типы. Публичные функции слоя никогда не
принимают C-структуры: конверсия в них — внутреннее дело слоя, и она же место,
где теряется (или не теряется) информация.

## Где что лежит

- `rust/forma/src/value.rs` — `FormaColor`, `FormaSize`, `FormaPadding`,
  `FormaSpacing`, `FormaPos`, `FormaText`, `FormaDimensions`, `FormaRect`,
  `FormaConstraints`.
- `rust/forma/src/color.rs` — цвет как модель: конструкторы из разных пространств,
  операции, метрики, предикаты, форматы вывода.
- `rust/forma/src/gen_enums.rs` — 25 enum'ов-свойств (`FormaDirection`,
  `FormaJustify`, `FormaSizeMode`, …), сгенерированных `rust/tools/safegen.py` из
  заголовков (`rust/forma/src/value.rs:109-113`).

Модули закрыты (`rust/forma/src/lib.rs:22`, `43`), типы доходят до потребителя
через `pub use` корня crate и `forma::prelude` (`rust/forma/src/lib.rs:51-63`,
`68-90`). Исключение — `FormaRect`: он не переэкспортирован, поэтому именованным
путём недоступен, но возвращается из `Widget::bounds()`
(`rust/forma/src/handle.rs:478-481`) с полями и методом `contains`
(`rust/forma/src/value.rs:414-427`).

## Unset: `Option<T>` вместо флага `set`

Необязательные значения в C — обёртки `{ …поля…, bool set }`
(`src/includes/forma/forma_types.h`: `FormaBool` 29-32, `FormaFloat` 39-42,
`FormaMetric` 50-53, `FormaString` 67-70, `FormaRounding` 81-84, `FormaCount` 95-98,
`FormaDuration` 113-116, `FormaPadding` 133-139, `FormaSpacing` 154-157,
`FormaSize` 181-185, `FormaPos` 306-310). Rust-флаг не дублируется: «не задано»
выражено отсутствием значения — `Option<T>`, где `None` <=> unset
(`rust/forma/src/value.rs:12-17`). Смысл unset задаёт ядро и контекст: в сеттере —
«не менять», в create/дескрипторе — «значение по умолчанию»
(`src/includes/forma/forma_types.h:58-66`).

Значит `Some(0.0)` и `Some(false)` — установки, а не пропуск: обнулить отступ или
выключить флаг можно только явным значением. `None` в поле `FormaConstraints` —
«ограничения нет», и readback оставляет поле `None`, а не нулём
(`rust/forma/src/value.rs:360-371`).

## Мост в C: `to_sys` / `from_sys`

Прямое направление всегда ставит `set = true` (`rust/forma/src/value.rs:74-76`,
`142-149`, `185-187`, `234-242`). Обратное читает флаг, а неизвестный режим C даёт
`None` — слой не выдумывает смысл (`rust/forma/src/value.rs:306-317`, `333-345`, `349-357`).

```rust
// rust/forma/src/value.rs:74-80
pub(crate) fn to_sys(self) -> f::FormaColor {
    f::FormaColor { r: self.r, g: self.g, b: self.b, a: self.a, set: true }
}
pub(crate) fn from_sys(v: f::FormaColor) -> Option<Self> {
    v.set.then_some(Self { r: v.r, g: v.g, b: v.b, a: v.a })
}
```

У доменных типов оба метода `pub(crate)` — наружу они не выходят, `forma_sys` не
реэкспортируется (см. `01-install.md`). У enum'ов мост асимметричен: `to_sys`
закрыт, `pub fn from_sys` открыт (`rust/forma/src/gen_enums.rs`,
`rust/forma/src/color.rs:144-153`, `rust/forma/src/events.rs:55-60`), потому что C
принимает и возвращает произвольный `int`, и неизвестное число обязано переживаться
в `None`, а не в панику (`rust/forma/src/gen_enums.rs:1-7`).

## Цвет: канон и способы ввода

Канон `FormaColor` — RGBA в линейном свете, примары sRGB, D65, straight alpha,
каналы не клампятся (`rust/forma/src/value.rs:21-28`, контракт `forma_color.h:13-47`);
поля `r/g/b/a` названы как в C.

- Сырьё без пересчёта: `FormaColor::rgba(r, g, b, a)` и `rgb(r, g, b)` — `const`,
  всегда установленный цвет; `transparent()` — нулевая инициализация C
  (`rust/forma/src/value.rs:38-47`).
- 8-бит sRGB: `from_srgb8(r, g, b, a)` (`rust/forma/src/value.rs:52-55`) и
  `FormaColor::rgb8` (`rust/forma/src/color.rs:197-200`) — имя с суффиксом,
  потому что `rgb` занято сырым конструктором (`rust/forma/src/color.rs:26-30`).
- CSS-модели `rgbf`/`rgbaf`, `hsl`/`hsla`, `hsv`/`hsva`, `hwb`/`hwba`,
  `display_p3`/`display_p3a` и научные `linear_rgb`/`linear_rgba`, `xyz`, `lab`,
  `lch`, `oklab`, `oklch` (`rust/forma/src/color.rs:186-262`), плюс
  `from_hex("#rrggbb" | "#rrggbbaa")` (`rust/forma/src/value.rs:58-70`).

Сигнатуры делятся на два класса. `rgba`/`rgb`/`from_srgb8` возвращают `Self`:
вход заведомо конечен. Остальные 18 конструкторов возвращают `Option<Self>` —
это отказ ядра на NaN/±Inf и вне-доменных входах, а не «иногда не получается»
(`rust/forma/src/color.rs:186-262`). `try_from` для `&str` превращает отказ hex в
`FormaError::BadColor` (`rust/forma/src/value.rs:102-107`). Hex-грамматика узкая:
обязательный `#`, длина 7 или 9, только цифры и строчные `a`-`f` — верхний регистр
отвергается (`rust/forma/src/value.rs:58-65`, на C-стороне так же
`src/core/color/forma_color.c:233-255`).

## Потери и обратимость

Lossless: `rgba`/`rgb` и `From<[f32; 4]>` (`rust/forma/src/value.rs:84-88`) — каналы
уходят как есть, round-trip точен.

Encoded: всё, что описывает не-линейные значения. `from_srgb8`/`rgb8` и `from_hex`
теряют дробную часть канала (квантизация 8 бит); обратное форматирование — тоже
кодирование, `format_hex`/`to_hex` просят ядро закодировать линейный канон в sRGB
(`rust/forma/src/color.rs:413-454`), поэтому `FormaColor::from_hex(&c.to_hex())` —
аппроксимация. Те же потери у `to_hsl`/`to_hsv`/`to_display_p3` (`305-323`).

Модельные преобразования (`to_lab`, `to_oklch`, …), смешение (`mix`, `over`) и
метрики (`luminance`, `contrast`, `delta_e2000`) посчитаны ядром: на каждый элемент
ровно один вызов `forma_color_*`, математика в проекте одна
(`rust/forma/src/color.rs:6-9`, методы `277-407`). Носители конвертируются в обе
стороны через `From`: `From<FormaX> for Option<FormaColor>` (отказ => `None`) и
`From<FormaColor> for FormaX` (`rust/forma/src/color.rs:466-571`). Unset-вход
принимает тот же трейт `FormaColorOps` — `Copy + Into<Option<FormaColor>>` с
blanket-реализацией (`rust/forma/src/color.rs:273`, `460`): `None` уходит в ядро как
`forma_color_unset()`, и контракт «операция над unset -> unset» выполняет ядро.

## Раздельность доменов

`FormaPadding` и `FormaSpacing` не объединены в один тип: в ядре padding — внутренние
отступы по четырём сторонам, spacing — расстояние между соседними детьми по главной оси
(`rust/forma/src/value.rs:3-9`). Ошибочно подставленное значение ядро ловит
диагностикой, а слой не пытается угадать, что имелось в виду.

`FormaConstraints` и рамка развёрнуты в листья (`min_width`/`max_width`/
`min_height`/`max_height`, `border_color`/`border_width`) — отдельный тип не вводился,
чтобы не плодить второй способ задать то же свойство (`rust/forma/src/value.rs:218-221`).
Сам `FormaConstraints` — структура с четырьмя `Option<f32>` и цепными конструкторами
(`rust/forma/src/value.rs:432-444`), её принимает императивный API
(`rust/forma/src/imperative.rs:194-196`; пример `rust/examples/ex17_constraints.rs:88-115`).

`FormaText` — строка с владением на стороне Rust: `Static(&'static CStr)` для
литералов без аллокации, `Owned(Box<CStr>)` для динамических
(`rust/forma/src/value.rs:257-260`). Указатель в C-дескрипторе обязан пережить
`forma_ui_build`, поэтому `to_sys` берёт `as_ptr()` из собственного буфера (`rust/forma/src/value.rs:269-271`).
Из `&str`/`String` конвертация без паники, но встроенный NUL обесценивает строку:
`unwrap_or_default()` даёт пустую (`279-288`). Readback копирует данные, т.к.
указатель ядра живёт только внутри вызова (`rust/forma/src/value.rs:380-388`).

## Свойства принимают `Into<T>`

Сеттеры генерируются двух видов. Доменные значения принимают `impl Into<T>`,
поэтому в `ui!` и билдерах пишут литерал:

```rust
// rust/examples/ex03_toolbar_menu.rs:40-46
.padding(FormaPadding::trbl(6.0, 10.0, 6.0, 10.0))
.background([18u8, 26, 48])
```

`FormaColor` — из `[f32; 4]`, `[u8; 4]`, `[u8; 3]`; `FormaSize` — из `f32`/`i32` как
`Fixed`; `FormaPadding`, `FormaSpacing`, `FormaPos` — из `f32`; `FormaText` — из `&str`,
`String`, `&'static CStr`, `Box<CStr>`; `FormaDimensions::new` — из `Into<FormaSize>`
по каждой оси (всё `rust/forma/src/value.rs:84-100`, `152-161`, `190-194`, `212-216`,
`245-249`, `274-293`, `399-401`).

Значения-переключатели (`FormaDirection`, `FormaJustify`, `FormaInputFilter`, …),
`bool` и `f32`-свойства принимаются по своему типу, без `Into`
(`rust/forma/src/gen_nodes.rs:75-94`). Это следствие генерации: `Into` из чисел
для enum'ов не синтезируется — неизвестное число обязано остаться невыразимым, а
не превращаться в вариант (`rust/forma/src/gen_enums.rs:1-7`).

## Чего в слое нет осознанно

- Нет операторов для значений: `std::ops` не реализован ни для `FormaColor`, ни для
  размеров/отступов; арифметику даёт `FormaColorOps`, смешение по CSS-грамматике —
  `FormaColorMix` (`rust/forma/src/color.rs:125`, применение
  `rust/examples/ex13_theming.rs:38-48`).
- Нет `Display` у `FormaColor` — вывод это `format_hex`/`to_hex`
  (`rust/forma/src/color.rs:418-450`), и нет обратных `From<FormaColor> for
  [f32; 4]` / `[u8; 4]`: массивы — только вход.
- Нет `From<FormaSize> for f32`: `Auto`/`Fill` в число не распадаются, нужен
  `match` (`rust/forma/src/value.rs:119-127`).
- Нет публичных `to_sys`/`from_sys` у доменных типов; сырой доступ к ABI — только
  `forma::raw` под фичей `internals` (`rust/forma/src/raw.rs`).
