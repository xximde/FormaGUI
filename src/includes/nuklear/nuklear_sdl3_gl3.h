#ifndef NK_SDL3_GL3_H_
#define NK_SDL3_GL3_H_

#include "SDL3/SDL.h"

struct nk_sdl3_device;
struct nk_sdl3_share_group;

/*
 * Share-group этапа 2 (§3.1.1 аудита FloatWin): одно состояние публикации
 * атласа на все устройства группы. Владелец группы — root platform window:
 * создаёт её перед nk_sdl3_init своего устройства и уничтожает при shutdown.
 */
NK_API struct nk_sdl3_share_group *nk_sdl3_share_group_create(void);

/*
 * Уничтожает share-group: GL-слоты атласа и publish-fence удаляются на
 * ТЕКУЩЕМ контексте — контексте владельца группы (п.7 §3.1.1). Вызывать
 * после shutdown всех устройств группы; пустая группа (без атласа) не
 * делает GL-вызовов.
 */
NK_API void nk_sdl3_share_group_destroy(struct nk_sdl3_share_group *group);

/* GFX-03: heap-only release группы для отказного teardown (make-current не
 * удался): heap атласных слотов и deferred-массив освобождается, GL-объекты
 * умирают вместе с контекстом владельца, который уничтожается сразу после.
 * Вызывать после снятия регистрации всех устройств группы. */
NK_API void nk_sdl3_share_group_release_heap(struct nk_sdl3_share_group *group);

/* Создаёт устройство backend (Nuklear context + GL renderer) для window в
 * share-group. Группа обязательна (NULL — отказ); устройство регистрируется
 * потребителем группы. force_linear_fallback форсирует фоллбек цветового
 * pipeline §5.6 (тестовый шов; production передаёт false — режим выбирает
 * зонд). Возвращает устройство или NULL (partial-init пути чистятся сами).
 * После nk_sdl3_shutdown(dev) указатель устройства недействителен. */
NK_API struct nk_sdl3_device *nk_sdl3_init(SDL_Window *win,
                                           struct nk_sdl3_share_group *group,
                                           bool force_linear_fallback);
/* R03 RD-08: режим цветового pipeline устройства (true — основной sRGB-путь
 * §5.1, false — фоллбек §5.6). Определяется зондом при device_create и
 * постоянен на жизнь контекста. */
NK_API bool nk_sdl3_device_srgb_pipeline(const struct nk_sdl3_device *dev);
/* R03 RD-08 §5.6: привязывает кадровую цель кадра. Основной путь — no-op
 * (кадровый буфер 0 уже является sRGB-кодирующей целью). Фоллбек — лениво
 * растит линейный RGBA16F FBO и привязывает его; glClear платформы после
 * этого попадает в FBO. Вызывается платформой в начале кадра (при текущем
 * контексте окна) до clear; false — кадр не строить (нет цели). */
NK_API bool nk_sdl3_device_frame_target_begin(struct nk_sdl3_device *dev);
/* Q1: режим представления прозрачного окна (linear-premul контент →
 * sRGB-доменный premul на финальном blit). Вызывается платформой до
 * frame_target_begin каждый кадр; непрозрачные окна — false (путь не меняется). */
NK_API void nk_sdl3_device_set_transparent_present(struct nk_sdl3_device *dev, bool on);
/* R03 RD-08 §5.6: финал кадра. Основной путь — no-op. Фоллбек — encode-blit
 * содержимого линейного FBO в кадровый буфер 0 (piecewise-энкод в шейдере,
 * NEAREST, без blend/scissor) и перепривязка 0. Прозрачное представление —
 * blit sRGB-доменного premul (GL_FRAMEBUFFER_SRGB выключен на время записи).
 * Вызывается платформой после shape-пасса и до тестовых pre-swap швов и
 * представления. */
NK_API void nk_sdl3_device_frame_target_end(struct nk_sdl3_device *dev);
NK_API struct nk_context *nk_sdl3_context(struct nk_sdl3_device *dev);
NK_API bool nk_sdl3_font_stash_begin(struct nk_sdl3_device *dev, struct nk_font_atlas **atlas);
NK_API bool nk_sdl3_font_stash_end(struct nk_sdl3_device *dev);
NK_API void nk_sdl3_font_stash_abort(struct nk_sdl3_device *dev);
/* Размер атласа текущего активного поколения (tex_width x tex_height);
 * 0x0 - активный atlas отсутствует. */
NK_API bool nk_sdl3_font_atlas_size(struct nk_sdl3_device *dev, int *width, int *height);
NK_API int nk_sdl3_handle_event(struct nk_sdl3_device *dev, SDL_Event *evt);
/* GFX-13: возвращает false, если nk_convert отказал (переполнение/отказ
 * аллокации одного из трёх буферов вывода либо invalid param): геометрия
 * кадра не эмитировалась и не рисовалась, frame-fence не обновлён, и
 * вызывающий НЕ должен представлять кадр (SDL_GL_SwapWindow). Нулевой
 * размер окна и отказ SDL_GetWindowSize - не отказ отрисовки (истика:
 * кадр пуст по внешним причинам), возвращают true. Причины отказа —
 * nk_sdl3_render_fail_info. Ранее присутствовавшие параметры
 * max_vertex_buffer/max_element_buffer никогда не использовались бэкендом
 * (декоративный контракт) и удалены; реальные пределы — сеттер ниже. */
NK_API bool nk_sdl3_render(struct nk_sdl3_device *dev, enum nk_anti_aliasing AA);

/* GFX-13: технические потолки динамического роста буферов вывода кадра
 * (байты). Превышение — отказ с сигналом (Q8: сигнал вместо тихой
 * потери), а не неограниченный рост или молчаливая потеря геометрии.
 * 16-битных индексов в конфигурации нет (NK_UINT_DRAW_INDEX), поэтому
 * отдельный класс «индексное переполнение» структурно недостижим:
 * упирается раньше в потолок элементов. */
#define NK_SDL3_VERTEX_BUFFER_CEILING  ((nk_size)64u * 1024u * 1024u)
#define NK_SDL3_ELEMENT_BUFFER_CEILING ((nk_size)16u * 1024u * 1024u)
#define NK_SDL3_COMMAND_BUFFER_CEILING ((nk_size)16u * 1024u * 1024u)

/* Применяет собственные пределы буферов устройства (0 = потолок по
 * умолчанию, значения выше технического потолка понижаются до него). Действуют на
 * следующий рост буфера в nk_convert; уже существующий блок не сжимается.
 * Вызывать после nk_sdl3_init (до create аллокаций нет). Тестовая точка
 * стресс-проверок отказа и восстановления. */
NK_API void nk_sdl3_set_buffer_caps(struct nk_sdl3_device *dev, nk_size max_vertices,
                                    nk_size max_elements, nk_size max_commands);

/* Состояние последнего nk_sdl3_render: convert_result — биты
 * nk_convert_result (0 — предыдущий кадр успешен либо ранний выход без
 * конвертации); alloc_cause — причина отказа аллокации в этом кадре:
 * 0 нет, 1 технический потолок, 2 host OOM (первая установленная причина
 * сохраняется). NULL-аргументы пропускаются. */
NK_API void nk_sdl3_render_fail_info(const struct nk_sdl3_device *dev,
                                     unsigned *convert_result, int *alloc_cause);

/*
 * Q8: внутренние переносимые счётчики кадра. gpu_frame_ns — GPU-время
 * последнего ЗАВЕРШЁННОГО кадра (GL_TIME_ELAPSED, ping-pong запросы,
 * результат читается только в nk_sdl3_device_stats_get — блокирующее
 * чтение внутри измеряемого цикла ограничило бы глубину конвейера
 * CPU-GPU и изменило бы семантику CPU frame-time, что недопустимо при
 * сравнении с базой Q5). draw_calls/upload_bytes/vertices накапливаются
 * с начала текущего кадра; читать их следует после завершения кадра,
 * вне измеряемого цикла. Все поля nk_size; недоступная метрика = 0.
 * Определение в API-секции: потребители объявляют экземпляр под геттер.
 */
struct nk_sdl3_stats {
    nk_size gpu_frame_ns;
    nk_size draw_calls;
    nk_size upload_bytes;
    nk_size vertices;
};

NK_API void nk_sdl3_device_stats_get(struct nk_sdl3_device *dev,
                                     struct nk_sdl3_stats *out);

/* GFX-13 (тестовый шов): подмена malloc для аллокаций трёх буферов вывода
 * (cmds/vertices/elements). NULL — обычный malloc. Возврат NULL из хука —
 * моделирование host OOM. Вне тестов не устанавливается. */
extern void *(*nk_sdl3_test_buffer_alloc_hook)(nk_size size);
NK_API void nk_sdl3_shutdown(struct nk_sdl3_device *dev);
NK_API void nk_sdl3_device_destroy(struct nk_sdl3_device *dev);
/* GFX-02: heap-снятие регистрации устройства в его share group (без GL). */
NK_API void nk_sdl3_device_unregister_group(void *device);
/* GFX-03: heap-only release устройства для отказного teardown, на котором
 * make-current не удался: registration/group_unregister, nk_free контекста,
 * nk_buffer_free и free(dev) исполняются; GL-объекты устройства НЕ
 * удаляются (владелец уничтожает контекст сразу после, объекты умирают с
 * ним). device_release_heap_begin hook (heap-only counterpart) вызывается;
 * GL-coupled device_destroy_begin НЕ вызывается. */
NK_API void nk_sdl3_device_release_heap(struct nk_sdl3_device *dev);
/* RD-08 §5.2: true — основной sRGB-путь (зонд+enable); false — форс фоллбека
 * §5.6 (тестовый шов; в production передаётся false). */
NK_API bool nk_sdl3_device_create(struct nk_sdl3_device *dev, bool force_linear_fallback);
NK_API void nk_sdl3_handle_grab(struct nk_sdl3_device *dev);
NK_API void nk_sdl3_set_ui_scale(struct nk_sdl3_device *dev, float scale);
/* Этап 7 (per-surface DPI): включает приватные атласные слоты устройства.
 * Спутник печёт свой набор шрифтов в масштабе своей поверхности, не трогая
 * слоты share group (переворот слота группы инвалидирует handles root).
 * Вызывать после nk_sdl3_init и до любых stash-путей. */
NK_API void nk_sdl3_set_private_fonts(struct nk_sdl3_device *dev, bool enabled);
/* Ждёт frame-fence всех устройств группы (GPU-side, мгновенно): перед
 * уничтожением shared-ресурса владельцем (§3.1.1 п.6). */
NK_API void nk_sdl3_group_wait_all_frame_fences(struct nk_sdl3_share_group *group);
/* GFX-02 (test seam): число устройств, зарегистрированных в группе. */
NK_API int nk_sdl3_group_consumer_count(const struct nk_sdl3_share_group *group);
/* GFX-03: отложенные удаления shared-объектов (image texture/fence), чей
 * destroy попал на недоступный контекст. Владелец push'ает пару на группу;
 * drain исполняется при первом успешном make-current любого устройства
 * группы: wait-all frame-fence (протокол §3.1.1 п.6) + glDeleteSync/
 * glDeleteTextures. nk_sdl3_share_group_destroy drains перед GL-очисткой;
 * release_heap (отказной teardown группы) освобождает массив без GL. */
NK_API void nk_sdl3_group_defer_object_delete(struct nk_sdl3_share_group *group,
                                              GLuint texture, GLsync fence);
NK_API void nk_sdl3_group_drain_deferred(struct nk_sdl3_share_group *group);
/* GFX-03 (test seam): число отложенных удалений группы (0 при NULL). */
NK_API int nk_sdl3_group_deferred_count(const struct nk_sdl3_share_group *group);

/* P3 §3: лабораторный A/B субпиксельной горизонтали текста. Определение —
 * в impl-регионе этого заголовка (standalone-TU компилируют бэкенд без
 * platform/sdl3.c); 0 = snap обеих осей (production default), 1 =
 * pixel_round уходит в draw list отрицательным (snap только вертикали). */
extern int nk_sdl3_text_subpixel_x;

/* clipping (§3.6/§4.2 geometric clipping): слой маски цепи геометрической
 * обрезки. Координаты — draw list (логические px, та же система, что и у
 * scissor-прямоугольников команд) и уже снапнуты: резолвер обязан применить
 * тот же квант (|config.pixel_round|) и тот же кламп радиуса, что и
 * растеризация контейнера (nk_draw_list_snap_clip_layer), иначе маска
 * расходится с нарисованной формой. Бэкенд выполняет только перевод
 * логических px в физические. До-снаповая геометрия хранится у Forma
 * (FormaClipRecord), а снап — в едином обходе цепи, который читают и
 * рендер, и hit-test. */
#define NK_SDL3_CLIP_MAX_LAYERS 8

/* Форма слоя маски, логические px. Определение типа принадлежит Forma-стороне
 * (src/rendering/forma_nuklear_clip_bridge_internal.h): include-графы бэкенда
 * и Forma не пересекаются (standalone §4.2), поэтому здесь - только форвард
 * для сигнатуры хука. Собственные чтения слоёв бэкенд ведёт полным типом
 * nk_sdl3_clip_layer той же раскладки; совпадение раскладок статически
 * проверяет тест обхода цепи (два тега свободно живут в одном TU). */
struct FormaClipLayer;

struct nk_sdl3_clip_layer {
	float x, y, w, h;
	float radius;
};

/* Роль команды в цепи (§3.3): base — фон контейнера, открывшего цепь; clip —
 * потомок под активной базой; none — цепь есть, базы нет (clip-only группа).
 * base_square — изолированная композиция: роль-3 резолва в промежуточном
 * буфере, чья точка стоит на собственном BASE-контейнере группы-этажа; фон
 * рисуется квадратом, маска к нему применится композитом один раз. Значение
 * фиксировано контрактом моста (FORMA_CLIP_ROLE_BASE_SQUARE). */
enum nk_sdl3_clip_role {
	NK_SDL3_CLIP_ROLE_NONE = 0,
	NK_SDL3_CLIP_ROLE_BASE = 1,
	NK_SDL3_CLIP_ROLE_CLIP = 2,
	NK_SDL3_CLIP_ROLE_BASE_SQUARE = 3
};

/*
 * Расширение бэкенда без обратных зависимостей (2.0.0 P0 §3).
 *
 * Бэкенд самодостаточен: вместо прямых вызовов внешнего кода он предлагает
 * hooks — точки перехвата draw-цикла. NULL-хуки
 * (по умолчанию, после nk_sdl3_init и после set_hooks(NULL)) дают чистое
 * поведение Nuklear. Порядок вызовов фиксирован контрактом:
 *   - command_intercept: для каждой draw-команды (elem_count > 0) ДО
 *     обычного рендера; возврат true означает «команда перехвачена», бэкенд
 *     пропускает её обычный путь и сдвигает index offset;
 *   - iso_pad: для каждой draw-команды предскана изоляции — запрос выноса
 *     содержимого за геометрию команды (радиус размытия, этапы 2–4);
 *   - regular_draw_begin: перед каждым обычным draw (после command_intercept
 *     с false), перед каждым сбросом аналитического батча (RD-13: flush —
 *     тоже draw бэкенда, T4-семантика poison-cleanup обязана покрывать его)
 *     и один раз после draw-цикла (перед восстановлением GL-состояния);
 *   - frame_end: в точке очистки кадра (в т.ч. при отказе nk_convert);
 *     второй параметр — событийная пауза кадра (§0.4): true, когда кадр
 *     начался не раньше NK_SDL3_IDLE_SETTLE_MS после предыдущего; расширение
 *     обязано считать свои streak-гистерезисы усадки выдержанными.
 *   - device_destroy_begin: в начале удаления GL-устройства, до разрушения
 *     шейдеров/буферов.
 * Все хуки получают userdata, заданный вместе с таблицей. Хуки могут менять
 * GL-состояние — бэкенд сохраняет/восстанавливает своё состояние кадра
 * независимо.
 */
struct nk_sdl3_hooks {
    void *userdata;
    /* R03 RD-08: srgb_backbuffer — режим цветового pipeline устройства
     * (основной §5.1 либо фоллбек §5.6). Определяет домен содержимого
     * кадрового буфера в момент вызова: sRGB-кодированные байты либо
     * линейный premul float — эффекты-перехватчики обязаны копировать и
     * интерпретировать регион в правильном домене.
     * Этап 1 (IA-01): framebuffer_w/h — размер ТЕКУЩЕЙ цели растеризации
     * (поверхность региона открытого изолированного прохода либо кадр);
     * frame_x/frame_y — левый верхний угол этой цели в физических px окна
     * (0,0 для кадра). Координаты команды остаются оконными логическими:
     * перехватчик переводит их в локальные координаты цели сам. */
    bool (*command_intercept)(void *userdata, const struct nk_draw_command *cmd,
                              float scale_x, float scale_y,
                              int framebuffer_w, int framebuffer_h,
                              int frame_x, int frame_y,
                              bool srgb_backbuffer);
    /* Этап 1 (IA-01): расширение bbox поддерева под вынос содержимого за
     * геометрию команды (радиус размытия). Вызывается в предскане изоляции
     * на каждую draw-команду; возврат true с *pad > 0 в ЛОГИЧЕСКИХ
     * px добавляет pad ко всем сторонам геометрии команды. false / нулевой
     * pad — без расширения. */
    bool (*iso_pad)(void *userdata, const struct nk_draw_command *cmd, float *pad);
    void (*regular_draw_begin)(void *userdata);
    /* clipping §4.2 п.5: разрешение clip_shape_id команды в слои маски.
     * Вызывается бэкендом один раз на изменение id за кадр (кэш). resolver
     * возвращает ВСЕ выжившие слои от внешнего контейнера к внутреннему,
     * уже снапнутые и с правилом отброса избыточных слоёв — теми же, что
     * отдаёт hit-test; усечения по глубине нет (D9): слои сверх
     * NK_SDL3_CLIP_MAX_LAYERS бэкенд кладёт в layer-текстуру. *layers
     * обязан оставаться валидным до возврата из вызова (копирование делает
     * бэкенд). *role и *bg_alpha — роль команды и альфа фона базы из §3.3.
     * Возврат false = цепи нет: бэкенд рисует штатным путём. */
    bool (*clip_resolve)(void *userdata, unsigned int clip_shape_id,
                         const struct FormaClipLayer **layers, size_t *count,
                         unsigned int *role, float *bg_alpha);
    /* Изолированная композиция: декодирует clip_shape_id в индекс слота
     * арены (0 = «цепи нет» — маркер FORMA_CLIP_SLOT_NONE моста недопустим,
     * платформа транслирует его в 0). NULL хук = изолированная композиция
     * недоступна, все группы остаются прямыми. */
    unsigned int (*clip_slot_of)(unsigned int clip_shape_id);
    /* clip_resolve с «этажом»: обход цепи останавливается перед слотом
     * floor_slot (0 = без этажа, эквивалент clip_resolve). Контракт слоёв
     * и ролей тот же; роль base_square описана в nk_sdl3_clip_role. */
    bool (*clip_resolve_scoped)(void *userdata, unsigned int clip_shape_id,
                                unsigned int floor_slot,
                                const struct FormaClipLayer **layers, size_t *count,
                                unsigned int *role, float *bg_alpha);
    void (*frame_end)(void *userdata, bool idle_gap);
    void (*device_destroy_begin)(void *userdata);
    /* GFX-03: heap-only counterpart device_destroy_begin, вызывается из
     * nk_sdl3_device_release_heap (отказной teardown без контекста); обязан
     * освобождать heap-состояние расширения, не трогая GL. */
    void (*device_release_heap_begin)(void *userdata);
};

/* Устанавливает таблицу хуков устройства (копируется) или снимает все
 * хуки (NULL). Каждое устройство получает нулевые хуки при nk_sdl3_init. */
NK_API void nk_sdl3_set_hooks(struct nk_sdl3_device *dev, const struct nk_sdl3_hooks *hooks);

/*
 * Единая таблица соответствия SDL-клавиш ключам Nuklear (0.9.1 §1).
 * Бэкенд кормит nk_input_key по ней; потребители, которым нужен тот же
 * набор для обнуления кадровой активности ключа, используют эту функцию
 * напрямую. Возвращает число пар (0..2); effective down повторяет
 * семантику бэкенда (down && ctrl/shift), набор ключей от down не зависит.
 * R03: таблица задаёт отображение только для KEY-DOWN; KEY-UP освобождает
 * записанное в key_track бэкенда отображение.
 */
int nk_sdl3_key_map(int keycode, unsigned int mod, int down,
                    int out_keys[2], int out_downs[2]);

#endif

#ifdef NK_SDL3_GL3_IMPLEMENTATION

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

/* P3 §3: лабораторный A/B субпиксельной горизонтали текста (см. extern в
 * декларационной части). Definition живёт здесь: impl-регион компилируется
 * в одном TU на сборку (бэкенд-фork или standalone-тест). */
int nk_sdl3_text_subpixel_x = 0;


/* Сатурация float→int при конверсии координат клипа (анти-UB). C17 6.3.1.4p2:
 * конверсия float вне диапазона int не определена, а валидная геометрия
 * (fixed-размеры, popup bounds, метрики) даёт координаты до ~1e38 до отсечения
 * framebuffer. Все потребители дальше клампят в [0, framebuffer_*] и отбрасывают
 * пустые интервалы, поэтому сатурация за пределами ±1e8 (на порядки больше
 * координат любого кадрового буфера) сохраняет решение рисовать/пропустить и
 * делает конверсию определённой. NaN уходит в нижнюю границу. */
static int nk_sdl3_coord_narrow(float value) {
	if (!(value > -1.0e8f)) return -100000000;
	if (value > 1.0e8f) return 100000000;
	return (int)value;
}

/* OpenGL 3.3 pixel unpack state вокруг texture uploads (атласы шрифтов).
 * Сохраняет 10 полей pixel-unpack состояния и устанавливает нейтральные
 * значения на время загрузки, восстанавливая их после. */
struct nk_sdl3_unpack_state {
	GLint buffer, alignment, row_length, image_height;
	GLint skip_pixels, skip_rows, skip_images;
	GLint swap_bytes, lsb_first;
};

static void nk_sdl3_unpack_begin(struct nk_sdl3_unpack_state *state) {
	glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &state->buffer);
	glGetIntegerv(GL_UNPACK_ALIGNMENT, &state->alignment);
	glGetIntegerv(GL_UNPACK_ROW_LENGTH, &state->row_length);
	glGetIntegerv(GL_UNPACK_IMAGE_HEIGHT, &state->image_height);
	glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &state->skip_pixels);
	glGetIntegerv(GL_UNPACK_SKIP_ROWS, &state->skip_rows);
	glGetIntegerv(GL_UNPACK_SKIP_IMAGES, &state->skip_images);
	glGetIntegerv(GL_UNPACK_SWAP_BYTES, &state->swap_bytes);
	glGetIntegerv(GL_UNPACK_LSB_FIRST, &state->lsb_first);

	glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, 0);
	glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
	glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
	glPixelStorei(GL_UNPACK_SKIP_IMAGES, 0);
	glPixelStorei(GL_UNPACK_SWAP_BYTES, GL_FALSE);
	glPixelStorei(GL_UNPACK_LSB_FIRST, GL_FALSE);
}

static void nk_sdl3_unpack_end(const struct nk_sdl3_unpack_state *state) {
	glPixelStorei(GL_UNPACK_ALIGNMENT, state->alignment);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, state->row_length);
	glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, state->image_height);
	glPixelStorei(GL_UNPACK_SKIP_PIXELS, state->skip_pixels);
	glPixelStorei(GL_UNPACK_SKIP_ROWS, state->skip_rows);
	glPixelStorei(GL_UNPACK_SKIP_IMAGES, state->skip_images);
	glPixelStorei(GL_UNPACK_SWAP_BYTES, state->swap_bytes);
	glPixelStorei(GL_UNPACK_LSB_FIRST, state->lsb_first);
	glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)state->buffer);
}

/*
 * Заголовок публикации разделяемого GL-ресурса (§3.1.1 аудита FloatWin).
 * Производитель: запись staging-текстуры -> glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE)
 * -> glFlush -> атомарная смена active/staging и generation += 1.
 * Потребитель: в начале своего кадра при generation != last_seen_generation
 * -> glWaitSync(fence) + bind active_id + last_seen = generation.
 * Fence живёт до supersession (следующая публикация того же ресурса)
 * либо до уничтожения ресурса - НЕ до конца кадра (REV 2.2).
 */
struct nk_sdl3_publish {
    GLuint active_id;            /* текущий объект для семплирования */
    GLuint staging_id;           /* слот следующей публикации */
    uint64_t generation;         /* монотонный счётчик публикаций */
    GLsync fence;                /* fence последней публикации */
};

/* Формат вершины, генерируемой Nuklear.
 * Q2: цвет — линейный float RGBA (R32G32B32A32_FLOAT), 32 байта на вершину;
 * шейдер декодирования sRGB больше не выполняет. */
struct nk_sdl3_vertex {
    float position[2];
    float uv[2];
    float col[4];
};

/*
 * Один физический slot font atlas.
 *
 * Backend держит два независимых slot: один active, второй используется
 * как staging во время transactional rebuild.
 */
struct nk_sdl3_font_slot {
    struct nk_font_atlas atlas;
    struct nk_draw_null_texture tex_null;
    GLuint texture;
    bool initialized;
    /* Размер последнего bake; nk_font_atlas_end обнуляет atlas.tex_width,
     * а accessor nk_sdl3_font_atlas_size читает размеры после него. */
    int atlas_width;
    int atlas_height;
};

#define NK_SDL3_KEY_TRACK_MAX 16

/*
 * Изолированная композиция clip-группы: один промежуточный проход.
 *
 * Группа с собственным фоном и >=2 draw-командами в поддереве рисуется в
 * свой RGBA16F-текстурный пул уровня level, композит возвращается в цель
 * родительского прохода одним quad'ом с маской, применённой один раз.
 * floor_slot — «этаж» группы: индекс слота арены её BASE-контейнера; все
 * резолвы внутри прохода ограничены этим этажом (слои выше применит
 * композит). mask_id — clip_shape_id draw-команды фона (BASE). bbox —
 * объединение геометрии команд поддерева в логических px; в физическом
 * домене его раздувает паддинг до scissor'а (по границе маски не вылезает).
 */
struct nk_sdl3_iso_pass {
	unsigned int floor_slot; /* 0 = без этажа (уровень 0) */
	unsigned int mask_id;    /* BASE-id фона группы */
	float bbox[4];           /* логические px: x, y, w, h */
	int level;
};

/* Изолированные уровни не ограничены сверху: поверхность уровня создаётся при
 * открытии прохода и живёт, пока регион кадра её вмещает (IA-23). Ёмкость
 * массива имён растёт по требованию, как iso_plan. */
#define NK_SDL3_ISO_LEVEL_INIT 4
/* Квант региона изоляции (физ. px). Регион кадра = выровненное по сетке
 * объединение bbox всех изолированных проходов. Выравнивание держит размер
 * поверхностей устойчивым к дрейфу содержимого: растеризация не меняется,
 * потому что регион только СДВИГАЕТ viewport, не масштабируя его. */
#define NK_SDL3_ISO_GRAIN 64
/* Гистерезис сокращения: поверхности отпускаются, когда регион меньше
 * выделенного NK_SDL3_ISO_SHRINK_FRAMES кадров подряд (IA-02). */
#define NK_SDL3_ISO_SHRINK_FRAMES 30
/* Событийный сон (приёмка §0.4): streak усадки считается выдержанным, если
 * между началом последнего и предпоследнего кадров прошло не меньше этого
 * окна. Счёт остаётся кадровым (детерминизм стенда с фиксированным числом
 * кадров), но приложение, stopped на событийном ожидании, освобождает
 * удержанное первым кадром после пробуждения, а не ещё через 30 кадров.
 * 500 мс = ~30 кадров при 60 Гц; кадр длиннее окна в живом рендере —
 * аномалия, для гистерезиса она равна паузе. */
#define NK_SDL3_IDLE_SETTLE_MS 500

/* Регион изоляции кадра в физических px окна. fb_y = display_height - (y+h):
 * нижний край региона в gl-координатах framebuffer (bottom-up). on = 0 —
 * регион совпадает с окном, все производные равны прежнему full-window
 * поведению побитово. */
struct nk_sdl3_iso_region {
    int on;
    int x, y;
    int w, h;
    int fb_y;
};

/*
 * Устройство backend: один SDL window + Nuklear context + GL 3.3 core
 * renderer. Единица владения всеми графическими ресурсами (§3.1 аудита:
 * программы per-device по uniform-hazard, VBO/EBO/VAO/FBO контекстно-локальны;
 * разделяемые атлас/изображения живут вне устройства и входят через
 * протокол публикации). Глобального состояния у backend нет: все nk_sdl3_*
 * принимают устройство явно, wrapper-путей нет (REV 2.2 §7).
 */
struct nk_sdl3_device {
    SDL_Window *win;
    struct nk_context ctx;
    float ui_scale;
    /* R03: логическое отображение, установленное физическим key-down
     * (keycode -> до 2 ключей Nuklear). Key-up освобождает записанную
     * пару независимо от текущих модификаторов; repeat шлёт down по
     * записи. code == 0 - слот свободен. */
    struct {
        int code;
        int keys[2];
        int count;
    } key_track[NK_SDL3_KEY_TRACK_MAX];
    /* A07: счётчик физических владельцев логического ключа. RETURN и
     * KP_ENTER оба держат NK_KEY_ENTER; down уходит только при переходе
     * 0->1, up - только при возврате в 0, чтобы второй down не удваивал
     * clicked и первый key-up не отпускал ещё удерживаемый ключ. */
    int key_down_count[NK_KEY_MAX];
    struct nk_sdl3_hooks hooks;

    /* OpenGL-ресурсы renderer backend. */
    struct nk_buffer cmds;
    struct nk_buffer vertices, elements;
    GLuint vbo, vao, ebo;
    GLuint prog, vert_shdr, frag_shdr;
    GLint attrib_pos, attrib_uv, attrib_col;
    GLint uniform_tex, uniform_proj;

    /* Этап 2 (§3.1.1): состояние публикации атласа живёт в share group;
     * устройство хранит ссылку на группу, последнее увиденное поколение
     * публикации (дисциплина bind покрывает скрытые/пропустившие/новые
     * устройства) и per-кадровый consumer fence. */
    struct nk_sdl3_share_group *group;
    uint64_t atlas_seen_generation;
    /* Fence текущего кадра (supersession: новый fence кадра заменяет и
     * удаляет предыдущий). Ждётся другими устройствами группы перед
     * переиспользованием опубликованных ресурсов. */
    GLsync frame_fence;

    /* Этап 7 (per-surface DPI): приватные атласные слоты спутника. Два
     * слота и transactional rebuild — как в группе, но без публикации:
     * набор печётся и потребляется одним устройством, generation-протокол
     * группы не задействуется. Публикация группы при этом остаётся для
     * потребления изображений root (tex_null картинок идёт через
     * cmd->texture.id, текст — из приватного слота). Индексы -1 = пусто;
     * инициализируются при set_private_fonts(true) (calloc-нуль невалиден). */
    struct nk_sdl3_font_slot private_fonts[2];
    int private_active_slot;
    int private_staging_slot;
    bool private_fonts_enabled;

    /* GFX-13: аллокация трёх буферов вывода (cmds/vertices/elements) идёт
     * через собственный пул устройства с техническим потолком. Контексты
     * живут в устройстве: b->pool.userdata указывает на них, а буферы
     * device_create/shutdown существуют в парах с устройством (после
     * shutdown буферы обнулены, персистирующего pool.userdata нет — на
     * следующем create пул перепривязывается). cap: 0 = потолок по
     * умолчанию, иначе собственный предел (сеттер понижает до потолка).
     * fail_convert/fail_cause: результат последнего nk_convert и причина
     * отказа аллокации (см. nk_sdl3_render_fail_info); обнуляются на
     * входе каждого nk_sdl3_render. */
    struct nk_sdl3_buf_ctx {
        struct nk_sdl3_device *dev;
        nk_size cap;
        int which; /* 0 cmds, 1 vertices, 2 elements */
    } buf_cmd, buf_vtx, buf_elem;
    unsigned fail_convert;
    int fail_cause;

    /* R03 RD-08 (этап 5): единый линейный цветовой pipeline.
     * srgb_backbuffer — результат эмпирического зонда: фрагментные записи в
     * кадровый буфер кодируются (pixfmt sRGB-capable, SDL_GL_FRAMEBUFFER_SRGB_CAPABLE=1
     * запрошен платформой при создании окна; WGL/GLX могут промолчать, поэтому
     * свойство проверяется той же операцией, которой живёт pipeline).
     * true  — основной путь §5.1: GL_FRAMEBUFFER_SRGB включён на всё время
     *         контекста, blend исполняется в линейном свете, encode — HW.
     * false — фоллбек §5.6: кадр рендерится в линейный RGBA16F FBO (linear
     *         premul), финальный encode-blit в backbuffer (+~22µs/кадр);
     *         GL_FRAMEBUFFER_SRGB выключен (кодирует blit-шейдер). */
    bool srgb_backbuffer;
    /* Q1 (2026-12-17): прозрачное представление. Когда окно композитится
     * DWM'ом (SDL_WINDOW_TRANSPARENT), кадр всегда идёт через линейный
     * RGBA16F FBO (premul-linear), а финальный blit выдаёт sRGB-доменный
     * premul: rgb = encode(P.rgb/P.a)·P.a, a = P.a — с принудительно
     * выключенным GL_FRAMEBUFFER_SRGB на время записи (ручной энкод).
     * Непрозрачные окна не получают лишнего прохода. */
    bool transparent_present;
    GLuint linear_fbo, linear_tex, blit_prog, blit_vert, blit_frag, blit_vao;
    GLuint blit2_prog, blit2_vert, blit2_frag;
    /* REG-02: uv-масштаб активной области ёмкости (ёмкость может быть шире
     * фактического кадра: рост мгновенный, сжатие — дебаунс, см.
     * nk_sdl3_linear_capacity). */
    GLint blit_region_loc, blit2_region_loc;
    int linear_capacity_w, linear_capacity_h;
    int linear_small_frames; /* IA-24: streak кадров с квантованной потребностью меньше ёмкости */

    /* R03 RD-12/13: аналитический side-car путь. Программа рисует
     * скруглённые rect'ы/кольца/круги из инстанс-payload'а (64 Б/примитив,
     * слой координат draw list + ortho основного пути). shape_scratch —
     * heap-скретч батча между сбросами (16 float на примитив);
     * освобождается в device_destroy/release_heap (GFX-03-инвариант). */
    GLuint shape_prog, shape_vert, shape_frag;
    GLint shape_uniform_proj;
    /* Точное площадное покрытие считается в физических px; u_scale =
     * лог.px -> физ.px для шейдера покрытия. */
    GLint shape_uniform_scale;
    float shape_scale;
    GLuint shape_vao, shape_vbo, shape_inst_vbo;
    GLfloat *shape_scratch;
    int shape_scratch_floats;

    /* Q8: тайм-кверы GPU-времени кадра (GL_TIME_ELAPSED, core GL 3.3).
     * ping-pong: кадр N открывает queries[frame%2], результат queries[1-N%2]
     * (предыдущий кадр) читается в stats_get. stats_query_active гарантирует
     * симметрию begin/end на всех путях выхода nk_sdl3_render (включая
     * goto cleanup при отказе конвертации — частичный кадр закрывается,
     * но результат отбраковывается при снапшоте). Создание неудачей
     * устройства не считается: метрики просто недоступны (stats_enabled
     * = false, stats_get возвращает нули). */
    bool stats_enabled;
    bool stats_query_active;
    int stats_frame_parity;
    GLuint stats_queries[2];
    bool stats_ever_started;
    struct nk_sdl3_stats stats_live;

    /* clipping §4.2: кэш разрешённой цепи (один разрешение-вызов на смену
     * id) и loc'ы mask-uniform'ов обеих программ. clip_alpha_lock — состояние
     * кадровой blend-пары alpha: 1 = (ZERO, ONE) для masked clip-пассивов
     * (§3.3 п.2), 0 = штатная кадровая пара. Кэш ключуется парой (id, floor):
     * изолированная композиция резолвит тот же id с разным «этажом» в буфере
     * и на композите — один id без этажа недостаточен. clip_floor = 0 —
     * обход без этажа (обычный полный путь). */
    unsigned int clip_id;
    unsigned int clip_floor;
    int clip_n;
    int clip_role;
    float clip_bg_alpha;
    unsigned int clip_alpha_lock;
    /* id, загруженный в каждую из программ (uniform-состояние живёт на
     * program-объекте между кадрами, поэтому маркеры сбрасываются в начале
     * кадра, а не при смене программы). Индекс 2 — композитная программа
     * изолированной композиции (загрузка редкая, кэш общий). Пара
     * (id, floor): один id с разным этажом — разные uniform-состояния. */
    unsigned int clip_up[3];
    unsigned int clip_up_floor[3];
    float clip_rect[NK_SDL3_CLIP_MAX_LAYERS][4];
    float clip_r[NK_SDL3_CLIP_MAX_LAYERS];
    /* D9: layer-текстура слоёв сверх uniform-лимита. 2 x clip_tex_h RGBA32F,
     * высота растёт по требованию; сэмплер привязан к текстурному блоку 1. */
    unsigned int clip_tex;
    int clip_tex_h;
    GLint uniform_mask_n, uniform_mask_role, uniform_mask_bg, uniform_mask_rect,
          uniform_mask_r, uniform_mask_tex, uniform_view_h, uniform_org;
    GLint shape_uniform_mask_n, shape_uniform_mask_role, shape_uniform_mask_bg,
          shape_uniform_mask_rect, shape_uniform_mask_r, shape_uniform_mask_tex;

    /* Изолированная композиция clip-групп (env FORMA_TEST_CLIP_ISOLATE).
     * Композитная программа + quad; пул RGBA16F-текстур per уровень
     * (ёмкость grow-only). iso_stack — план активных проходов кадра,
     * iso_enabled решается один раз за кадр (env read раз в процесс). */
    GLuint iso_prog, iso_vert, iso_frag;
    GLuint iso_vao, iso_vbo;
    GLint iso_uniform_proj, iso_uniform_buf, iso_uniform_res, iso_uniform_view_h,
          iso_uniform_bbox, iso_uniform_org, iso_uniform_uvoff,
          iso_uniform_mask_n, iso_uniform_mask_role,
          iso_uniform_mask_bg, iso_uniform_mask_rect, iso_uniform_mask_r,
          iso_uniform_mask_tex;
    struct nk_sdl3_iso_pass *iso_stack;
    int iso_stack_cap;
    int iso_depth;
    unsigned int iso_cur_floor;
    int iso_enabled;
    /* Регион кадра (считается в iso_scan) + размер выделенных поверхностей и
     * счётчик кадров, чтобы сокращение требовало подтверждение серией. */
    struct nk_sdl3_iso_region iso_rgn;
    int iso_frame_on; /* 1 = текущая цель — регион (открытый проход уровня) */
    int iso_small_frames;
    unsigned int iso_alloc_fails;
    /* Тестовая инъекция: если > 0, следующие N обращений к аллокации уровня
     * возвращают отказ (счётчик падает). В production всегда 0. */
    int iso_fail_inject;
    /* Кадровые часы (§0.4): settle_gap = 1, когда кадр начался не раньше,
     * чем NK_SDL3_IDLE_SETTLE_MS после начала предыдущего. Обновляется раз
     * за кадр в nk_sdl3_device_frame_target_begin; потребляют streak-сайты
     * iso/linear и хук frame_end. */
    Uint64 settle_last_ms;
    int settle_gap;
    struct {
        GLuint *tex, *fbo;
        int cap;
        int w, h;
    } iso_pool;
    /* Предскан кадра: плоского списка проходов в порядке открытия
     * (потребляется рендер-циклом в том же порядке) и маркеров по индексу
     * команды. Скретчи растут по требованию и живут на устройстве
     * (освобождение — device_destroy / release_heap). */
    struct nk_sdl3_iso_pass *iso_plan;
    int iso_plan_count, iso_plan_cap;
    int *iso_open_at, *iso_close_at;
    int iso_marker_cap;
};

/*
 * Share-group этапа 2: одно состояние публикации атласа на все устройства
 * группы (§3.1.1). Атлас запекает единственный производитель — устройство,
 * создавшее его первым; остальные устройства группы — потребители
 * (generation-дисциплина bind). Устройства регистрируются при nk_sdl3_init
 * и снимаются при shutdown; frame-fence каждого потребителя живёт на самом
 * устройстве, группа хранит только адреса для wait-all протокола п.4.
 */
struct nk_sdl3_share_group {
    struct nk_sdl3_publish atlas_publish;
    /* Поколение публикации, в котором каждый слот был active (п.4 §3.1.1). */
    uint64_t slot_generation[2];
    struct nk_sdl3_font_slot fonts[2];
    int active_font_slot;
    int staging_font_slot;
    /* Адреса зарегистрированных устройств; владение устройствами — у их
     * владельцев (platform windows), группа их не освобождает. */
    struct nk_sdl3_device **consumers;
    int consumer_count;
    int consumer_capacity;
    /* GFX-03: shared-объекты (image texture/fence), чей destroy попал на
     * недоступный контекст; удаляются drain'ом при первом успешном
     * make-current (см. nk_sdl3_group_defer_object_delete). */
    struct nk_sdl3_deferred_object {
        GLuint texture;
        GLsync fence;
    } *deferred;
    int deferred_count;
    int deferred_capacity;
};

#define NK_SHADER_VERSION "#version 330 core\n"

/* Регистрирует устройство в share group (вызов из nk_sdl3_init). */
static bool
nk_sdl3_group_register(struct nk_sdl3_share_group *group, struct nk_sdl3_device *dev)
{
    if (group->consumer_count == group->consumer_capacity) {
        int cap = group->consumer_capacity ? group->consumer_capacity * 2 : 4;
        struct nk_sdl3_device **grown = (struct nk_sdl3_device **)realloc(group->consumers, (size_t)cap * sizeof(*grown));
        if (!grown) return false;
        group->consumers = grown;
        group->consumer_capacity = cap;
    }
    group->consumers[group->consumer_count++] = dev;
    dev->group = group;
    return true;
}

/* Снимает регистрацию устройства (вызов из nk_sdl3_device_destroy). */
static void
nk_sdl3_group_unregister(struct nk_sdl3_device *dev)
{
    struct nk_sdl3_share_group *group = dev->group;
    int i;
    if (!group) return;
    for (i = 0; i < group->consumer_count; i++) {
        if (group->consumers[i] == dev) {
            group->consumers[i] = group->consumers[--group->consumer_count];
            break;
        }
    }
    dev->group = NULL;
}

/* GFX-02: heap-снятие регистрации устройства в его share group без GL-вызовов.
 * Путь отказа или уничтожения, на котором контекст недоступен (make-current
 * не удался), обязан убрать устройство из consumers[] до освобождения его
 * памяти - иначе ближайший wait-all протокол производителя читает висячий
 * указатель и frame-fence освобождённого устройства. GL-объекты устройства
 * при этом не затрагиваются: их освобождение остаётся обязанностью
 * nk_sdl3_shutdown на доступном контексте. */
NK_API void
nk_sdl3_device_unregister_group(void *device)
{
    struct nk_sdl3_device *dev = (struct nk_sdl3_device *)device;
    if (dev) nk_sdl3_group_unregister(dev);
}

/* Протокол п.4 §3.1.1 (wait-all): производитель ждёт fence ТЕКУЩЕГО кадра
 * каждого потребителя группы (кроме себя). Старые кадры, семплировавшие
 * слот N-1, покрыты FIFO только последним fence потребителя; условная
 * выборка по frame_seen == slot_generation[S] оставляла гонку. Fence
 * сигналятся мгновенно (фактически уже завершены), cost ~0. */
static void
nk_sdl3_group_wait_consumers(struct nk_sdl3_share_group *group, struct nk_sdl3_device *producer)
{
    int i;
    for (i = 0; i < group->consumer_count; i++) {
        struct nk_sdl3_device *consumer = group->consumers[i];
        if (consumer != producer && consumer->frame_fence) {
            glWaitSync(consumer->frame_fence, 0, GL_TIMEOUT_IGNORED);
        }
    }
}

/* Ждёт frame-fence всех зарегистрированных устройств группы (GPU-side,
 * фактически мгновенно). Используется владельцем shared-ресурсов (image)
 * перед уничтожением: fence каждого потребителя покрывает его последний
 * кадр, семплировавший ресурс. Wait на собственном fence легален и
 * вырожден. */
NK_API void nk_sdl3_group_wait_all_frame_fences(struct nk_sdl3_share_group *group) {
    int i;
    if (!group) return;
    for (i = 0; i < group->consumer_count; i++) {
        if (group->consumers[i]->frame_fence)
            glWaitSync(group->consumers[i]->frame_fence, 0, GL_TIMEOUT_IGNORED);
    }
}

/* Освобождает OpenGL-ресурсы backend. */
NK_INTERN void nk_sdl3_font_slot_clear(struct nk_sdl3_font_slot *slot);

NK_API void nk_sdl3_device_destroy(struct nk_sdl3_device *dev) {

    if (dev->hooks.device_destroy_begin)
        dev->hooks.device_destroy_begin(dev->hooks.userdata);
    if (dev->prog && dev->vert_shdr) glDetachShader(dev->prog, dev->vert_shdr);
    if (dev->prog && dev->frag_shdr) glDetachShader(dev->prog, dev->frag_shdr);
    if (dev->vert_shdr) glDeleteShader(dev->vert_shdr);
    if (dev->frag_shdr) glDeleteShader(dev->frag_shdr);
    if (dev->prog) glDeleteProgram(dev->prog);
    if (dev->vbo) glDeleteBuffers(1, &dev->vbo);
    if (dev->ebo) glDeleteBuffers(1, &dev->ebo);
    if (dev->vao) glDeleteVertexArrays(1, &dev->vao);
    /* R03 RD-08 §5.6: ресурсы фоллбека цветового pipeline. */
    if (dev->linear_fbo) glDeleteFramebuffers(1, &dev->linear_fbo);
    if (dev->linear_tex) glDeleteTextures(1, &dev->linear_tex);
    /* D9: layer-текстура цепи обрезки. */
    if (dev->clip_tex) glDeleteTextures(1, &dev->clip_tex);
    dev->clip_tex = 0;
    dev->clip_tex_h = 0;
    if (dev->blit_prog && dev->blit_vert) glDetachShader(dev->blit_prog, dev->blit_vert);
    if (dev->blit_prog && dev->blit_frag) glDetachShader(dev->blit_prog, dev->blit_frag);
    if (dev->blit_vert) glDeleteShader(dev->blit_vert);
    if (dev->blit_frag) glDeleteShader(dev->blit_frag);
    if (dev->blit_prog) glDeleteProgram(dev->blit_prog);
    if (dev->blit_vao) glDeleteVertexArrays(1, &dev->blit_vao);
    /* Q1: программа прозрачного представления (VAO общий с blit_prog). */
    if (dev->blit2_prog && dev->blit2_vert) glDetachShader(dev->blit2_prog, dev->blit2_vert);
    if (dev->blit2_prog && dev->blit2_frag) glDetachShader(dev->blit2_prog, dev->blit2_frag);
    if (dev->blit2_vert) glDeleteShader(dev->blit2_vert);
    if (dev->blit2_frag) glDeleteShader(dev->blit2_frag);
    if (dev->blit2_prog) glDeleteProgram(dev->blit2_prog);
    /* R03 RD-12/13: ресурсы аналитического side-car пути. */
    if (dev->shape_prog && dev->shape_vert) glDetachShader(dev->shape_prog, dev->shape_vert);
    if (dev->shape_prog && dev->shape_frag) glDetachShader(dev->shape_prog, dev->shape_frag);
    if (dev->shape_vert) glDeleteShader(dev->shape_vert);
    if (dev->shape_frag) glDeleteShader(dev->shape_frag);
    if (dev->shape_prog) glDeleteProgram(dev->shape_prog);
    if (dev->shape_vbo) glDeleteBuffers(1, &dev->shape_vbo);
    if (dev->shape_inst_vbo) glDeleteBuffers(1, &dev->shape_inst_vbo);
    if (dev->shape_vao) glDeleteVertexArrays(1, &dev->shape_vao);
    free(dev->shape_scratch);
    dev->shape_scratch = NULL;
    dev->shape_scratch_floats = 0;
    /* Изолированная композиция: композитная программа + quad + пул проходов. */
    if (dev->iso_prog && dev->iso_vert) glDetachShader(dev->iso_prog, dev->iso_vert);
    if (dev->iso_prog && dev->iso_frag) glDetachShader(dev->iso_prog, dev->iso_frag);
    if (dev->iso_vert) glDeleteShader(dev->iso_vert);
    if (dev->iso_frag) glDeleteShader(dev->iso_frag);
    if (dev->iso_prog) glDeleteProgram(dev->iso_prog);
    if (dev->iso_vbo) glDeleteBuffers(1, &dev->iso_vbo);
    if (dev->iso_vao) glDeleteVertexArrays(1, &dev->iso_vao);
    for (int i = 0; i < dev->iso_pool.cap; i++) {
        if (dev->iso_pool.fbo[i]) glDeleteFramebuffers(1, &dev->iso_pool.fbo[i]);
        if (dev->iso_pool.tex[i]) glDeleteTextures(1, &dev->iso_pool.tex[i]);
        dev->iso_pool.fbo[i] = 0;
        dev->iso_pool.tex[i] = 0;
    }
    free(dev->iso_pool.tex);
    free(dev->iso_pool.fbo);
    dev->iso_pool.tex = dev->iso_pool.fbo = NULL;
    dev->iso_pool.cap = 0;
    dev->iso_pool.w = dev->iso_pool.h = 0;
    free(dev->iso_stack);
    dev->iso_stack = NULL;
    dev->iso_stack_cap = 0;
    dev->iso_small_frames = 0;
    dev->iso_frame_on = 0;
    dev->iso_alloc_fails = 0;
    dev->settle_last_ms = 0;
    dev->settle_gap = 0;
    dev->iso_rgn.on = 0;
    dev->iso_rgn.x = dev->iso_rgn.y = dev->iso_rgn.w = dev->iso_rgn.h = 0;
    dev->iso_rgn.fb_y = 0;
    dev->iso_prog = dev->iso_vert = dev->iso_frag = 0;
    dev->iso_vao = dev->iso_vbo = 0;
    dev->iso_depth = 0;
    dev->iso_cur_floor = 0;
    free(dev->iso_plan);
    dev->iso_plan = NULL;
    dev->iso_plan_count = dev->iso_plan_cap = 0;
    free(dev->iso_open_at);
    free(dev->iso_close_at);
    dev->iso_open_at = NULL;
    dev->iso_close_at = NULL;
    dev->iso_marker_cap = 0;
    if (dev->frame_fence) {
        glDeleteSync(dev->frame_fence);
        dev->frame_fence = 0;
    }
    /* Q8: тайм-кверы умирают с устройством (контекстные объекты). */
    if (dev->stats_queries[0] || dev->stats_queries[1]) {
        glDeleteQueries(2, dev->stats_queries);
        dev->stats_queries[0] = dev->stats_queries[1] = 0;
    }
    dev->stats_enabled = false;
    dev->stats_query_active = false;
    dev->stats_ever_started = false;
    dev->stats_live.gpu_frame_ns = 0;
    dev->stats_live.draw_calls = 0;
    dev->stats_live.upload_bytes = 0;
    dev->stats_live.vertices = 0;
    /* Этап 7: приватные атласные слоты device-owned, освобождаются вместе
     * с GL-ресурсами устройства (слоты группы живут до share_group_destroy). */
    for (int i = 0; i < 2; i++)
        nk_sdl3_font_slot_clear(&dev->private_fonts[i]);
    dev->private_active_slot = -1;
    dev->private_staging_slot = -1;
    /* Адрес устройства больше не участвует в wait-all протоколе группы. */
    nk_sdl3_group_unregister(dev);

    if (dev->hooks.frame_end)
        dev->hooks.frame_end(dev->hooks.userdata, false);
    nk_buffer_free(&dev->cmds);
    nk_buffer_free(&dev->vertices);
    nk_buffer_free(&dev->elements);
    /* Устройство живёт дальше (владелец освобождает сам): обнуляются
     * только GL-поля, ctx/win/hooks/key-state не трогаются. */
    memset(&dev->cmds, 0, sizeof(dev->cmds));
    memset(&dev->vertices, 0, sizeof(dev->vertices));
    memset(&dev->elements, 0, sizeof(dev->elements));
    dev->vbo = dev->vao = dev->ebo = 0;
    dev->prog = dev->vert_shdr = dev->frag_shdr = 0;
    dev->attrib_pos = dev->attrib_uv = dev->attrib_col = 0;
    dev->uniform_tex = dev->uniform_proj = 0;
    dev->linear_fbo = dev->linear_tex = 0;
    dev->blit_prog = dev->blit_vert = dev->blit_frag = dev->blit_vao = 0;
    dev->blit2_prog = dev->blit2_vert = dev->blit2_frag = 0;
    dev->blit_region_loc = dev->blit2_region_loc = -1;
    dev->linear_capacity_w = dev->linear_capacity_h = 0;
    dev->linear_small_frames = 0;
    dev->shape_prog = dev->shape_vert = dev->shape_frag = 0;
    dev->shape_uniform_proj = 0;
    dev->shape_uniform_scale = -1;
    dev->shape_scale = 1.0f;
    /* clipping §4.2: loc'ы становятся недействительными вместе с программами,
     * кэш цепи — вместе с состоянием устройства. */
    dev->uniform_mask_n = dev->uniform_mask_role = dev->uniform_mask_bg = -1;
    dev->uniform_mask_rect = dev->uniform_mask_r = dev->uniform_view_h = -1;
    dev->uniform_mask_tex = dev->uniform_org = -1;
    dev->shape_uniform_mask_n = dev->shape_uniform_mask_role = -1;
    dev->shape_uniform_mask_bg = dev->shape_uniform_mask_rect = -1;
    dev->shape_uniform_mask_r = dev->shape_uniform_mask_tex = -1;
    dev->clip_tex = 0;
    dev->clip_tex_h = 0;
    dev->clip_id = 0;
    dev->clip_floor = 0;
    dev->clip_n = 0;
    dev->clip_role = 0;
    dev->clip_bg_alpha = 1.0f;
    dev->clip_alpha_lock = 0;
    dev->clip_up[0] = dev->clip_up[1] = dev->clip_up[2] = 0xFFFFFFFFu;
    dev->clip_up_floor[0] = dev->clip_up_floor[1] = dev->clip_up_floor[2] = 0xFFFFFFFFu;
    dev->shape_vao = dev->shape_vbo = dev->shape_inst_vbo = 0;
    dev->iso_uniform_proj = dev->iso_uniform_buf = dev->iso_uniform_res = -1;
    dev->iso_uniform_view_h = dev->iso_uniform_bbox = -1;
    dev->iso_uniform_org = dev->iso_uniform_uvoff = -1;
    dev->iso_uniform_mask_n = dev->iso_uniform_mask_role = -1;
    dev->iso_uniform_mask_bg = dev->iso_uniform_mask_rect = -1;
    dev->iso_uniform_mask_r = dev->iso_uniform_mask_tex = -1;
    dev->iso_enabled = 0;
}

/* Создаёт shader program и OpenGL buffers. */
/* GFX-13 (тестовый шов): определение живёт в impl-регионе (один TU на
 * сборку), декларация — в интерфейсной части. */
void *(*nk_sdl3_test_buffer_alloc_hook)(nk_size size) = NULL;

/*
 * GFX-13: собственный аллокатор буферов вывода устройства. Контракт
 * pool.alloc — realloc-подобный: вернуть блок новых size байт со
 * сохранением old содержимым ИЛИ (как nk_malloc) новый malloc-блок, пока
 * old жив: nk_buffer_realloc сам копирует memory.size байт и освобождает
 * old при temp != old. Поэтому здесь именно malloc(old не трогаем) —
 * raw realloc двигал бы блок и освобождал old до копирования (UB).
 * Отказ: превышение технического потолка -> cause=1 (LIMIT), malloc
 * вернул NULL -> cause=2 (OOM); первая установленная в кадре причина
 * сохраняется. cause обнуляется на входе nk_sdl3_render.
 */
static void *nk_sdl3_buf_alloc(nk_handle usr, void *old, nk_size size) {
	struct nk_sdl3_buf_ctx *ctx = (struct nk_sdl3_buf_ctx *)usr.ptr;
	struct nk_sdl3_device *dev = ctx->dev;
	nk_size cap = ctx->cap;
	void *mem;
	(void)old;
	if (!cap)
		cap = ctx->which == 1 ? NK_SDL3_VERTEX_BUFFER_CEILING
		    : ctx->which == 2 ? NK_SDL3_ELEMENT_BUFFER_CEILING
		                      : NK_SDL3_COMMAND_BUFFER_CEILING;
	if (size > cap) {
		if (!dev->fail_cause) dev->fail_cause = 1;
		return 0;
	}
	mem = nk_sdl3_test_buffer_alloc_hook
	    ? nk_sdl3_test_buffer_alloc_hook(size) : malloc((size_t)size);
	if (!mem) { if (!dev->fail_cause) dev->fail_cause = 2; return 0; }
	return mem;
}

static void nk_sdl3_buf_free(nk_handle usr, void *ptr) {
	(void)usr;
	free(ptr);
}

/* Инициализация буфера вывода с потолочным пулом. Начальный размер —
 * NK_BUFFER_DEFAULT_INITIAL_SIZE, как у nk_buffer_init_default (битовая
 * совместимость траектории роста; see comment in nk_sdl3_render upload). */
static void nk_sdl3_buffer_init_capped(struct nk_sdl3_device *dev, struct nk_buffer *b,
                                       struct nk_sdl3_buf_ctx *ctx, int which) {
	struct nk_allocator alloc;
	ctx->dev = dev;
	ctx->which = which;
	ctx->cap = 0;
	alloc.userdata.ptr = ctx;
	alloc.alloc = nk_sdl3_buf_alloc;
	alloc.free = nk_sdl3_buf_free;
	nk_buffer_init(b, &alloc, NK_BUFFER_DEFAULT_INITIAL_SIZE);
}

/* R03 RD-08: эмпирический зонд sRGB-кодирования кадрового буфера. Запрос
 * SDL_GL_FRAMEBUFFER_SRGB_CAPABLE не гарантирует соблюдения драйвером (и
 * WGL, и GLX вправе промолчать), поэтому свойство проверяется той же
 * операцией, которой живёт pipeline: фрагментная запись 0.25 серого при
 * включённом GL_FRAMEBUFFER_SRGB читается обратно. Кодирующий кадровый
 * буфер даёт encode(0.25) ≈ 137, сырой — 64. Ошибка зонда в любую сторону
 * уводит pipeline в корректный фоллбек §5.6 — безопасное направление.
 * Вызывается из nk_sdl3_device_create при свежесозданном контексте; по
 * результату устанавливает GL_FRAMEBUFFER_SRGB на всё время контекста. */
NK_INTERN bool nk_sdl3_probe_srgb_backbuffer(void) {
    static const GLchar *vs =
        NK_SHADER_VERSION
        "void main(){ vec2 p=vec2((gl_VertexID & 1), (gl_VertexID >> 1));"
        "gl_Position=vec4(p*2.0-1.0,0.0,1.0); }\n";
    static const GLchar *fs =
        NK_SHADER_VERSION
        "out vec4 o; void main(){ o=vec4(0.25,0.25,0.25,1.0); }\n";

    GLint old_program = 0, old_vao = 0;
    GLint old_viewport[4] = {0,0,0,0}, old_scissor_box[4] = {0,0,0,0};
    GLboolean old_scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean old_blend = glIsEnabled(GL_BLEND);
    glGetIntegerv(GL_CURRENT_PROGRAM, &old_program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &old_vao);
    glGetIntegerv(GL_VIEWPORT, old_viewport);
    glGetIntegerv(GL_SCISSOR_BOX, old_scissor_box);

    GLuint vert = glCreateShader(GL_VERTEX_SHADER);
    GLuint frag = vert ? glCreateShader(GL_FRAGMENT_SHADER) : 0;
    GLuint prog = frag ? glCreateProgram() : 0;
    bool result = false;
    if (prog) {
        GLint draw_fb = 0;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fb);
        /* Зонд измеряет именно кадровый буфер (свойство pixfmt, а не
         * attachment'ов FBO); привязка не по умолчанию — свойство не
         * определимо, консервативный фоллбек. */
        if (draw_fb == 0) {
            glShaderSource(vert, 1, &vs, NULL);
            glShaderSource(frag, 1, &fs, NULL);
            glCompileShader(vert);
            glCompileShader(frag);
            glAttachShader(prog, vert);
            glAttachShader(prog, frag);
            glLinkProgram(prog);
            GLint ok = GL_FALSE;
            glGetProgramiv(prog, GL_LINK_STATUS, &ok);
            if (ok == GL_TRUE) {
                GLuint vao = 0;
                glGenVertexArrays(1, &vao);
                if (vao) {
                    glDisable(GL_SCISSOR_TEST);
                    glDisable(GL_BLEND);
                    glViewport(0, 0, 1, 1);
                    glUseProgram(prog);
                    glBindVertexArray(vao);
                    glEnable(GL_FRAMEBUFFER_SRGB);
                    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                    GLubyte px[4];
                    glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
                    result = px[0] > 100; /* encode(0.25)≈137 против сырых 64 */
                    glBindVertexArray(old_vao);
                    glDeleteVertexArrays(1, &vao);
                }
            }
        }
        glDetachShader(prog, vert);
        glDetachShader(prog, frag);
    }
    if (vert) glDeleteShader(vert);
    if (frag) glDeleteShader(frag);
    if (prog) glDeleteProgram(prog);
    while (glGetError() != GL_NO_ERROR) {} /* зонд не оставляет ошибок кадру */

    glUseProgram((GLuint)old_program);
    glBindVertexArray((GLuint)old_vao);
    glViewport(old_viewport[0], old_viewport[1], old_viewport[2], old_viewport[3]);
    glScissor(old_scissor_box[0], old_scissor_box[1], old_scissor_box[2], old_scissor_box[3]);
    if (old_blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (old_scissor) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
    /* Итог pipeline: энкод включён только на кодирующем кадровом буфере.
     * В фоллбеке §5.6 кодирование выполняет encode-blit, включение должно
     * быть выключено (иначе запись уже закодированных байтов задвоила бы
     * гамму на sRGB-capable pixfmt при форс-тесте шва). */
    if (result) glEnable(GL_FRAMEBUFFER_SRGB); else glDisable(GL_FRAMEBUFFER_SRGB);
    return result;
}

/* clipping §3.5/§4.2 п.1: единый GLSL-чанк аналитического покрытия. Одна
 * копия формул для обеих фрагментных программ - иначе побитовое совпадение
 * аналитических границ (§3.2) недостижимо. glShaderSource подаётся массивом
 * (версия + чанк + тело), второй копии математики в файле нет.
 *
 * Состав: точная площадь пересечения скруглённого прямоугольника с
 * ПРОИЗВОЛЬНЫМ прямоугольником (area_rb_rect - то же разложение на 5
 * прямоугольников и 4 квадрантных куска диска, что у боевой
 * area_round_box_cover), цепочная площадь маски (min по слоям) и композиция
 * ролей norm (§3.3). area_round_box_cover сохраняет ранние выходы sd < ±0.7072
 * и порядок слагаемых, поэтому interior-путь побитово прежний. */
#define NK_SDL3_CLIP_GLSL_LAYERS "8"

/* D9: слои сверх NK_SDL3_CLIP_MAX_LAYERS бэкенд держит в layer-текстуре
 * (2 texel на слой: (cx,cy,hw,hh) и (r,0,0,0), физические px). До лимита
 * текстура не сэмплируется вовсе — путь ≤8 слоёв побитово прежний. */
static const GLchar *nk_sdl3_cover_glsl =
    "uniform int u_mask_n;\n"
    "uniform int u_mask_role;\n"
    "uniform float u_mask_bg_alpha;\n"
    "uniform sampler2D u_mask_tex;\n"
    "uniform vec4 u_mask_rect[" NK_SDL3_CLIP_GLSL_LAYERS "];\n"
    "uniform float u_mask_r[" NK_SDL3_CLIP_GLSL_LAYERS "];\n"
    "void mask_layer(int i, out vec4 rect, out float rad){\n"
    "   if (i < " NK_SDL3_CLIP_GLSL_LAYERS ") {\n"
    "      rect = u_mask_rect[i];\n"
    "      rad = u_mask_r[i];\n"
    "      return;\n"
    "   }\n"
    "   rect = texelFetch(u_mask_tex, ivec2(0, i - " NK_SDL3_CLIP_GLSL_LAYERS "), 0);\n"
    "   rad = texelFetch(u_mask_tex, ivec2(1, i - " NK_SDL3_CLIP_GLSL_LAYERS "), 0).x;\n"
    "}\n"
    "float sd_round_box(vec2 p, vec2 b, float r){\n"
    "   vec2 q = abs(p) - b + r;\n"
    "   return min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0))) - r;\n"
    "}\n"
    "float rect_rect(float x0, float x1, float y0, float y1, vec2 r0, vec2 r1){\n"
    "   vec2 lo = max(vec2(x0, y0), r0);\n"
    "   vec2 hi = min(vec2(x1, y1), r1);\n"
    "   vec2 e = max(hi - lo, vec2(0.0));\n"
    "   return e.x * e.y;\n"
    "}\n"
    "float disc_g(float z, float r){\n"
    "   return 0.5 * (z * sqrt(max(r * r - z * z, 0.0)) + r * r * asin(clamp(z / r, -1.0, 1.0)));\n"
    "}\n"
    "float p_cap(float z, float cap, float r){\n"
    "   if (cap <= 0.0) return cap * z;\n"
    "   if (cap >= r) return disc_g(z, r);\n"
    "   float ta = sqrt(max(r * r - cap * cap, 0.0));\n"
    "   return cap * min(z, ta) + max(disc_g(z, r) - disc_g(ta, r), 0.0);\n"
    "}\n"
    "float sgn_int(float t0, float t1, float cap, float r){\n"
    "   return p_cap(abs(t1), cap, r) * sign(t1) - p_cap(abs(t0), cap, r) * sign(t0);\n"
    "}\n"
    "float disc_rect(float x0, float x1, float y0, float y1, vec2 C, float r){\n"
    "   float t0 = max(x0 - C.x, -r), t1 = min(x1 - C.x, r);\n"
    "   if (t0 >= t1) return 0.0;\n"
    "   float a = y1 - C.y, b = C.y - y0;\n"
    "   float neg = min(a, b), pos = max(a, b);\n"
    "   if (pos < 0.0) return 0.0;\n"
    "   if (neg < 0.0) {\n"
    "       float sstar = -neg;\n"
    "       if (sstar > pos || sstar >= r) return 0.0;\n"
    "       float zs = sqrt(max(r * r - sstar * sstar, 0.0));\n"
    "       float u0 = max(t0, -zs), u1 = min(t1, zs);\n"
    "       if (u0 >= u1) return 0.0;\n"
    "       t0 = u0; t1 = u1;\n"
    "   }\n"
    "   return sgn_int(t0, t1, a, r) + sgn_int(t0, t1, b, r);\n"
    "}\n"
    /* площадь (прямоугольник x0..x1, y0..y1) ∩ rounded box(b, r) с центром в
     * начале координат; порядок слагаемых совпадает с боевой
     * area_round_box_cover этапа 2, поэтому побитовая идентичность границ
     * (§3.2) сохраняется */
    "float area_rb_rect(float x0, float x1, float y0, float y1, vec2 b, float r){\n"
    "   vec2 ib = max(b - r, vec2(0.0));\n"
    "   float A = rect_rect(x0, x1, y0, y1, -ib, ib);\n"
    "   A += rect_rect(x0, x1, y0, y1, vec2(-b.x, -ib.y), vec2(-ib.x, ib.y));\n"
    "   A += rect_rect(x0, x1, y0, y1, vec2(ib.x, -ib.y), vec2(b.x, ib.y));\n"
    "   A += rect_rect(x0, x1, y0, y1, vec2(-ib.x, -b.y), vec2(ib.x, -ib.y));\n"
    "   A += rect_rect(x0, x1, y0, y1, vec2(-ib.x, ib.y), vec2(ib.x, b.y));\n"
    "   A += disc_rect(max(x0, ib.x), min(x1, b.x), max(y0, ib.y), min(y1, b.y), vec2(ib.x, ib.y), r);\n"
    "   A += disc_rect(max(x0, -b.x), min(x1, -ib.x), max(y0, ib.y), min(y1, b.y), vec2(-ib.x, ib.y), r);\n"
    "   A += disc_rect(max(x0, ib.x), min(x1, b.x), max(y0, -b.y), min(y1, -ib.y), vec2(ib.x, -ib.y), r);\n"
    "   A += disc_rect(max(x0, -b.x), min(x1, -ib.x), max(y0, -b.y), min(y1, -ib.y), vec2(-ib.x, -ib.y), r);\n"
    "   return A;\n"
    "}\n"
    "float area_round_box_cover(vec2 q, vec2 b, float r){\n"
    "   float sd = sd_round_box(q, b, r);\n"
    "   if (sd > 0.7072) return 0.0;\n"
    "   if (sd < -0.7072) return 1.0;\n"
    "   return area_rb_rect(q.x - 0.5, q.x + 0.5, q.y - 0.5, q.y + 0.5, b, r);\n"
    "}\n"
    "float inner_ring_cover(vec2 q, vec2 b, float r, float w){\n"
    "   vec2 bi = b - w * 0.5;\n"
    "   if (bi.x <= 0.0 || bi.y <= 0.0) return 0.0;\n"
    "   return area_round_box_cover(q, bi, max(r - w * 0.5, 0.0));\n"
    "}\n";

/* Вторая половина чанка (слои маски и композиция ролей §3.3). Два массива,
 * а не один: суммарная длина литерала превысила 4095, который ISO C99
 * гарантирует трансляторам, и -Woverlength-strings стал шуметь. */
static const GLchar *nk_sdl3_cover_glsl_chain =
    /* m = min_i area((пиксель ∩ [lo,hi]) ∩ mask_i) §3.4; [lo,hi] = пиксель
     * для base-роли и для main-программы (геометрия примитива ей неизвестна),
     * для shape-потомка - пересечение пикселя с AABB примитива (§3.3.1).
     * (pixel∩AABB) ⊆ pixel, поэтому результат по построению ≤ m. */
    /* Точная площадь [q0,q1] внутри скруглённого слоя L (центр L.xy,
     * полуразмеры L.zw, радиус r). Ранний выход по тому же порогу
     * sd < -0.7072, что у боевой area_round_box_cover, возвращает ровно
     * площадь прямоугольника: для целого пикселя это 1.0 без float-дрейфа,
     * поэтому interior-путь цепи остаётся побитово сегодняшним. */
    "float area_layer_cover(vec2 q0, vec2 q1, vec4 L, float r){\n"
    "   vec2 far = max(abs(q0 - L.xy), abs(q1 - L.xy));\n"
    "   if (sd_round_box(far, L.zw, r) < -0.7072) return (q1.x - q0.x) * (q1.y - q0.y);\n"
    "   return area_rb_rect(q0.x - L.x, q1.x - L.x, q0.y - L.y, q1.y - L.y, L.zw, r);\n"
    "}\n"
    "float chain_area(vec2 p0, vec2 p1, vec2 lo, vec2 hi){\n"
    "   vec2 q0 = max(p0, lo), q1 = min(p1, hi);\n"
    "   float v = 1.0;\n"
    "   if (q0.x >= q1.x || q0.y >= q1.y) return 0.0;\n"
    "   for (int i = 0; i < u_mask_n; ++i) {\n"
    "      vec4 L;\n"
    "      float r;\n"
    "      mask_layer(i, L, r);\n"
    "      v = min(v, area_layer_cover(q0, q1, L, r));\n"
    "   }\n"
    "   return v;\n"
    "}\n"
    /* Композиция ролей norm (§3.3). Возврат: x - покрытие примитива
     * относительно ОБРЕЗАННОЙ области (вызывающий сам применяет C*a, чтобы
     * множители остались в сегодняшнем порядке ассоциации), y - абсолютная
     * alpha выхода. a - альфа примитива, c - его собственное аналитическое
     * покрытие. Ветка (c, a*c) = побитово сегодняшний путь (нет цепи либо
     * interior); роль base (1) пишет a*m, роль clip (2) при непрозрачном
     * фоне цепи - over с обрезанным покрытием (a*cc): ранее нарисованные
     * под потомком цвета сохраняют вклад dst*(1-a*cc); нормировка a*cc/m
     * доводит alpha до 1 на полосе маски (cc=m<1), обнуляет dst-член и
     * проваливает premul-цвет в ноль; полупрозрачный фон - прежняя формула,
     * сохраняющая бленд фона; роль none (0) - обычным
     * over уже обрезанной площадью (clip-only контейнер, C12/C13).
     * Роль base_square (3) - фон группы изолированной композиции в
     * промежуточном буфере: квадрат без маски и без собственного покрытия
     * (полный AABB примитива, включая AA-кайму растеризации). Композит
     * умножит буфер на площадь маски ровно один раз; залитье за границей
     * геометрии убивается нулевой маской за пределами цепи. */
    "vec2 clip_compose(float a, float c, vec2 p0, vec2 p1, vec2 lo, vec2 hi){\n"
    "   float m;\n"
    "   if (u_mask_n <= 0) return (u_mask_role == 3) ? vec2(1.0, a) : vec2(c, a * c);\n"
    "   m = chain_area(p0, p1, p0, p1);\n"
    "   if (m >= 1.0) return vec2(c, a * c);\n"
    "   if (u_mask_role == 1) return vec2(m, a * m);\n"
    "   float cc = min(c, chain_area(p0, p1, lo, hi));\n"
    "   if (u_mask_role == 2) {\n"
    "      float na = (u_mask_bg_alpha >= 1.0)\n"
    "         ? a * cc\n"
    "         : a * cc * (1.0 - u_mask_bg_alpha) / max(1.0 - u_mask_bg_alpha * m, 1e-5);\n"
    "      return vec2(cc, clamp(na, 0.0, 1.0));\n"
    "   }\n"
    "   return vec2(cc, a * cc);\n"
    "}\n";

NK_API bool nk_sdl3_device_create(struct nk_sdl3_device *dev, bool force_linear_fallback) {
    static const GLchar *vertex_shader =
        NK_SHADER_VERSION
        "uniform mat4 ProjMtx;\n"
        "in vec2 Position;\n"
        "in vec2 TexCoord;\n"
        "in vec4 Color;\n"
        "out vec2 Frag_UV;\n"
        "out vec4 Frag_Color;\n"
        "void main() {\n"
        /* Q2: вершина несёт линейный RGB float (R32G32B32A32_FLOAT, 32 байта);
         * декодирование sRGB выполнил writer (nk_srgb_decode_f, двойная
         * точность RD-06) — шейдер передаёт цвет как есть. Альфа линейна. */
        "   Frag_UV = TexCoord;\n"
        "   Frag_Color = Color;\n"
        "   gl_Position = ProjMtx * vec4(Position.xy, 0, 1);\n"
        "}\n";
    /* clipping §3.3/§4.2 п.1: литерал без NK_SHADER_VERSION и без функций
     * покрытия - их приносит общий чанк, glShaderSource склеивает
     * (версия, чанк, тело). Геометрия примитива этой программе неизвестна
     * (батч смешивает виджеты), поэтому lo = hi = пиксель и cc = min(c, m)
     * по §3.3.1; прямоугольные фоны под активной цепью nk_convert переводит
     * в shape-путь, где поправка доступна. Без масок cov = (a*c, a*c) -
     * побитово сегодняшний выход. */
    static const GLchar *fragment_shader =
        "uniform sampler2D Texture;\n"
        "uniform float u_view_h;\n"
        "uniform vec2 u_org;\n"
        "in vec2 Frag_UV;\n"
        "in vec4 Frag_Color;\n"
        "out vec4 Out_Color;\n"
        "void main(){\n"
        /* RD-08 §5.2 п.3: премультипликация в шейдере — выход linear
         * premultiplied, без u8-premul квантования. Атлас R8: swizzle
         * (1,1,1,R) — RGB белый, alpha coverage (линейная величина,
         * декодированию не подлежит). Изображения SRGB8_ALPHA8: RGB
         * декодирован HW на сэмплинге, цвет виджета работает тонированием
         * в линейном свете (§5.4). Blend — GL_ONE, GL_ONE_MINUS_SRC_ALPHA
         * (over-оператор в premul-домене; blend исполняется в линейном
         * свете кодирующего кадрового буфера). */
        "   vec4 tex = texture(Texture, Frag_UV.st);\n"
        "   vec2 pc = vec2(gl_FragCoord.x + u_org.x, u_view_h - gl_FragCoord.y + u_org.y);\n"
        "   vec2 p0 = pc - 0.5, p1 = pc + 0.5;\n"
        "   vec2 cov = clip_compose(Frag_Color.a, tex.a, p0, p1, p0, p1);\n"
        "   Out_Color = vec4(Frag_Color.rgb * tex.rgb * (Frag_Color.a * cov.x), cov.y);\n"
        "}\n";

    GLint status;
    GLint previous_vao = 0, previous_array_buffer = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previous_vao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previous_array_buffer);

    /* Вызывается один раз из nk_sdl3_init на calloc-нулевом устройстве:
     * GL-поля уже нулевые, ctx/win/hooks не затрагиваются. GFX-13: буферы
     * вывода получают потолочный пул вместо default-аллокатора. */
    nk_sdl3_buffer_init_capped(dev, &dev->cmds, &dev->buf_cmd, 0);
    nk_sdl3_buffer_init_capped(dev, &dev->vertices, &dev->buf_vtx, 1);
    nk_sdl3_buffer_init_capped(dev, &dev->elements, &dev->buf_elem, 2);

    dev->prog = glCreateProgram();
    if (!dev->prog) goto fail;

    dev->vert_shdr = glCreateShader(GL_VERTEX_SHADER);
    if (!dev->vert_shdr) goto fail;

    dev->frag_shdr = glCreateShader(GL_FRAGMENT_SHADER);
    if (!dev->frag_shdr) goto fail;

    glShaderSource(dev->vert_shdr, 1, &vertex_shader, NULL);
    glCompileShader(dev->vert_shdr);
    glGetShaderiv(dev->vert_shdr, GL_COMPILE_STATUS, &status);
    if (status != GL_TRUE) goto fail;

    /* (версия, общий чанк покрытий, цепь клип-слоёв, тело) - одной передачей,
     * без second copy; счётчик обязан совпадать с числом элементов массива,
     * иначе тело шейдера молча не попадёт в компиляцию. */
    { const GLchar *frag_src[4] = { NK_SHADER_VERSION, nk_sdl3_cover_glsl, nk_sdl3_cover_glsl_chain, fragment_shader };
      glShaderSource(dev->frag_shdr, 4, frag_src, NULL); }
    glCompileShader(dev->frag_shdr);
    glGetShaderiv(dev->frag_shdr, GL_COMPILE_STATUS, &status);
    if (status != GL_TRUE) goto fail;

    glAttachShader(dev->prog, dev->vert_shdr);
    glAttachShader(dev->prog, dev->frag_shdr);
    glLinkProgram(dev->prog);
    glGetProgramiv(dev->prog, GL_LINK_STATUS, &status);
    if (status != GL_TRUE) goto fail;

    dev->uniform_tex = glGetUniformLocation(dev->prog, "Texture");
    dev->uniform_proj = glGetUniformLocation(dev->prog, "ProjMtx");
    dev->attrib_pos = glGetAttribLocation(dev->prog, "Position");
    dev->attrib_uv = glGetAttribLocation(dev->prog, "TexCoord");
    dev->attrib_col = glGetAttribLocation(dev->prog, "Color");
    /* clipping §4.2 п.2: общий чанк даёт обеим программам u_mask_*;
     * u_view_h нужен только main-программе (переворот gl_FragCoord).
     * Нулевые локации не фатальны: upload просто игнорируется. */
    dev->uniform_mask_n = glGetUniformLocation(dev->prog, "u_mask_n");
    dev->uniform_mask_role = glGetUniformLocation(dev->prog, "u_mask_role");
    dev->uniform_mask_bg = glGetUniformLocation(dev->prog, "u_mask_bg_alpha");
    dev->uniform_mask_rect = glGetUniformLocation(dev->prog, "u_mask_rect");
    dev->uniform_mask_r = glGetUniformLocation(dev->prog, "u_mask_r");
    dev->uniform_mask_tex = glGetUniformLocation(dev->prog, "u_mask_tex");
    dev->uniform_view_h = glGetUniformLocation(dev->prog, "u_view_h");
    /* Регион изоляции: u_org переводит сдвинутый gl_FragCoord обратно в
     * окно, чтобы маски/градиенты оставались в оконных координатах. */
    dev->uniform_org = glGetUniformLocation(dev->prog, "u_org");

    if (dev->uniform_tex < 0 || dev->uniform_proj < 0 || dev->attrib_pos < 0 || dev->attrib_uv < 0 || dev->attrib_col < 0) goto fail;

    GLsizei vs = sizeof(struct nk_sdl3_vertex);
    size_t vp = offsetof(struct nk_sdl3_vertex, position);
    size_t vt = offsetof(struct nk_sdl3_vertex, uv);
    size_t vc = offsetof(struct nk_sdl3_vertex, col);

    glGenBuffers(1, &dev->vbo);
    glGenBuffers(1, &dev->ebo);
    glGenVertexArrays(1, &dev->vao);
    if (!dev->vbo || !dev->ebo || !dev->vao) goto fail;

    glBindVertexArray(dev->vao);
    glBindBuffer(GL_ARRAY_BUFFER, dev->vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, dev->ebo);
    glEnableVertexAttribArray((GLuint)dev->attrib_pos);
    glEnableVertexAttribArray((GLuint)dev->attrib_uv);
    glEnableVertexAttribArray((GLuint)dev->attrib_col);
    glVertexAttribPointer((GLuint)dev->attrib_pos, 2, GL_FLOAT, GL_FALSE, vs, (void*)vp);
    glVertexAttribPointer((GLuint)dev->attrib_uv, 2, GL_FLOAT, GL_FALSE, vs, (void*)vt);
    /* Q2: цветовой атрибут — R32G32B32A32_FLOAT (16 байт), без normalized. */
    glVertexAttribPointer((GLuint)dev->attrib_col, 4, GL_FLOAT, GL_FALSE, vs, (void*)vc);

    glBindVertexArray((GLuint)previous_vao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)previous_array_buffer);

    /* R03 RD-12/13: программа аналитического side-car пути. Координаты
     * инстансов — draw list (логические px), проекция и blend — те же, что у
     * основного пути; coverage повторяет AA-механику тесса (полный цвет на
     * границе, линейная 1-лог.px рампа наружу). */
    {
        static const GLchar *shape_vertex_shader =
            NK_SHADER_VERSION
            "uniform float u_scale;\n"
            "layout(location = 0) in vec2 a_uv;\n"
            "layout(location = 1) in vec4 a_rect;\n"
            "layout(location = 2) in vec4 a_radii;\n"
            "layout(location = 3) in vec4 a_color;\n"
            "layout(location = 4) in vec4 a_params;\n"
            "uniform mat4 ProjMtx;\n"
            "out vec2 v_local;\n"
            "out vec4 v_color;\n"
            "out vec4 v_geom;\n"
            "out float v_op;\n"
            /* clipping §3.3.1: AABB примитива в физ. px (y-вниз). Нужен, чтобы
             * площадь потомка считалась на пикселе, обрезанном собственным
             * прямоугольником: min двух полутонов даёт 0.5 там, где честная
             * площадь 0.25 (C10 = 51 уровень). Значение одинаково во всех
             * вершинах инстанса, интерполяция дрейфа не вносит. */
            "out vec4 v_aabb;\n"
            "void main(){\n"
            /* Квад расширяется на половину толщины кольца + запас 2 физ.px:
             * полоса точного площадного покрытия (до ~0.71 ф.px за границей
             * примитива) обязана попасть в растр; /u_scale переводит запас
             * в лог.px. */
            "   float pad = max(1.0, (a_params.y * 0.5 + 2.0) / u_scale);\n"
            "   vec2 center = a_rect.xy + a_rect.zw * 0.5;\n"
            "   vec2 pos = a_rect.xy - vec2(pad) + a_uv * (a_rect.zw + vec2(pad * 2.0));\n"
            "   v_local = pos - center;\n"
            /* Q2: инстанс несёт линейный RGB float — decode перенесён в writer. */
            "   v_color = a_color;\n"
            "   v_geom = vec4(a_rect.zw * 0.5, a_radii.x, a_params.y);\n"
            "   v_op = a_params.x;\n"
            "   v_aabb = vec4(a_rect.xy, a_rect.xy + a_rect.zw) * u_scale;\n"
            "   gl_Position = ProjMtx * vec4(pos, 0.0, 1.0);\n"
            "}\n";
        static const GLchar *shape_fragment_shader =
            "in vec2 v_local;\n"
            "in vec4 v_color;\n"
            "in vec4 v_geom;\n"
            "in float v_op;\n"
            "in vec4 v_aabb;\n"
            "out vec4 Out_Color;\n"
            "uniform float u_scale;\n"
            /* RD-08 §5.2 п.3: премультипликация в линейном свете, blend
             * GL_ONE/GL_ONE_MINUS_SRC_ALPHA (задан кадровой настройкой).
             * Покрытие — точная площадь пересечения пикселя (физ.px,
             * q = v_local * u_scale) с примитивом: fill — 5 прямоугольных
             * кусков + 4 квадрантных куска диска; кольцо — разность внешней
             * и внутренней фигур; круг/круглое кольцо — disc_rect (интеграл
             * высоты диска по x). Радиус равномерный (форк округляет все
             * четыре угла одинаково). Функции покрытия (sd_round_box,
             * rect_rect, disc_rect, area_round_box_cover, inner_ring_cover)
             * объявлены в общем чанке nk_sdl3_cover_glsl - одна копия
             * математики на обе программы, иначе побитовое совпадение
             * аналитических границ §3.2 недостижимо. */
            "void main(){\n"
            "   float S = u_scale;\n"
            "   vec2 q = v_local * S;\n"
            "   vec2 b = v_geom.xy * S; float r = v_geom.z * S; float w = v_geom.w * S;\n"
            "   float cov = 0.0;\n"
            "   int op = int(v_op + 0.5);\n"
            "   if (op == 1) {\n"
            "       cov = area_round_box_cover(q, b, r);\n"
            "   } else if (op == 2) {\n"
            "       cov = area_round_box_cover(q, b + w * 0.5, r + w * 0.5) - inner_ring_cover(q, b, r, w);\n"
            "   } else if (op == 3) {\n"
            "       cov = disc_rect(q.x - 0.5, q.x + 0.5, q.y - 0.5, q.y + 0.5, vec2(0.0), r);\n"
            "   } else if (op == 4) {\n"
            "       cov = disc_rect(q.x - 0.5, q.x + 0.5, q.y - 0.5, q.y + 0.5, vec2(0.0), r + w * 0.5);\n"
            "       if (r - w * 0.5 > 0.0) cov -= disc_rect(q.x - 0.5, q.x + 0.5, q.y - 0.5, q.y + 0.5, vec2(0.0), r - w * 0.5);\n"
            "   }\n"
            "   cov = clamp(cov, 0.0, 1.0);\n"
            /* q - центр пикселя в физ. px (y-вниз), тот же контур, что у
             * area_round_box_cover (x0 = q.x - 0.5). Без масок ветка возвращает
             * (cov, a*cov) - побитово сегодняшний выход. */
            "   vec2 pc = (v_aabb.xy + v_aabb.zw) * 0.5 + q;\n"
            "   vec2 p0 = pc - 0.5, p1 = pc + 0.5;\n"
            "   vec2 cm = clip_compose(v_color.a, cov, p0, p1, max(p0, v_aabb.xy), min(p1, v_aabb.zw));\n"
            "   Out_Color = vec4(v_color.rgb * v_color.a * cm.x, cm.y);\n"
            "}\n";
        static const GLfloat shape_quad[8] = {
            0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f
        };

        dev->shape_prog = glCreateProgram();
        if (!dev->shape_prog) goto fail;
        dev->shape_vert = glCreateShader(GL_VERTEX_SHADER);
        dev->shape_frag = glCreateShader(GL_FRAGMENT_SHADER);
        if (!dev->shape_vert || !dev->shape_frag) goto fail;
        glShaderSource(dev->shape_vert, 1, &shape_vertex_shader, NULL);
        glCompileShader(dev->shape_vert);
        glGetShaderiv(dev->shape_vert, GL_COMPILE_STATUS, &status);
        if (status != GL_TRUE) goto fail;
        { const GLchar *frag_src[4] = { NK_SHADER_VERSION, nk_sdl3_cover_glsl, nk_sdl3_cover_glsl_chain, shape_fragment_shader };
          glShaderSource(dev->shape_frag, 4, frag_src, NULL); }
        glCompileShader(dev->shape_frag);
        glGetShaderiv(dev->shape_frag, GL_COMPILE_STATUS, &status);
        if (status != GL_TRUE) goto fail;
        glAttachShader(dev->shape_prog, dev->shape_vert);
        glAttachShader(dev->shape_prog, dev->shape_frag);
        glLinkProgram(dev->shape_prog);
        glGetProgramiv(dev->shape_prog, GL_LINK_STATUS, &status);
        if (status != GL_TRUE) goto fail;
        dev->shape_uniform_proj = glGetUniformLocation(dev->shape_prog, "ProjMtx");
        if (dev->shape_uniform_proj < 0) goto fail;
        dev->shape_uniform_scale = glGetUniformLocation(dev->shape_prog, "u_scale");
        /* clipping §4.2 п.2: нулевые локации не фатальны - upload просто
         * игнорируется, а clip_n остаётся 0, пока резолвер не вернёт слои. */
        dev->shape_uniform_mask_n = glGetUniformLocation(dev->shape_prog, "u_mask_n");
        dev->shape_uniform_mask_role = glGetUniformLocation(dev->shape_prog, "u_mask_role");
        dev->shape_uniform_mask_bg = glGetUniformLocation(dev->shape_prog, "u_mask_bg_alpha");
        dev->shape_uniform_mask_rect = glGetUniformLocation(dev->shape_prog, "u_mask_rect");
        dev->shape_uniform_mask_r = glGetUniformLocation(dev->shape_prog, "u_mask_r");
        dev->shape_uniform_mask_tex = glGetUniformLocation(dev->shape_prog, "u_mask_tex");

        glGenBuffers(1, &dev->shape_vbo);
        glGenBuffers(1, &dev->shape_inst_vbo);
        glGenVertexArrays(1, &dev->shape_vao);
        if (!dev->shape_vbo || !dev->shape_inst_vbo || !dev->shape_vao) goto fail;

        glBindVertexArray(dev->shape_vao);
        glBindBuffer(GL_ARRAY_BUFFER, dev->shape_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(shape_quad), shape_quad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (void *)0);
        /* Инстанс-payload 64 Б: rect/radii/color/params по 16 Б. */
        glBindBuffer(GL_ARRAY_BUFFER, dev->shape_inst_vbo);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 64, (void *)0);
        glVertexAttribDivisor(1, 1);
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 64, (void *)16);
        glVertexAttribDivisor(2, 1);
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 64, (void *)32);
        glVertexAttribDivisor(3, 1);
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, 64, (void *)48);
        glVertexAttribDivisor(4, 1);

        glBindVertexArray((GLuint)previous_vao);
        glBindBuffer(GL_ARRAY_BUFFER, (GLuint)previous_array_buffer);
    }

    /* Изолированная композиция: композитная программа. Квад покрывает bbox
     * группы (лог. px, общий ortho кадра); буфер читается точными текселями
     * (NEAREST, gl_FragCoord/u_res), маска — та же аналитическая цепь
     * chain_area из общего чанка: композит и содержимое считают маску одной
     * математикой. Выход — premul-умножение на площадь маски ровно один раз. */
    {
        static const GLchar *iso_vertex_shader =
            NK_SHADER_VERSION
            "uniform mat4 ProjMtx;\n"
            "uniform vec4 u_bbox;\n"
            "layout(location = 0) in vec2 a_uv;\n"
            "void main(){\n"
            "   vec2 pos = u_bbox.xy + a_uv * u_bbox.zw;\n"
            "   gl_Position = ProjMtx * vec4(pos, 0.0, 1.0);\n"
            "}\n";
        static const GLchar *iso_fragment_shader =
            "uniform sampler2D u_buf;\n"
            "uniform vec2 u_res;\n"
            "uniform float u_view_h;\n"
            "uniform vec2 u_org;\n"
            "uniform vec2 u_uvoff;\n"
            "out vec4 Out_Color;\n"
            "void main(){\n"
            /* u_uvoff = origin цели - origin содержимого (gl-координаты
             * framebuffer): регион читается теми же текселями, что записан,
             * при совпадении цели и региона сдвиг нулевой. */
            "   vec4 buf = texture(u_buf, (gl_FragCoord.xy + u_uvoff) / u_res);\n"
            "   vec2 pc = vec2(gl_FragCoord.x + u_org.x, u_view_h - gl_FragCoord.y + u_org.y);\n"
            "   float m = chain_area(pc - 0.5, pc + 0.5, pc - 0.5, pc + 0.5);\n"
            "   Out_Color = vec4(buf.rgb * m, buf.a * m);\n"
            "}\n";
        static const GLfloat iso_quad[8] = { 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f };

        dev->iso_prog = glCreateProgram();
        if (!dev->iso_prog) goto fail;
        dev->iso_vert = glCreateShader(GL_VERTEX_SHADER);
        dev->iso_frag = glCreateShader(GL_FRAGMENT_SHADER);
        if (!dev->iso_vert || !dev->iso_frag) goto fail;
        glShaderSource(dev->iso_vert, 1, &iso_vertex_shader, NULL);
        glCompileShader(dev->iso_vert);
        glGetShaderiv(dev->iso_vert, GL_COMPILE_STATUS, &status);
        if (status != GL_TRUE) goto fail;
        { const GLchar *frag_src[4] = { NK_SHADER_VERSION, nk_sdl3_cover_glsl, nk_sdl3_cover_glsl_chain, iso_fragment_shader };
          glShaderSource(dev->iso_frag, 4, frag_src, NULL); }
        glCompileShader(dev->iso_frag);
        glGetShaderiv(dev->iso_frag, GL_COMPILE_STATUS, &status);
        if (status != GL_TRUE) goto fail;
        glAttachShader(dev->iso_prog, dev->iso_vert);
        glAttachShader(dev->iso_prog, dev->iso_frag);
        glLinkProgram(dev->iso_prog);
        glGetProgramiv(dev->iso_prog, GL_LINK_STATUS, &status);
        if (status != GL_TRUE) goto fail;
        dev->iso_uniform_proj = glGetUniformLocation(dev->iso_prog, "ProjMtx");
        dev->iso_uniform_bbox = glGetUniformLocation(dev->iso_prog, "u_bbox");
        dev->iso_uniform_buf = glGetUniformLocation(dev->iso_prog, "u_buf");
        dev->iso_uniform_res = glGetUniformLocation(dev->iso_prog, "u_res");
        dev->iso_uniform_view_h = glGetUniformLocation(dev->iso_prog, "u_view_h");
        dev->iso_uniform_org = glGetUniformLocation(dev->iso_prog, "u_org");
        dev->iso_uniform_uvoff = glGetUniformLocation(dev->iso_prog, "u_uvoff");
        dev->iso_uniform_mask_n = glGetUniformLocation(dev->iso_prog, "u_mask_n");
        dev->iso_uniform_mask_role = glGetUniformLocation(dev->iso_prog, "u_mask_role");
        dev->iso_uniform_mask_bg = glGetUniformLocation(dev->iso_prog, "u_mask_bg_alpha");
        dev->iso_uniform_mask_rect = glGetUniformLocation(dev->iso_prog, "u_mask_rect");
        dev->iso_uniform_mask_r = glGetUniformLocation(dev->iso_prog, "u_mask_r");
        dev->iso_uniform_mask_tex = glGetUniformLocation(dev->iso_prog, "u_mask_tex");
        if (dev->iso_uniform_proj < 0 || dev->iso_uniform_bbox < 0 ||
            dev->iso_uniform_buf < 0 || dev->iso_uniform_res < 0 ||
            dev->iso_uniform_view_h < 0 || dev->iso_uniform_org < 0 ||
            dev->iso_uniform_uvoff < 0) goto fail;
        /* Сэмплеры фиксируются на блоках: буфер — 0, слои цепи — 1. */
        glUseProgram(dev->iso_prog);
        glUniform1i(dev->iso_uniform_buf, 0);
        if (dev->iso_uniform_mask_tex >= 0) glUniform1i(dev->iso_uniform_mask_tex, 1);
        glUseProgram(dev->prog);

        glGenBuffers(1, &dev->iso_vbo);
        glGenVertexArrays(1, &dev->iso_vao);
        if (!dev->iso_vbo || !dev->iso_vao) goto fail;
        glBindVertexArray(dev->iso_vao);
        glBindBuffer(GL_ARRAY_BUFFER, dev->iso_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(iso_quad), iso_quad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (void *)0);
        glBindVertexArray((GLuint)previous_vao);
        glBindBuffer(GL_ARRAY_BUFFER, (GLuint)previous_array_buffer);
    }

    /* R03 RD-08 §5.2: выбор режима цветового pipeline. Зонд запускается на
     * текущем контексте устройства (свежесозданном, кадровый буфер 0);
     * неудача зонда (отказ компиляции/линковки) уводит в фоллбек §5.6 —
     * безопасное направление. */
    dev->srgb_backbuffer = force_linear_fallback ? false : nk_sdl3_probe_srgb_backbuffer();

    /* Q8: парные тайм-кверы. Отказ создания (NULL-имя) не валидный сбой
     * устройства — метрики недоступны (stats_enabled=false), кадр рисуется. */
    glGenQueries(2, dev->stats_queries);
    dev->stats_enabled = dev->stats_queries[0] != 0 && dev->stats_queries[1] != 0;
    if (!dev->stats_enabled) dev->stats_queries[0] = dev->stats_queries[1] = 0;
    dev->stats_query_active = false;
    dev->stats_ever_started = false;
    dev->stats_frame_parity = 0;
    dev->stats_live.gpu_frame_ns = 0;
    dev->stats_live.draw_calls = 0;
    dev->stats_live.upload_bytes = 0;
    dev->stats_live.vertices = 0;

    /* D9: layer-текстура создаётся сразу (2x1, нулевая) — сэмплер всегда
     * указывает на полный текстурный объект, даже когда цепь не превышает
     * uniform-лимита и texelFetch недостижим. */
    glGenTextures(1, &dev->clip_tex);
    if (!dev->clip_tex) goto fail;
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, dev->clip_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    {
        /* 2 пикселя × RGBA × float = 8 элементов; меньше — драйвер читает
         * за границу (ASan global-buffer-overflow на glTexImage2D). */
        static const GLfloat zero[8] = {0.0f, 0.0f, 0.0f, 0.0f,
                                        0.0f, 0.0f, 0.0f, 0.0f};
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 2, 1, 0, GL_RGBA, GL_FLOAT, zero);
    }
    glActiveTexture(GL_TEXTURE0);
    dev->clip_tex_h = 1;
    return true;

fail:
    glBindVertexArray((GLuint)previous_vao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)previous_array_buffer);
    nk_sdl3_device_destroy(dev);
    return false;
}

/*
 * Создаёт новую OpenGL texture для font atlas.
 *
 * Существующая active texture здесь не изменяется. Это необходимо для
 * transactional rebuild: новая texture становится active только после
 * успешного завершения staging atlas.
 */
NK_INTERN GLuint nk_sdl3_device_create_atlas_texture(const void *image, int width, int height) {
    if (!image || width <= 0 || height <= 0) return 0;

    GLint max_texture_size = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture_size);
    if (max_texture_size <= 0 || width > max_texture_size || height > max_texture_size) return 0;

    GLint old_active_texture = 0, old_texture = 0;
    struct nk_sdl3_unpack_state unpack;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &old_active_texture);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &old_texture);
    nk_sdl3_unpack_begin(&unpack);

    GLuint texture = 0;
    glGenTextures(1, &texture);
    bool success = texture != 0 && texture <= INT32_MAX;
    if (success) {
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        /* B08: монохромный атлас GL_R8 - 1 байт на пиксель вместо 4.
         * Шейдер семплирует полный RGBA; swizzle (1,1,1,R) восстанавливает
         * прежний вид запечки RGBA32 (белые пиксели, покрытие в альфе),
         * поэтому результат текстурирования бит-в-бит совпадает. */
        const GLint swizzle_mask[4] = { GL_ONE, GL_ONE, GL_ONE, GL_RED };
        glTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_RGBA, swizzle_mask);
        while (glGetError() != GL_NO_ERROR) {} /* Отделяем ошибки предшествующих операций. */
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, (GLsizei)width, (GLsizei)height, 0, GL_RED, GL_UNSIGNED_BYTE, image);
        success = glGetError() == GL_NO_ERROR;
    }

    nk_sdl3_unpack_end(&unpack);
    glBindTexture(GL_TEXTURE_2D, (GLuint)old_texture);
    glActiveTexture((GLenum)old_active_texture);
    if (!success) { if (texture) glDeleteTextures(1, &texture); return 0; }
    return texture;
}

/*
 * Освобождает один font slot.
 */
NK_INTERN void nk_sdl3_font_slot_clear(struct nk_sdl3_font_slot *slot) {
    if (!slot) return;
    if (slot->initialized) nk_font_atlas_clear(&slot->atlas);
    if (slot->texture) glDeleteTextures(1, &slot->texture);
    memset(slot, 0, sizeof(*slot));
}

/* clipping §4.2 п.3: маска целиком живёт в состоянии устройства. Разрешение
 * id - один вызов резолвера на смену id; загрузка uniform'ов - одна на пару
 * (программа, id); blend-замок alpha - одна на смену режима. Слои приходят от
 * Forma в координатах draw list, уже снапнутые публичной обёрткой форка к той
 * же сетке, что и растеризация, поэтому здесь остаётся только перевод в
 * физические пиксели тем же множителем, что и у геометрии. */
NK_INTERN void nk_sdl3_clip_state_reset(struct nk_sdl3_device *dev) {
    dev->clip_id = 0;
    dev->clip_floor = 0;
    dev->clip_n = 0;
    dev->clip_role = 0;
    dev->clip_bg_alpha = 1.0f;
    dev->clip_alpha_lock = 0;
    dev->clip_up[0] = dev->clip_up[1] = dev->clip_up[2] = 0xFFFFFFFFu;
    dev->clip_up_floor[0] = dev->clip_up_floor[1] = dev->clip_up_floor[2] = 0xFFFFFFFFu;
}

/* D9: слои сверх uniform-лимита — в layer-текстуру (физические px, те же
 * значения, что у uniform-слоёв). texel (0,i) = (cx,cy,hw,hh),
 * texel (1,i) = (r,0,0,0). Текстура привязана к блоку 1 постоянно; активным
 * по выходе остаётся блок 0 (draw-цикл биндит атлас на блоке 0). */
NK_INTERN void nk_sdl3_clip_tex_upload(struct nk_sdl3_device *dev,
                                       const struct nk_sdl3_clip_layer *lay, size_t n, float scale) {
    size_t i;
    if ((size_t)dev->clip_tex_h < n) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, dev->clip_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 2, (GLsizei)n, 0, GL_RGBA, GL_FLOAT, NULL);
        dev->clip_tex_h = (int)n;
        glActiveTexture(GL_TEXTURE0);
    }
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, dev->clip_tex);
    for (i = 0; i < n; ++i) {
        GLfloat rect_tex[4], radius_tex[4];
        rect_tex[0] = (lay[i].x + lay[i].w * 0.5f) * scale;
        rect_tex[1] = (lay[i].y + lay[i].h * 0.5f) * scale;
        rect_tex[2] = lay[i].w * 0.5f * scale;
        rect_tex[3] = lay[i].h * 0.5f * scale;
        radius_tex[0] = lay[i].radius * scale;
        radius_tex[1] = radius_tex[2] = radius_tex[3] = 0.0f;
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, (GLint)i, 1, 1, GL_RGBA, GL_FLOAT, rect_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 1, (GLint)i, 1, 1, GL_RGBA, GL_FLOAT, radius_tex);
    }
    glActiveTexture(GL_TEXTURE0);
}

NK_INTERN void nk_sdl3_clip_resolve(struct nk_sdl3_device *dev, unsigned int id, float scale) {
    unsigned int floor = dev->iso_cur_floor;
    if (id == dev->clip_id && floor == dev->clip_floor) return;
    dev->clip_id = id;
    dev->clip_floor = floor;
    dev->clip_n = 0;
    dev->clip_role = 0;
    dev->clip_bg_alpha = 1.0f;
    if (!id || !dev->hooks.clip_resolve) return;
    {
        const struct FormaClipLayer *layers = NULL;
        size_t n = 0, i, fast;
        unsigned int role = NK_SDL3_CLIP_ROLE_NONE;
        float bg = 1.0f;
        bool ok;
        if (floor && dev->hooks.clip_resolve_scoped)
            ok = dev->hooks.clip_resolve_scoped(dev->hooks.userdata, id, floor,
                                                &layers, &n, &role, &bg);
        else
            ok = dev->hooks.clip_resolve(dev->hooks.userdata, id, &layers, &n, &role, &bg);
        if (!ok) return;
        /* Роль/фон фиксируются и при пустой цепи: роль 3 (base_square) несёт
         * именно их, слоёв у неё нет. */
        dev->clip_role = (int)role;
        dev->clip_bg_alpha = (bg < 0.0f) ? 0.0f : ((bg > 1.0f) ? 1.0f : bg);
        if (n == 0 || !layers) return;
        /* Раскладка FormaClipLayer совпадает с nk_sdl3_clip_layer (проверка
         * в тесте обхода цепи): доступ к полям - через собственный полный
         * тип. Запись в массив делает только resolver Forma-стороны, чтение
         * - здесь (разные TU, IPO не интегрирован). */
        const struct nk_sdl3_clip_layer *lay = (const struct nk_sdl3_clip_layer *)layers;
        fast = n < (size_t)NK_SDL3_CLIP_MAX_LAYERS ? n : (size_t)NK_SDL3_CLIP_MAX_LAYERS;
        for (i = 0; i < fast; ++i) {
            dev->clip_rect[i][0] = (lay[i].x + lay[i].w * 0.5f) * scale;
            dev->clip_rect[i][1] = (lay[i].y + lay[i].h * 0.5f) * scale;
            dev->clip_rect[i][2] = lay[i].w * 0.5f * scale;
            dev->clip_rect[i][3] = lay[i].h * 0.5f * scale;
            dev->clip_r[i] = lay[i].radius * scale;
        }
        if (n > (size_t)NK_SDL3_CLIP_MAX_LAYERS)
            nk_sdl3_clip_tex_upload(dev, lay, n, scale);
        dev->clip_n = (int)n;
    }
}

/* target: 0 - main-программа, 1 - аналитический side-car (без u_view_h,
 * координаты приходят через v_aabb), 2 - композитная программа изолированной
 * композиции. */
NK_INTERN void nk_sdl3_clip_upload(struct nk_sdl3_device *dev, int target) {
    GLint loc_n, loc_role, loc_bg, loc_rect, loc_r, loc_tex;
    if (target == 1) {
        loc_n = dev->shape_uniform_mask_n;
        loc_role = dev->shape_uniform_mask_role;
        loc_bg = dev->shape_uniform_mask_bg;
        loc_rect = dev->shape_uniform_mask_rect;
        loc_r = dev->shape_uniform_mask_r;
        loc_tex = dev->shape_uniform_mask_tex;
    } else if (target == 2) {
        loc_n = dev->iso_uniform_mask_n;
        loc_role = dev->iso_uniform_mask_role;
        loc_bg = dev->iso_uniform_mask_bg;
        loc_rect = dev->iso_uniform_mask_rect;
        loc_r = dev->iso_uniform_mask_r;
        loc_tex = dev->iso_uniform_mask_tex;
    } else {
        loc_n = dev->uniform_mask_n;
        loc_role = dev->uniform_mask_role;
        loc_bg = dev->uniform_mask_bg;
        loc_rect = dev->uniform_mask_rect;
        loc_r = dev->uniform_mask_r;
        loc_tex = dev->uniform_mask_tex;
    }
    int fast = dev->clip_n < NK_SDL3_CLIP_MAX_LAYERS ? dev->clip_n : NK_SDL3_CLIP_MAX_LAYERS;
    if (loc_n < 0) return;
    glUniform1i(loc_n, dev->clip_n);
    if (loc_role >= 0) glUniform1i(loc_role, dev->clip_role);
    if (loc_bg >= 0) glUniform1f(loc_bg, dev->clip_bg_alpha);
    /* Сэмплер слоя-текстуры живёт на блоке 1 (uniform-состояние программы). */
    if (loc_tex >= 0) glUniform1i(loc_tex, 1);
    if (dev->clip_n <= 0) return;
    /* В uniform-массив кладутся только слои быстрого пути; сверхлиммитные
     * живут в layer-текстуре (u_mask_n — полное число слоёв). */
    if (loc_rect >= 0 && fast > 0) glUniform4fv(loc_rect, fast, &dev->clip_rect[0][0]);
    if (loc_r >= 0 && fast > 0) glUniform1fv(loc_r, fast, dev->clip_r);
}

/* §3.3 п.2: каналом alpha у обрезанной области владеет база. Потомок при
 * глухом фоне (a_bg >= 1) не должен дописывать alpha - иначе полоса получает
 * просвет (C1: 25.8 уровня). При полупрозрачной базе alpha-ветка norm_bgfix
 * даёт честный прирост, поэтому штатная кадровая пара сохраняется. */
NK_INTERN void nk_sdl3_clip_blend(struct nk_sdl3_device *dev, unsigned int want) {
    if (dev->clip_alpha_lock == want) return;
    dev->clip_alpha_lock = want;
    if (want)
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    else
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

/* target: 0 main, 1 shape (см. nk_sdl3_clip_upload). */
NK_INTERN void nk_sdl3_clip_apply(struct nk_sdl3_device *dev, unsigned int id, int target, float scale) {
    unsigned int lock;
    nk_sdl3_clip_resolve(dev, id, scale);
    if (dev->clip_up[target] != dev->clip_id || dev->clip_up_floor[target] != dev->clip_floor) {
        dev->clip_up[target] = dev->clip_id;
        dev->clip_up_floor[target] = dev->clip_floor;
        nk_sdl3_clip_upload(dev, target);
    }
    lock = (dev->clip_n > 0 && dev->clip_role == (int)NK_SDL3_CLIP_ROLE_CLIP &&
            dev->clip_bg_alpha >= 1.0f) ? 1u : 0u;
    nk_sdl3_clip_blend(dev, lock);
}

/*
 * Региональные поверхности изоляции (IA-01, IA-02, IA-23, IA-24).
 *
 * Один регион на кадр: объединение bbox всех изолированных проходов,
 * выровненное наружу по сетке NK_SDL3_ISO_GRAIN и расширенное до размера
 * выделенных поверхностей. Растеризация внутри региона — это растеризация
 * окна со СДВИНУТЫМ началом отсчёта: viewport (-x, -fb_y, W, H) сохраняет
 * масштаб и все арифметические операции над координатами побитовыми, поэтому
 * u_view_h/u_org переводят gl_FragCoord обратно в оконные координаты и данные
 * команд (вершины, маски, scissor-клипы) не переводятся вовсе.
 */
NK_INTERN struct nk_sdl3_iso_region nk_sdl3_frame_window(int win_w, int win_h) {
    struct nk_sdl3_iso_region f;
    f.on = 0;
    f.x = f.y = 0;
    f.w = win_w;
    f.h = win_h;
    f.fb_y = 0;
    return f;
}

/* Текущая цель растеризации: регион открытого прохода либо окно. */
NK_INTERN struct nk_sdl3_iso_region nk_sdl3_frame_current(const struct nk_sdl3_device *dev,
                                                          int win_w, int win_h) {
    if (dev->iso_frame_on && dev->iso_rgn.on) return dev->iso_rgn;
    return nk_sdl3_frame_window(win_w, win_h);
}

NK_INTERN void nk_sdl3_frame_viewport(const struct nk_sdl3_iso_region *f,
                                      int win_w, int win_h) {
    if (f->on) glViewport(-f->x, -f->fb_y, win_w, win_h);
    else glViewport(0, 0, win_w, win_h);
}

/* Прямоугольник клипа кадра (левый верх, физ. px, y-вниз) -> scissor цели
 * (bottom-up). Для окна формула совпадает с прежней побитово. */
NK_INTERN void nk_sdl3_frame_scissor(const struct nk_sdl3_iso_region *f, int win_h,
                                     int left, int top, int right, int bottom) {
    const int dx = f->on ? f->x : 0;
    const int dy = f->on ? f->fb_y : 0;
    glScissor(left - dx, win_h - bottom - dy, right - left, bottom - top);
}

/* Scissor текущей цели растеризации (регион открытого прохода либо окно). */
NK_INTERN void nk_sdl3_iso_scissor(const struct nk_sdl3_device *dev, int display_height,
                                   int left, int top, int right, int bottom) {
    const int on = (dev->iso_frame_on && dev->iso_rgn.on);
    const int dx = on ? dev->iso_rgn.x : 0;
    const int dy = on ? dev->iso_rgn.fb_y : 0;
    glScissor(left - dx, display_height - bottom - dy, right - left, bottom - top);
}

/* Uniform-состояние main-программы для цели f (loc'ы нулевые не фатальны:
 * без u_org регион недоступен, см. nk_sdl3_iso_region_plan). */
NK_INTERN void nk_sdl3_frame_uniforms(struct nk_sdl3_device *dev,
                                      const struct nk_sdl3_iso_region *f) {
    if (dev->uniform_view_h >= 0)
        glUniform1f(dev->uniform_view_h, (GLfloat)f->h);
    if (dev->uniform_org >= 0)
        glUniform2f(dev->uniform_org, (GLfloat)f->x, (GLfloat)f->y);
}

/* Конвертирует command queue Nuklear и рисует её через OpenGL.
 * GFX-13: false = кадр не эмитирован целиком (см. декларацию); буферы после
 * отказа сохраняют согласованное состояние (очистка в clear-ветке штатная),
 * следующий кадр повторяет конвертацию с нуля — восстановление прозрачно. */
/* R03 RD-13: сброс накопленного shape-батча в поток. Инстансы лежат в
 * shape_scratch (16 float/примитив = 64 Б); батч рисуется одним
 * glDrawArraysInstanced с scissor'ом батча, затем основное состояние
 * (program/VAO/ARRAY_BUFFER) возвращается — регулярный путь привязывает их
 * один раз до цикла и не ожидает подмены между draw. */
NK_INTERN void nk_sdl3_shape_flush(struct nk_sdl3_device *dev, GLfloat (*ortho)[4],
                                   int count, int left, int top, int right, int bottom,
                                   unsigned int shape_id, int display_height) {
    if (!count) return;
    glUseProgram(dev->shape_prog);
    glUniformMatrix4fv(dev->shape_uniform_proj, 1, GL_FALSE, &ortho[0][0]);
    glUniform1f(dev->shape_uniform_scale, dev->shape_scale);
    /* Батч однороден по clip_shape_id (предикат разбиения), поэтому маска —
     * uniform состояния программы, а не атрибут инстанса. */
    nk_sdl3_clip_apply(dev, shape_id, 1, dev->shape_scale);
    glBindVertexArray(dev->shape_vao);
    glBindBuffer(GL_ARRAY_BUFFER, dev->shape_inst_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)count * 64),
        dev->shape_scratch, GL_STREAM_DRAW);
    nk_sdl3_iso_scissor(dev, display_height, left, top, right, bottom);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)count);
    dev->stats_live.draw_calls++;
    glUseProgram(dev->prog);
    glBindVertexArray(dev->vao);
    glBindBuffer(GL_ARRAY_BUFFER, dev->vbo);
}

/*
 * Изолированная композиция clip-групп (исследовательский протокол 2026-12-24,
 * фазы 0-1): группа с собственным фоном и >= 2 draw-командами в поддереве
 * рисуется в RGBA16F-пул своего уровня вложенности, композит возвращается в
 * цель родительского контекста одним quad'ом с умножением на площадь маски
 * цепи. Маска применяется к содержимому РОВНО ОДИН РАЗ: резолвы внутри
 * прохода ограничены «этажом» группы (floor_slot), композит резолвит цепь с
 * этажом родителя. Устраняет квадрат покрытия на рёбрах flush-потомков
 * (K1-K10 модели: худший случай владельца 55.49 -> 2.40 уровня 8-бит).
 *
 * Группа остаётся прямой (полный путь D9) при: bgless/сgpu-only фоне
 * (bg_alpha = 0), одной draw-команде в поддереве, отказе пула/скретчей,
 * отсутствии scoped-хуков, FORMA_TEST_CLIP_ISOLATE=0. Потолка глубины нет:
 * поверхность уровня создаётся при открытии прохода (IA-23).
 * Отказ любого звена деградирует в штатный однопроходный рендер —
 * корректность не теряется, уходит только выгода нормировки. Отказ
 * выделения — транзитный: на следующий кадр попытка повторяется.
 *
 * Предскан (два прохода по командам, CPU): проход 1 собирает группы в список
 * (стек слотов), считает draw-команды поддерева, решает изоляцию по
 * scoped-резолву собственного BASE-id (роль 3 моста = свой bg); уровни
 * назначаются подъёмом по списку (родители раньше детей). Проход 2 эмитит
 * план проходов (порядок открытия) и маркеры open/close по индексу команды.
 * Закрытие группы в потоке — первая команда с id ниже её слота (restore-
 * scissor group_end) или сброс цепи (id 0); хвост кадра закрывает остаток.
 */

#define NK_SDL3_ISO_SCAN_STACK 64

struct nk_sdl3_iso_group {
    int parent;              /* индекс в списке, -1 = корень */
    unsigned int slot;
    unsigned int mask_id;    /* BASE-id фона группы */
    int start_i;             /* индекс открывающей BASE-команды */
    int close_i;             /* индекс команды, закрывшей группу */
    int draws;               /* draw-команды поддерева (включая вложенные группы) */
    float bbox[4];           /* логические px: x, y, w, h — объединение геометрии */
    float bg_alpha;          /* собственный фон (0 = bgless) */
    int decided;             /* bg > 0 && draws >= 2 */
    int ctx;                 /* уровень прохода окружающего контекста */
    int level;               /* назначенный уровень (ctx + 1) */
    int isolated;            /* decided; потолка глубины нет (IA-23) */
};


/* Размер поверхностей меняется — имена уровней сбрасываются, аллокация
 * ленивая (следующее открытие прохода создаст нужный уровень). */
NK_INTERN void nk_sdl3_iso_pool_reset(struct nk_sdl3_device *dev, int w, int h) {
    int i;
    for (i = 0; i < dev->iso_pool.cap; i++) {
        if (dev->iso_pool.fbo[i]) { glDeleteFramebuffers(1, &dev->iso_pool.fbo[i]); dev->iso_pool.fbo[i] = 0; }
        if (dev->iso_pool.tex[i]) { glDeleteTextures(1, &dev->iso_pool.tex[i]); dev->iso_pool.tex[i] = 0; }
    }
    dev->iso_pool.w = w;
    dev->iso_pool.h = h;
}

/* Ёмкость массива имён уровней: растёт по требованию, новые слоты нулевые. */
NK_INTERN bool nk_sdl3_iso_pool_reserve(struct nk_sdl3_device *dev, int cap) {
    if (cap <= dev->iso_pool.cap) return true;
    {
        int ncap = dev->iso_pool.cap ? dev->iso_pool.cap : NK_SDL3_ISO_LEVEL_INIT;
        GLuint *nt, *nf;
        while (ncap < cap) ncap *= 2;
        nt = (GLuint *)realloc(dev->iso_pool.tex, (size_t)ncap * sizeof(GLuint));
        if (!nt) return false;
        dev->iso_pool.tex = nt;
        nf = (GLuint *)realloc(dev->iso_pool.fbo, (size_t)ncap * sizeof(GLuint));
        if (!nf) return false;
        dev->iso_pool.fbo = nf;
        {
            int i;
            for (i = dev->iso_pool.cap; i < ncap; i++) {
                dev->iso_pool.tex[i] = 0;
                dev->iso_pool.fbo[i] = 0;
            }
        }
        dev->iso_pool.cap = ncap;
        return true;
    }
}

/*
 * Поверхность уровня `level` (1-based): RGBA16F, NEAREST (композит читает
 * точные тексели), размер = регион кадра. Создаётся при первом открытии
 * прохода уровня — глубина вложенности больше не ограничена сверху и
 * неиспользованные уровни не аллоцируются. Отказ выделения транзитный:
 * поверхность остаётся несозданной, проход в этом кадре рисуется прямым
 * путём, в следующем кадре попытка повторяется (latch отсутствует).
 */
NK_INTERN bool nk_sdl3_iso_pool_level(struct nk_sdl3_device *dev, int w, int h, int level) {
    GLuint tex = 0, fbo = 0;
    if (level < 1) return false;
    if (w <= 0 || h <= 0) return false;
    if (dev->iso_pool.w != w || dev->iso_pool.h != h)
        nk_sdl3_iso_pool_reset(dev, w, h);
    if (dev->iso_fail_inject > 0) { dev->iso_fail_inject--; dev->iso_alloc_fails++; return false; }
    if (!nk_sdl3_iso_pool_reserve(dev, level)) { dev->iso_alloc_fails++; return false; }
    if (dev->iso_pool.tex[level - 1] && dev->iso_pool.fbo[level - 1]) return true;
    glGenTextures(1, &tex);
    if (!tex) { dev->iso_alloc_fails++; return false; }
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    while (glGetError() != GL_NO_ERROR) {}
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
    if (glGetError() != GL_NO_ERROR) {
        glDeleteTextures(1, &tex);
        dev->iso_alloc_fails++;
        return false;
    }
    glGenFramebuffers(1, &fbo);
    if (!fbo) { glDeleteTextures(1, &tex); dev->iso_alloc_fails++; return false; }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &tex);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        dev->iso_alloc_fails++;
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    dev->iso_pool.tex[level - 1] = tex;
    dev->iso_pool.fbo[level - 1] = fbo;
    return true;
}

/* Проход 1, закрытие группы: решение об изоляции + перенос счётчика поддерева
 * родителю. Решение по scoped-резолву собственного BASE-id с этажом слота:
 * мост возвращает роль 3 и СВОЙ фон записи. */
NK_INTERN void nk_sdl3_iso_pop1(struct nk_sdl3_device *dev,
                                struct nk_sdl3_iso_group *groups, int g, int close_i) {
    struct nk_sdl3_iso_group *grp = &groups[g];
    grp->close_i = close_i;
    grp->bg_alpha = 0.0f;
    if (dev->hooks.clip_resolve_scoped) {
        const struct FormaClipLayer *layers = NULL;
        size_t n = 0;
        unsigned int role = 0;
        float bg = 0.0f;
        if (dev->hooks.clip_resolve_scoped(dev->hooks.userdata, grp->mask_id, grp->slot,
                                           &layers, &n, &role, &bg) &&
            role == (unsigned)NK_SDL3_CLIP_ROLE_BASE_SQUARE)
            grp->bg_alpha = bg;
    }
    grp->decided = (grp->bg_alpha > 0.0f && grp->draws >= 2) ? 1 : 0;
    if (grp->parent >= 0) groups[grp->parent].draws += grp->draws;
}

NK_INTERN int nk_sdl3_iso_find_group(const struct nk_sdl3_iso_group *groups, int count,
                                     unsigned int slot, int start_i) {
    int k;
    for (k = count - 1; k >= 0; k--)
        if (groups[k].slot == slot && groups[k].start_i == start_i) return k;
    return -1;
}

/* Проход 2, закрытие группы: маркер закрывающей команды для изолированных. */
NK_INTERN void nk_sdl3_iso_pop2(struct nk_sdl3_device *dev,
                                const struct nk_sdl3_iso_group *groups, int g, int close_i) {
    if (groups[g].isolated && close_i >= 0 && close_i < dev->iso_marker_cap)
        dev->iso_close_at[close_i]++;
}

NK_INTERN bool nk_sdl3_iso_scan(struct nk_sdl3_device *dev, int n_cmds) {
    struct nk_sdl3_iso_group *groups = NULL;
    int group_count = 0, group_cap = 0;
    int stack[NK_SDL3_ISO_SCAN_STACK];
    int sp = 0;
    int i, k;
    const struct nk_draw_command *cmd;
    bool ok = true;

    if (n_cmds + 1 > dev->iso_marker_cap) {
        int cap = dev->iso_marker_cap ? dev->iso_marker_cap : 1024;
        int *p_open, *p_close;
        while (cap < n_cmds + 1) cap *= 2;
        p_open = (int *)realloc(dev->iso_open_at, (size_t)cap * sizeof(int));
        if (!p_open) { ok = false; goto done; }
        dev->iso_open_at = p_open;
        p_close = (int *)realloc(dev->iso_close_at, (size_t)cap * sizeof(int));
        if (!p_close) { ok = false; goto done; }
        dev->iso_close_at = p_close;
        dev->iso_marker_cap = cap;
    }
    for (i = 0; i <= n_cmds; i++) { dev->iso_open_at[i] = -1; dev->iso_close_at[i] = 0; }
    dev->iso_plan_count = 0;

    /* Проход 1: группы, поддеревья, решения. */
    i = 0;
    nk_draw_foreach(cmd, &dev->ctx, &dev->cmds) {
        unsigned int id = cmd->clip_shape_id;
        unsigned int role = id & 3u;
        unsigned int slot = 0;
        int is_draw = (cmd->elem_count > 0 || cmd->shape_opcode) ? 1 : 0;
        if (id && dev->hooks.clip_slot_of) slot = dev->hooks.clip_slot_of(id);

        if (slot && role == (unsigned)NK_SDL3_CLIP_ROLE_BASE) {
            int g;
            while (sp > 0 && groups[stack[sp - 1]].slot >= slot)
                nk_sdl3_iso_pop1(dev, groups, stack[--sp], i);
            if (group_count == group_cap) {
                int ncap = group_cap ? group_cap * 2 : 32;
                struct nk_sdl3_iso_group *ng =
                    (struct nk_sdl3_iso_group *)realloc(groups, (size_t)ncap * sizeof(*ng));
                if (!ng) { ok = false; break; }
                groups = ng;
                group_cap = ncap;
            }
            g = group_count++;
            groups[g].parent = sp > 0 ? stack[sp - 1] : -1;
            groups[g].slot = slot;
            groups[g].mask_id = id;
            groups[g].start_i = i;
            groups[g].close_i = -1;
            groups[g].draws = is_draw;
            groups[g].bbox[0] = groups[g].bbox[1] = 0.0f;
            groups[g].bbox[2] = groups[g].bbox[3] = 0.0f;
            groups[g].bg_alpha = 0.0f;
            groups[g].decided = 0;
            groups[g].ctx = 0;
            groups[g].level = 0;
            groups[g].isolated = 0;
            if (sp < NK_SDL3_ISO_SCAN_STACK) stack[sp++] = g;
        } else if (slot && role == (unsigned)NK_SDL3_CLIP_ROLE_CLIP) {
            while (sp > 0 && groups[stack[sp - 1]].slot > slot)
                nk_sdl3_iso_pop1(dev, groups, stack[--sp], i);
            if (sp > 0 && groups[stack[sp - 1]].slot == slot && is_draw)
                groups[stack[sp - 1]].draws++;
        } else if (!id) {
            while (sp > 0)
                nk_sdl3_iso_pop1(dev, groups, stack[--sp], i);
        }
        /* Геометрия команды — во все открытые поддеревья (shape-примитив по
         * собственной геометрии, остальное по консервативному clip_rect). */
        if (is_draw && sp > 0) {
            float rx, ry, rw, rh;
            if (cmd->shape_opcode) {
                rx = cmd->shape_rect.x; ry = cmd->shape_rect.y;
                rw = cmd->shape_rect.w; rh = cmd->shape_rect.h;
            } else {
                rx = cmd->clip_rect.x; ry = cmd->clip_rect.y;
                rw = cmd->clip_rect.w; rh = cmd->clip_rect.h;
            }
            /* Эффект размытия выходит за свою геометрию на радиус: регион
             * обязан накрывать размытую кайму, иначе она обрежется по краю
             * поверхности (тот же расчёт расширения, что в gaussian-мосту). */
            if (dev->hooks.iso_pad) {
                float ep = 0.0f;
                if (dev->hooks.iso_pad(dev->hooks.userdata, cmd, &ep) &&
                    ep > 0.0f && ep < 1e6f) {
                    rx -= ep; ry -= ep; rw += 2.0f * ep; rh += 2.0f * ep;
                }
            }
            for (k = 0; k < sp; k++) {
                float *b = groups[stack[k]].bbox;
                if (rw <= 0.0f || rh <= 0.0f) continue;
                if (b[2] <= 0.0f || b[3] <= 0.0f) {
                    b[0] = rx; b[1] = ry; b[2] = rw; b[3] = rh;
                } else {
                    float nx0 = b[0] < rx ? b[0] : rx;
                    float ny0 = b[1] < ry ? b[1] : ry;
                    float nx1 = b[0] + b[2] > rx + rw ? b[0] + b[2] : rx + rw;
                    float ny1 = b[1] + b[3] > ry + rh ? b[1] + b[3] : ry + rh;
                    b[0] = nx0; b[1] = ny0; b[2] = nx1 - nx0; b[3] = ny1 - ny0;
                }
            }
        }
        i++;
    }
    if (ok) {
        while (sp > 0)
            nk_sdl3_iso_pop1(dev, groups, stack[--sp], i);
        /* Уровни: подъём по списку (родители в списке раньше детей). */
        for (k = 0; k < group_count; k++) {
            struct nk_sdl3_iso_group *g = &groups[k];
            g->ctx = (g->parent < 0) ? 0
                : (groups[g->parent].isolated ? groups[g->parent].level
                                              : groups[g->parent].ctx);
            g->level = g->ctx + 1;
            g->isolated = g->decided;
        }
    }

    /* Проход 2: план проходов (порядок открытия) и маркеры. */
    if (ok) {
        sp = 0;
        i = 0;
        nk_draw_foreach(cmd, &dev->ctx, &dev->cmds) {
            unsigned int id = cmd->clip_shape_id;
            unsigned int role = id & 3u;
            unsigned int slot = 0;
            if (id && dev->hooks.clip_slot_of) slot = dev->hooks.clip_slot_of(id);

            if (slot && role == (unsigned)NK_SDL3_CLIP_ROLE_BASE) {
                int g;
                while (sp > 0 && stack[sp - 1] >= 0 && groups[stack[sp - 1]].slot >= slot)
                    nk_sdl3_iso_pop2(dev, groups, stack[--sp], i);
                while (sp > 0 && stack[sp - 1] < 0) sp--; /* страховка переполнения */
                g = nk_sdl3_iso_find_group(groups, group_count, slot, i);
                if (g >= 0 && groups[g].isolated) {
                    if (dev->iso_plan_count == dev->iso_plan_cap) {
                        int ncap = dev->iso_plan_cap ? dev->iso_plan_cap * 2 : 8;
                        struct nk_sdl3_iso_pass *np = (struct nk_sdl3_iso_pass *)realloc(
                            dev->iso_plan, (size_t)ncap * sizeof(*np));
                        if (!np) { ok = false; break; }
                        dev->iso_plan = np;
                        dev->iso_plan_cap = ncap;
                    }
                    dev->iso_plan[dev->iso_plan_count].floor_slot = slot;
                    dev->iso_plan[dev->iso_plan_count].mask_id = groups[g].mask_id;
                    dev->iso_plan[dev->iso_plan_count].bbox[0] = groups[g].bbox[0];
                    dev->iso_plan[dev->iso_plan_count].bbox[1] = groups[g].bbox[1];
                    dev->iso_plan[dev->iso_plan_count].bbox[2] = groups[g].bbox[2];
                    dev->iso_plan[dev->iso_plan_count].bbox[3] = groups[g].bbox[3];
                    dev->iso_plan[dev->iso_plan_count].level = groups[g].level;
                    dev->iso_open_at[i] = dev->iso_plan_count;
                    dev->iso_plan_count++;
                }
                if (sp < NK_SDL3_ISO_SCAN_STACK) stack[sp++] = g;
            } else if (slot && role == (unsigned)NK_SDL3_CLIP_ROLE_CLIP) {
                while (sp > 0 && stack[sp - 1] >= 0 && groups[stack[sp - 1]].slot > slot)
                    nk_sdl3_iso_pop2(dev, groups, stack[--sp], i);
                while (sp > 0 && stack[sp - 1] < 0) sp--;
            } else if (!id) {
                while (sp > 0) {
                    int g = stack[--sp];
                    if (g >= 0) nk_sdl3_iso_pop2(dev, groups, g, i);
                }
            }
            i++;
        }
        if (ok) {
            while (sp > 0) {
                int g = stack[--sp];
                if (g >= 0) nk_sdl3_iso_pop2(dev, groups, g, i);
            }
        }
    }

done:
    free(groups);
    if (!ok) {
        dev->iso_plan_count = 0;
        if (dev->iso_open_at && dev->iso_close_at) {
            for (i = 0; i <= n_cmds && i < dev->iso_marker_cap; i++) {
                dev->iso_open_at[i] = -1;
                dev->iso_close_at[i] = 0;
            }
        }
    }
    return ok;
}

/* Стек активных проходов кадра: ёмкость по числу проходов плана (глубина
 * вложенности не превосходит их количества), роста потолка уровней нет. */
NK_INTERN bool nk_sdl3_iso_stack_reserve(struct nk_sdl3_device *dev, int cap) {
    if (cap <= dev->iso_stack_cap) return true;
    {
        int ncap = dev->iso_stack_cap ? dev->iso_stack_cap : NK_SDL3_ISO_LEVEL_INIT;
        struct nk_sdl3_iso_pass *ns;
        while (ncap < cap) ncap *= 2;
        ns = (struct nk_sdl3_iso_pass *)realloc(dev->iso_stack, (size_t)ncap * sizeof(*ns));
        if (!ns) return false;
        dev->iso_stack = ns;
        dev->iso_stack_cap = ncap;
        return true;
    }
}

/*
 * Регион кадра (IA-01, IA-02): выравнивание объединённого bbox по сетке
 * наружу + гистерезис размера поверхностей. Регион никогда не меньше
 * выделенных поверхностей (композит читает текстуру 1:1 по размеру региона),
 * поэтому сокращение — это либо рост региона до выделенного размера, либо
 * пересборка пула после NK_SDL3_ISO_SHRINK_FRAMES кадров меньшего региона
 * (первым же кадром после событийной паузы >= NK_SDL3_IDLE_SETTLE_MS).
 * Полнооконный случай даёт on = 0 — побитово прежний путь.
 */
NK_INTERN void nk_sdl3_iso_region_plan(struct nk_sdl3_device *dev, int win_w, int win_h,
                                       float scale_x, float scale_y) {
    int i, left, top, right, bottom, gw, gh;
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f, pad = 2.0f;
    struct nk_sdl3_iso_region r = nk_sdl3_frame_window(win_w, win_h);

    for (i = 0; i < dev->iso_plan_count; i++) {
        const float *b = dev->iso_plan[i].bbox;
        if (b[2] <= 0.0f || b[3] <= 0.0f) continue;
        if (b[0] - pad < x0) x0 = b[0] - pad;
        if (b[1] - pad < y0) y0 = b[1] - pad;
        if (b[0] + b[2] + pad > x1) x1 = b[0] + b[2] + pad;
        if (b[1] + b[3] + pad > y1) y1 = b[1] + b[3] + pad;
    }
    if (x1 <= x0 || y1 <= y0) {
        /* нет изолированных проходов: отпускаем пул по тому же гистерезису;
         * событийная пауза засчитывает streak целиком (§0.4) */
        if (dev->iso_pool.w > 0) {
            dev->iso_small_frames +=
                dev->settle_gap ? NK_SDL3_ISO_SHRINK_FRAMES : 1;
            if (dev->iso_small_frames >= NK_SDL3_ISO_SHRINK_FRAMES)
                nk_sdl3_iso_pool_reset(dev, 0, 0);
        }
        dev->iso_small_frames = (dev->iso_pool.w > 0) ? dev->iso_small_frames : 0;
        dev->iso_rgn = r;
        return;
    }
    if (x0 < 0.0f) x0 = 0.0f;
    if (y0 < 0.0f) y0 = 0.0f;
    if (x1 > (float)win_w / scale_x) x1 = (float)win_w / scale_x;
    if (y1 > (float)win_h / scale_y) y1 = (float)win_h / scale_y;
    left = (int)floorf(x0 * scale_x);
    top = (int)floorf(y0 * scale_y);
    right = (int)ceilf(x1 * scale_x);
    bottom = (int)ceilf(y1 * scale_y);
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > win_w) right = win_w;
    if (bottom > win_h) bottom = win_h;
    left = (left / NK_SDL3_ISO_GRAIN) * NK_SDL3_ISO_GRAIN;
    top = (top / NK_SDL3_ISO_GRAIN) * NK_SDL3_ISO_GRAIN;
    right = ((right + NK_SDL3_ISO_GRAIN - 1) / NK_SDL3_ISO_GRAIN) * NK_SDL3_ISO_GRAIN;
    bottom = ((bottom + NK_SDL3_ISO_GRAIN - 1) / NK_SDL3_ISO_GRAIN) * NK_SDL3_ISO_GRAIN;
    if (right > win_w) right = win_w;
    if (bottom > win_h) bottom = win_h;
    if (right - left >= win_w && bottom - top >= win_h) {
        dev->iso_small_frames = 0;
        dev->iso_rgn = r;
        return;
    }
    gw = right - left;
    gh = bottom - top;
    if (dev->iso_pool.w > 0 && (dev->iso_pool.w >= gw && dev->iso_pool.h >= gh)) {
        if (dev->iso_pool.w != gw || dev->iso_pool.h != gh) {
            dev->iso_small_frames +=
                dev->settle_gap ? NK_SDL3_ISO_SHRINK_FRAMES : 1;
            if (dev->iso_small_frames < NK_SDL3_ISO_SHRINK_FRAMES) {
                /* держим выделенный размер: регион расширяем наружу от левого
                 * верхнего угла, сдвигом начала в пределы окна */
                gw = dev->iso_pool.w;
                gh = dev->iso_pool.h;
                if (left + gw > win_w) left = win_w - gw;
                if (top + gh > win_h) top = win_h - gh;
            } else {
                dev->iso_small_frames = 0;
            }
        } else {
            dev->iso_small_frames = 0;
        }
    } else {
        dev->iso_small_frames = 0;
    }
    r.on = (dev->uniform_org >= 0); /* без u_org регион недоступен */
    if (!r.on) { dev->iso_small_frames = 0; dev->iso_rgn = r; return; }
    r.x = left;
    r.y = top;
    r.w = gw;
    r.h = gh;
    r.fb_y = win_h - top - gh;
    dev->iso_rgn = r;
}

/* Открытие прохода: поверхность уровня по размеру региона, снап bbox в физ.
 * px, скиссор-очистка региона (blend выключен, цвет 0). Scissor после
 * очистки не восстанавливается: каждая следующая draw задаёт свой клип. */
NK_INTERN bool nk_sdl3_iso_pass_open(struct nk_sdl3_device *dev,
                                     const struct nk_sdl3_iso_pass *p,
                                     int display_width, int display_height,
                                     float scale_x, float scale_y) {
    GLfloat old_clear[4];
    float pad = 2.0f;
    int left, top, right, bottom;
    struct nk_sdl3_iso_region f;
    if (p->level < 1) return false;
    if (p->bbox[2] <= 0.0f || p->bbox[3] <= 0.0f) return false;
    /* Регион недоступен (целое окно, нет u_org) — поверхность во весь кадр. */
    f = dev->iso_rgn;
    if (!f.on) { f.w = display_width; f.h = display_height; }
    if (!nk_sdl3_iso_pool_level(dev, f.w, f.h, p->level)) return false;
    glGetFloatv(GL_COLOR_CLEAR_VALUE, old_clear);
    left = nk_sdl3_coord_narrow(floorf((p->bbox[0] - pad) * scale_x));
    top = nk_sdl3_coord_narrow(floorf((p->bbox[1] - pad) * scale_y));
    right = nk_sdl3_coord_narrow(ceilf((p->bbox[0] + p->bbox[2] + pad) * scale_x));
    bottom = nk_sdl3_coord_narrow(ceilf((p->bbox[1] + p->bbox[3] + pad) * scale_y));
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > display_width) right = display_width;
    if (bottom > display_height) bottom = display_height;
    if (right <= left || bottom <= top) return false;
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, dev->iso_pool.fbo[p->level - 1]);
    nk_sdl3_frame_viewport(&f, display_width, display_height);
    if (dev->iso_rgn.on)
        dev->iso_frame_on = 1;
    nk_sdl3_frame_scissor(&f, display_height, left, top, right, bottom);
    glClear(GL_COLOR_BUFFER_BIT);
    glClearColor(old_clear[0], old_clear[1], old_clear[2], old_clear[3]);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    /* Uniform-состояние main-программы переводится на цель прохода: следующие
     * draw этого прохода читают маски/градиенты в оконных координатах, а
     * gl_FragCoord — со сдвигом региона. */
    nk_sdl3_frame_uniforms(dev, &f);
    dev->clip_alpha_lock = 0;
    return true;
}

/* Композит прохода в цель родительского контекста: resolve маски с этажом
 * РОДИТЕЛЯ (dev->iso_cur_floor уже восстановлен вызывающим), загрузка в
 * iso-программу, quad по bbox. Состояние clip-кэша после — сброс (состояние
 * принадлежало композиту). */
NK_INTERN void nk_sdl3_iso_composite(struct nk_sdl3_device *dev,
                                     const struct nk_sdl3_iso_pass *p,
                                     GLfloat (*ortho)[4],
                                     int display_width, int display_height,
                                     float scale_x, float scale_y) {
    int left, top, right, bottom;
    float x0f, y0f, x1f, y1f;
    struct nk_sdl3_iso_region pf;
    if (p->bbox[2] <= 0.0f || p->bbox[3] <= 0.0f) return;
    /* Цель композита = кадр, восстановленный вызывающим (iso_frame_on уже
     * пересчитан по стеку проходов), содержимое = регион прохода. */
    pf = nk_sdl3_frame_current(dev, display_width, display_height);
    x0f = p->bbox[0] * scale_x;
    y0f = p->bbox[1] * scale_y;
    x1f = (p->bbox[0] + p->bbox[2]) * scale_x;
    y1f = (p->bbox[1] + p->bbox[3]) * scale_y;
    left = nk_sdl3_coord_narrow(floorf(x0f));
    top = nk_sdl3_coord_narrow(floorf(y0f));
    right = nk_sdl3_coord_narrow(ceilf(x1f));
    bottom = nk_sdl3_coord_narrow(ceilf(y1f));
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > display_width) right = display_width;
    if (bottom > display_height) bottom = display_height;
    if (right <= left || bottom <= top) return;

    /* Композит — штатный over: маска учтена умножением, alpha-замок (ROLE_CLIP
     * при глухом фоне) к нему не применяется. */
    nk_sdl3_clip_blend(dev, 0);
    nk_sdl3_clip_resolve(dev, p->mask_id, scale_x);
    glUseProgram(dev->iso_prog);
    glUniformMatrix4fv(dev->iso_uniform_proj, 1, GL_FALSE, &ortho[0][0]);
    glUniform1i(dev->iso_uniform_buf, 0);
    glUniform2f(dev->iso_uniform_res, (GLfloat)dev->iso_rgn.w, (GLfloat)dev->iso_rgn.h);
    glUniform1f(dev->iso_uniform_view_h, (GLfloat)pf.h);
    glUniform2f(dev->iso_uniform_org, (GLfloat)pf.x, (GLfloat)pf.y);
    glUniform2f(dev->iso_uniform_uvoff, (GLfloat)(pf.x - dev->iso_rgn.x),
                (GLfloat)(pf.fb_y - dev->iso_rgn.fb_y));
    glUniform4f(dev->iso_uniform_bbox, p->bbox[0], p->bbox[1], p->bbox[2], p->bbox[3]);
    if (dev->clip_up[2] != dev->clip_id || dev->clip_up_floor[2] != dev->clip_floor) {
        dev->clip_up[2] = dev->clip_id;
        dev->clip_up_floor[2] = dev->clip_floor;
        nk_sdl3_clip_upload(dev, 2);
    }
    glBindVertexArray(dev->iso_vao);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, dev->iso_pool.tex[p->level - 1]);
    nk_sdl3_frame_viewport(&pf, display_width, display_height);
    nk_sdl3_frame_scissor(&pf, display_height, left, top, right, bottom);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    dev->stats_live.draw_calls++;
    dev->clip_id = 0;
    dev->clip_floor = 0;
    dev->clip_n = 0;
    dev->clip_role = 0;
    dev->clip_bg_alpha = 1.0f;
    glUseProgram(dev->prog);
    glBindVertexArray(dev->vao);
    glBindBuffer(GL_ARRAY_BUFFER, dev->vbo);
    /* Дальше идёт родительский проход: его цель и uniform'ы уже выставлены. */
    nk_sdl3_frame_uniforms(dev, &pf);
}

NK_INTERN void nk_sdl3_iso_pass_close(struct nk_sdl3_device *dev,
                                      GLint fb_draw_save,
                                      GLfloat (*ortho)[4],
                                      int display_width, int display_height,
                                      float scale_x, float scale_y) {
    struct nk_sdl3_iso_pass *p;
    if (dev->iso_depth <= 0) return;
    p = &dev->iso_stack[--dev->iso_depth];
    dev->iso_cur_floor = (dev->iso_depth > 0) ? dev->iso_stack[dev->iso_depth - 1].floor_slot : 0;
    /* Цель родителя: активный проход уровня >= 1 — регион, иначе окно. */
    dev->iso_frame_on = (dev->iso_depth > 0 && dev->iso_stack[dev->iso_depth - 1].level > 0 &&
                         dev->iso_rgn.on);
    if (p->level <= 0) return; /* открытый неудачно проход: поддерево прямое */
    /* Цель композита: пул родительского прохода (level >= 1) либо кадровый
     * буфер кадра — включая случай dummy-родителя (неудавшийся проход:
     * поддерево рисуется прямым путём в кадровую цель). */
    if (dev->iso_depth > 0 && dev->iso_stack[dev->iso_depth - 1].level > 0)
        glBindFramebuffer(GL_FRAMEBUFFER, dev->iso_pool.fbo[dev->iso_stack[dev->iso_depth - 1].level - 1]);
    else
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)fb_draw_save);
    nk_sdl3_iso_composite(dev, p, ortho, display_width, display_height, scale_x, scale_y);
}

NK_API bool nk_sdl3_render(struct nk_sdl3_device *dev, enum nk_anti_aliasing AA) {
    int width, height, display_width, display_height;
    float logical_width, logical_height;
    struct nk_vec2 scale;
    GLfloat ortho[4][4] = {
        { 2.0f, 0.0f, 0.0f, 0.0f },
        { 0.0f, -2.0f, 0.0f, 0.0f },
        { 0.0f, 0.0f, -1.0f, 0.0f },
        { -1.0f, 1.0f, 0.0f, 1.0f },
    };

    /* GFX-13: пер-кадровый сброс состояния отказа. */
    dev->fail_convert = 0u;
    dev->fail_cause = 0;
    /* Восстановление после init-time OOM: отказ пула в nk_buffer_init
     * оставляет буфер обнулённым (тип fixed) и каждая конвертация падала
     * бы навсегда; повторная попытка аллокации — здесь, латча нет, а
     * повторный отказ штатно виден по битам nk_convert_result. */
    if (!dev->cmds.memory.ptr)
        nk_sdl3_buffer_init_capped(dev, &dev->cmds, &dev->buf_cmd, 0);
    if (!dev->vertices.memory.ptr)
        nk_sdl3_buffer_init_capped(dev, &dev->vertices, &dev->buf_vtx, 1);
    if (!dev->elements.memory.ptr)
        nk_sdl3_buffer_init_capped(dev, &dev->elements, &dev->buf_elem, 2);

    if (!SDL_GetWindowSize(dev->win, &width, &height)) goto clear;
    if (!SDL_GetWindowSizeInPixels(dev->win, &display_width, &display_height)) goto clear;
    if (width <= 0 || height <= 0 || display_width <= 0 || display_height <= 0) goto clear;

    /* Q8: счётчики кадра с нуля; GPU-время — тайм-квера на всю GPU-часть
     * кадра (begin после ранних выходов, end симметричен в cleanup).
     * Сбор результата в кадре НЕ выполняется: блокирующее чтение ограничило
     * бы конвейер и нарушило равные условия измерения Q5. */
    dev->stats_live.draw_calls = 0;
    dev->stats_live.upload_bytes = 0;
    dev->stats_live.vertices = 0;
    dev->stats_live.gpu_frame_ns = 0;
    if (dev->stats_enabled) {
        dev->stats_frame_parity ^= 1;
        glBeginQuery(GL_TIME_ELAPSED, dev->stats_queries[dev->stats_frame_parity]);
        dev->stats_query_active = true;
        dev->stats_ever_started = true;
    }

    logical_width = (float)width / dev->ui_scale;
    logical_height = (float)height / dev->ui_scale;

    ortho[0][0] /= logical_width;
    ortho[1][1] /= logical_height;

    scale.x = (float)display_width / logical_width;
    scale.y = (float)display_height / logical_height;
    /* Точному площадному покрытию нужен множитель лог.px -> физ.px. */
    dev->shape_scale = scale.x;

    /*
     * §3.1.1 п.3: consumer-дисциплина по generation, до первого draw.
     * Этап 2: состояние публикации общее для всех устройств share group —
     * wait идёт на fence производителя актуального поколения. Скрытые и
     * временно не рендерящие устройства не ждут вовсе (нет кадра - нет
     * wait) и корректно догоняют при пробуждении; пропущенные поколения
     * покрываются одним wait на актуальном fence (производитель один -
     * порядок транзитивен); новые устройства стартуют с seen=0 и проходят
     * ту же ветку при первом кадре.
     */
    /* GFX-26: группа может быть отсоединена из-под устройства (detach_all
     * при нарушении контракта destroy) - деградированный рендер без
     * wait-протокола и atlas-слотов, без deref freed-группы. */
    if (dev->group && dev->atlas_seen_generation != dev->group->atlas_publish.generation) {
        if (dev->group->atlas_publish.fence)
            glWaitSync(dev->group->atlas_publish.fence, 0, GL_TIMEOUT_IGNORED);
        dev->atlas_seen_generation = dev->group->atlas_publish.generation;
    }

    GLint old_program, old_vao, old_array_buffer;
    GLint old_active_texture, old_texture_2d, old_texture_0;
    GLint old_viewport[4], old_scissor_box[4];
    GLint old_blend_src_rgb, old_blend_dst_rgb, old_blend_src_alpha, old_blend_dst_alpha;
    GLint old_blend_equation_rgb, old_blend_equation_alpha;
    /* Изолированная композиция: цель уровня 0 — кадровый буфер, привязанный
     * на входе кадра (0 на основном пути, linear_fbo в фолбеке/прозрачном). */
    GLint iso_fb_draw = 0, iso_fb_read = 0;
    GLboolean old_blend = glIsEnabled(GL_BLEND);
    GLboolean old_cull_face = glIsEnabled(GL_CULL_FACE);
    GLboolean old_depth_test = glIsEnabled(GL_DEPTH_TEST);
    GLboolean old_scissor_test = glIsEnabled(GL_SCISSOR_TEST);
    glGetIntegerv(GL_CURRENT_PROGRAM, &old_program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &old_vao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &old_array_buffer);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &old_active_texture);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &old_texture_2d);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &old_texture_0);
    glGetIntegerv(GL_VIEWPORT, old_viewport);
    glGetIntegerv(GL_SCISSOR_BOX, old_scissor_box);
    glGetIntegerv(GL_BLEND_SRC_RGB, &old_blend_src_rgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &old_blend_dst_rgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &old_blend_src_alpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &old_blend_dst_alpha);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &old_blend_equation_rgb);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &old_blend_equation_alpha);

    /* Изолированная композиция: ручка по образцу FORMA_TEST_SHAPE_ANALYTIC.
     * Тестовые сборки читают env (0 = все группы прямые), production — ON.
     * Требуются оба расширения хуков; их отсутствие (сторонний владелец
     * хуков, старая платформа) деградирует в штатный однопроходный рендер. */
    #ifdef FORMA_TEST_WINDOWS_HIDDEN
    {
        const char *iso_ab = getenv("FORMA_TEST_CLIP_ISOLATE");
        dev->iso_enabled = !(iso_ab && iso_ab[0] == '0');
    }
    #else
    dev->iso_enabled = 1;
    #endif
    dev->iso_enabled = dev->iso_enabled && dev->hooks.clip_slot_of &&
                       dev->hooks.clip_resolve && dev->hooks.clip_resolve_scoped;
    dev->iso_depth = 0;
    dev->iso_cur_floor = 0;
    dev->iso_frame_on = 0;
    dev->iso_alloc_fails = 0;
    dev->iso_rgn = nk_sdl3_frame_window(display_width, display_height);
    if (dev->iso_enabled) {
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &iso_fb_draw);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &iso_fb_read);
    }

    glViewport(0, 0, display_width, display_height);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    /* RD-08 (§5.2 п.3): premul over-оператор в линейном свете. Шейдер
     * выдаёт linear premul (rgb*=alpha), поэтому rgb-факторы GL_ONE,
     * GL_ONE_MINUS_SRC_ALPHA; alpha-канал кадрового буфера копится как у
     * straight-alpha composite (ONE, ONE_MINUS_SRC_ALPHA). Запись в
     * sRGB-кадровый буфер кодируется HW (GL_FRAMEBUFFER_SRGB); в
     * фоллбеке — encode-blit'ом в frame_target_end. Прежние SRC_ALPHA
     * факторы давали двойное умножение на alpha (rgb уже premul). */
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_SCISSOR_TEST);
    glActiveTexture(GL_TEXTURE0);
    glUseProgram(dev->prog);
    glUniform1i(dev->uniform_tex, 0);
    glUniformMatrix4fv(dev->uniform_proj, 1, GL_FALSE, &ortho[0][0]);
    /* clipping §4.2 п.2: main-программа не знает абсолютных координат
     * примитива, пиксель восстанавливается из gl_FragCoord переворотом по
     * высоте вьюпорта (физ. px, y-вниз - та же система, что и у слоя). */
    if (dev->uniform_view_h >= 0) glUniform1f(dev->uniform_view_h, (GLfloat)display_height);
    if (dev->uniform_org >= 0) glUniform2f(dev->uniform_org, 0.0f, 0.0f);
    nk_sdl3_clip_state_reset(dev);

    const struct nk_draw_command *cmd;
    size_t offset = 0;
    nk_flags convert_result;

    /* RD-13: накапливаемый side-car батч. Инстансы копятся в скретче в
     * порядке команд (семантика потока) и сбрасываются единым
     * instanced-draw: при смене scissor, перед любым регулярным draw
     * (blur читает кадровый буфер) и в конце кадра. */
    int shape_count = 0, shape_sl = 0, shape_st = 0, shape_sr = 0, shape_sb = 0;
    /* clipping §4.2 п.4: id текущей цепи батча - маска uniform-состояние,
     * поэтому смена id обязана разрывать батч так же, как смена scissor. */
    unsigned int shape_id = 0;
    /* Изолированная композиция: индекс команды (маркеры проходов). */
    int cmd_index = -1;

    struct nk_convert_config config;
    static const struct nk_draw_vertex_layout_element vertex_layout[] = {
        { NK_VERTEX_POSITION, NK_FORMAT_FLOAT, NK_OFFSETOF(struct nk_sdl3_vertex, position) },
        { NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, NK_OFFSETOF(struct nk_sdl3_vertex, uv) },
        /* Q2: R32G32B32A32_FLOAT — линейный RGBA float без квантования;
         * лейаут распознаётся nk_draw_vertex_layout_is_fast как B03
         * fast-vertex (специализированная запись вершин без обхода лейаута).
         * Общий путь (nk_draw_vertex_color) и fast-путь дают побитово
         * одинаковые вершины: один и тот же nk_rgba_f + memcpy. */
        { NK_VERTEX_COLOR, NK_FORMAT_R32G32B32A32_FLOAT, NK_OFFSETOF(struct nk_sdl3_vertex, col) },
        { NK_VERTEX_LAYOUT_END }
    };

    memset(&config, 0, sizeof(config));
    config.vertex_layout = vertex_layout;
    config.vertex_size = sizeof(struct nk_sdl3_vertex);
    config.vertex_alignment = NK_ALIGNOF(struct nk_sdl3_vertex);
    /* null-область атласа для текстовых команд (конвертация embed-ит её в
     * draw list): спутник с приватным набором рендерит текст из собственного
     * атласа, остальные потребляют активный слот группы. Картинки root идут
     * через cmd->texture.id по каждому command bind и не зависят от выбора
     * здесь. До первого stash config остаётся нулевым (memset выше). */
    if (dev->private_fonts_enabled && dev->private_active_slot >= 0)
        config.tex_null = dev->private_fonts[dev->private_active_slot].tex_null;
    else if (dev->group && dev->group->active_font_slot >= 0)
        config.tex_null = dev->group->fonts[dev->group->active_font_slot].tex_null;
    config.circle_segment_count = 32;
    config.curve_segment_count = 32;
    config.arc_segment_count = 32;
    config.global_alpha = 1.0f;
    config.shape_AA = AA;
    config.line_AA = AA;
    /* A14: один физический пиксель, выраженный в координатах draw list.
     * Кватование позиций глифов этой величиной устраняет фракционный
     * сдвиг семплинга атласа (главный источник размытия мелкого текста).
     * P3 §3: лабораторный A/B субпиксельной горизонтали — знак минус
     * (draw-путь snap'ит только вертикаль); флаг задает vqlab. */
    config.pixel_round = (nk_sdl3_text_subpixel_x ? -1.0f : 1.0f)
        * (float)logical_width / (float)display_width;
    /* R03 RD-12/13: аналитический side-car путь включён по умолчанию (утверж-
     * дённый план Фазы 3). Тестовые сборки получают A/B-ручку по образцу
     * FORMA_TEST_WINDOWS_HIDDEN: FORMA_TEST_SHAPE_ANALYTIC=0 возвращает
     * прежнюю тесс-развёртку для diff-протокола. Production env не читает. */
    #ifdef FORMA_TEST_WINDOWS_HIDDEN
    {
        const char *shape_ab = getenv("FORMA_TEST_SHAPE_ANALYTIC");
        config.shape_analytic = !(shape_ab && shape_ab[0] == '0');
    }
    #else
    config.shape_analytic = 1;
    #endif

    nk_buffer_clear(&dev->vertices);
    nk_buffer_clear(&dev->elements);
    convert_result = nk_convert(&dev->ctx, &dev->cmds, &dev->vertices, &dev->elements, &config);
    if (convert_result != NK_CONVERT_SUCCESS) {
        /* GFX-13: отказ — рисунок не начинается (частичная геометрия не
         * попадает в GL), fence остаётся от последнего полного кадра;
         * причина (buffer/limit/oom) зафиксирована для вызывающего. */
        dev->fail_convert = (unsigned)convert_result;
        goto cleanup;
    }
    /* Q8: счётчик вершин кадра (32-байтовый R32G32B32A32_FLOAT лейаут). */
    dev->stats_live.vertices = dev->vertices.allocated / sizeof(struct nk_sdl3_vertex);

    /* Изолированная композиция: предскан командного потока. Отказ скретчей
     * деградирует в прямую отрисовку всего кадра. */
    if (dev->iso_enabled) {
        int n_cmds = 0;
        nk_draw_foreach(cmd, &dev->ctx, &dev->cmds) n_cmds++;
        if (!nk_sdl3_iso_scan(dev, n_cmds)) dev->iso_enabled = 0;
        else {
            nk_sdl3_iso_region_plan(dev, display_width, display_height, scale.x, scale.y);
            /* Глубина вложенности не ограничена сверху: место под стек
             * проходов берётся заранее; отказ = кадр без изоляции, и в
             * следующем кадре попытка повторяется (латча нет). */
            if (!nk_sdl3_iso_stack_reserve(dev, dev->iso_plan_count + 1))
                dev->iso_enabled = 0;
        }
    }

    glBindVertexArray(dev->vao);
    glBindBuffer(GL_ARRAY_BUFFER, dev->vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, dev->ebo);
    /* G01: конвертация аллоцирует vertices/elements только с FRONT-стороны,
     * AA-скретч (normals) снимается mark/reset до конца конвертации, а все
     * аллокации кратны выравниванию (без паддинга), поэтому buffer->allocated
     * равен точно используемым байтам, на которые ссылается elem_count команд.
     * nk_buffer_total() вернул бы размер блока (ёмкость, сохраняющуюся между
     * кадрами после роста) - лишний перенос всей ёмкости в GPU каждый кадр. */
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)dev->vertices.allocated, nk_buffer_memory(&dev->vertices), GL_STREAM_DRAW);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)dev->elements.allocated, nk_buffer_memory(&dev->elements), GL_STREAM_DRAW);
    /* Q8: объём загрузки кадра в GPU (обе половины конвертации). */
    dev->stats_live.upload_bytes = (nk_size)dev->vertices.allocated + (nk_size)dev->elements.allocated;

    nk_draw_foreach(cmd, &dev->ctx, &dev->cmds) {
        cmd_index++;
        /* Изолированная композиция: маркеры проходов до любой обработки
         * команды (нулевые scissor-команды цикл пропускает, а проход обязан
         * открываться до BASE-команды и закрываться до первой внешней). */
        if (dev->iso_enabled) {
            while (dev->iso_close_at[cmd_index] > 0) {
                if (shape_count) {
                    if (dev->hooks.regular_draw_begin)
                        dev->hooks.regular_draw_begin(dev->hooks.userdata);
                    nk_sdl3_shape_flush(dev, ortho, shape_count, shape_sl, shape_st,
                                        shape_sr, shape_sb, shape_id, display_height);
                    shape_count = 0;
                }
                dev->iso_close_at[cmd_index]--;
                nk_sdl3_iso_pass_close(dev, iso_fb_draw, ortho,
                                       display_width, display_height, scale.x, scale.y);
            }
            if (dev->iso_open_at[cmd_index] >= 0) {
                const struct nk_sdl3_iso_pass *pp = &dev->iso_plan[dev->iso_open_at[cmd_index]];
                if (shape_count) {
                    if (dev->hooks.regular_draw_begin)
                        dev->hooks.regular_draw_begin(dev->hooks.userdata);
                    nk_sdl3_shape_flush(dev, ortho, shape_count, shape_sl, shape_st,
                                        shape_sr, shape_sb, shape_id, display_height);
                    shape_count = 0;
                }
                if (nk_sdl3_iso_pass_open(dev, pp, display_width, display_height,
                                          scale.x, scale.y)) {
                    dev->iso_stack[dev->iso_depth++] = *pp;
                    /* Этаж прохода: резолвы поддерева останавливаются перед
                     * собственным BASE-слотом группы (role-3 квадрат фона,
                     * сырое содержимое без маски — её применит композит). */
                    dev->iso_cur_floor = pp->floor_slot;
                } else {
                    /* Проход не удался: поддерево рисуется прямым путём;
                     * dummy-запись балансирует закрывающий маркер. */
                    dev->iso_stack[dev->iso_depth].level = 0;
                    dev->iso_stack[dev->iso_depth].floor_slot = 0;
                    dev->iso_stack[dev->iso_depth].mask_id = 0;
                    dev->iso_stack[dev->iso_depth].bbox[0] = 0.0f;
                    dev->iso_stack[dev->iso_depth].bbox[1] = 0.0f;
                    dev->iso_stack[dev->iso_depth].bbox[2] = 0.0f;
                    dev->iso_stack[dev->iso_depth].bbox[3] = 0.0f;
                    dev->iso_depth++;
                }
            }
        }

        if (cmd->shape_opcode) {
            float x0f = cmd->clip_rect.x * scale.x;
            float y0f = cmd->clip_rect.y * scale.y;
            float x1f = (cmd->clip_rect.x + cmd->clip_rect.w) * scale.x;
            float y1f = (cmd->clip_rect.y + cmd->clip_rect.h) * scale.y;

            /* H02: та же сатурация координат, что и у регулярного пути. */
            int left = nk_sdl3_coord_narrow(floorf(x0f));
            int top = nk_sdl3_coord_narrow(floorf(y0f));
            int right = nk_sdl3_coord_narrow(ceilf(x1f));
            int bottom = nk_sdl3_coord_narrow(ceilf(y1f));
            if (left < 0) left = 0;
            if (top < 0) top = 0;
            if (right > display_width) right = display_width;
            if (bottom > display_height) bottom = display_height;
            if (right <= left || bottom <= top) continue;

            if (shape_count && (left != shape_sl || top != shape_st ||
                                right != shape_sr || bottom != shape_sb ||
                                cmd->clip_shape_id != shape_id)) {
                if (dev->hooks.regular_draw_begin)
                    dev->hooks.regular_draw_begin(dev->hooks.userdata);
                nk_sdl3_shape_flush(dev, ortho, shape_count, shape_sl, shape_st,
                                    shape_sr, shape_sb, shape_id, display_height);
                shape_count = 0;
            }
            /* 16 float на примитив; рост без «утечки» инстансов батча. */
            if ((shape_count + 1) * 16 > dev->shape_scratch_floats) {
                int cap = dev->shape_scratch_floats ? dev->shape_scratch_floats : 256;
                GLfloat *grown;
                while (cap < (shape_count + 1) * 16) cap *= 2;
                grown = (GLfloat *)realloc(dev->shape_scratch,
                    (size_t)cap * sizeof(GLfloat));
                if (!grown) {
                    /* GFX-13/Q8: кадр не представляется (fence остаётся от
                     * последнего полного), причина фиксируется — fail_cause
                     * = 2 поднимается вызывающим до RENDER_BUFFER_OOM. */
                    if (!dev->fail_convert) { dev->fail_convert = 1u; dev->fail_cause = 2; }
                    goto cleanup;
                }
                dev->shape_scratch = grown;
                dev->shape_scratch_floats = cap;
            }
            {
                GLfloat *inst = dev->shape_scratch + (size_t)shape_count * 16;
                inst[0] = cmd->shape_rect.x;
                inst[1] = cmd->shape_rect.y;
                inst[2] = cmd->shape_rect.w;
                inst[3] = cmd->shape_rect.h;
                inst[4] = cmd->shape_radii[0];
                inst[5] = cmd->shape_radii[1];
                inst[6] = cmd->shape_radii[2];
                inst[7] = cmd->shape_radii[3];
                /* Q2: shape_color — линейный float, прямая запись без /255. */
                inst[8] = cmd->shape_color.r;
                inst[9] = cmd->shape_color.g;
                inst[10] = cmd->shape_color.b;
                inst[11] = cmd->shape_color.a;
                inst[12] = (GLfloat)cmd->shape_opcode;
                inst[13] = cmd->shape_params[0];
                inst[14] = 0.0f;
                inst[15] = 0.0f;
            }
            if (!shape_count) {
                shape_sl = left; shape_st = top; shape_sr = right; shape_sb = bottom;
                shape_id = cmd->clip_shape_id;
            }
            shape_count++;
            continue;
        }

        if (!cmd->elem_count) continue;
        /* RD-13: батч сбрасывается до перехвата эффектов — blur обязан
         * читать кадровый буфер, уже содержащий аналитические примитивы
         * в порядке потока. regular_draw_begin (run_end) здесь idempotent-
         * но: серия ещё не открыта. */
        if (shape_count) {
            if (dev->hooks.regular_draw_begin)
                dev->hooks.regular_draw_begin(dev->hooks.userdata);
            nk_sdl3_shape_flush(dev, ortho, shape_count, shape_sl, shape_st,
                                shape_sr, shape_sb, shape_id, display_height);
            shape_count = 0;
        }
        /* Цели перехвата = текущая поверхность растеризации: регион открытого
         * прохода либо кадр (этап 1, IA-01). */
        const struct nk_sdl3_iso_region tgt =
            nk_sdl3_frame_current(dev, display_width, display_height);
        if (dev->hooks.command_intercept &&
            dev->hooks.command_intercept(dev->hooks.userdata, cmd, scale.x, scale.y,
                                        tgt.w, tgt.h, tgt.x, tgt.y,
                                        /* Проход изолированной композиции: цель —
                                         * линейный RGBA16F, домен совпадает с
                                         * фоллбеком (srgb=false), независимо от
                                         * кадрового backbuffer. */
                                        (dev->iso_depth > 0) ? false : dev->srgb_backbuffer)) {
            /* Хук мог вернуть иную blend-пару; считаем, что regular_draw_begin
             * оставил штатную кадровую, и пересогласуем замок при следующем
             * apply. */
            dev->clip_alpha_lock = 0;
            offset += (size_t)cmd->elem_count * sizeof(nk_draw_index);
            continue;
        }

        float x0f = cmd->clip_rect.x * scale.x;
        float y0f = cmd->clip_rect.y * scale.y;
        float x1f = (cmd->clip_rect.x + cmd->clip_rect.w) * scale.x;
        float y1f = (cmd->clip_rect.y + cmd->clip_rect.h) * scale.y;

        /* H02: clip_rect команды повторяет bounds валидной экстремальной
         * геометрии; конверсия через nk_sdl3_coord_narrow (сатурация вне
         * диапазона int). */
        int left = nk_sdl3_coord_narrow(floorf(x0f));
        int top = nk_sdl3_coord_narrow(floorf(y0f));
        int right = nk_sdl3_coord_narrow(ceilf(x1f));
        int bottom = nk_sdl3_coord_narrow(ceilf(y1f));

        if (left < 0) left = 0;
        if (top < 0) top = 0;
        if (right > display_width) right = display_width;
        if (bottom > display_height) bottom = display_height;

        if (right <= left || bottom <= top) {
            offset += (size_t)cmd->elem_count * sizeof(nk_draw_index);
            continue;
        }

        /* B2: перед первой обычной draw после серии эффектов вернуть
         * GL-состояние (save/restore выполняются один раз на серию). */
        if (dev->hooks.regular_draw_begin)
            dev->hooks.regular_draw_begin(dev->hooks.userdata);
        glBindTexture(GL_TEXTURE_2D, (GLuint)cmd->texture.id);
        nk_sdl3_iso_scissor(dev, display_height, left, top, right, bottom);
        /* D2: scissor остаётся обязательным; маска добавляется к нему и
         * действует только в полосе контура. */
        nk_sdl3_clip_apply(dev, cmd->clip_shape_id, 0, scale.x);
        glDrawElements(GL_TRIANGLES, (GLsizei)cmd->elem_count, sizeof(nk_draw_index) == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT, (const void *)(uintptr_t)offset);
        dev->stats_live.draw_calls++;
        offset += (size_t)cmd->elem_count * sizeof(nk_draw_index);
    }

    /* Изолированная композиция: хвостовое закрытие. Nuklear балансирует
     * begin/end внутри кадра, путь — страховка от испорченного потока. */
    if (dev->iso_enabled && cmd_index + 1 < dev->iso_marker_cap &&
        dev->iso_close_at[cmd_index + 1] > 0) {
        while (dev->iso_close_at[cmd_index + 1] > 0) {
            if (shape_count) {
                if (dev->hooks.regular_draw_begin)
                    dev->hooks.regular_draw_begin(dev->hooks.userdata);
                nk_sdl3_shape_flush(dev, ortho, shape_count, shape_sl, shape_st,
                                    shape_sr, shape_sb, shape_id, display_height);
                shape_count = 0;
            }
            dev->iso_close_at[cmd_index + 1]--;
            nk_sdl3_iso_pass_close(dev, iso_fb_draw, ortho,
                                   display_width, display_height, scale.x, scale.y);
        }
    }

    /* RD-13: батч, замкнувший кадр, сбрасывается последним draw. */
    if (shape_count) {
        if (dev->hooks.regular_draw_begin)
            dev->hooks.regular_draw_begin(dev->hooks.userdata);
        nk_sdl3_shape_flush(dev, ortho, shape_count, shape_sl, shape_st,
                            shape_sr, shape_sb, shape_id, display_height);
        shape_count = 0;
    }

    /* B2: кадр может закончиться серией эффектов - закрыть её до cleanup. */
    if (dev->hooks.regular_draw_begin)
        dev->hooks.regular_draw_begin(dev->hooks.userdata);

    /* §3.1.1 п.4: consumer fence текущего кадра. Supersession: новый fence
     * заменяет и удаляет предыдущий (wait других устройств перед
     * переиспользованием ресурсов идёт на ПОСЛЕДНЕМ fence потребителя -
     * FIFO покрывает старые кадры). Путь goto cleanup (fail convert) не
     * ставит fence: действителен fence предыдущего полного кадра. */
    if (dev->frame_fence) glDeleteSync(dev->frame_fence);
    dev->frame_fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();

cleanup:
    /* Q8: симметричное закрытие тайм-кверы на всех путях (включая отказ
     * конвертации — частичный кадр закрывается, результат остаётся
     * доступным, но вершины/upload счётчики частичны по определению). */
    if (dev->stats_query_active) {
        glEndQuery(GL_TIME_ELAPSED);
        dev->stats_query_active = false;
    }
    /* Изолированная композиция: вернуть привязки кадрового буфера (пути
     * отказа могли выйти с привязанным пулом). */
    if (dev->iso_enabled) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)iso_fb_read);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)iso_fb_draw);
        dev->iso_depth = 0;
        dev->iso_cur_floor = 0;
    }
    glUseProgram((GLuint)old_program);
    glBindVertexArray((GLuint)old_vao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)old_array_buffer);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, (GLuint)old_texture_0);
    glActiveTexture((GLenum)old_active_texture);
    glBindTexture(GL_TEXTURE_2D, (GLuint)old_texture_2d);
    glBlendEquationSeparate((GLenum)old_blend_equation_rgb, (GLenum)old_blend_equation_alpha);
    glBlendFuncSeparate((GLenum)old_blend_src_rgb, (GLenum)old_blend_dst_rgb, (GLenum)old_blend_src_alpha, (GLenum)old_blend_dst_alpha);
    glViewport(old_viewport[0], old_viewport[1], old_viewport[2], old_viewport[3]);
    glScissor(old_scissor_box[0], old_scissor_box[1], old_scissor_box[2], old_scissor_box[3]);
    if (old_blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (old_cull_face) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    if (old_depth_test) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (old_scissor_test) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);

clear:
    if (dev->hooks.frame_end)
        dev->hooks.frame_end(dev->hooks.userdata, dev->settle_gap != 0);
    nk_clear(&dev->ctx);
    nk_buffer_clear(&dev->cmds);
    nk_buffer_clear(&dev->vertices);
    nk_buffer_clear(&dev->elements);
    return dev->fail_convert == 0u;
}

/* Q8: единственная точка сбора GPU-времени кадра. gpu_frame_ns — результат
 * GL_TIME_ELAPSED последней ЗАКРЫТОЙ тайм-кверы (вне активной кверы это
 * завершённый предыдущий кадр; чтение блокирующее и потому допустимо
 * только вне измеряемого цикла). Счётчики — накопление текущего кадра
 * (после завершения кадра = полные значения кадра). Недоступные метрики
 * (кверы не созданы / кадра ещё не было) возвращают 0. */
NK_API void nk_sdl3_device_stats_get(struct nk_sdl3_device *dev,
                                     struct nk_sdl3_stats *out) {
    if (!out) return;
    out->gpu_frame_ns = 0;
    out->draw_calls = 0;
    out->upload_bytes = 0;
    out->vertices = 0;
    if (!dev) return;
    *out = dev->stats_live;
    if (dev->stats_enabled && dev->stats_ever_started) {
        int query = dev->stats_query_active
            ? (dev->stats_frame_parity ^ 1) /* предыдущий закрытый кадр */
            : dev->stats_frame_parity;      /* последний закрытый кадр */
        GLuint64 ns = 0;
        glGetQueryObjectui64v(dev->stats_queries[query], GL_QUERY_RESULT, &ns);
        out->gpu_frame_ns = (nk_size)ns;
    }
}

/* GFX-13: см. декларацию. ctx->cap — единственный источник предела:
 * nk_buffer хранит копию пула с userdata на контекст внутри устройства,
 * поэтому сеттер влияет на все последующие росты без пересоздания буфера. */
NK_API void nk_sdl3_set_buffer_caps(struct nk_sdl3_device *dev, nk_size max_vertices,
                                    nk_size max_elements, nk_size max_commands) {
    if (!dev) return;
    dev->buf_vtx.cap = max_vertices > NK_SDL3_VERTEX_BUFFER_CEILING
        ? NK_SDL3_VERTEX_BUFFER_CEILING : max_vertices;
    dev->buf_elem.cap = max_elements > NK_SDL3_ELEMENT_BUFFER_CEILING
        ? NK_SDL3_ELEMENT_BUFFER_CEILING : max_elements;
    dev->buf_cmd.cap = max_commands > NK_SDL3_COMMAND_BUFFER_CEILING
        ? NK_SDL3_COMMAND_BUFFER_CEILING : max_commands;
}

NK_API void nk_sdl3_render_fail_info(const struct nk_sdl3_device *dev,
                                     unsigned *convert_result, int *alloc_cause) {
    if (convert_result) *convert_result = dev ? dev->fail_convert : 0u;
    if (alloc_cause) *alloc_cause = dev ? dev->fail_cause : 0;
}

NK_API void nk_sdl3_set_hooks(struct nk_sdl3_device *dev, const struct nk_sdl3_hooks *hooks) {
    if (hooks) dev->hooks = *hooks;
    else memset(&dev->hooks, 0, sizeof(dev->hooks));
}

/* Системный clipboard -> Nuklear editor. */
static void nk_sdl3_clipboard_paste(nk_handle usr, struct nk_text_edit *edit) {
    const char *text = SDL_GetClipboardText();
    if (text) {
        nk_textedit_paste(edit, text, nk_strlen(text));
        SDL_free((void*)text);
    }
    (void)usr;
}

/* Nuklear editor -> системный clipboard. */
static void nk_sdl3_clipboard_copy(nk_handle usr, const char *text, int len) {
    (void)usr;
    if (!len) return;

    char *str = malloc((size_t)len + 1);
    if (!str) return;

    memcpy(str, text, (size_t)len);
    str[len] = '\0';
    SDL_SetClipboardText(str);
    free(str);
}

/* Создаёт share group этапа 2: общее для всех устройств группы состояние
 * публикации атласа (§3.1.1). Вызывается на контексте будущего владельца
 * (root); пустая группа GL-вызовов не делает. */
NK_API struct nk_sdl3_share_group *nk_sdl3_share_group_create(void) {
    struct nk_sdl3_share_group *group = calloc(1, sizeof(*group));
    if (!group) return NULL;
    group->active_font_slot = -1;
    group->staging_font_slot = -1;
    return group;
}

/* GFX-26: контракт destroy/release группы - все устройства сняты до вызова.
 * Enforcement: живые потребители (нарушение контракта прямым platform-вызовом
 * или будущим кодом) отсоединяются - group pointer обнуляется, устройства
 * продолжают рендерить деградированно (без wait-протокола публикации и без
 * atlas-слотов группы), UAF на freed-группе исключён. Render-пути устройств
 * NULL-безопасны по group. */
static void
nk_sdl3_group_detach_all(struct nk_sdl3_share_group *group)
{
    for (int i = 0; i < group->consumer_count; i++) {
        if (group->consumers[i]) group->consumers[i]->group = NULL;
    }
    group->consumer_count = 0;
}

/* Уничтожает share group. Вызывается на контексте владельца после shutdown
 * всех устройств группы (регистрация снимается в device_destroy). Пустая
 * группа без GL-ресурсов освобождается без GL-вызовов. */
NK_API void nk_sdl3_share_group_destroy(struct nk_sdl3_share_group *group) {
    if (!group) return;
    /* GFX-26: enforcement контракта (см. detach_all). */
    nk_sdl3_group_detach_all(group);
    /* GFX-03: shared-объекты, отложенные из-за недоступного контекста,
     * удаляются на этом (теперь доступном) контексте до разрушения группы. */
    nk_sdl3_group_drain_deferred(group);
    nk_sdl3_font_slot_clear(&group->fonts[0]);
    nk_sdl3_font_slot_clear(&group->fonts[1]);
    group->active_font_slot = -1;
    group->staging_font_slot = -1;
    /* Уничтожение ресурса (§3.1.1 п.2/7): fence текущей публикации живёт
     * до сюда - дальше ресурса нет. */
    if (group->atlas_publish.fence) glDeleteSync(group->atlas_publish.fence);
    free(group->deferred);
    free(group->consumers);
    free(group);
}

/* GFX-03: heap-only release группы для отказного teardown, где make-current
 * не удался: heap атласных слотов и deferred-массив освобождается, GL-объекты
 * (текстуры слотов, publish-fence, отложенные удаления) умирают вместе с
 * контекстом владельца, который уничтожается сразу после. Вызывать после
 * снятия регистрации всех устройств группы. */
NK_API void nk_sdl3_share_group_release_heap(struct nk_sdl3_share_group *group) {
    if (!group) return;
    /* GFX-26: enforcement контракта (см. detach_all). */
    nk_sdl3_group_detach_all(group);
    for (int i = 0; i < 2; i++)
        if (group->fonts[i].initialized) nk_font_atlas_clear(&group->fonts[i].atlas);
    group->active_font_slot = -1;
    group->staging_font_slot = -1;
    free(group->deferred);
    free(group->consumers);
    free(group);
}

/* GFX-03: отложить удаление shared-объекта до доступного контекста группы. */
NK_API void nk_sdl3_group_defer_object_delete(struct nk_sdl3_share_group *group,
                                              GLuint texture, GLsync fence) {
    if (!group) return;
    if (group->deferred_count == group->deferred_capacity) {
        int cap = group->deferred_capacity ? group->deferred_capacity * 2 : 4;
        struct nk_sdl3_deferred_object *grown =
            (struct nk_sdl3_deferred_object *)realloc(group->deferred, (size_t)cap * sizeof(*grown));
        if (!grown) return; /* объекты умирают с контекстом владельца */
        group->deferred = grown;
        group->deferred_capacity = cap;
    }
    group->deferred[group->deferred_count].texture = texture;
    group->deferred[group->deferred_count].fence = fence;
    group->deferred_count++;
}

/* GFX-03 (test seam): число отложенных удалений группы (0 при NULL). */
NK_API int nk_sdl3_group_deferred_count(const struct nk_sdl3_share_group *group) {
    return group ? group->deferred_count : 0;
}

/* GFX-03: исполнить отложенные удаления (wait-all frame-fence протокол
 * §3.1.1 п.6 - переиспользование GL-имени безопасно). Вызывается при
 * успешном make-current устройства группы или при destroy группы. */
NK_API void nk_sdl3_group_drain_deferred(struct nk_sdl3_share_group *group) {
    if (!group || group->deferred_count == 0) return;
    nk_sdl3_group_wait_all_frame_fences(group);
    for (int i = 0; i < group->deferred_count; i++) {
        if (group->deferred[i].fence) glDeleteSync(group->deferred[i].fence);
        if (group->deferred[i].texture) glDeleteTextures(1, &group->deferred[i].texture);
    }
    group->deferred_count = 0;
}

/* GFX-02 (test seam): число зарегистрированных устройств группы. */
NK_API int nk_sdl3_group_consumer_count(const struct nk_sdl3_share_group *group) {
    return group ? group->consumer_count : 0;
}

/* Создаёт Nuklear context и renderer backend. Share group обязательна:
 * устройство регистрируется в ней для протокола публикации атласа. */
NK_API struct nk_sdl3_device *nk_sdl3_init(SDL_Window *win, struct nk_sdl3_share_group *group,
                                           bool force_linear_fallback) {
    if (!win || !group) return NULL;

    struct nk_sdl3_device *dev = calloc(1, sizeof(*dev));
    if (!dev) return NULL;
    dev->ui_scale = 1.0f;
    dev->win = win;

    if (!nk_init_default(&dev->ctx, 0)) goto fail;

    dev->ctx.clip.copy = nk_sdl3_clipboard_copy;
    dev->ctx.clip.paste = nk_sdl3_clipboard_paste;
    dev->ctx.clip.userdata = nk_handle_ptr(0);

    if (!nk_sdl3_device_create(dev, force_linear_fallback)) goto fail_context;
    if (!SDL_StartTextInput(dev->win)) goto fail_device;
    if (!nk_sdl3_group_register(group, dev)) goto fail_device;
    return dev;

fail_device:
    SDL_StopTextInput(dev->win); /* регистрация могла упасть после успешного Start */
    nk_sdl3_device_destroy(dev);
fail_context:
    nk_free(&dev->ctx);
fail:
    free(dev);
    return NULL;
}

/* R03 RD-08: режим цветового pipeline устройства. */
NK_API bool nk_sdl3_device_srgb_pipeline(const struct nk_sdl3_device *dev) {
    return dev ? dev->srgb_backbuffer : false;
}

/* Q1: программа прозрачного представления. Источник — linear premul (16F);
 * выход — sRGB-доменный premul: rgb = encode(P.rgb/P.a)·P.a, a = P.a
 * (композитор применяет непрозрачность фона к sRGB-закодированному
 * straight-цвету — проверено Run-1 на DWM). VS общий с encode-blit
 * (gl_VertexID-квад без атрибутов), VAO общий. */
NK_INTERN bool nk_sdl3_transparent_blit_create(struct nk_sdl3_device *dev) {
    static const GLchar *vs =
        NK_SHADER_VERSION
        "uniform vec2 u_region;\n"
        "out vec2 uv;\n"
        "void main(){ vec2 p=vec2((gl_VertexID & 1), (gl_VertexID >> 1));"
        "uv=p*u_region; gl_Position=vec4(p*2.0-1.0,0.0,1.0); }\n";
    static const GLchar *fs =
        NK_SHADER_VERSION
        "in vec2 uv; out vec4 color; uniform sampler2D source;\n"
        "float forma_srgb_encode(float c){\n"
        "   return c <= 0.0031308f ? c * 12.92f\n"
        "                           : 1.055f * pow(c, 1.0f / 2.4f) - 0.055f;\n"
        "}\n"
        "void main(){\n"
        "   vec4 p = texture(source, uv);\n"
        "   float a = clamp(p.a, 0.0, 1.0);\n"
        "   vec3 straight = (a > 0.0) ? p.rgb / a : vec3(0.0);\n"
        "   straight = clamp(straight, 0.0, 1.0);\n"
        "   vec3 enc = vec3(forma_srgb_encode(straight.r),"
        "forma_srgb_encode(straight.g), forma_srgb_encode(straight.b));\n"
        "   color = vec4(enc * a, a);\n"
        "}\n";
    GLuint vert = glCreateShader(GL_VERTEX_SHADER);
    GLuint frag = vert ? glCreateShader(GL_FRAGMENT_SHADER) : 0;
    GLuint prog = frag ? glCreateProgram() : 0;
    bool ok = prog != 0;
    if (ok) {
        GLint status = GL_FALSE;
        glShaderSource(vert, 1, &vs, NULL);
        glShaderSource(frag, 1, &fs, NULL);
        glCompileShader(vert);
        glCompileShader(frag);
        glAttachShader(prog, vert);
        glAttachShader(prog, frag);
        glLinkProgram(prog);
        glGetProgramiv(prog, GL_LINK_STATUS, &status);
        ok = status == GL_TRUE;
    }
    if (ok) {
        dev->blit2_prog = prog;
        dev->blit2_vert = vert;
        dev->blit2_frag = frag;
        dev->blit2_region_loc = glGetUniformLocation(prog, "u_region");
        glUseProgram(prog);
        glUniform1i(glGetUniformLocation(prog, "source"), 0);
        glUseProgram(0);
    } else {
        if (vert) glDeleteShader(vert);
        if (frag) glDeleteShader(frag);
        if (prog) glDeleteProgram(prog);
    }
    return ok;
}

/* Растит линейный RGBA16F FBO фоллбека §5.6 (grow-only, как у Gaussian-
 * ёмкости: перевыделение только при первом превышении). Заодно лениво
 * создаёт программу encode-blit. Все объекты — на текущем контексте
 * устройства; отказ сохраняет предыдущие валидные ресурсы. */
NK_INTERN bool nk_sdl3_linear_capacity(struct nk_sdl3_device *dev, int width, int height) {
    /* Q1: прозрачное представление живёт на этом же FBO-пути и лениво
     * поднимает свою программу при первом прозрачном кадре. */
    if (dev->transparent_present && !dev->blit2_prog) {
        if (!nk_sdl3_transparent_blit_create(dev)) return false;
    }
    if (!dev->blit_prog) {
        static const GLchar *vs =
            NK_SHADER_VERSION
            "uniform vec2 u_region;\n"
            "out vec2 uv;\n"
            "void main(){ vec2 p=vec2((gl_VertexID & 1), (gl_VertexID >> 1));"
            "uv=p*u_region; gl_Position=vec4(p*2.0-1.0,0.0,1.0); }\n";
        static const GLchar *fs =
            NK_SHADER_VERSION
            "in vec2 uv; out vec4 color; uniform sampler2D source;\n"
            /* RD-02: точный кусочный энкод. Источник — linear premul (16F);
             * кадровый буфер в фоллбеке не sRGB-capable, поэтому записанные
             * байты остаются закодированными (GL_FRAMEBUFFER_SRGB выключен
             * зондом). */
            "float forma_srgb_encode(float c){\n"
            "   return c <= 0.0031308f ? c * 12.92f\n"
            "                           : 1.055f * pow(c, 1.0f / 2.4f) - 0.055f;\n"
            "}\n"
            "void main(){ vec4 v=texture(source,uv);\n"
            "color=vec4(forma_srgb_encode(v.r),forma_srgb_encode(v.g),"
            "forma_srgb_encode(v.b),v.a); }\n";
        GLuint vert = glCreateShader(GL_VERTEX_SHADER);
        GLuint frag = vert ? glCreateShader(GL_FRAGMENT_SHADER) : 0;
        GLuint prog = frag ? glCreateProgram() : 0;
        bool ok = prog != 0;
        if (ok) {
            glShaderSource(vert, 1, &vs, NULL);
            glShaderSource(frag, 1, &fs, NULL);
            glCompileShader(vert);
            glCompileShader(frag);
            glAttachShader(prog, vert);
            glAttachShader(prog, frag);
            glLinkProgram(prog);
            GLint status = GL_FALSE;
            glGetProgramiv(prog, GL_LINK_STATUS, &status);
            ok = status == GL_TRUE;
        }
        if (ok) {
            GLuint vao = 0;
            glGenVertexArrays(1, &vao);
            ok = vao != 0;
            if (ok) {
                dev->blit_prog = prog;
                dev->blit_vert = vert;
                dev->blit_frag = frag;
                dev->blit_vao = vao;
                dev->blit_region_loc = glGetUniformLocation(prog, "u_region");
                glUseProgram(prog);
                glUniform1i(glGetUniformLocation(prog, "source"), 0);
                glUseProgram(0);
            }
        }
        if (!ok) {
            if (vert) glDeleteShader(vert);
            if (frag) glDeleteShader(frag);
            if (prog) glDeleteProgram(prog);
            return false;
        }
    }
    /* Этап 1 (IA-24): линейная цель — квант 256 px по обеим сторонам
     * (интерактивный resize не гоняет пересоздание на каждый пиксель),
     * возврат избытка — после дебаунса streak (тот же порог, что у
     * региона изоляции). */
    const int Q = 256;
    int qw = ((width + Q - 1) / Q) * Q;
    int qh = ((height + Q - 1) / Q) * Q;
    if (width <= dev->linear_capacity_w && height <= dev->linear_capacity_h) {
        if (qw >= Q && qw < dev->linear_capacity_w &&
            qh >= Q && qh < dev->linear_capacity_h) {
            /* событийная пауза выдерживает дебаунс без дополнительных кадров
             * (§0.4): сжатие — первым кадром после пробуждения */
            if (!dev->settle_gap &&
                dev->linear_small_frames < NK_SDL3_ISO_SHRINK_FRAMES - 1) {
                dev->linear_small_frames++;
                return true;
            }
        } else {
            dev->linear_small_frames = 0;
            return true;
        }
    } else {
        dev->linear_small_frames = 0;
    }
    GLint maximum = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximum);
    if (width > maximum || height > maximum) return false;
    int w = qw, h = qh;
    GLuint texture = 0, fbo = 0;
    glGenTextures(1, &texture);
    if (!texture) return false;
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    while (glGetError() != GL_NO_ERROR) {}
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
    if (glGetError() != GL_NO_ERROR) { glDeleteTextures(1, &texture); return false; }
    glGenFramebuffers(1, &fbo);
    if (!fbo) { glDeleteTextures(1, &texture); return false; }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!complete) {
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &texture);
        return false;
    }
    if (dev->linear_tex) glDeleteTextures(1, &dev->linear_tex);
    if (dev->linear_fbo) glDeleteFramebuffers(1, &dev->linear_fbo);
    dev->linear_tex = texture;
    dev->linear_fbo = fbo;
    dev->linear_capacity_w = w;
    dev->linear_capacity_h = h;
    dev->linear_small_frames = 0;
    return true;
}

/* R03 RD-08 §5.6 + Q1: привязка кадровой цели. Основной путь — no-op:
 * кадровый буфер 0 кодирующий, платформа чистит и рисует прямо в него (как
 * до миграции). Фоллбек — FBO 16F; кадр целиком (UI, blur, shape-маска)
 * живёт в линейном premul-домене до encode-blit. Прозрачное окно всегда
 * идёт через FBO 16F, даже на основном пути: представление — sRGB-доменный
 * premul (frame_target_end), домен backbuffer-энкода для него не годится. */
NK_API bool nk_sdl3_device_frame_target_begin(struct nk_sdl3_device *dev) {
    if (!dev) return false;
    /* Кадровые часы §0.4: снимок в начале кадра (платформа вызывает эту
     * точку на каждом кадре до любых streak-решений: linear здесь, iso и
     * хук frame_end — в nk_sdl3_render тем же флагом). */
    {
        Uint64 now_ms = SDL_GetTicks();
        dev->settle_gap = (dev->settle_last_ms != 0 &&
            now_ms - dev->settle_last_ms >= NK_SDL3_IDLE_SETTLE_MS) ? 1 : 0;
        dev->settle_last_ms = now_ms;
    }
    if (dev->srgb_backbuffer && !dev->transparent_present) return true;
    int width = 0, height = 0;
    if (!SDL_GetWindowSizeInPixels(dev->win, &width, &height) ||
        width <= 0 || height <= 0) return false;
    if (!nk_sdl3_linear_capacity(dev, width, height)) return false;
    glBindFramebuffer(GL_FRAMEBUFFER, dev->linear_fbo);
    return true;
}

/* Q1: режим представления прозрачного окна. Вызывается платформой до
 * frame_target_begin (per-frame, значение — window->transparent_active). */
NK_API void nk_sdl3_device_set_transparent_present(struct nk_sdl3_device *dev, bool on) {
    if (dev) dev->transparent_present = on;
}

/* R03 RD-08 §5.6 + Q1: финал кадра. Фоллбек — encode-blit в кадровый буфер 0
 * и перепривязка 0 (порядок состояния платформенного frame_end между кадрами
 * сохраняется: после возврата всегда привязан 0). Основной путь — no-op.
 * Прозрачное представление — blit sRGB-доменного premul с ручным энкодом:
 * GL_FRAMEBUFFER_SRGB на время записи выключен и возвращён в прежнее
 * состояние после (на основном пути он включён; в фоллбеке уже выключен). */
NK_API void nk_sdl3_device_frame_target_end(struct nk_sdl3_device *dev) {
    if (!dev || !dev->linear_fbo) return;
    if (dev->srgb_backbuffer && !dev->transparent_present) return;
    int width = 0, height = 0;
    if (!SDL_GetWindowSizeInPixels(dev->win, &width, &height) ||
        width <= 0 || height <= 0) return;

    GLint old_program = 0, old_vao = 0, old_active_texture = 0, old_texture = 0;
    GLint old_viewport[4], old_scissor_box[4];
    GLboolean old_blend = glIsEnabled(GL_BLEND);
    GLboolean old_scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean old_srgb = glIsEnabled(GL_FRAMEBUFFER_SRGB);
    glGetIntegerv(GL_CURRENT_PROGRAM, &old_program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &old_vao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &old_active_texture);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &old_texture);
    glGetIntegerv(GL_VIEWPORT, old_viewport);
    glGetIntegerv(GL_SCISSOR_BOX, old_scissor_box);

    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    /* REG-02: ёмкость grow-only, после сжатия окна кадр занимает левый
     * верхний угол текстуры; без масштаба uv blit растянул бы долю ёмкости
     * на всё окно (видимое сжатие контента). */
    float region_x = (float)width / (float)dev->linear_capacity_w;
    float region_y = (float)height / (float)dev->linear_capacity_h;
    if (dev->transparent_present && dev->blit2_prog) {
        /* Q1: encode в шейдере — HW-энкод на записи должен быть выключен
         * (на sRGB-capable backbuffer он включён основным путём). */
        glDisable(GL_FRAMEBUFFER_SRGB);
        glUseProgram(dev->blit2_prog);
        glUniform2f(dev->blit2_region_loc, region_x, region_y);
        glBindVertexArray(dev->blit_vao);
        glBindTexture(GL_TEXTURE_2D, dev->linear_tex);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        if (old_srgb) glEnable(GL_FRAMEBUFFER_SRGB); else glDisable(GL_FRAMEBUFFER_SRGB);
    } else {
        glUseProgram(dev->blit_prog);
        glUniform2f(dev->blit_region_loc, region_x, region_y);
        glBindVertexArray(dev->blit_vao);
        glBindTexture(GL_TEXTURE_2D, dev->linear_tex);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    glBindTexture(GL_TEXTURE_2D, (GLuint)old_texture);
    glActiveTexture((GLenum)old_active_texture);
    glUseProgram((GLuint)old_program);
    glBindVertexArray((GLuint)old_vao);
    glViewport(old_viewport[0], old_viewport[1], old_viewport[2], old_viewport[3]);
    glScissor(old_scissor_box[0], old_scissor_box[1], old_scissor_box[2], old_scissor_box[3]);
    if (old_blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (old_scissor) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
}

/* Nuklear context устройства (живёт внутри устройства, адрес стабилен). */
NK_API struct nk_context *nk_sdl3_context(struct nk_sdl3_device *dev) {
    return dev ? &dev->ctx : NULL;
}

NK_API void nk_sdl3_set_ui_scale(struct nk_sdl3_device *dev, float scale) {
    dev->ui_scale = isfinite(scale) && scale > 0.0f ? scale : 1.0f;
}

NK_API void nk_sdl3_set_private_fonts(struct nk_sdl3_device *dev, bool enabled) {
    if (!dev || dev->private_fonts_enabled == enabled) return;
    dev->private_fonts_enabled = enabled;
    if (enabled) {
        /* Свежие слоты и валидные индексы на включение: calloc-нуль оставил
         * бы active_slot = 0 (ссылка на незапечённый слот). */
        memset(dev->private_fonts, 0, sizeof(dev->private_fonts));
        dev->private_active_slot = -1;
        dev->private_staging_slot = -1;
    }
}

/*
 * Начинает transactional font atlas rebuild. Этап 2: атлас живёт в share
 * group; begin может вызвать любое устройство группы (в platform-слое это
 * делает root), группа хранит оба поколения.
 *
 * Active atlas остаётся полностью нетронутым. Новый atlas создаётся во
 * втором slot и становится staging generation.
 *
 * Одновременно может существовать только один staging rebuild.
 */
NK_API bool nk_sdl3_font_stash_begin(struct nk_sdl3_device *dev, struct nk_font_atlas **atlas) {
    if (!atlas) return false;

    /*
     * Этап 7 (per-surface DPI): приватный путь спутника. Transactional
     * rebuild — как в группе (active нетронут до успешного end), но без
     * wait потребителей и без слота группы: набор никем не потребляется,
     * а переписываемый слот семплируется только этим же контекстом, где
     * удаление GL-текстуры отложено до конца использования (нет
     * межконтекстной гонки, ради которой в группе ставится wait-all).
     */
    if (dev->private_fonts_enabled) {
        if (dev->private_staging_slot >= 0) return false;
        int slot_index = dev->private_active_slot == 0 ? 1 : 0;
        struct nk_sdl3_font_slot *slot = &dev->private_fonts[slot_index];
        nk_sdl3_font_slot_clear(slot);
        nk_font_atlas_init_default(&slot->atlas);
        nk_font_atlas_begin(&slot->atlas);
        slot->initialized = true;
        dev->private_staging_slot = slot_index;
        *atlas = &slot->atlas;
        return true;
    }

    struct nk_sdl3_share_group *group = dev->group;
    if (!group || group->staging_font_slot >= 0) return false;

    int slot_index = group->active_font_slot == 0 ? 1 : 0;
    struct nk_sdl3_font_slot *slot = &group->fonts[slot_index];

    /*
     * Неактивный slot обычно уже пуст после предыдущего commit.
     * Очистка здесь также делает begin устойчивым к ранее прерванной
     * незавершённой staging generation.
     *
     * §3.1.1 п.4 (wait-all): staging-слот, бывший active поколением <= N-2,
     * переписывается только после glWaitSync fence ТЕКУЩЕГО кадра каждого
     * потребителя группы (кроме производителя): старые кадры, семплировавшие
     * слот N-1, покрыты FIFO только последним fence потребителя; условная
     * выборка по frame_seen == slot_generation[S] оставляла гонку. Fence
     * сигналятся мгновенно (фактически уже завершены), cost ~0.
     */
    nk_sdl3_group_wait_consumers(group, dev);
    nk_sdl3_font_slot_clear(slot);
    nk_font_atlas_init_default(&slot->atlas);
    nk_font_atlas_begin(&slot->atlas);

    slot->initialized = true;
    group->staging_font_slot = slot_index;
    *atlas = &slot->atlas;
    return true;
}

/*
 * Отменяет текущий transactional rebuild.
 *
 * Active atlas, его texture, tex_null и текущий Nuklear font остаются
 * неизменными.
 */
NK_API void nk_sdl3_font_stash_abort(struct nk_sdl3_device *dev) {
    if (dev->private_fonts_enabled) {
        if (dev->private_staging_slot < 0) return;
        nk_sdl3_font_slot_clear(&dev->private_fonts[dev->private_staging_slot]);
        dev->private_staging_slot = -1;
        return;
    }
    struct nk_sdl3_share_group *group = dev->group;
    if (!group || group->staging_font_slot < 0) return;
    nk_sdl3_font_slot_clear(&group->fonts[group->staging_font_slot]);
    group->staging_font_slot = -1;
}

/*
 * Завершает transactional rebuild и атомарно переключает generation.
 *
 * До успешного bake и создания новой GL texture active atlas не изменяется.
 * После успешной подготовки staging generation:
 *
 * 1. завершается новый Nuklear atlas;
 * 2. staging становится active;
 * 3. Nuklear style переключается на default нового atlas (у производителя);
 * 4. только затем уничтожается старое поколение.
 *
 * Потребители группы догоняют новое поколение в nk_sdl3_render (дисциплина
 * generation); спутники платформенного слоя синхронно пере-adopt'ят шрифты
 * root — этап 7: пере-пекут свои ПРИВАТНЫЕ наборы (stash-путь выше), группа
 * используется ими только для потребления изображений.
 */
NK_API bool nk_sdl3_font_stash_end(struct nk_sdl3_device *dev) {
    if (dev->private_fonts_enabled) {
        if (dev->private_staging_slot < 0) return false;
        int new_index = dev->private_staging_slot;
        struct nk_sdl3_font_slot *new_slot = &dev->private_fonts[new_index];
        const void *image;
        int width, height;

        image = nk_font_atlas_bake(&new_slot->atlas, &width, &height, NK_FONT_ATLAS_ALPHA8);
        if (!image || width <= 0 || height <= 0) {
            nk_sdl3_font_stash_abort(dev);
            return false;
        }

        GLuint texture = nk_sdl3_device_create_atlas_texture(image, width, height);
        if (!texture) {
            nk_sdl3_font_stash_abort(dev);
            return false;
        }

        new_slot->texture = texture;
        new_slot->atlas_width = width;
        new_slot->atlas_height = height;
        nk_font_atlas_end(&new_slot->atlas, nk_handle_id((int)new_slot->texture), &new_slot->tex_null);

        int old_index = dev->private_active_slot;
        dev->private_active_slot = new_index;
        dev->private_staging_slot = -1;
        if (new_slot->atlas.default_font)
            nk_style_set_font(&dev->ctx, &new_slot->atlas.default_font->handle);
        if (old_index >= 0 && old_index != new_index)
            nk_sdl3_font_slot_clear(&dev->private_fonts[old_index]);
        return true;
    }

    struct nk_sdl3_share_group *group = dev->group;
    if (!group || group->staging_font_slot < 0) return false;

    int new_index = group->staging_font_slot;
    struct nk_sdl3_font_slot *new_slot = &group->fonts[new_index];
    const void *image;
    int width, height;

    image = nk_font_atlas_bake(&new_slot->atlas, &width, &height, NK_FONT_ATLAS_ALPHA8);
    if (!image || width <= 0 || height <= 0) {
        nk_sdl3_font_stash_abort(dev);
        return false;
    }

    GLuint texture = nk_sdl3_device_create_atlas_texture(image, width, height);
    if (!texture) {
        nk_sdl3_font_stash_abort(dev);
        return false;
    }

    new_slot->texture = texture;
    new_slot->atlas_width = width;
    new_slot->atlas_height = height;
    nk_font_atlas_end(&new_slot->atlas, nk_handle_id((int)new_slot->texture), &new_slot->tex_null);

    /*
     * §3.1.1 п.1-2: публикация атласа. Fence ставится после записи
     * staging-текстуры (upload уже в командном потоке этого контекста),
     * glFlush делает запись видимой consumers share-group. Fence
     * предыдущей публикации удаляется только здесь (supersession, п.2):
     * пока он текущий, скрытый потребитель ждёт его после пробуждения.
     */
    {
        GLsync sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        glFlush();
        if (group->atlas_publish.fence) glDeleteSync(group->atlas_publish.fence);
        group->atlas_publish.active_id = new_slot->texture;
        group->atlas_publish.staging_id = 0;
        group->atlas_publish.generation += 1;
        group->atlas_publish.fence = sync;
        group->slot_generation[new_index] = group->atlas_publish.generation;
    }

    int old_index = group->active_font_slot;
    group->active_font_slot = new_index;
    group->staging_font_slot = -1;

    if (new_slot->atlas.default_font) nk_style_set_font(&dev->ctx, &new_slot->atlas.default_font->handle);

    /*
     * Старое поколение уничтожается только после полного переключения
     * renderer и Nuklear context на новое (wait-all уже был в begin;
     * между begin и end никто не рендерил, однопоточный UI).
     */
    if (old_index >= 0 && old_index != new_index) nk_sdl3_font_slot_clear(&group->fonts[old_index]);
    return true;
}

NK_API bool nk_sdl3_font_atlas_size(struct nk_sdl3_device *dev, int *width, int *height) {
    struct nk_sdl3_share_group *group = dev->group;
    if (!width || !height) return false;
    *width = 0;
    *height = 0;
    if (dev->private_fonts_enabled) {
        if (dev->private_active_slot < 0) return true;
        *width = dev->private_fonts[dev->private_active_slot].atlas_width;
        *height = dev->private_fonts[dev->private_active_slot].atlas_height;
        return true;
    }
    if (!group || group->active_font_slot < 0) return true;
    *width = group->fonts[group->active_font_slot].atlas_width;
    *height = group->fonts[group->active_font_slot].atlas_height;
    return true;
}

/* Обрабатывает grab/ungrab мыши, запрошенный Nuklear. */
NK_API void nk_sdl3_handle_grab(struct nk_sdl3_device *dev) {
    struct nk_context *ctx = &dev->ctx;

    /* Тестовая сборка: SDL_SetWindowRelativeMouseMode захватывает
     * ФИЗИЧЕСКИЙ курсор ОС (и у скрытого окна теста), а warp при ungrab
     * двигает реальный курсор — в батарее это перехват мыши у оператора.
     * Grab-семантика Nuklear внутри контекста сохраняется (pin pos при
     * dragged), глобальные побочные эффекты SDL подавляются. Injection
     * событий не зависит от relative mode, ветвлений на него в бэкенде
     * нет. Production env не читает. */
    #ifdef FORMA_TEST_WINDOWS_HIDDEN
    if (ctx->input.mouse.grabbed) {
        ctx->input.mouse.pos.x = ctx->input.mouse.prev.x;
        ctx->input.mouse.pos.y = ctx->input.mouse.prev.y;
    }
    return;
    #endif

    if (ctx->input.mouse.grab) {
        SDL_SetWindowRelativeMouseMode(dev->win, true);
    } else if (ctx->input.mouse.ungrab) {
        SDL_SetWindowRelativeMouseMode(dev->win, false);
        SDL_WarpMouseInWindow(dev->win, ctx->input.mouse.prev.x * dev->ui_scale, ctx->input.mouse.prev.y * dev->ui_scale);
    } else if (ctx->input.mouse.grabbed) {
        ctx->input.mouse.pos.x = ctx->input.mouse.prev.x;
        ctx->input.mouse.pos.y = ctx->input.mouse.prev.y;
    }
}

NK_INTERN void nk_sdl3_key_track_reset(struct nk_sdl3_device *dev) {
    for (int i = 0; i < NK_SDL3_KEY_TRACK_MAX; i++) {
        dev->key_track[i].code = 0;
        dev->key_track[i].count = 0;
    }
}

/* Сбрасывает удерживаемые Nuklear input states при потере фокуса. */
NK_INTERN void nk_sdl3_release_input(struct nk_sdl3_device *dev, struct nk_context *ctx) {
    int i;
    const float x = ctx->input.mouse.pos.x;
    const float y = ctx->input.mouse.pos.y;

    for (i = 0; i < NK_KEY_MAX; i++) nk_input_key(ctx, (enum nk_keys)i, 0);
    for (i = 0; i < NK_BUTTON_MAX; i++) nk_input_button(ctx, (enum nk_buttons)i, x, y, 0);
    nk_sdl3_key_track_reset(dev);
    /* A07: записи владельцев сброшены вместе с key_track. */
    for (i = 0; i < NK_KEY_MAX; i++) dev->key_down_count[i] = 0;

    ctx->input.mouse.grab = 0;
    ctx->input.mouse.grabbed = 0;
    ctx->input.mouse.ungrab = 0;
    #ifndef FORMA_TEST_WINDOWS_HIDDEN
    SDL_SetWindowRelativeMouseMode(dev->win, false);
    #endif
}

/*
 * Единая таблица соответствия SDL-клавиш ключам Nuklear - единственный
 * источник истины для KEY-DOWN (декларация в шапке файла; компилируется в
 * TU NK_SDL3_GL3_IMPLEMENTATION). Бэкенд кормит nk_input_key по ней, маска
 * prevent_default (0.9.1 §1) берёт тот же набор для обнуления кадровой
 * активности ключа.
 * Эксклюзивность обязательна: один SDL-переход - ровно одна пара
 * (ключ, down). Маскированные пары (down && ctrl / down && !ctrl)
 * запрещены: nk_input_key увеличивает clicked безусловно, и неактивный
 * вариант срабатывает на plain-тапе через (!down && clicked >= 2)
 * (до 0.9.1 это был форк-баг: plain Left прыгал по словам, plain
 * z/a давали UNDO/SELECT_ALL).
 * R03: KEY-UP в таблицу не смотрит - он освобождает отображение,
 * записанное key-down в key_track (модификаторы могли измениться, пока
 * клавиша удерживалась).
 */
int nk_sdl3_key_map(int keycode, unsigned int mod, int down,
                    int out_keys[2], int out_downs[2]) {
    int ctrl_down = (mod & SDL_KMOD_CTRL) != 0;
    int shift_down = (mod & SDL_KMOD_SHIFT) != 0;
    int n = 0;
    switch (keycode) {
        case SDLK_RSHIFT:
        case SDLK_LSHIFT: out_keys[n] = NK_KEY_SHIFT; out_downs[n] = shift_down; n++; break;
        case SDLK_DELETE: out_keys[n] = NK_KEY_DEL; out_downs[n] = down; n++; break;
        case SDLK_KP_ENTER:
        case SDLK_RETURN: out_keys[n] = NK_KEY_ENTER; out_downs[n] = down; n++; break;
        case SDLK_TAB: out_keys[n] = NK_KEY_TAB; out_downs[n] = down; n++; break;
        case SDLK_BACKSPACE: out_keys[n] = NK_KEY_BACKSPACE; out_downs[n] = down; n++; break;
        case SDLK_HOME:
            out_keys[n] = NK_KEY_TEXT_START; out_downs[n] = down; n++;
            out_keys[n] = NK_KEY_SCROLL_START; out_downs[n] = down; n++;
            break;
        case SDLK_END:
            out_keys[n] = NK_KEY_TEXT_END; out_downs[n] = down; n++;
            out_keys[n] = NK_KEY_SCROLL_END; out_downs[n] = down; n++;
            break;
        case SDLK_PAGEDOWN: out_keys[n] = NK_KEY_SCROLL_DOWN; out_downs[n] = down; n++; break;
        case SDLK_PAGEUP: out_keys[n] = NK_KEY_SCROLL_UP; out_downs[n] = down; n++; break;
        case SDLK_Z: if (ctrl_down) { out_keys[n] = NK_KEY_TEXT_UNDO; out_downs[n] = down; n++; } break;
        case SDLK_R: if (ctrl_down) { out_keys[n] = NK_KEY_TEXT_REDO; out_downs[n] = down; n++; } break;
        case SDLK_C: if (ctrl_down) { out_keys[n] = NK_KEY_COPY; out_downs[n] = down; n++; } break;
        case SDLK_V: if (ctrl_down) { out_keys[n] = NK_KEY_PASTE; out_downs[n] = down; n++; } break;
        case SDLK_X: if (ctrl_down) { out_keys[n] = NK_KEY_CUT; out_downs[n] = down; n++; } break;
        case SDLK_B: if (ctrl_down) { out_keys[n] = NK_KEY_TEXT_LINE_START; out_downs[n] = down; n++; } break;
        case SDLK_E: if (ctrl_down) { out_keys[n] = NK_KEY_TEXT_LINE_END; out_downs[n] = down; n++; } break;
        case SDLK_UP: out_keys[n] = NK_KEY_UP; out_downs[n] = down; n++; break;
        case SDLK_DOWN: out_keys[n] = NK_KEY_DOWN; out_downs[n] = down; n++; break;
        case SDLK_ESCAPE: out_keys[n] = NK_KEY_TEXT_RESET_MODE; out_downs[n] = down; n++; break;
        case SDLK_INSERT: out_keys[n] = NK_KEY_TEXT_INSERT_MODE; out_downs[n] = down; n++; break;
        case SDLK_A: if (ctrl_down) { out_keys[n] = NK_KEY_TEXT_SELECT_ALL; out_downs[n] = down; n++; } break;
        case SDLK_LEFT:
            out_keys[n] = ctrl_down ? NK_KEY_TEXT_WORD_LEFT : NK_KEY_LEFT;
            out_downs[n] = down; n++;
            break;
        case SDLK_RIGHT:
            out_keys[n] = ctrl_down ? NK_KEY_TEXT_WORD_RIGHT : NK_KEY_RIGHT;
            out_downs[n] = down; n++;
            break;
    }
    return n;
}

/* R03: логическая запись key-down. Отображение count>0 записывается или
 * перезаписывается; count == 0 (буква без Ctrl) прежнюю запись сохраняет -
 * её ключ остаётся нажатым в Nuklear и должен быть поднят физическим
 * key-up. */
NK_INTERN int nk_sdl3_key_track_find(struct nk_sdl3_device *dev, int code) {
    for (int i = 0; i < NK_SDL3_KEY_TRACK_MAX; i++)
        if (dev->key_track[i].code == code) return i;
    return -1;
}

/* A07: владелец логического ключа теряется (реальный key-up по записи,
 * вытеснение при переполнении таблицы): счётчик уменьшается, up уходит
 * только когда физических владельцев не осталось. */
NK_INTERN void nk_sdl3_key_owner_release(struct nk_sdl3_device *dev, struct nk_context *ctx, int key) {
    if (key < 0 || key >= NK_KEY_MAX) return;
    if (dev->key_down_count[key] > 0) dev->key_down_count[key]--;
    if (dev->key_down_count[key] > 0) return;
    if (!ctx->input.keyboard.keys[key].down) return;
    nk_input_key(ctx, (enum nk_keys)key, 0);
}

NK_INTERN void nk_sdl3_key_track_down(struct nk_sdl3_device *dev, int code, const int keys[2], int count) {
    int slot;
    if (count <= 0) return;
    slot = nk_sdl3_key_track_find(dev, code);
    if (slot < 0) {
        for (int i = 0; i < NK_SDL3_KEY_TRACK_MAX; i++)
            if (dev->key_track[i].code == 0) { slot = i; break; }
        if (slot < 0) {
            /* Переполнение: вытесняем слот 0. Запись теряется, будущий
             * key-up вытесненной клавиши ничего не поднимет, поэтому её
             * логические ключи освобождаются сейчас (A07). */
            struct nk_context *ctx = &dev->ctx;
            for (int i = 0; i < dev->key_track[0].count && i < 2; i++)
                nk_sdl3_key_owner_release(dev, ctx, dev->key_track[0].keys[i]);
            slot = 0;
        }
    }
    dev->key_track[slot].code = code;
    for (int i = 0; i < count && i < 2; i++) dev->key_track[slot].keys[i] = keys[i];
    dev->key_track[slot].count = count;
}

/* Логический key-up: ровно записанное отображение, запись освобождается. */
NK_INTERN int nk_sdl3_key_track_up(struct nk_sdl3_device *dev, int code, int out_keys[2]) {
    int slot = nk_sdl3_key_track_find(dev, code);
    int count;
    if (slot < 0) return 0;
    count = dev->key_track[slot].count;
    for (int i = 0; i < count && i < 2; i++) out_keys[i] = dev->key_track[slot].keys[i];
    dev->key_track[slot].code = 0;
    dev->key_track[slot].count = 0;
    return count;
}

/* Переводит SDL3 events в Nuklear input. */
NK_API int nk_sdl3_handle_event(struct nk_sdl3_device *dev, SDL_Event *evt) {
    struct nk_context *ctx = &dev->ctx;

    switch (evt->type) {
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            nk_sdl3_release_input(dev, ctx);
            return 1;

        /* FormaGUI fork (EVT-13): WM объявил не-NORMAL hit-test (draggable
         * strip / resize border) при удерживаемой кнопке - это момент
         * перехвата ввода системой: тот же путь release_input, что и при
         * потере фокуса, не даёт widget-press залипнуть через системный
         * move/resize (UP приходит в смещённых координатах или не
         * приходит вовсе). Без нажатой кнопки событие - штатный hover по
         * strip - ничего не меняет. */
        case SDL_EVENT_WINDOW_HIT_TEST:
            if (ctx->input.mouse.buttons[NK_BUTTON_LEFT].down ||
                ctx->input.mouse.buttons[NK_BUTTON_RIGHT].down ||
                ctx->input.mouse.buttons[NK_BUTTON_MIDDLE].down)
                nk_sdl3_release_input(dev, ctx);
            return 1;

        case SDL_EVENT_KEY_UP:
        case SDL_EVENT_KEY_DOWN: {
            int keys[2], downs[2] = {0, 0};
            int count = 0;
            int down = evt->type == SDL_EVENT_KEY_DOWN;
            int repeat_tracked = 0;
            if (down) {
                if (evt->key.repeat) {
                    /* Повтор удержания: down по записи key-down, не по
                     * текущим модификаторам - отпущенный Ctrl не
                     * перемаппирует удерживаемую клавишу (R03). */
                    int slot = nk_sdl3_key_track_find(dev, (int)evt->key.key);
                    if (slot >= 0 && dev->key_track[slot].count > 0) {
                        repeat_tracked = 1;
                        count = dev->key_track[slot].count;
                        for (int i = 0; i < count && i < 2; i++) {
                            keys[i] = dev->key_track[slot].keys[i];
                            downs[i] = 1;
                        }
                    } else {
                        /* Повтор без записи (потеря фокуса при удержании):
                         * plain-отображение с записью, чтобы физический
                         * key-up поднял ключ. */
                        count = nk_sdl3_key_map((int)evt->key.key, 0, 1, keys, downs);
                        nk_sdl3_key_track_down(dev, (int)evt->key.key, keys, count);
                    }
                } else {
                    count = nk_sdl3_key_map((int)evt->key.key, (unsigned)evt->key.mod, 1, keys, downs);
                    nk_sdl3_key_track_down(dev, (int)evt->key.key, keys, count);
                }
            } else {
                count = nk_sdl3_key_track_up(dev, (int)evt->key.key, keys);
            }
            for (int i = 0; i < count; i++) {
                int key = keys[i];
                if (down) {
                    if (repeat_tracked) {
                        /* Повтор по записи: владелец учтён исходным
                         * key-down, шлётся только авторепит down. */
                        nk_input_key(ctx, (enum nk_keys)key, 1);
                        continue;
                    }
                    {
                        int was = dev->key_down_count[key]++;
                        if (was > 0 && !evt->key.repeat) {
                            /* A07: второй физический владелец (RETURN +
                             * KP_ENTER -> ENTER) не удваивает clicked и
                             * не перезапускает down. */
                            continue;
                        }
                        /* Повтор без записи создаёт нового владельца и
                         * шлёт down для авторепита независимо от чужих
                         * владельцев того же логического ключа. */
                    }
                } else {
                    if (dev->key_down_count[key] > 0) dev->key_down_count[key]--;
                    /* A07: логический ключ отпускается, когда отпустил
                     * последний физический владелец, а не первый. */
                    if (dev->key_down_count[key] > 0) continue;
                    /* Два физических источника одного логического ключа
                     * или потеря фокуса: лишний up без перехода не
                     * генерирует (clicked++ безусловно). */
                    if (!ctx->input.keyboard.keys[key].down) continue;
                }
                nk_input_key(ctx, (enum nk_keys)key, downs[i]);
            }
            return 1;
        }

        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            int down = evt->type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            const float x = evt->button.x / dev->ui_scale;
            const float y = evt->button.y / dev->ui_scale;

            switch (evt->button.button) {
                case SDL_BUTTON_LEFT:
                    if (evt->button.clicks > 1) nk_input_button(ctx, NK_BUTTON_DOUBLE, x, y, down);
                    nk_input_button(ctx, NK_BUTTON_LEFT, x, y, down);
                    break;
                case SDL_BUTTON_MIDDLE: nk_input_button(ctx, NK_BUTTON_MIDDLE, x, y, down); break;
                case SDL_BUTTON_RIGHT: nk_input_button(ctx, NK_BUTTON_RIGHT, x, y, down); break;
            }
            return 1;
        }

        case SDL_EVENT_MOUSE_MOTION:
            if (ctx->input.mouse.grabbed) {
                float x = ctx->input.mouse.prev.x + evt->motion.xrel / dev->ui_scale;
                float y = ctx->input.mouse.prev.y + evt->motion.yrel / dev->ui_scale;
                nk_input_motion(ctx, x, y);
            } else {
                nk_input_motion(ctx, evt->motion.x / dev->ui_scale, evt->motion.y / dev->ui_scale);
            }
            return 1;

        case SDL_EVENT_TEXT_INPUT:
            /* Текст в Nuklear при pump не поступает (0.9.1 §1): платформа
             * staged-ит текстовые события кадра, а очередь текста Nuklear
             * собирается после dispatch с гранулярностью per-event
             * (prevent_default подписчика). */
            return 1;

        case SDL_EVENT_MOUSE_WHEEL: {
            float x = evt->wheel.x;
            float y = evt->wheel.y;
            if (evt->wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
                x = -x;
                y = -y;
            }
            nk_input_scroll(ctx, nk_vec2(x, y));
            return 1;
        }
    }

    return 0;
}

/* Завершает text input и освобождает Nuklear/OpenGL ресурсы. */
NK_API void nk_sdl3_shutdown(struct nk_sdl3_device *dev) {
    if (!dev || !dev->win) return;
    SDL_StopTextInput(dev->win);
    nk_free(&dev->ctx);
    /* Снятие регистрации из share group внутри device_destroy; атласные
     * слоты группы живут до nk_sdl3_share_group_destroy. */
    nk_sdl3_device_destroy(dev);
    free(dev);
}

/* GFX-03: heap-only release устройства, когда make-current недоступен и
 * GL-половина device_destroy исполнена быть не может. Heap устройства
 * (контекст, командные буферы, регистрация в группе, heap расширения через
 * device_release_heap_begin hook, heap-половина приватных атласных слотов)
 * освобождается полностью; GL-объекты (program/buffers/VAO/fence/текстуры
 * приватных слотов) умирают вместе с контекстом, который владелец уничтожает
 * сразу после отказного teardown. Heap-половина слотов — тот же инвариант,
 * что у nk_sdl3_share_group_release_heap: nk_font_atlas_clear без GL. */
NK_API void nk_sdl3_device_release_heap(struct nk_sdl3_device *dev) {
    if (!dev || !dev->win) return;
    SDL_StopTextInput(dev->win);
    if (dev->hooks.device_release_heap_begin)
        dev->hooks.device_release_heap_begin(dev->hooks.userdata);
    for (int i = 0; i < 2; i++)
        if (dev->private_fonts[i].initialized)
            nk_font_atlas_clear(&dev->private_fonts[i].atlas);
    dev->private_active_slot = -1;
    dev->private_staging_slot = -1;
    free(dev->shape_scratch);
    dev->shape_scratch = NULL;
    dev->shape_scratch_floats = 0;
    free(dev->iso_plan);
    dev->iso_plan = NULL;
    dev->iso_plan_count = dev->iso_plan_cap = 0;
    free(dev->iso_open_at);
    free(dev->iso_close_at);
    dev->iso_open_at = NULL;
    dev->iso_close_at = NULL;
    dev->iso_marker_cap = 0;
    /* Хост-массивы пула и стека проходов аллоцируются лениво в nk_sdl3_render;
     * отказной teardown освобождает их так же, как device_destroy. */
    free(dev->iso_pool.tex);
    free(dev->iso_pool.fbo);
    dev->iso_pool.tex = dev->iso_pool.fbo = NULL;
    dev->iso_pool.cap = 0;
    free(dev->iso_stack);
    dev->iso_stack = NULL;
    dev->iso_stack_cap = 0;
    nk_free(&dev->ctx);
    nk_sdl3_group_unregister(dev);
    nk_buffer_free(&dev->cmds);
    nk_buffer_free(&dev->vertices);
    nk_buffer_free(&dev->elements);
    free(dev);
}

#endif