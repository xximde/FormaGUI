/* FORMA STUDIO — палитры тем и настройки внешнего вида. */
#include "app.h"

#include <string.h>

static FsThemeId g_theme = FS_THEME_OBSIDIAN;
static float g_corner = 8.0f;
static bool g_effects = true;
static bool g_animations = true;

const char *const FS_THEME_NAMES[FS_THEME_COUNT] = {
	"Obsidian", "Arctic", "Ember", "Emerald", "Porcelain"
};

FsThemeId fs_theme_id(void) { return g_theme; }
float fs_corner(void) { return g_corner; }
bool fs_effects_enabled(void) { return g_effects; }
bool fs_animations_enabled(void) { return g_animations; }

void fs_set_theme(FsThemeId id) { if (id >= 0 && id < FS_THEME_COUNT) g_theme = id; }
void fs_set_corner(float radius) { g_corner = radius; }
void fs_set_effects_enabled(bool on) { g_effects = on; }
void fs_set_animations_enabled(bool on) { g_animations = on; }

FormaColor fs_alpha(FormaColor c, uint8_t a) { return forma_color_rgba(c.r, c.g, c.b, a); }

/* C запрещает вызовы функций в static-инициализаторах, поэтому палитры
 * заполняются один раз при первом обращении. */
static FsTheme FS_THEMES[FS_THEME_COUNT];
static bool g_themes_ready;

#define FILL_THEME(t, W, TB, SB, C, CA, P, IN, B, BS, T, TD, TF, TBR, A, AD, ADP, OA, OK, WR, ER, INF, SEL, IB) do { \
	(t)->window = forma_color_rgb W; (t)->titlebar = forma_color_rgb TB; (t)->sidebar = forma_color_rgb SB; \
	(t)->card = forma_color_rgb C; (t)->card_alt = forma_color_rgb CA; (t)->panel = forma_color_rgb P; \
	(t)->inset = forma_color_rgb IN; (t)->border = forma_color_rgb B; (t)->border_soft = forma_color_rgb BS; \
	(t)->text = forma_color_rgb T; (t)->text_dim = forma_color_rgb TD; (t)->text_faint = forma_color_rgb TF; \
	(t)->text_bright = forma_color_rgb TBR; (t)->accent = forma_color_rgb A; (t)->accent_dim = forma_color_rgb AD; \
	(t)->accent_deep = forma_color_rgb ADP; (t)->on_accent = forma_color_rgb OA; (t)->ok = forma_color_rgb OK; \
	(t)->warn = forma_color_rgb WR; (t)->err = forma_color_rgb ER; (t)->info = forma_color_rgb INF; \
	(t)->selection = forma_color_rgb SEL; (t)->input_bg = forma_color_rgb IB; \
} while (0)

static void init_themes(void)
{
	if (g_themes_ready) return;
	/* Obsidian — тёмный фиолетовый */
	FILL_THEME(&FS_THEMES[FS_THEME_OBSIDIAN],
		(22, 20, 30), (28, 25, 40), (25, 22, 35), (35, 30, 49), (43, 37, 62),
		(28, 24, 40), (19, 16, 28), (60, 52, 86), (44, 38, 64),
		(233, 229, 245), (168, 160, 197), (116, 108, 148), (255, 255, 255),
		(146, 118, 240), (120, 94, 208), (58, 46, 104), (255, 255, 255),
		(96, 208, 143), (232, 180, 90), (235, 106, 106), (95, 180, 232),
		(54, 44, 92), (24, 21, 35));
	/* Arctic — тёмный сине-циановый */
	FILL_THEME(&FS_THEMES[FS_THEME_ARCTIC],
		(15, 23, 31), (20, 31, 41), (18, 27, 36), (24, 37, 49), (30, 47, 62),
		(20, 31, 41), (12, 19, 26), (48, 74, 96), (35, 54, 71),
		(228, 238, 245), (156, 180, 199), (104, 128, 148), (255, 255, 255),
		(64, 190, 222), (46, 152, 182), (24, 70, 88), (10, 18, 24),
		(88, 200, 138), (226, 170, 80), (230, 110, 110), (96, 168, 235),
		(26, 58, 76), (14, 22, 30));
	/* Ember — тёмный янтарно-оранжевый */
	FILL_THEME(&FS_THEMES[FS_THEME_EMBER],
		(27, 21, 14), (36, 28, 18), (32, 25, 16), (42, 33, 21), (53, 41, 26),
		(36, 28, 18), (22, 17, 11), (86, 66, 40), (64, 50, 30),
		(243, 234, 221), (193, 175, 149), (136, 121, 100), (255, 250, 242),
		(235, 152, 70), (200, 122, 52), (96, 60, 26), (30, 20, 10),
		(150, 195, 100), (230, 180, 90), (226, 106, 80), (220, 165, 90),
		(72, 54, 28), (22, 17, 11));
	/* Emerald — тёмный зелёный */
	FILL_THEME(&FS_THEMES[FS_THEME_EMERALD],
		(16, 25, 19), (21, 33, 25), (19, 29, 22), (26, 41, 31), (33, 52, 39),
		(21, 33, 25), (12, 19, 14), (50, 79, 60), (37, 58, 44),
		(227, 240, 231), (160, 188, 168), (108, 134, 116), (255, 255, 255),
		(84, 200, 140), (60, 160, 112), (28, 76, 52), (10, 22, 15),
		(96, 208, 143), (216, 180, 90), (226, 108, 108), (88, 184, 216),
		(30, 62, 44), (13, 21, 16));
	/* Porcelain — светлая нейтральная */
	FILL_THEME(&FS_THEMES[FS_THEME_PORCELAIN],
		(240, 238, 233), (227, 224, 216), (232, 229, 222), (255, 255, 255), (248, 246, 241),
		(235, 232, 225), (222, 219, 211), (204, 199, 188), (219, 214, 205),
		(44, 44, 52), (110, 110, 122), (155, 155, 166), (20, 20, 26),
		(92, 96, 205), (74, 78, 178), (214, 216, 240), (255, 255, 255),
		(56, 150, 100), (184, 130, 40), (196, 78, 72), (66, 118, 176),
		(224, 226, 248), (255, 255, 255));
	g_themes_ready = true;
}

const FsTheme *fs_theme(void)
{
	init_themes();
	return &FS_THEMES[g_theme];
}

void fs_status_colors(FsItemStatus status, FormaColor *bg, FormaColor *fg)
{
	const FsTheme *t = fs_theme();
	switch (status) {
	case WS_HEALTHY:  *bg = fs_alpha(t->ok, 38);   *fg = t->ok;   break;
	case WS_DEGRADED: *bg = fs_alpha(t->warn, 38); *fg = t->warn; break;
	case WS_OFFLINE:  *bg = fs_alpha(t->err, 38);  *fg = t->err;  break;
	case WS_SYNCING:  *bg = fs_alpha(t->info, 38); *fg = t->info; break;
	default:          *bg = t->inset;              *fg = t->text_dim; break;
	}
}

void fs_severity_colors(FsSeverity sev, FormaColor *bg, FormaColor *fg)
{
	const FsTheme *t = fs_theme();
	switch (sev) {
	case ACT_OK:   *bg = fs_alpha(t->ok, 38);   *fg = t->ok;   break;
	case ACT_WARN: *bg = fs_alpha(t->warn, 38); *fg = t->warn; break;
	case ACT_ERR:  *bg = fs_alpha(t->err, 38);  *fg = t->err;  break;
	default:       *bg = fs_alpha(t->info, 38); *fg = t->info; break;
	}
}
