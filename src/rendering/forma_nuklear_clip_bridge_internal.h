#ifndef FORMA_NUKLEAR_CLIP_BRIDGE_INTERNAL_H
#define FORMA_NUKLEAR_CLIP_BRIDGE_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct nk_draw_list;

/*
 * Цепь геометрической обрезки (clipping §3/§4.2 п.7).
 *
 * Здесь живёт ЕДИНСТВЕННАЯ реализация обхода цепи: снап слоёв и правило
 * отбрасывания избыточных слоёв. Три потребителя вызывают её без вариантов,
 * поэтому рендер, внутренний hit-test и системный hit-test физически не
 * могут разойтись (D9):
 *   - hook clip_resolve (platform/sdl3.c) -> forma_clip_chain_walk;
 *   - forma_window_hit_test (core)        -> forma_clip_chain_hit;
 *   - forma_platform_hit_result (OS)      -> forma_clip_chain_hit.
 *
 * Цепь НЕ усекается никаким лимитом слоёв (D9): обход отдаёт все выжившие
 * слои, какой бы глубины ни была вложенность. Быстрым путём бэкенда остаются
 * первые NK_SDL3_CLIP_MAX_LAYERS слоёв в uniform-массиве; слои сверх них
 * бэкенд кладёт в layer-текстуру и считает тем же аналитическим кодом на
 * фрагмент — без AABB-подмены и без offscreen-проходов. Отбрасывается только
 * слой, чья rounded-область доказанно избыточна над внутренним выжившим.
 *
 * Модуль не аллокирует и не знает ни FormaWindow, ни platform: арена
 * принадлежит окну, сюда приходит только массив записей + draw list, из
 * которого берётся квант снапа. Никаких платформенных вызовов.
 */

#define FORMA_CLIP_SLOT_NONE 0xFFFFFFFFu

/*
 * Кодирование роли в clip_shape_id (разрешение D9) инкапсулировано здесь:
 * ни один вызывающий не пишет сдвиги руками. slot 0 не используется, значит
 * id 0 = «цепи нет» = штатный путь без маски.
 */
static inline unsigned int forma_clip_encode(unsigned int slot, unsigned int role) {
	return (slot << 2) | (role & 3u);
}
static inline unsigned int forma_clip_slot(unsigned int id) {
	return id ? (id >> 2) : 0u;
}
static inline unsigned int forma_clip_role(unsigned int id) {
	return id ? (id & 3u) : 0u;
}

/* Роль команды в цепи (зеркало enum nk_sdl3_clip_role; значения фиксированы
 * контрактом бэкенда, тип не импортируется, чтобы заголовок не тянул GL). */
#define FORMA_CLIP_ROLE_NONE 0u
#define FORMA_CLIP_ROLE_BASE 1u
#define FORMA_CLIP_ROLE_CLIP 2u
/* BASE с единичным (квадратным) покрытием: изолированная композиция группы
 * рисует её фон без повторного применения маски (маска применяется один раз
 * к композиту). Мост возвращает роль 3, когда обход ограничен этажом, а
 * первый необработанный слой — сам BASE-контейнер этажа. */
#define FORMA_CLIP_ROLE_BASE_SQUARE 3u

/*
 * Запись арены: геометрия контейнера ДО снапа, в координатах draw list
 * (логические px). Снап выполняется на лету в обходе, потому что квант
 * (|config.pixel_round|) становится известен только после nk_convert этого
 * кадра, а регистрация происходит раньше (traversal -> publish -> render).
 */
typedef struct FormaClipRecord {
	float x, y, w, h;
	float radius;     /* собственный rounding контейнера, до клампа */
	float bg_alpha;   /* альфа фона контейнера, 0 = фон не задан */
	uint32_t parent_slot; /* FORMA_CLIP_SLOT_NONE у корня цепи */
	uint8_t dead;     /* зарезервирована, но не закоммичена (group не открылась) */
} FormaClipRecord;

/* Слой маски после снапа и клампа радиуса — в тех же логических px. */
typedef struct FormaClipLayer {
	float x, y, w, h;
	float radius;
} FormaClipLayer;

typedef struct {
	size_t count;        /* выжившие слои, внешний -> внутренний */
	unsigned int role;   /* BASE сохраняется; содержимое CLIP/NONE по фону цепи */
	float bg_alpha;      /* альфа фона ближайшего к содержимому предка с фоном */
} FormaClipChain;

/*
 * Разбирает id в цепь. false — цепи нет (id == 0, мёртвый или невозможный
 * слот): вызывающий ведёт себя ровно как до геометрической обрезки.
 *
 * out_layers != NULL: заполняется *out->count слоями (внешний -> внутренний),
 * ёмкость буфера — ответственность вызывающего (подсчётный вызов с
 * out_layers == NULL даёт точное число). Вызов дважды допустим: обход
 * чистый, без состояния.
 *
 * list даёт квант снапа; NULL или нулевой pixel_round (вырожденный кадр)
 * оставляют геометрию неснапнутой, а раздутие правила отбрасывания берётся
 * в 1 логическом px.
 */
bool forma_clip_chain_walk(const FormaClipRecord *records, size_t record_count,
	unsigned int clip_shape_id, const struct nk_draw_list *list,
	FormaClipLayer *out_layers, FormaClipChain *out);

/*
 * Обход цепи с «этажом»: слой floor_slot и всё выше него НЕ входят в цепь.
 * floor_slot = FORMA_CLIP_SLOT_NONE — обычный полный обход (эквивалент
 * forma_clip_chain_walk).
 *
 * Назначение — изолированная композиция: содержимое группы рисуется в
 * промежуточный буфер с резолвами, ограниченными этажом группы, а маска
 * композита резолвится с этажом родительского прохода, поэтому маска
 * применяется к содержимому ровно один раз.
 *
 * Особый случай: первый слой под точкой резолва — сам BASE-контейнер этажа
 * (роль id == BASE, slot == floor_slot). Тогда фон контейнера в промежуточном
 * буфере — квадрат без маски: out->count = 0, out->role =
 * FORMA_CLIP_ROLE_BASE_SQUARE, out->bg_alpha = собственный фон записи. Слои
 * при этом не собираются (out_layers не трогается).
 *
 * Возврат false — «цепи нет над этажом» (id == 0, мёртвый/невозможный слот,
 * либо обход упёрся в этаж, не собрав ни одного слоя, и случай BASE_SQUARE
 * не применим): вызывающий ведёт себя как без маски.
 */
bool forma_clip_chain_walk_scoped(const FormaClipRecord *records, size_t record_count,
	unsigned int clip_shape_id, unsigned int floor_slot,
	const struct nk_draw_list *list,
	FormaClipLayer *out_layers, FormaClipChain *out);

/*
 * Точка (логические px) внутри цепи? true при отсутствии цепи. Материализации
 * слоёв нет: точность не зависит от ёмкости буферов на любой глубине.
 *
 * Граница маски — геометрическая: пиксель, чей центр вне rounded-области,
 * считается внешним, несмотря на AA-кромку (полоса <= 1 px, тот же класс,
 * что у различия scissor/snap сегодня).
 */
bool forma_clip_chain_hit(const FormaClipRecord *records, size_t record_count,
	unsigned int clip_shape_id, const struct nk_draw_list *list, float x, float y);

#endif
