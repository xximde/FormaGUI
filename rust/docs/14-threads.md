# Потоковые ограничения

## Контракт ядра

Window и всё его содержимое принадлежат одному UI-потоку — тому, который
поднял runtime и вызывает `forma_window_render`; прямые вызовы из другого
потока не поддерживаются, единственный потокобезопасный вход —
`forma_window_post` (`src/includes/forma/forma_window.h:155-159`). Поток-владелец
фиксируется при старте runtime (`src/core/forma.c:70`) и сверяется в
`forma_runtime_is_owner_thread` (`src/core/forma.c:112-116`).

Каждая публичная UI-функция начинается с гейта: `FORMA_THREAD_REJECT(ret)`
возвращает отказ не входя в тело (`src/core/forma_internal.h:33-34`), примеры —
`forma_widget_get_id` (`src/core/widgets/forma_widget.c:1851`),
`forma_widget_resolve` (`:1857`), `forma_window_invalidate`
(`src/core/window/forma_window.c:1115-1116`). Единая точка отчёта —
`forma_runtime_report_wrong_thread`: пишет в журнал `ERROR` +
`FORMA_DIAG_CAT_THREAD`/`WRONG_THREAD`, а в поле `object_id` кладёт id
потока-нарушителя (`src/core/forma.c:139-160`). Печать в stderr включается
только сборкой с `FORMA_THREAD_DIAG` и гасится лимитом в 32 отказа на процесс
(`src/core/forma.c:141-152`).

## Почему ручки не пересекают потоки

Ни один тип слоя не `Send` и не `Sync`: ни одной такой маркировки в crate нет,
аффинитет заявлен маркером `PhantomData<*mut ()>` —
`Widget` и `Popup` (`rust/forma/src/handle.rs:391-396`, `:400-404`),
`WindowRef` (`rust/forma/src/window.rs:486-490`),
`FormaClipboardPublication` (`rust/forma/src/clipboard.rs:164-168`). Ресурсы
привязаны туда же: `FormaFont` грузится, пересобирается глифы и уничтожается
только в UI-потоке (`rust/forma/src/font.rs:27-28`), `FormaImage` принадлежит
GL-контексту окна (`rust/forma/src/image.rs:25-26`).

Всё состояние слоя — thread-local, без атомиков и мьютексов: таблица окон и
payload'ы `REG` (`rust/forma/src/handle.rs:129`), глубина dispatch
(`:60`), припаркованные коробки (`:62`), контекст сборки в `node.rs`
(`rust/forma/src/node.rs:249-250, 284, 317`), живые публикации clipboard
(`rust/forma/src/clipboard.rs:145`). Отсюда два следствия: горячий путь не
платит за блокировку, а чужой поток физически не видит состояние окна.

## Что будет при вызове не из своего потока

- Ручку в `thread::spawn` не унести — это ошибка компиляции (`!Send`).
- Если указатель всё же добыт через `forma_sys` (только под фичей `internals`,
  `rust/forma/src/raw.rs:1-11`), ядро отказывает: `FORMA_UI_ERR_THREAD` для
  декларативных операций, `false`/`0`/`NULL` для остальных, и запись
  `WRONG_THREAD` в журнал вызывающего потока.
- Журнал — процессный, курсор ошибки — поток-локальный: UI-поток чужую ошибку
  через `error_last` не видит (`src/includes/forma/forma_diag.h:371-375`).

Закреплено тестом `journal_snapshot_monotonic_growth_and_cross_thread`
(`rust/forma/tests/diag.rs:64-96`): 12 вызовов `forma::clipboard::has_text()` из
`std::thread::spawn` (`:73-77`) дают не меньше 12 записей категории `Thread`
(`:85`), `object_id` записи совпадает с id нарушителя
(`:91-93`), курсор UI-потока остаётся пустым (`:95`).

## Легальный контур фоновой работы

Тяжёлые вычисления идут в worker, в UI-поток попадает только результат:

```rust
use forma::prelude::*;
use std::sync::mpsc;
use std::thread;

let (tx, rx) = mpsc::channel::<usize>();
thread::spawn(move || {
    // Никаких вызовов Forma: только std и свои данные.
    let sum = (0..4_000_000usize).fold(0usize, |a, i| a ^ i);
    let _ = tx.send(sum);
});

while window.is_open() {
    // Таймаут обязателен: разбудить wait_event из worker легального пути нет.
    window.wait_event(16);
    while let Ok(sum) = rx.try_recv() {
        let Some(h) = window.widget("status") else { break };
        let _ = h.set_tooltip(&format!("посчитано: {sum}"));
        window.invalidate();
    }
    window.render();
}
```

`WindowRef::post` и `FormaWindow::post` принимают замыкание
`FnOnce() + 'static` (`rust/forma/src/window.rs:327-332`), но сами ручки
неперемещаемы, поэтому из worker-потока легальный вход — только ядерный
`forma_window_post` (`src/includes/forma/forma_window.h:161-186`), к которому
слой приложил из своего потока.

## Очередь задач окна

Safe-слой понижает `post` до `forma_window_post_with_dtor`
(`rust/forma/src/window.rs:466-474`) с контрактом ядра «исполнить один раз либо
отменить» (`src/includes/forma/forma_window.h:194-220`): тело задачи забирает
замыкание из `Option<Box<dyn FnOnce()>>`, деструктор освобождает коробку — на
обоих путях ровно один раз (`rust/forma/src/window.rs:541-559`).

Порядок исполнения: очередь разгружается в UI-потоке до открытия кадра
(`render_depth == 0`, `mutation_scope` не активен), поэтому внутри задачи
легальны `forma_widget_add`, `forma_widget_delete`, `forma_ui_build`,
`forma_window_set_root`, и их результат виден в этом же кадре
(`src/includes/forma/forma_window.h:160-168`; замер —
`rust/examples/ex05_progress_tasks.rs:113-128`). За один `render` исполняется
одна партия; задача не может уничтожить своё окно синхронно, а владелец обязан
соединить worker'ы до `forma_window_destroy`
(`src/includes/forma/forma_window.h:175-183`).

Трамплин задачи привязывает контекст окна (`node::enter(w)`), иначе
`add_ui`/поиск внутри задачи работали бы с нулевым контекстом
(`rust/forma/src/window.rs:549-556`), и перехватывает панику:
`catch_unwind` → `node::note_panic("panic in posted task")` → ошибка из `run()`
(`rust/forma/src/window.rs:557-564`). Отмена работы — флагом: ядро задачу
исполнит всегда, отменить можно только её действие
(`rust/examples/ex05_progress_tasks.rs:131-146`).

Гэп наблюдаемости: отказ `forma_window_post_with_dtor` (`window == NULL`,
`task == NULL`, `destroy_pending`) из безопасного слоя ненаблюдаем —
`FormaWindow::post` всегда получает валидное окно; отказ показан в C-двойнике
(`rust/examples/ex05_progress_tasks.rs:16-17`).

## Dispatch-контекст: что можно из обработчика

Обработчик события исполняется внутри кадра, поэтому `&mut window` недоступен,
а ядро разрешает из этой фазы ровно `invalidate`, `post`, `request_close`,
`find` (`rust/forma/src/window.rs:476-484`,
`src/includes/forma/forma_window.h:120-140`). Перестроение дерева из кадра
отклоняется ядром с `FORMA_UI_ERR_ROOT_INSTALL`
(`src/core/ui/forma_ui.c:1254-1258`), а `forma_widget_add` в render-фазе
отклоняется как структурная мутация — исключение только `fill` у Recycler
(`src/includes/forma/forma_widget.h:67`).

## Что это значит на практике

- Одно окно ведёт один поток; спутники и попапы живут в том же потоке
  (`09-windows.md`, `10-floating.md`).
- Никакой внутренней синхронизации в слое нет и не нужно: гонки исключены
  типами и thread-local состоянием.
- Всё, что приходит извне, приходит через `post` или через забор канала в
  UI-потоке; данные для задачи должны быть `move`-совместимыми, но не
  дескрипторами другого окна.
- Тесты слоя гоняются `--test-threads=1` (process-синглтон runtime, одно
  основное окно на процесс — `rust/forma/tests/multi_window.rs:71-83`).

## См. также

- `13-lifecycle.md` — живость дескрипторов; `15-errors.md` — коды отказов.
- `16-performance.md` — цена проверок; `rust/examples/ex24_manual_loop.rs`.
