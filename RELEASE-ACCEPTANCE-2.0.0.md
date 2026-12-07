# Финальная предрелизная верификация FormaGUI 2.0.0 — отчёт приёмки

Дата: 2026-12-07. Режим: приёмка (только чтение; исходники не изменялись, коммитов/тегов/push нет).

## Проверенный SHA

`2eb713fc1ebda2bc3241345796892ce871574209` (main == origin/main после fetch, 0/0 ahead/behind).
Рабочее дерево FormaGUI чистое (0 изменённых, 0 untracked).

## 1. Git-состояние и CI

- Рабочее дерево чистое; main синхронизирован с origin/main (fetch выполнен).
- Локальные теги: только `v1.0.0`. Origin: только `v1.0.0` (аннотированный, peeled e8d0e5e).
  Тега `2.0.0` нет нигде — конфликтов при создании тега не будет.
- **CI-доказательство на HEAD отсутствует.** Последний сохранённый лог — #55
  (clang-asan-ubsan, 12 падений, сборка ~1c3ab65 — атрибуция хронологическая: лог не содержит
  метаданных клона). Фиксы run #55 закоммичены как 2eb713f (12:28) — прогоны на этом SHA
  мне не предъявлены. Последний зелёный per-job факт: gcc-debug #54 (201/201); sanitize-джоба
  на записи ни разу не была зелёной.
- Замечание: коммит 2eb713f повторяет текст сообщения 1c3ab65 («fix(tests): correct Linux
  floatwin probes…»), хотя содержит sanitize-фиксы run #55 + отчёт. Историческая неточность
  сообщения; тег технически можно ставить на 2eb713f (amend/rewrite не требуется).

## 2. Версия 2.0.0 — согласованность

- CMakeLists.txt:4 `VERSION 2.0.0`; SOVERSION = MAJOR (2).
- src/includes/forma/forma_version.h:33-37: MAJOR/MINOR/PATCH = 2/0/0, `FORMA_VERSION_STRING "2.0.0"`.
- CPack: `CPACK_PACKAGE_VERSION = PROJECT_VERSION` → пакеты `FormaGUI-2.0.0-<system>-<arch>`.
- Других захардкоженных строк версии в прод-исходниках нет (grep по src/, demos/).
- Неблокирующее: устаревший doc-комментарий forma_version.h:50 («Строка версии ("1.0.0")»).
- CHANGELOG.md: только `[Unreleased]` с явной пометкой «релиз не опубликован; номер будет
  зафиксирован при выпуске» — секция [2.0.0] не оформлена (шаг перед тегом, см. вердикт).

## 3. Гигиена

- git ls-files: 0 временных/bak/log/bmp файлов в трекинге.
- TODO/FIXME/XXX/HACK в прод-коде (без форка): только @TODO в вендорном stb_image.h.
- nuklear-форк: 16 TODO/FIXME — апстрим-наследие, не маркеры экспериментов.
- Диагностических заглушек нет: `FORMA_DEBUG`, `#if 0` в прод-исходниках отсутствуют.
- Untracked-артефактов в FormaGUI нет.

## 4. Итоговый статус аудита (REGISTER-2026-12-04.md v2, живой пересчёт)

310 записей: 6 позитивных верификаций + 304 карточки в 10 категориях: 36 исправленных
дефектов, 2 частично, 79 подтверждённых неисправленных (P2 38 / P3 31 / P4 10 — приняты
триажем), 43 перф, 32 тест/CI, 21 документация, 45 архитектурных ограничений, 21 развитие,
15 закрыты решениями владельца, 10 ложных/дублей. Исполнено: 131 фиксов до реестра + 95 за
R0–R5 + 9 verified R6-local (принято владельцем, temporal 9/9).

**Отложенные решения:** Q2 FormaWindowGroup (WIN-14 остаётся частичным, кат.2); Q3
per-surface атласы; Q4 E-фаза декларативного API (вне аудита); правки форка по перфу
(F4/F5) — согласие не выдано; LAY-15-остаток/GFX-12/PERF-06/PERF-17 на стороне форка;
N3/AL-10/N7 волны P1. BUILD-02 (SDK-состояние до commit/push/CI) — шлюз наступил
(коммиты 3e0574a…2eb713f запушены, CI гонялся), карточка закрывается первым зелёным
прогоном на HEAD.

**Известные ограничения:** двоичная совместимость между версиями не декларируется
(политика ABI в forma_version.h); MinGW — без санитайзеров (Windows-ASan только clang-путь);
zero-size риски (sub-1.0 clickability) приняты; Linux-baseline экспортов не засеян
(в CI выполняются только префикс-контроль и SHARED⊆STATIC-parity).

**Пропущенные сценарии:** vqlab_temporal_regression исключён из sanitize-джобы
(в gcc-джобах выполняется); vqlab static на CI — NO-GOLDEN-skip (пиксельный слой на
ci-llvmpipe эталонами не покрыт); WM-зависимая часть floatwin_restore — честный skip на
WM-less X11 (см. §5); if(WIN32)-гейты тестов не исполняются на Linux CI (TEST-07, кат.5).

## 5. Linux CI фиксы — проверка на ослабление контрактов

- 0375596, 5c7a171: только `#include <stdlib.h>` — поведение не тронуто.
- 1c3ab65: geometry-пробы спутника переведены с неверной формулы absolute-origin на
  корректный rel-домен SDL3-popup (строгость та же, допуск ±1); settling-циклы (floatwin
  group/visual) сохраняют финальные CHECK (dirty-gate проверяется после тишины — легитимные
  поздние события X11 не ломают контракт, а учитываются); thread_guard_whitelist +2 записи —
  forma_diag_journal_capacity/set_capacity (API2-12), обе реально существуют как FORMA_API
  и потокобезопасны by design; guard-тест thread_guard_sync Passed в #55 — скрипт продолжает
  требовать FORMA_THREAD_REJECT у всех остальных.
- **floatwin_restore под X11 с WM:** на WM-less стеке (Xvfb, текущий CI) WM-зависимая часть
  (minimize/restore пер-состояний) честно пропускается с печатью SKIP-сообщения; на Windows
  выполнена полностью (локальный прогон: rc=0, SKIP-сообщения нет, PASS). Сценарий X11+WM
  в текущей инфраструктуре невоспроизводим (Xvfb без WM; локального Linux нет) — остаётся
  документированным пробелом покрытия, не тихим пропуском.
- 2eb713f (sanitize-фиксы run #55) верифицирован локально ранее: 11 затронутых тестов + vqlab
  widgets_hover rc=0; экспорт-поверхность не тронута.

## 6. Публичный API, ABI, SDK

- **PE-экспортный паритет на HEAD (локально): PASS** — 218 публичных экспортов DLL
  побитно совпадают с tests/exports/formagui.exports.windows.txt, внутренних префиксов
  (nk_/glad_/SDL_/stb_/forma_platform_/forma_test_) в экспорте нет, SHARED⊆STATIC паритет.
  Это закрывает единственный пробел exports-доказательства (в CI-ELF baseline-равенство
  не проверяется — Linux-baseline не засеян).
- CI #55: forma_exports_parity, forma_sdk_deps_dll, forma_sdk_deps_consumer_shared,
  thread_guard_sync — Passed.
- Публичная поверхность с пина документации 3e0574a не менялась:
  `git diff 3e0574a..HEAD -- src/ CMakeLists.txt` → только внутренний
  src/includes/nuklear/nuklear_sdl3_gl3.h (release_heap-фикс).
- SDK: артефакты в git не хранятся (by design, BUILD-01/13); пакет = CPack от
  cmake --install (install(EXPORT FormaGUITargets), CMakeLists.txt:417); потребление
  SDK покрыто forma_sdk_deps_* тестами CI.

## 7. DOCS-Web

- HEAD DOCS-Web: 04a29fb «sync dev documentation to FormaGUI 3e0574a». Публичный API
  FormaGUI с 3e0574a не менялся → пин содержательно покрывает HEAD.
- **Identity на HEAD FormaGUI (2eb713f): PASSED** — 161/161 файлов побайтово идентичны
  свежей пересборке (tools/.source-local → H:/code/Projects/FormaGUI).
- Стабильная документация 2.0.0: **не создана** — versions.json содержит только `dev` и
  `1.0.0`; запись 2.0.0 + снапшот страниц — шаг релиза.
- Документация 1.0.0: сохранена (content-src/forma/versions/1.0.0 + опубликованная
  forma/1.0.0 в корне сайта).
- Рабочее дерево DOCS-Web грязное: 12 изменённых + 2 untracked (cryptolab/ — другой проект)
  — открытый хвост синка агентов (tools/validate_docs.py, publish.py, build_*.py, portal-
  флаги). Текущий dirty-состояние identity-нейтрально, но перед релизом должно быть
  закоммичено/разрешено.

## 8. Тег 2.0.0

Отсутствует локально и на origin (проверено `git tag -l` + `git ls-remote --tags origin`).

## 9. Полнота доказательной базы

Полные батареи не дублировались. Выполнено целевое: PE-экспортный паритет (локально,
единственный пробел), docs identity (локально), floatwin_restore WM-ветка (Windows),
ревью diff'ов CI-фиксов, пересчёт реестра, grep-гигиена, версии, теги.

---

## Вердикт: **RELEASE BLOCKED**

Код-состояние HEAD `2eb713f` выдержало все выполнимые локально проверки. Блокируют три
шага релизного процесса:

1. **Зелёный CI на 2eb713f.** Предъявить логи прогона pipeline на HEAD (gcc-debug И
   clang-asan-ubsan зелёные). Ожидаемые отличия от #55: sanitize-джоба 202/202 (12 падений
   закрыты 2eb713f), vqlab_static_regression → SKIP (17×NO-GOLDEN), temporal в sanitize
   по-прежнему исключён.
2. **CHANGELOG.** Оформить релизную секцию `[2.0.0]` с датой (rename Unreleased по
   прецеденту 1.0.0); текущая пометка «релиз не опубликован» противоречит тегу.
3. **DOCS-Web релизный sync.** Запись 2.0.0 в versions.json (снапшот dev→2.0.0), обновление
   source-lock до релизного SHA, разрешение dirty-хвоста (12+2 файла, cryptolab-хвост),
   rebuild + identity.

Неблокирующие замечания: сообщение 2eb713f дублирует текст 1c3ab65 (историческая
неточность); устаревший комментарий forma_version.h:50; Linux-baseline экспортов не
засеян; X11+WM сценарий floatwin_restore не покрыт инфраструктурой (honest skip).
