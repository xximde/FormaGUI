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
 * потребителем группы. Возвращает устройство или NULL (partial-init пути
 * чистятся сами). После nk_sdl3_shutdown(dev) указатель устройства
 * недействителен. */
NK_API struct nk_sdl3_device *nk_sdl3_init(SDL_Window *win,
                                           struct nk_sdl3_share_group *group);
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
NK_API bool nk_sdl3_device_create(struct nk_sdl3_device *dev);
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
 *   - regular_draw_begin: перед каждым обычным draw (после command_intercept
 *     с false) и один раз после draw-цикла (перед восстановлением GL-состояния);
 *   - frame_end: в точке очистки кадра (в т.ч. при отказе nk_convert);
 *   - device_destroy_begin: в начале удаления GL-устройства, до разрушения
 *     шейдеров/буферов.
 * Все хуки получают userdata, заданный вместе с таблицей. Хуки могут менять
 * GL-состояние — бэкенд сохраняет/восстанавливает своё состояние кадра
 * независимо.
 */
struct nk_sdl3_hooks {
    void *userdata;
    bool (*command_intercept)(void *userdata, const struct nk_draw_command *cmd,
                              float scale_x, float scale_y,
                              int framebuffer_w, int framebuffer_h);
    void (*regular_draw_begin)(void *userdata);
    void (*frame_end)(void *userdata);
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

/* Формат вершины, генерируемой Nuklear. */
struct nk_sdl3_vertex {
    float position[2];
    float uv[2];
    nk_byte col[4];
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
    if (dev->frame_fence) {
        glDeleteSync(dev->frame_fence);
        dev->frame_fence = 0;
    }
    /* Этап 7: приватные атласные слоты device-owned, освобождаются вместе
     * с GL-ресурсами устройства (слоты группы живут до share_group_destroy). */
    for (int i = 0; i < 2; i++)
        nk_sdl3_font_slot_clear(&dev->private_fonts[i]);
    dev->private_active_slot = -1;
    dev->private_staging_slot = -1;
    /* Адрес устройства больше не участвует в wait-all протоколе группы. */
    nk_sdl3_group_unregister(dev);

    if (dev->hooks.frame_end)
        dev->hooks.frame_end(dev->hooks.userdata);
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

NK_API bool nk_sdl3_device_create(struct nk_sdl3_device *dev) {
    static const GLchar *vertex_shader =
        NK_SHADER_VERSION
        "uniform mat4 ProjMtx;\n"
        "in vec2 Position;\n"
        "in vec2 TexCoord;\n"
        "in vec4 Color;\n"
        "out vec2 Frag_UV;\n"
        "out vec4 Frag_Color;\n"
        "void main() {\n"
        "   Frag_UV = TexCoord;\n"
        "   Frag_Color = Color;\n"
        "   gl_Position = ProjMtx * vec4(Position.xy, 0, 1);\n"
        "}\n";
    static const GLchar *fragment_shader =
        NK_SHADER_VERSION
        "uniform sampler2D Texture;\n"
        "in vec2 Frag_UV;\n"
        "in vec4 Frag_Color;\n"
        "out vec4 Out_Color;\n"
        "void main(){\n"
        "   Out_Color = Frag_Color * texture(Texture, Frag_UV.st);\n"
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

    glShaderSource(dev->frag_shdr, 1, &fragment_shader, NULL);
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
    glVertexAttribPointer((GLuint)dev->attrib_col, 4, GL_UNSIGNED_BYTE, GL_TRUE, vs, (void*)vc);

    glBindVertexArray((GLuint)previous_vao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)previous_array_buffer);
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

/* Конвертирует command queue Nuklear и рисует её через OpenGL.
 * GFX-13: false = кадр не эмитирован целиком (см. декларацию); буферы после
 * отказа сохраняют согласованное состояние (очистка в clear-ветке штатная),
 * следующий кадр повторяет конвертацию с нуля — восстановление прозрачно. */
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

    logical_width = (float)width / dev->ui_scale;
    logical_height = (float)height / dev->ui_scale;

    ortho[0][0] /= logical_width;
    ortho[1][1] /= logical_height;

    scale.x = (float)display_width / logical_width;
    scale.y = (float)display_height / logical_height;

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

    glViewport(0, 0, display_width, display_height);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    /* A11: RGB-факторы прежние, alpha-канал кадрового буфера копится как
     * у straight-alpha composite (ONE, ONE_MINUS_SRC_ALPHA); glBlendFunc
     * здесь портил dst_a на (src_a*src_a + (1-src_a)*dst_a) и весь кадр
     * уходил с искажённым alpha при полупрозрачном UI. */
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_SCISSOR_TEST);
    glActiveTexture(GL_TEXTURE0);
    glUseProgram(dev->prog);
    glUniform1i(dev->uniform_tex, 0);
    glUniformMatrix4fv(dev->uniform_proj, 1, GL_FALSE, &ortho[0][0]);

    const struct nk_draw_command *cmd;
    size_t offset = 0;
    nk_flags convert_result;

    struct nk_convert_config config;
    static const struct nk_draw_vertex_layout_element vertex_layout[] = {
        { NK_VERTEX_POSITION, NK_FORMAT_FLOAT, NK_OFFSETOF(struct nk_sdl3_vertex, position) },
        { NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, NK_OFFSETOF(struct nk_sdl3_vertex, uv) },
        { NK_VERTEX_COLOR, NK_FORMAT_R8G8B8A8, NK_OFFSETOF(struct nk_sdl3_vertex, col) },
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

    nk_draw_foreach(cmd, &dev->ctx, &dev->cmds) {
        if (!cmd->elem_count) continue;
        if (dev->hooks.command_intercept &&
            dev->hooks.command_intercept(dev->hooks.userdata, cmd, scale.x, scale.y,
                                        display_width, display_height)) {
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
        glScissor(left, display_height - bottom, right - left, bottom - top);
        glDrawElements(GL_TRIANGLES, (GLsizei)cmd->elem_count, sizeof(nk_draw_index) == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT, (const void *)(uintptr_t)offset);
        offset += (size_t)cmd->elem_count * sizeof(nk_draw_index);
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
        dev->hooks.frame_end(dev->hooks.userdata);
    nk_clear(&dev->ctx);
    nk_buffer_clear(&dev->cmds);
    nk_buffer_clear(&dev->vertices);
    nk_buffer_clear(&dev->elements);
    return dev->fail_convert == 0u;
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
NK_API struct nk_sdl3_device *nk_sdl3_init(SDL_Window *win, struct nk_sdl3_share_group *group) {
    if (!win || !group) return NULL;

    struct nk_sdl3_device *dev = calloc(1, sizeof(*dev));
    if (!dev) return NULL;
    dev->ui_scale = 1.0f;
    dev->win = win;

    if (!nk_init_default(&dev->ctx, 0)) goto fail;

    dev->ctx.clip.copy = nk_sdl3_clipboard_copy;
    dev->ctx.clip.paste = nk_sdl3_clipboard_paste;
    dev->ctx.clip.userdata = nk_handle_ptr(0);

    if (!nk_sdl3_device_create(dev)) goto fail_context;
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
    SDL_SetWindowRelativeMouseMode(dev->win, false);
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
    nk_free(&dev->ctx);
    nk_sdl3_group_unregister(dev);
    nk_buffer_free(&dev->cmds);
    nk_buffer_free(&dev->vertices);
    nk_buffer_free(&dev->elements);
    free(dev);
}

#endif