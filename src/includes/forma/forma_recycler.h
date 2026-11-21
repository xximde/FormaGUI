#ifndef FORMA_RECYCLER_H
#define FORMA_RECYCLER_H

#include <stdbool.h>
#include <stdint.h>

#include "forma_api.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

/*
 * RecyclerView — виртуализированный список (0.9.3).
 *
 * Компонент поверх Box/FloatLayout, а не новый layout-тип: FormaRecycler —
 * обычный widget, размещаемый в Box или FloatLayout. Внутри он содержит
 * прокручиваемый viewport FloatLayout, в котором физически существуют только
 * экземпляры видимой области (+ overscan). Логические записи физических
 * виджетов не имеют: запись i описывается высотой (height_fn либо
 * default_item_height) и отображается экземпляром, созданным по шаблону и
 * переиспользуемым для других записей.
 *
 * Данные RecyclerView не владеет и не копирует: bind-функция сама читает
 * запись по индексу из пользовательского хранилища. Порядок записей
 * сохраняется; диапазон видимых записей находится бинарным поиском по
 * префиксным суммам высот — линейного обхода записей на кадр нет, вставка/
 * удаление/обновление пересчитывают префикс за O(n).
 *
 * Формат записей не навязывается: шаблон — это фабрика; create возвращает
 * корень поддерева экземпляра, опциональный fill достраивает композитное
 * поддерево публичным API после attach корня (см. FormaRecyclerFillFn);
 * bind заполняет его содержимое под индекс записи.
 * Экземпляры переиспользуются только между записями одного template_id.
 */

/* Заполняет экземпляр (поддерево, созданное create) содержимым записи index. */
typedef void (*FormaRecyclerBindFn)(FormaWidget *item, uint64_t index, void *userdata);

/*
 * Освобождает привязку экземпляра к записи index перед переиспользованием,
 * переводом в pool либо удалением. Вызывается до очистки подписок экземпляра.
 * При уничтожении RecyclerView не вызывается (см. forma_recycler_destroy).
 */
typedef void (*FormaRecyclerUnbindFn)(FormaWidget *item, uint64_t index, void *userdata);

/*
 * Создаёт корень поддерева нового экземпляра шаблона template_id. Виджет
 * создаётся в owning Window RecyclerView; прикрепляет его к дереву не нужно —
 * это делает RecyclerView. Layout корня (width FILL, height FIXED = высота
 * записи) и позицию задаёт RecyclerView. NULL эквивалентен отказу создания:
 * запись пропускается до появления свободного экземпляра.
 */
typedef FormaWidget *(*FormaRecyclerCreateFn)(unsigned template_id, void *userdata);

/*
 * Двухстадийный шаблон: достраивает поддерево строки после attach корня.
 * RecyclerView вызывает fill(root, ...) один раз на создание экземпляра —
 * сразу после attach корня к viewport и до первого bind. Внутри fill
 * разрешён публичный forma_widget_add к виджетам окна: это единственное
 * место render-фазы, где он не отклоняется. Композитная строка (Box с
 * label, button и т.п.) строится целиком публичным API; дочерние виджеты
 * для последующего bind фабрика отслеживает сама (userdata, имена
 * виджетов). NULL — шаблон из одного корневого виджета create.
 *
 * Правила колбэков те же, что у create/bind: реентерабельные мутации
 * RecyclerView (notify_*, refresh, set_count, add_template, sync)
 * отклоняются; удаление корня внутри fill эквивалентно отказу создания —
 * запись пропускается до появления свободного экземпляра.
 */
typedef void (*FormaRecyclerFillFn)(FormaWidget *root, unsigned template_id, void *userdata);

/*
 * Возвращает template_id записи index. Неизвестный template_id (не
 * зарегистрирован) — запись не отображается. NULL — все записи используют
 * первый зарегистрированный шаблон.
 */
typedef unsigned (*FormaRecyclerTemplateFn)(uint64_t index, void *userdata);

/*
 * Высота записи index в logical px. Вызывается при (пере)строении префиксных
 * сумм — после set_count, notify_* и refresh, не на кадр. Значение NaN,
 * бесконечное или отрицательное трактуется как default_item_height. NULL —
 * все записи имеют default_item_height.
 */
typedef float (*FormaRecyclerHeightFn)(uint64_t index, void *userdata);

typedef struct {
	unsigned template_id;        /* > 0, уникален в пределах RecyclerView */
	FormaRecyclerCreateFn create;
	FormaRecyclerBindFn bind;
	FormaRecyclerUnbindFn unbind; /* опциональна */
	void *userdata;
	FormaRecyclerFillFn fill;     /* опционален: двухстадийный композитный шаблон, см. выше */
} FormaRecyclerTemplate;

typedef struct {
	const char *name;   /* имя widget'а RecyclerView; NULL — без имени */

	FormaSize width;    /* unset — AUTO; RecyclerView без intrinsic-высоты */
	FormaSize height;   /* unset — AUTO; обычно FILL либо FIXED */

	FormaMetric min_width;
	FormaMetric max_width;
	FormaMetric min_height;
	FormaMetric max_height;

	/*
	 * Высота записи при отсутствии height_fn; также fallback для
	 * недопустимых значений height_fn. Unset — 24. Должна быть конечной
	 * и >= 0.
	 */
	FormaMetric default_item_height;

	FormaRecyclerHeightFn height_fn;
	void *height_userdata;

	FormaRecyclerTemplateFn template_fn;
	void *template_userdata;

	/*
	 * Целевой предел числа экземпляров в pool (не привязанных к видимой
	 * области). 0 — 200. Предел мягкий по necessity: если видимая область
	 * требует физических экземпляров больше предела, они создаются — записи
	 * не теряются и порядок не нарушается. После видимой области pool
	 * усекается до предела; суммарное число физических экземпляров не
	 * превышает видимых плюс предел.
	 */
	uint32_t max_instances;

	/*
	 * Запас виртуализации за пределами видимой области, px. Unset — 25%
	 * высоты viewport: элементы готовятся до появления на экране. Set —
	 * значение в px (>= 0).
	 */
	FormaMetric overscan;

	FormaColor background; /* фон viewport; unset — прозрачный */
	FormaMetric radius;    /* скругление viewport */
} FormaRecyclerConfig;

#ifdef __cplusplus
#define forma_recycler_config(...) (&static_cast<const FormaRecyclerConfig&>(FormaRecyclerConfig{__VA_ARGS__}))
#else
#define forma_recycler_config(...) (&(FormaRecyclerConfig){__VA_ARGS__})
#endif

/*
 * Создаёт RecyclerView. Widget не прикреплён к дереву: разместите его
 * forma_widget_add в Box/FloatLayout (или сделайте root Window). Viewport и
 * служебные widget'ы создаются при первом traversal.
 *
 * NULL window либо недопустимая конфигурация возвращают NULL.
 */
FORMA_API FormaWidget *forma_recycler_create(FormaWindow *window, const FormaRecyclerConfig *config);

/*
 * Частично обновляет конфигурацию: unset-поля сохраняют прежние значения.
 * Изменение default_item_height/height_fn не перестраивает префикс сам по
 * себе — вызовите forma_recycler_refresh. Имя виджета обновляется по общим
 * правилам forma_widget_set_name.
 */
FORMA_API bool forma_recycler_set(FormaWidget *recycler, const FormaRecyclerConfig *config);

/*
 * Регистрирует шаблон. template_id обязателен (> 0) и уникален; create и
 * bind обязательны. Повторный template_id возвращает false.
 */
FORMA_API bool forma_recycler_add_template(FormaWidget *recycler, const FormaRecyclerTemplate *template_);

/*
 * Задаёт число логических записей. Экземпляры записей >= нового count
 * отвязываются и уходят в pool. Префикс высот перестраивается (O(n)).
 */
FORMA_API bool forma_recycler_set_count(FormaWidget *recycler, uint64_t count);

/* Число логических записей. Для NULL — 0. */
FORMA_API uint64_t forma_recycler_get_count(const FormaWidget *recycler);

/*
 * Записи [index, index + count) вставлены: индексы записей >= index
 * сдвигаются вверх, префикс перестраивается (O(n)). Отображение сместившихся
 * записей обновляется к следующему кадру.
 */
FORMA_API bool forma_recycler_notify_inserted(FormaWidget *recycler, uint64_t index, uint64_t count);

/*
 * Записи [index, index + count) удалены: индексы записей за диапазоном
 * сдвигаются вниз, экземпляры удалённого диапазона отвязываются, префикс
 * перестраивается (O(n)).
 */
FORMA_API bool forma_recycler_notify_removed(FormaWidget *recycler, uint64_t index, uint64_t count);

/*
 * Содержимое записей [index, index + count) изменилось (возможно, и высота):
 * видимые экземпляры диапазона перепривязываются (unbind + bind), высоты
 * диапазона перечитываются, позиции записей за диапазоном пересчитываются.
 * Для массовых изменений высот вне диапазона используйте forma_recycler_refresh.
 */
FORMA_API bool forma_recycler_notify_changed(FormaWidget *recycler, uint64_t index, uint64_t count);

/*
 * Полное перестроение префикса высот (O(n)) и перепривязка видимых
 * экземпляров. После произвольного изменения данных, влияющих на height_fn.
 */
FORMA_API bool forma_recycler_refresh(FormaWidget *recycler);

/*
 * Прокручивает список так, чтобы запись index оказалась у верхней границы
 * viewport (клампится в допустимый диапазон). Действует с текущего кадра,
 * если recycler уже в дереве, иначе применяется при первом traversal.
 */
FORMA_API bool forma_recycler_scroll_to(FormaWidget *recycler, uint64_t index);

/*
 * Удаляет RecyclerView вместе с viewport, служебными widget'ами и всеми
 * экземплярами. unbind экземпляров при этом не вызывается; подписки
 * экземпляров освобождаются общим путём уничтожения дерева.
 */
FORMA_API bool forma_recycler_destroy(FormaWidget *recycler);

/*
 * Явная высота логической записи, отображаемой физическим экземпляром.
 *
 * item — корень физического экземпляра, как он получен в bind(): функция
 * определяет логическую запись по привязке экземпляра и работает с ней, а
 * не с widget'ом. Высота принадлежит ЛОГИЧЕСКОЙ ЗАПИСИ, а не физическому
 * виджету: переиспользование экземпляра для другой записи явную высоту не
 * наследует; новая запись (notify_inserted, рост set_count) её не получает.
 *
 * Эффективная высота записи определяется по цепочке приоритетов: явный
 * override (этот setter) > height_fn > default_item_height. Override
 * сохраняется при refresh(), notify_changed() и повторном bind
 * (переиспользовании экземпляра той же записью) и отбрасывается вместе с
 * записью (notify_removed, усечение set_count, уничтожение RecyclerView).
 * Публичного механизма сброса override пока нет: он заменяется следующим
 * set_height той же записи либо исчезает вместе с записью.
 *
 * Вызов разрешён в любой момент, включая колбэк bind() текущего кадра:
 * изменение применяется сразу к данным высоты, геометрия (позиции записей,
 * scroll extent, scrollbar) применяется после завершения колбэка
 * автоматически — без refresh(), notify_changed() или повторного bind().
 * В create(), fill() и unbind() setter возвращает false (запись ещё не
 * привязана либо уже отвязана). Изменение высоты записи выше верхней
 * границы viewport сохраняет числовое значение scroll offset: видимый
 * контент может сместиться визуально (anchoring не выполняется).
 *
 * height обязана быть конечной и >= 0 (unset FormaMetric — отказ). Повторный
 * вызов с той же высотой — no-op по геометрии; значение запоминается как
 * явная высота записи. Возвращает false, если item — не корень привязанного
 * экземпляра (child, сам RecyclerView, отвязанный pool-экземпляр), вызов из
 * create/fill/unbind, RecyclerView погибает, значение недопустимо либо
 * выделение памяти не удалось.
 */
FORMA_API bool forma_recycler_item_set_height(FormaWidget *item, FormaMetric height);

/*
 * Текущая высота логической записи, отображаемой экземпляром item (корень,
 * полученный в bind()), — по цепочке приоритетов override > height_fn >
 * default_item_height. Успешный forma_recycler_item_set_height виден здесь
 * немедленно, включая вызов из bind() до завершения колбэка. Как и setter,
 * разрешён внутри bind(); в create(), fill() и unbind() возвращает false.
 * Возвращает false, если item — не корень привязанного экземпляра.
 */
FORMA_API bool forma_recycler_item_get_height(const FormaWidget *item, float *out_height);

FORMA_EXTERN_C_END

#endif
