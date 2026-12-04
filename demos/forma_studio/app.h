/*
 * FORMA STUDIO — флагманское демо FormaGUI 1.0.0.
 *
 * Единый заголовок приложения: состояние, темы, экраны, общие хелперы.
 * Только публичный API <forma/forma.h>; layout — Box и FloatLayout.
 */
#ifndef FS_APP_H
#define FS_APP_H

#include <forma/forma.h>

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

/* ============================ темы ============================ */

typedef enum {
	FS_THEME_OBSIDIAN,
	FS_THEME_ARCTIC,
	FS_THEME_EMBER,
	FS_THEME_EMERALD,
	FS_THEME_PORCELAIN,
	FS_THEME_COUNT
} FsThemeId;

extern const char *const FS_THEME_NAMES[FS_THEME_COUNT];

typedef struct {
	FormaColor window;        /* фон корня и окна */
	FormaColor titlebar;      /* titlebar */
	FormaColor sidebar;       /* навигационная колонка */
	FormaColor card;          /* поверхность карточки */
	FormaColor card_alt;      /* приподнятая поверхность */
	FormaColor panel;         /* глубокая панель (списки, таблицы) */
	FormaColor inset;         /* утопленные области (полосы прогресса, треки) */
	FormaColor border;        /* выраженная граница */
	FormaColor border_soft;   /* тихая граница */
	FormaColor text;          /* основной текст */
	FormaColor text_dim;      /* вторичный текст */
	FormaColor text_faint;    /* подписи */
	FormaColor text_bright;   /* акцентный заголовок */
	FormaColor accent;        /* основной акцент */
	FormaColor accent_dim;    /* акцент под давлением / вторичные кнопки */
	FormaColor accent_deep;   /* тёмный вариант акцента (selected nav) */
	FormaColor on_accent;     /* текст на акценте */
	FormaColor ok;            /* успех */
	FormaColor warn;          /* предупреждение */
	FormaColor err;           /* ошибка */
	FormaColor info;          /* информация */
	FormaColor selection;     /* выделенная строка/элемент */
	FormaColor input_bg;      /* фон полей ввода */
} FsTheme;

/* Текущая тема и настройки внешнего вида (theme.c). */
FsThemeId fs_theme_id(void);
const FsTheme *fs_theme(void);
float fs_corner(void);        /* базовый радиус скругления */
bool fs_effects_enabled(void);
bool fs_animations_enabled(void);
void fs_set_theme(FsThemeId id);
void fs_set_corner(float radius);
void fs_set_effects_enabled(bool on);
void fs_set_animations_enabled(bool on);

/* Полупрозрачный вариант цвета (для чипов и оверлеев). */
FormaColor fs_alpha(FormaColor c, uint8_t a);

/* ============================ данные ============================ */

typedef enum {
	WS_HEALTHY,
	WS_DEGRADED,
	WS_OFFLINE,
	WS_SYNCING,
	WS_STATUS_COUNT
} FsItemStatus;

extern const char *const FS_STATUS_NAMES[WS_STATUS_COUNT];

typedef enum { FS_CAT_CORE, FS_CAT_EDGE, FS_CAT_STORAGE, FS_CAT_CLIENT, FS_CAT_COUNT } FsCategory;
extern const char *const FS_CATEGORY_NAMES[FS_CAT_COUNT];

typedef struct {
	uint32_t id;
	char name[40];
	FsCategory category;
	char region[12];
	FsItemStatus status;
	int progress;          /* 0..100 */
	int load;              /* 0..100 */
	bool selected;
} FsRecord;

typedef enum { ACT_INFO, ACT_OK, ACT_WARN, ACT_ERR, ACT_SEV_COUNT } FsSeverity;
extern const char *const FS_SEVERITY_NAMES[ACT_SEV_COUNT];

typedef struct {
	uint32_t id;
	FsSeverity severity;
	char message[104];
	char source[20];
	time_t at;             /* метка времени записи */
} FsEntry;

/* Рабочее пространство (data.c). */
typedef struct {
	FsRecord items[128];
	int count;
	FsCategory filter_category;   /* FS_CAT_COUNT = все */
	FsItemStatus filter_status;   /* WS_STATUS_COUNT = все */
	char search[48];
	bool has_selection;
	uint32_t selected_id;
	uint32_t next_id;
} FsWorkspace;

typedef struct {
	FsEntry entries[256];
	int head;              /* следующая позиция записи */
	int count;
	uint32_t next_id;
	int filter_severity;   /* ACT_SEV_COUNT = все */
} FsActivity;

void fs_data_init(FsWorkspace *ws, FsActivity *act);
void fs_activity_push(FsActivity *act, FsSeverity sev, const char *source, const char *fmt, ...);
const char *fs_time_ago(time_t at);

/* ============================ приложение ============================ */

typedef enum {
	FS_SCREEN_OVERVIEW,
	FS_SCREEN_WORKSPACE,
	FS_SCREEN_COMPONENTS,
	FS_SCREEN_APPEARANCE,
	FS_SCREEN_ACTIVITY,
	FS_SCREEN_ABOUT,
	FS_SCREEN_COUNT
} FsScreenId;

extern const char *const FS_SCREEN_NAMES[FS_SCREEN_COUNT];
extern const char *const FS_SCREEN_TITLES[FS_SCREEN_COUNT];

typedef struct {
	bool open;
	uint32_t record_id;    /* для edit: ID правимой записи; 0 = добавление */
	FormaPopup *popup;
	FormaWidget *inputs[4];
	FormaWidget *title_label;
	FormaWidget *error_label;
	FormaWidget *save_btn;
	char error_buf[96];
} FsDialog;

typedef struct {
	FormaWindow *win;
	FormaScreenManager *screens;
	int win_w, win_h;        /* logical client size (events + config) */
	FormaFont *font_body;    /* 13 */
	FormaFont *font_ui;      /* 14, default окна */
	FormaFont *font_title;   /* 19 */
	FormaFont *font_hero;    /* 26 */
	FormaFont *font_mono;    /* 13 cascadia */

	FsWorkspace ws;
	FsActivity act;

	/* shell */
	FormaWidget *root;
	FormaWidget *screen_host;
	FormaWidget *nav_buttons[FS_SCREEN_COUNT];
	FormaWidget *status_badge;                    /* чип состояния в titlebar */
	char status_buf[128];

	/* activity badge на навигации */
	FormaWidget *nav_badge;
	char nav_badge_buf[16];
	int nav_badge_count;

	FsScreenId current;
	FsDialog dialog;       /* модальный диалог edit/confirm */
	uint32_t ctx_record_id;
	FormaPopup *ctx_menu;  /* контекстное меню списка */

	/* op-queue: мутации из колбэков кадра, применяемые после render */
	enum {
		FS_OP_NONE = 0,
		FS_OP_DIALOG_ADD,
		FS_OP_DIALOG_EDIT,
		FS_OP_DIALOG_REMOVE,
		FS_OP_DIALOG_RESTART,
		FS_OP_CLOSE_DIALOG,
		FS_OP_CTX_MENU,
		FS_OP_REORDER_FRONT,
		FS_OP_QUIT
	} op;
	uint32_t op_record_id;
	FormaWidget *op_reorder_widget;
	float op_menu_x, op_menu_y;

	float hero_pulse;      /* фаза анимации метрик Overview 0..1 */
	bool quit_requested;
} FsApp;

extern FsApp g_app;

/* ============================ kit (kit.c) ============================ */

FormaWidget *fs_box(FormaWidget *parent, FormaBoxDirection dir, float spacing);
FormaWidget *fs_box_ex(FormaWidget *parent, FormaBoxDirection dir, float spacing, float padding);
FormaWidget *fs_card(FormaWidget *parent, float padding, float radius);
FormaWidget *fs_spacer(FormaWidget *parent);
FormaWidget *fs_fixed_spacer(FormaWidget *parent, bool horizontal, float size);

FormaWidget *fs_label(FormaWidget *parent, const char *text, FormaColor color);
FormaWidget *fs_caption(FormaWidget *parent, const char *text);
FormaWidget *fs_heading(FormaWidget *parent, const char *text);
FormaWidget *fs_metric_label(FormaWidget *parent, const char *text);

FormaWidget *fs_button(FormaWidget *parent, const char *text, FormaButtonClickFn cb, void *ud);
FormaWidget *fs_button_accent(FormaWidget *parent, const char *text, FormaButtonClickFn cb, void *ud);
FormaWidget *fs_button_danger(FormaWidget *parent, const char *text, FormaButtonClickFn cb, void *ud);
FormaWidget *fs_chip(FormaWidget *parent, const char *text, FormaColor bg, FormaColor fg);

/* Цвета строки состояния: bg/fg чипа для статуса записи. */
void fs_status_colors(FsItemStatus status, FormaColor *bg, FormaColor *fg);
void fs_severity_colors(FsSeverity sev, FormaColor *bg, FormaColor *fg);

/* ============================ shell (shell.c) ============================ */

bool fs_shell_build(void);
void fs_shell_apply_theme(void);
void fs_shell_set_status(const char *fmt, ...);
void fs_shell_refresh_nav(void);
void fs_shell_update_badge(void);

/* Открытие экрана (навигация). */
void fs_navigate(FsScreenId id);

/* Блокировка глобальных клавиатурных шорткатов, когда фокус в поле ввода. */
void fs_register_key_blocker(FormaWidget *input);
void fs_unregister_key_blocker(FormaWidget *input);
bool fs_input_would_capture_keys(void);

/* Диалоги и очередь операций (app.c). */
void fs_open_dialog_add(void);
/* Путь к ассету относительно исполняемого файла (PLAT-28). */
const char *fs_asset_path(const char *rel, char *buf, size_t cap);
void fs_open_dialog_edit(uint32_t record_id);
void fs_open_dialog_remove(uint32_t record_id);
void fs_open_ctx_menu(float x, float y);
void fs_queue(int op, uint32_t record_id);
bool fs_apply_pending(void);   /* true - применена операция, нужен кадр */
void fs_close_dialog(void);
bool fs_input_would_capture_keys(void);

/* ============================ экраны ============================ */

/* Каждый экран: builder (один раз при старте, возвращает корень для
 * ScreenManager) + apply_theme. */
FormaWidget *fs_overview_build(FormaWidget *host);
void fs_overview_apply_theme(void);
void fs_overview_tick(void);       /* шаг анимации метрик */

FormaWidget *fs_workspace_build(FormaWidget *host);
void fs_workspace_apply_theme(void);
void fs_workspace_refresh(void);   /* пересборка фильтрованного вида */
void fs_workspace_sync_step(void); /* продвижение WS_SYNCING */

FormaWidget *fs_components_build(FormaWidget *host);
void fs_components_apply_theme(void);

FormaWidget *fs_appearance_build(FormaWidget *host);
void fs_appearance_apply_theme(void);

FormaWidget *fs_activity_build(FormaWidget *host);
void fs_activity_apply_theme(void);
void fs_activity_refresh(void);

FormaWidget *fs_about_build(FormaWidget *host);
void fs_about_apply_theme(void);

/* Полное применение темы ко всем экранам и оболочке. */
void fs_apply_theme_all(void);

#endif
