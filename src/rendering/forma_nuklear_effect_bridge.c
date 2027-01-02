#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "nuklear_config.h"
#include <nuklear/nuklear.h>

#include "rendering/forma_effect_marker_internal.h"
#include "shaders/forma_gaussian_gl_internal.h"
#include "rendering/forma_nuklear_effect_bridge_internal.h"

/* G03: кадровые метки эффектов лежат в чанковом скретче. Чанки не
 * освобождаются между кадрами (free только в destroy), адреса меток
 * стабильны в течение всего кадра - userdata команд ссылается на адрес.
 * Сам скретч не растёт переаллокацией (перемещение записей уронило бы
 * адреса из userdata): растёт только параллельный индекс указателей,
 * сортируемый один раз за кадр при первом lookup, поэтому распознавание
 * команды в draw-цикле стоит O(log E) вместо O(E) обхода списка. */
#define FORMA_EFFECT_MARKER_CHUNK_ITEMS 64

struct forma_effect_marker {
    struct nk_rect bounds;
    float blur_radius;
    float corner_radius;
};

struct forma_effect_marker_chunk {
    struct forma_effect_marker_chunk *next;
    unsigned used;
    struct forma_effect_marker items[FORMA_EFFECT_MARKER_CHUNK_ITEMS];
};

static struct forma_effect_marker_chunk *forma_effect_chunks;
static const struct forma_effect_marker **forma_effect_index;
static size_t forma_effect_index_count;
static size_t forma_effect_index_capacity;
static bool forma_effect_index_sorted;

/* Этап 5 (FloatWin): per-device инстансы Gaussian. VAO и FBO — контейнерные
 * GL-объекты, не разделяются между контекстами share group, поэтому у каждого
 * nk_sdl3 device (root, спутники) собственный FormaGaussianGL. Ключ — userdata
 * хуков (FormaPlatformWindow устройства); реестр живёт на время жизни
 * устройств, инстанс создаётся лениво при первом эффекте устройства в его
 * контексте. Скретч маркеров остаётся глобальным: UI-поток сериализует кадры
 * окон (build → draw → frame_end каждого окна), маркеры кадрово-скоуплены. */
typedef struct {
    void *key;
    FormaGaussianGL *dev;
} FormaGaussianDevice;

static FormaGaussianDevice *forma_effect_devices;
static size_t forma_effect_device_count;
static size_t forma_effect_device_capacity;

static FormaGaussianGL *forma_effect_device_for(void *key, bool create) {
    for (size_t i = 0; i < forma_effect_device_count; i++)
        if (forma_effect_devices[i].key == key) return forma_effect_devices[i].dev;
    if (!create) return NULL;
    FormaGaussianGL *dev = calloc(1, sizeof(*dev));
    if (!dev) return NULL;
    if (forma_effect_device_count == forma_effect_device_capacity) {
        size_t capacity = forma_effect_device_capacity ? forma_effect_device_capacity * 2 : 4;
        FormaGaussianDevice *devices = realloc(forma_effect_devices, capacity * sizeof(*devices));
        if (!devices) {
            free(dev);
            return NULL;
        }
        forma_effect_devices = devices;
        forma_effect_device_capacity = capacity;
    }
    forma_effect_devices[forma_effect_device_count].key = key;
    forma_effect_devices[forma_effect_device_count].dev = dev;
    forma_effect_device_count++;
    return dev;
}

/* D09: указатели меток из разных malloc-чанков - несвязанные объекты,
 * реляционное сравнение "<"/">" для них не определено стандартом; порядок
 * задаётся целочисленным сравнением адресов (uintptr_t). */
static int forma_effect_marker_addr_cmp(const void *left, const void *right) {
    const struct forma_effect_marker *const *a = left;
    const struct forma_effect_marker *const *b = right;
    uintptr_t ia = (uintptr_t)*a;
    uintptr_t ib = (uintptr_t)*b;
    return (ia > ib) - (ia < ib);
}

void forma_nuklear_effect_bridge_clear(void *userdata, bool idle_gap) {
    /* GFX-06: кадровый тик устройства — окно экспоненциального backoff
     * транзитных отказов протикает только на frame_end.
     * §0.4: событийная пауза выдерживает streak усадки blur-ёмкости
     * целиком — пересоздание под квант происходит следующим кадром. */
    FormaGaussianGL *dev = forma_effect_device_for(userdata, false);
    if (dev) {
        if (idle_gap)
            dev->blur_small_frames = FORMA_GAUSS_SHRINK_FRAMES;
        else if (dev->blur_backoff_frames)
            dev->blur_backoff_frames--;
    }
    for (struct forma_effect_marker_chunk *chunk = forma_effect_chunks; chunk; chunk = chunk->next)
        chunk->used = 0;
    forma_effect_index_count = 0;
    forma_effect_index_sorted = true;
}

/* Не разыменовываем произвольный userdata: сверяем адрес только с нашими метками. */
static const struct forma_effect_marker *forma_effect_marker_lookup(nk_handle handle) {
    const struct forma_effect_marker *key = handle.ptr;
    if (!forma_effect_index_sorted) {
        /* 0/1 элемент отсортированы тривиально; при count==0 base==NULL, а
         * qsort объявляет первый аргумент nonnull (UBSan). */
        if (forma_effect_index_count > 1)
            qsort(forma_effect_index, forma_effect_index_count,
                  sizeof(*forma_effect_index), forma_effect_marker_addr_cmp);
        forma_effect_index_sorted = true;
    }
    size_t lo = 0, hi = forma_effect_index_count;
    uintptr_t ikey = (uintptr_t)key;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        uintptr_t imid = (uintptr_t)forma_effect_index[mid];
        if (imid == ikey) return forma_effect_index[mid];
        if (imid < ikey) lo = mid + 1;
        else hi = mid;
    }
    return NULL;
}

bool forma_effect_marker_gauss(struct nk_context *nk, struct nk_command_buffer *canvas, struct nk_rect bounds, float blur_radius, float corner_radius) {
    if (!nk || !canvas || !(blur_radius > 0.0f) || !(bounds.w > 0.0f) || !(bounds.h > 0.0f)) return false;

    struct forma_effect_marker_chunk *chunk = forma_effect_chunks;
    while (chunk && chunk->used == FORMA_EFFECT_MARKER_CHUNK_ITEMS) chunk = chunk->next;
    if (!chunk) {
        chunk = malloc(sizeof(*chunk));
        if (!chunk) return false;
        chunk->used = 0;
        chunk->next = forma_effect_chunks;
        forma_effect_chunks = chunk;
    }

    if (forma_effect_index_count == forma_effect_index_capacity) {
        size_t capacity = forma_effect_index_capacity ? forma_effect_index_capacity * 2 : 16;
        const struct forma_effect_marker **index = realloc(forma_effect_index, capacity * sizeof(*index));
        if (!index) return false;
        forma_effect_index = index;
        forma_effect_index_capacity = capacity;
    }

    struct forma_effect_marker *marker = &chunk->items[chunk->used++];
    marker->bounds = bounds;
    marker->blur_radius = blur_radius;
    /* Командный буфер хранит rounding как float (2.0.0), поэтому narrowing в
     * ushort-домен больше не нужен. Кламп к меньшей стороне прямоугольника
     * остаётся: шейдер Gaussian использует тот же контракт, что и
     * nk_draw_list_path_rect_to(). */
    marker->corner_radius = corner_radius > 0.0f ? corner_radius : 0.0f;
    float max_corner_radius = bounds.w < bounds.h ? bounds.w : bounds.h;
    if (marker->corner_radius > max_corner_radius) marker->corner_radius = max_corner_radius;
    forma_effect_index[forma_effect_index_count++] = marker;
    forma_effect_index_sorted = false;

    nk_handle previous = nk->userdata;
    nk_set_user_data(nk, nk_handle_ptr(marker));
    /* Геометрия нужна для ненулевого draw batch; backend пропускает её
     * только при успехе composite (GFX-05) — при отказе этот quad и есть
     * исходная отрисовка (запасная заливка региона). */
    nk_fill_rect(canvas, bounds, 0.0f, nk_rgba(255, 255, 255, 255));
    nk_set_user_data(nk, previous);
    return true;
}

bool forma_nuklear_effect_bridge_draw(void *userdata, const struct nk_draw_command *cmd, float scale_x, float scale_y, int framebuffer_w, int framebuffer_h, int frame_x, int frame_y, bool srgb_backbuffer) {
    if (!cmd) return false;
    const struct forma_effect_marker *marker = forma_effect_marker_lookup(cmd->userdata);
    if (!marker) return false;
    FormaGaussianGL *dev = forma_effect_device_for(userdata, true);
    if (!dev) return false;
    FormaGaussianBounds bounds = {
        .bounds = {marker->bounds.x, marker->bounds.y, marker->bounds.w, marker->bounds.h},
        .blur_radius = marker->blur_radius,
        .corner_radius = marker->corner_radius
    };
    FormaGaussianRect clip = {cmd->clip_rect.x, cmd->clip_rect.y, cmd->clip_rect.w, cmd->clip_rect.h};
    FormaGaussianScale scale = {scale_x, scale_y};
    /* B2: render_in_run лениво открывает серию (save/restore состояния —
     * один раз на серию подряд идущих эффектов, не на каждый эффект);
     * эффект, отсеянный геометрией, GL не вызывает вовсе.
     * GFX-05: suppression (true для backend) объявляется только при успехе
     * composite. false — команда уходит в обычный draw-проход: маркерный
     * quad остаётся запасной заливкой региона вместо «ничего вместо
     * исходной отрисовки». RD-09: srgb_backbuffer — домен текущего
     * кадрового буфера, задаёт формат copy_texture. */
    return forma_gaussian_gl_render_in_run(dev, &bounds, clip, scale, framebuffer_w, framebuffer_h, frame_x, frame_y, srgb_backbuffer);
}

/* Этап 1 (IA-01): размытие выходит за геометрию маркера на свой радиус —
 * регион изоляции обязан накрывать кайму. pad логический: физический радиус
 * ceil(radius*scale) покрывается им с запасом округления предскана. */
bool forma_nuklear_effect_bridge_iso_pad(void *userdata, const struct nk_draw_command *cmd, float *pad) {
    const struct forma_effect_marker *marker;
    (void)userdata;
    if (!cmd || !pad) return false;
    marker = forma_effect_marker_lookup(cmd->userdata);
    if (!marker || !(marker->blur_radius > 0.0f)) return false;
    *pad = marker->blur_radius;
    return true;
}

/* R5 (GFX-05) test seam: чистый lookup членства (тот же индекс, что у
 * draw-пути), без device-регистрации и без GL-вызовов. */
bool forma_nuklear_effect_bridge_recognize(const struct nk_draw_command *cmd) {
    return cmd && forma_effect_marker_lookup(cmd->userdata) != NULL;
}

/* B2: закрывает открытую серию эффектов перед первой обычной draw-командой
 * (и в конце draw-цикла). Без открытой серии run_end - no-op. */
void forma_nuklear_effect_bridge_before_regular(void *userdata) {
    FormaGaussianGL *dev = forma_effect_device_for(userdata, false);
    if (dev) forma_gaussian_gl_run_end(dev);
}

void forma_nuklear_effect_bridge_destroy(void *userdata) {
    for (size_t i = 0; i < forma_effect_device_count; i++) {
        if (forma_effect_devices[i].key != userdata) continue;
        forma_gaussian_gl_destroy(forma_effect_devices[i].dev);
        break;
    }
    forma_nuklear_effect_bridge_release_heap(userdata);
}

/* GFX-03: heap-часть destroy (отказной teardown без контекста). */
void forma_nuklear_effect_bridge_release_heap(void *userdata) {
    for (size_t i = 0; i < forma_effect_device_count; i++) {
        if (forma_effect_devices[i].key != userdata) continue;
        free(forma_effect_devices[i].dev);
        memmove(&forma_effect_devices[i], &forma_effect_devices[i + 1],
                (forma_effect_device_count - i - 1) * sizeof(*forma_effect_devices));
        forma_effect_device_count--;
        break;
    }
    /* Последний device снял инстанс: глобальный скретч маркеров и индекс
     * больше никому не нужны — освобождение сохраняет leak-free прогоны
     * тестов (без этого корневой destroy оставлял бы чанки до exit). */
    if (forma_effect_device_count == 0) {
        while (forma_effect_chunks) {
            struct forma_effect_marker_chunk *next = forma_effect_chunks->next;
            free(forma_effect_chunks);
            forma_effect_chunks = next;
        }
        free(forma_effect_index);
        forma_effect_index = NULL;
        forma_effect_index_count = 0;
        forma_effect_index_capacity = 0;
        forma_effect_index_sorted = true;
    }
}
