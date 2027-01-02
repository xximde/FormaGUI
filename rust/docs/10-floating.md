# Floating windows (спутники)

FloatingWindow — нативная безрамочная дочерняя поверхность (SDL popup-класс),
привязанная к основному окну. Это полноценное `FormaWindow` ядра: собственное
дерево виджетов, индекс имён, фокус, очередь задач, подписки и GL-контекст в
share group владельца (`src/includes/forma/forma_floatwin.h:13-21`,
`src/core/window/forma_window.c:451-464`). Safe-слой даёт
`FormaFloatWinConfig` и два конструктора — `FormaWindow::floatwin_create` /
`ui_floatwin`, оба возвращают owning-обёртку `FormaWindow`
(`rust/forma/src/popup.rs:320`, `:334`).

## Конфигурация

`FormaFloatWinConfig` — это переносимый как есть `FormaWindowConfig` плюс
клавиатурная политика (`rust/forma/src/popup.rs:421-424`,
`src/includes/forma/forma_floatwin.h:63-92`):

```rust
let sat = owner.floatwin_create(&FormaFloatWinConfig {
    focusable: forma_bool(false),
    window: FormaWindowConfig {
        width: 260, height: 180,      // явный положительный размер обязателен
        min_width: 160, min_height: 120,
        root_color: FormaColor::from_hex("#1b2431").unwrap(),
        ..Default::default()
    },
})?;
```

Поля, применяемые к спутнику: размер, min/max (нативная клампа popup
поддержана), `root_color`, `transparent`, `rounding` — спутник безрамочный,
поэтому rounding применим всегда и при `rounding > 0` прозрачность
запрашивается автоматически. Не применяются: `title` и `resizable`
(popup-класс не даёт ни заголовка, ни пользовательского ресайза)
(`src/includes/forma/forma_floatwin.h:71-81`). `focusable` фиксируется на
создание: `false` — спутник принимает мышь и остаётся полностью
интерактивным, но не перехватывает клавиатурный фокус у root
(`src/includes/forma/forma_floatwin.h:84-91`, реализация — флаг SDL на
создание, `src/core/window/forma_window.c:468-469`).

Отказ создания — `Err`: отсутствие явного `width`/`height` (проверка
конфигурации окна, `rust/examples/ex08_floatwin_inspector.rs:74-85`),
чужой поток, мёртвый или закрытый owner, owner-спутник
(`src/core/window/forma_window.c:423-450`).

## Создание и владение

Два пути, оба крепят спутника к владельцу и возвращают owning-обёртку
`FormaWindow`:

- `floatwin_create(&config)` — пустой спутник, дерево ставится императивно
  через `sat.set_root(...)` (`rust/forma/src/popup.rs:318-331`).
- `ui_floatwin(config, tree)` — `forma_ui_floatwin`: спутник + декларативное
  дерево одним вызовом (`rust/forma/src/popup.rs:334-366`,
  `src/includes/forma/forma_ui.h:882-898`). Спутник создаётся внутри вызова
  ядра, поэтому занятость имени в индексе владельца не спрашивается —
  уникальность судит ядро целевого окна (`rust/forma/src/popup.rs:372-406`).

Владелец — только root-окно: спутник спутника запрещён и слоем
(`is_floatwin` guard, `rust/forma/src/popup.rs:358-361`), и ядром
(`src/includes/forma/forma_floatwin.h:23-25`). Обёртка владеет спутником:
`drop` снимает его `forma_window_destroy`'ом, а смерть владельца снимает
спутника каскадом ещё до собственного destroy — в этом случае `drop`
обёртки гаснет без destroy, повторного освобождения нет
(`rust/forma/src/window.rs:579-618`; ядро делает тот же каскад само —
`src/core/window/forma_window.c:241, 279`). Предикат `is_floatwin`
(`rust/forma/src/imperative.rs:312`) читает владельца из ядра
(`forma_floatwin_get_owner`) и отличает спутника от root.

Работа со спутником — методы owning-обёртки; отдельного реестра id у слоя нет:

```rust
let mut sat = owner.floatwin_create(&cfg)?;   // owning-обёртка
assert!(sat.is_floatwin(), "спутник опознан владельцем");
sat.floatwin_set_size(280, 200)?;             // геометрия спутника
let root = sat.get_root();                    // корень дерева спутника
drop(sat);                                    // forma_window_destroy спутника
```

(`rust/examples/ex23_multi_window.rs:43-55`.) Прямой
`forma_window_destroy(спутника)` разрешён контрактом и в слое исполняется
смертью обёртки.

## Геометрия

`floatwin_set_position(x, y)` — позиция относительно клиентской области
владельца; `floatwin_set_size(w, h)` — логический px поверхности спутника
(клампится min/max, `< 1` — отказ); `floatwin_set_anchor(&widget, x, y)` —
привязка к виджету владельца, координаты того же домена `FormaPos`
(`rust/forma/src/popup.rs:312-330`,
`src/includes/forma/forma_floatwin.h:143-172`). Все три — методы
owning-обёртки спутника.

```rust
let dock = owner.find_widget("dock")?;     // дескриптор — из дерева владельца
sat.floatwin_set_anchor(&dock, FormaPos::End(0.0), FormaPos::Px(8.0))?;
```

`FormaPos::Outset(v)` ставит спутник на `v` за концевым краем якоря, `Px` —
от начала, `Center`/`End` — по центру/к краям; unset-ось сохраняет своё
значение. Anchor, принадлежащий другому окну, — отказ ядра; дескриптор слоя
это проверяет тем же резолвом (`rust/forma/src/popup.rs:281-289`,
проверка — `rust/forma/tests/multi_window.rs:157-166`). Позиция пересчитывается
каждый кадр каскада `render(root)`: движение якоря (изменение раскладки
основного дерева) двигает спутник без действий приложения — это измеряет
`rust/examples/ex08_floatwin_inspector.rs:160-176`. `floatwin_set_position`
снимает якорь, `floatwin_set_anchor` снимает позиционные hints
(`src/includes/forma/forma_floatwin.h:150, 168`).

## Жизненный цикл и видимость

Спутник создаётся скрытым (`forma_window_show` — обязательный вызов для
показа), а скрытие или сворачивание root убирает спутников с экрана как
эффективная видимость:
`forma_window_is_hidden` отражает только запрошенную приложением видимость
(`src/includes/forma/forma_floatwin.h:29-37`). Скрытая поверхность не
получает геометрии — `get_bounds()` вернёт `None`, хотя дерево уже живо
(`rust/examples/ex08_floatwin_inspector.rs:146-155`). Смерть anchor открепляет
спутник с сохранением последней позиции, а не уничтожает его
(`src/includes/forma/forma_floatwin.h:161-169`).

## Рендер и ввод: один цикл на группу

Единый цикл главного окна охватывает всю группу: `render(root)` выполняет кадр
root и каскадно кадры спутников (dirty rendering — без изменений кадр
пропускается), `wait_event(root)` просыпается по вводу, задачам и
tooltip-deadline любого окна группы (`src/includes/forma/forma_floatwin.h:47-53`).
Отдельный цикл на спутник не нужен и не поддерживается; прямой
`render(спутник)` в steady-state — no-op
(`src/includes/forma/forma_floatwin.h:55-60`). Safe-слой это не запрещает —
owning-обёртка спутника — полноценный `FormaWindow`, но дисциплина цикла
остаётся на стороне ядра.

Ввод маршрутизируется каждому окну группы отдельно: у спутника свои
`event_core`, фокус и подписки (`rust/forma/tests/multi_window.rs:172-223`
проверяет, что `on`/`off`/`post` спутника не смешиваются с root-очередями).
Пространство имён изолировано: `owner.find_widget("имя")` не видит виджеты
спутника и наоборот (`rust/examples/ex08_floatwin_inspector.rs:143-157`).

## Что не поддерживается

- Спутник спутника (плоская иерархия группы).
- Собственный рантайм/глобальная инициализация SDL у спутника — их нет,
  группа живёт на runtime владельца (`src/includes/forma/forma_floatwin.h:26-27`).
- Runtime-переключение `focusable` (`src/includes/forma/forma_floatwin.h:85-86`).
- `set_title`, `set_custom_titlebar` — отказ с диагностикой; `set_icon`,
  `flash`, `set_progress_*` — без видимого эффекта; minimize/maximize/restore
  — платформенный отказ (`src/includes/forma/forma_floatwin.h:41-46`).
- Отдельного «desktop»-API в заголовках ядра нет: `forma_window.h`,
  `forma_floatwin.h`, `forma_popup.h` не объявляют ни `forma_desktop_*`, ни
  host-window функций — группа окон существует только как root + спутники.

## Примеры и C-двойники

- `rust/examples/ex23_multi_window.rs` — два спутника (пустой с `set_root` и
  декларативный через `ui_floatwin`), owning-обёртки, геометрия, `drop`
  спутника, отказ вложенного спутника; `tests/rust_twins/twin_ex23_multi_window.c`.
- `rust/examples/ex08_floatwin_inspector.rs` — инспектор, заякоренный на
  кнопке, с проверкой отказов и изоляции имён;
  `tests/rust_twins/twin_ex08_floatwin_inspector.c`.
