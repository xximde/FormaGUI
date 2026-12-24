#ifndef FORMA_RECYCLER_H
#define FORMA_RECYCLER_H

#include <stdbool.h>
#include <stdint.h>

#include "forma_api.h"
#include "forma_box.h"
#include "forma_types.h"

FORMA_EXTERN_C_BEGIN

typedef struct FormaWindow FormaWindow;
typedef struct FormaWidget FormaWidget;

/*
 * RecyclerView — виртуализированный список (0.9.3).
 *
 * RecyclerView — специализированный Box: FormaRecycler встраивает FormaBox и
 * наследует его traversal-протокол, свойства layout (direction, padding,
 * spacing, justify, background, rounding, effects, ограничения размера) и
 * механику прокрутки. Widget размещается в Box или FloatLayout как обычный
 * widget. Отличие от Box — управление элементами: Box размещает обычных
 * дочерних виджетов, RecyclerView виртуализирует логические записи и
 * переиспользует ограниченный пул физических экземпляров: в дереве существуют
 * только экземпляры видимой области (+ overscan). Логические записи физических
 * виджетов не имеют: запись i описывается размером по главной оси (height_fn
 * либо default_item_height) и отображается экземпляром, созданным по шаблону
 * и переиспользуемым для других записей.
 *
 * Направление списка задаётся direction как у Box: VERTICAL виртуализирует
 * по Y (записи идут сверху вниз, размер записи — высота), HORIZONTAL — по X
 * (записи идут слева направо, размер записи — ширина). Прокрутка, полосы,
 * видимый диапазон, overscan и content size считаются по главной оси.
 *
 * Данные RecyclerView не владеет и не копирует: bind-функция сама читает
 * запись по индексу из пользовательского хранилища. Порядок записей
 * сохраняется; диапазон видимых записей находится бинарным поиском по
 * префиксным суммам размеров — линейного обхода записей на кадр нет, вставка/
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
 * это делает RecyclerView. Размер главной оси задаёт RecyclerView: FIXED =
 * размер записи (VERTICAL — высота, HORIZONTAL — ширина). Поперечная ось
 * подчиняется правилам Box: unset-размер трактуется как FILL (строка занимает
 * всю поперечную ось), заданный шаблоном размер и position-hint разрешаются
 * Box (выравнивание, pivot). NULL эквивалентен отказу создания: запись
 * пропускается до появления свободного экземпляра.
 */
typedef FormaWidget *(*FormaRecyclerCreateFn)(unsigned template_id, void *userdata);

/*
 * Двухстадийный шаблон: достраивает поддерево строки после attach корня.
 * RecyclerView вызывает fill(root, ...) один раз на создание экземпляра —
 * сразу после attach корня к списку и до первого bind. Внутри fill разрешён
 * публичный forma_widget_add к виджетам окна: это единственное место
 * render-фазы, где он не отклоняется. Композитная строка (Box с label,
 * button и т.п.) строится целиком публичным API; дочерние виджеты для
 * последующего bind фабрика отслеживает сама (userdata, имена виджетов).
 * NULL — шаблон из одного корневого виджета create.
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
 * Размер записи index по главной оси в logical px (VERTICAL — высота,
 * HORIZONTAL — ширина). Вызывается при (пере)строении префиксных сумм —
 * после set_count, notify_* и refresh, не на кадр. Значение NaN, бесконечное
 * или отрицательное трактуется как default_item_height. NULL — все записи
 * имеют default_item_height.
 */
typedef float (*FormaRecyclerHeightFn)(uint64_t index, void *userdata);

/*
 * Матрица актуальности размеров записей (LAY-25, единый контракт трёх
 * механизмов — кэш heights[], lazy-генерация префикса, overrides):
 *
 * Приоритет эффективной высоты: item_set_height override > height_fn >
 * default_item_height.
 *
 * Кэш heights валиден, пока не изменилась тройка (height_fn указатель,
 * height_userdata, default_item_height) и поколение метрик шрифтов;
 * forma_recycler_set с изменением любого элемента тройки инвалидирует кэш
 * целиком, смена метрик шрифтов (forma_font_set_size/load) перечитывает
 * кэш через height_fn один раз (generation-гейт).
 *
 * set_count — GEOMETRY-ONLY: высоты существующих индексов НЕ меняются;
 * при росте height_fn вызывается только для новых записей [old, count),
 * при усечении/равенстве — не вызывается вовсе, overrides и записи
 * усечённых записей умирают вместе с записями, экземпляры за new count
 * отвязываются в обеих геометриях (uniform и variable).
 * notify_inserted/removed — кэш и overrides СДВИГАЮТСЯ вместе с ключами
 * (содержимое записей не перечитывается); height_fn вызывается для
 * вставленных записей диапазона.
 * notify_changed — перечитывает height_fn только для диапазона;
 * overrides индексов диапазона остаются авторитетными.
 * refresh — полный пересчёт префикса через актуальную height_fn;
 * overrides сохраняются и перекрывают её.
 * item_set_height — write-through в кэш + override map (переживает
 * refresh/notify_changed/повторный bind; умирает с записью).
 */

typedef struct {
	unsigned template_id;        /* > 0, уникален в пределах RecyclerView */
	FormaRecyclerCreateFn create;
	FormaRecyclerBindFn bind;
	FormaRecyclerUnbindFn unbind; /* опциональна */
	void *userdata;
	FormaRecyclerFillFn fill;     /* опционален: двухстадийный композитный шаблон, см. выше */
} FormaRecyclerTemplate;

typedef struct {
	/* D13 (SONUS): служебный член макроса forma_recycler_config. Макрос
	 * всегда инициализирует его первым, поэтому вызов без аргументов
	 * раскрывается в непустой initializer (пустые {} допустимы только
	 * с C23) и не пересекается с designated-инициализацией реальных
	 * членов. Не предназначен для прямого использования. */
	bool forma_reserved;

	/*
	 * Имя widget'а RecyclerView: непустая строка из ASCII строчных букв,
	 * цифр и '_' (^[a-z0-9_]+$), уникальная в пределах Window.
	 *
	 * Unset — не менять имя (set) / не назначать имя (create).
	 * Имя также доступно через forma_widget_set_name()/get_name(),
	 * поиск по нему — forma_window_find_widget().
	 */
	FormaString name;

	/*
	 * Направление списка — то же поле, что у Box: VERTICAL — записи сверху
	 * вниз (виртуализация по Y, размер записи — высота), HORIZONTAL — слева
	 * направо (виртуализация по X, размер записи — ширина). Смена
	 * направления поддерживается на лету через forma_recycler_set.
	 * Unset — VERTICAL.
	 */
	FormaDirection direction;

	/*
	 * Размеры по осям (агрегатная designated-инициализация:
	 * .size = { .width = forma_size_fill(), .height = ... } либо
	 * .size.width = ...). Unset-ось — AUTO; RecyclerView без
	 * intrinsic-размера, обычно FILL либо FIXED.
	 */
	FormaDimensions size;

	/* Ограничения итогового размера (unset — не задано). */
	FormaConstraints constraints;

	/*
	 * Отступы контейнера по сторонам (px) — семантика Box: записи
	 * размещаются внутри padded content area; видимый диапазон, overscan,
	 * extent виртуализации и полосы учитывают padding по обеим осям.
	 * Unset — нулевые (create) / не менять (set).
	 */
	FormaPadding padding;

	/*
	 * Зазор между соседними записями по главной оси (px) — семантика Box:
	 * одно значение для обоих направлений и сохраняется при смене
	 * direction. Учитывается в префиксной геометрии записей, extent
	 * виртуализации и range. Unset — нулевой (create) / не менять (set).
	 */
	FormaSpacing spacing;

	FormaColor background; /* фон списка; unset — прозрачный */
	FormaRounding rounding; /* скругление списка */

	/*
	 * Прокрутка RecyclerView — семантика Box. Unset — true: список
	 * прокручиваем по умолчанию. false отключает полосы и wheel — для
	 * списков, помещающихся целиком; виртуализация сохраняется (offset
	 * остаётся 0).
	 */
	FormaBool scrollable;

	/*
	 * Обрезка содержимого формой контейнера — семантика Box: записи и
	 * прочее содержимое рисуются только внутри собственной rounded-области
	 * списка с учётом clip предков; hit-test учитывает ту же область.
	 * Область прокрутки и полос не затрагивает. Unset — false (create) /
	 * не менять (set).
	 */
	FormaBool clip;

	FormaEffects effects; /* unset — без эффектов */

	/*
	 * Распределение положительного остатка главной оси. Поддерживается
	 * только START: префиксная геометрия записей не моделирует justify_gap,
	 * поэтому значение != START отклоняется create/set целиком с journal
	 * RECYCLER_JUSTIFY_UNSUPPORTED (LAY-24). Unset — START.
	 */
	FormaJustify justify;

	/*
	 * Размер записи по главной оси при отсутствии height_fn; также fallback
	 * для недопустимых значений height_fn. Unset — 24. Должен быть конечным
	 * и >= 0.
	 */
	FormaMetric default_item_height;

	FormaRecyclerHeightFn height_fn;
	void *height_userdata;

	FormaRecyclerTemplateFn template_fn;
	void *template_userdata;

	/*
	 * Целевой предел числа экземпляров в pool (не привязанных к видимой
	 * области). Unset — не менять (set) / 200 (create). Предел мягкий по
	 * necessity: если видимая область требует физических экземпляров больше
	 * предела, они создаются — записи не теряются и порядок не нарушается.
	 * После видимой области pool усекается до предела; суммарное число
	 * физических экземпляров не превышает видимых плюс предел.
	 */
	FormaCount max_instances;

	/*
	 * Запас виртуализации за пределами видимой области по главной оси, px.
	 * Unset — 25% размера viewport по главной оси: элементы готовятся до
	 * появления на экране. Set — значение в px (>= 0).
	 */
	FormaMetric overscan;
} FormaRecyclerConfig;

#ifdef __cplusplus
#define forma_recycler_config(...) (&static_cast<const FormaRecyclerConfig&>(FormaRecyclerConfig{__VA_ARGS__}))
#else
/* Ведущий designated-член (см. FormaRecyclerConfig.forma_reserved): пустой
 * вызов forma_recycler_config() раскрывается в непустой initializer и остаётся
 * строгим C17; trailing comma после него валиден. */
#define forma_recycler_config(...) (&(FormaRecyclerConfig){ .forma_reserved = false, __VA_ARGS__ })
#endif

/*
 * Создаёт RecyclerView. Widget не прикреплён к дереву: разместите его
 * forma_widget_add в Box/FloatLayout (или сделайте root Window).
 *
 * NULL window либо недопустимая конфигурация возвращают NULL.
 */
FORMA_API FormaWidget *forma_recycler_create(FormaWindow *window, const FormaRecyclerConfig *config);

/*
 * Частично обновляет конфигурацию: unset-поля сохраняют прежние значения.
 * Изменение direction перестраивает геометрию экземпляров: размер на прежней
 * главной оси сбрасывается в FILL (строки снова занимают всю поперечную
 * ось), позиционные hints прежней главной оси снимаются; список начинается
 * с начала (offset новой главной оси = 0). Изменение default_item_height/
 * height_fn не перестраивает префикс само по себе — вызовите
 * forma_recycler_refresh. Имя виджета обновляется по общим правилам
 * forma_widget_set_name.
 */
FORMA_API bool forma_recycler_set(FormaWidget *recycler, const FormaRecyclerConfig *config);

/*
 * Регистрирует шаблон. template_id обязателен (> 0) и уникален; create и
 * bind обязательны. Повторный template_id возвращает false.
 */
FORMA_API bool forma_recycler_add_template(FormaWidget *recycler, const FormaRecyclerTemplate *template_);

/*
 * Задаёт число логических записей. Экземпляры записей >= нового count
 * отвязываются и уходят в pool. Префикс размеров перестраивается (O(n)).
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
 * Содержимое записей [index, index + count) изменилось (возможно, и размер):
 * видимые экземпляры диапазона перепривязываются (unbind + bind), размеры
 * диапазона перечитываются, позиции записей за диапазоном пересчитываются.
 * Для массовых изменений размеров вне диапазона используйте
 * forma_recycler_refresh.
 */
FORMA_API bool forma_recycler_notify_changed(FormaWidget *recycler, uint64_t index, uint64_t count);

/*
 * Полное перестроение префикса размеров (O(n)) и перепривязка видимых
 * экземпляров. После произвольного изменения данных, влияющих на height_fn.
 */
FORMA_API bool forma_recycler_refresh(FormaWidget *recycler);

/*
 * Прокручивает список так, чтобы запись index оказалась у начала главной оси
 * viewport (VERTICAL — верхний край, HORIZONTAL — левый; клампится в
 * допустимый диапазон). Действует с текущего кадра, если recycler уже в
 * дереве, иначе применяется при первом traversal.
 */
FORMA_API bool forma_recycler_scroll_to(FormaWidget *recycler, uint64_t index);

/*
 * Удаляет RecyclerView вместе со всеми экземплярами. unbind экземпляров при
 * этом не вызывается; подписки экземпляров освобождаются общим путём
 * уничтожения дерева.
 */
FORMA_API bool forma_recycler_destroy(FormaWidget *recycler);

/*
 * Явный размер логической записи по главной оси, отображаемой физическим
 * экземпляром (VERTICAL — высота, HORIZONTAL — ширина; имя API историческое).
 *
 * item — корень физического экземпляра, как он получен в bind(): функция
 * определяет логическую запись по привязке экземпляра и работает с ней, а
 * не с widget'ом. Размер принадлежит ЛОГИЧЕСКОЙ ЗАПИСИ, а не физическому
 * виджету: переиспользование экземпляра для другой записи явный размер не
 * наследует; новая запись (notify_inserted, рост set_count) его не получает.
 *
 * Эффективный размер записи определяется по цепочке приоритетов: явный
 * override (этот setter) > height_fn > default_item_height. Override
 * сохраняется при refresh(), notify_changed() и повторном bind
 * (переиспользовании экземпляра той же записью) и отбрасывается вместе с
 * записью (notify_removed, усечение set_count, уничтожение RecyclerView).
 * Публичного механизма сброса override пока нет: он заменяется следующим
 * set_height той же записи либо исчезает вместе с записью.
 *
 * Вызов разрешён в любой момент, включая колбэк bind() текущего кадра:
 * изменение применяется сразу к данным размера, геометрия (позиции записей,
 * extent виртуализации, scrollbar) применяется после завершения колбэка
 * автоматически — без refresh(), notify_changed() или повторного bind().
 * В create(), fill() и unbind() setter возвращает false (запись ещё не
 * привязана либо уже отвязана). Изменение размера записи выше верхней
 * границы viewport сохраняет числовое значение scroll offset: видимый
 * контент может сместиться визуально (anchoring не выполняется).
 *
 * height обязан быть конечным и >= 0 (unset FormaMetric — отказ). Повторный
 * вызов с тем же размером — no-op по геометрии; значение запоминается как
 * явный размер записи. Возвращает false, если item — не корень привязанного
 * экземпляра (child, сам RecyclerView, отвязанный pool-экземпляр), вызов из
 * create/fill/unbind, RecyclerView погибает, значение недопустимо либо
 * выделение памяти не удалось.
 */
FORMA_API bool forma_recycler_item_set_height(FormaWidget *item, FormaMetric height);

/*
 * Текущий размер логической записи по главной оси, отображаемой экземпляром
 * item (корень, полученный в bind()), — по цепочке приоритетов
 * override > height_fn > default_item_height. Успешный
 * forma_recycler_item_set_height виден здесь немедленно, включая вызов из
 * bind() до завершения колбэка. Как и setter, разрешён внутри bind();
 * в create(), fill() и unbind() возвращает false. Возвращает false, если
 * item — не корень привязанного экземпляра.
 */
FORMA_API bool forma_recycler_item_get_height(const FormaWidget *item, float *out_height);

FORMA_EXTERN_C_END

#endif
