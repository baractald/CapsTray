#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#define APP_NAME L"CapsTray"
#define MUTEX_NAME L"Local\\CapsTray_SingleInstance_Mutex"
#define RUN_VALUE_NAME L"CapsTray"
#define RUN_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define THEME_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"
#define THEME_VALUE L"SystemUsesLightTheme"

#define WM_TRAYICON (WM_APP + 1)
#define TIMER_ID 1
#define TIMER_INTERVAL_MS 100

#ifndef WM_WTSSESSION_CHANGE
#define WM_WTSSESSION_CHANGE 0x02B1
#endif
#ifndef NOTIFY_FOR_THIS_SESSION
#define NOTIFY_FOR_THIS_SESSION 0
#endif
#ifndef WTS_CONSOLE_CONNECT
#define WTS_CONSOLE_CONNECT 0x1
#endif
#ifndef WTS_REMOTE_CONNECT
#define WTS_REMOTE_CONNECT 0x3
#endif
#ifndef WTS_SESSION_LOGON
#define WTS_SESSION_LOGON 0x5
#endif
#ifndef WTS_SESSION_UNLOCK
#define WTS_SESSION_UNLOCK 0x8
#endif
#ifndef MSGFLT_ALLOW
#define MSGFLT_ALLOW 1
#endif

#define IDM_AUTOSTART 1001
#define IDM_EXIT 1002

#define IDM_THEME_AUTO  1101
#define IDM_THEME_LIGHT 1102
#define IDM_THEME_DARK  1103

#define IDM_LANG_AUTO 1201
#define IDM_LANG_EN   1202
#define IDM_LANG_ZH   1203
#define IDM_LANG_JA   1204

#define IDM_ABOUT     1301

/* Synthetic IDs for owner-drawn popup/title items (no command) */
#define IDM_THEME_MENU  1901
#define IDM_LANG_MENU   1902

#define APP_VERSION L"1.0.5"

#define SETTINGS_KEY L"Software\\CapsTray"
#define SETTINGS_THEME_VALUE L"ThemeOverride"
#define SETTINGS_LANG_VALUE  L"LangOverride"

/* Resource icon IDs (see res/app.rc) */
#define IDI_CAPS_ON_DARK   101
#define IDI_CAPS_OFF_DARK  102
#define IDI_CAPS_ON_LIGHT  103
#define IDI_CAPS_OFF_LIGHT 104

static HWND g_hwnd = NULL;
static NOTIFYICONDATAW g_nid;
static HICON g_hIcon = NULL;
static HICON g_iconOnDark = NULL;
static HICON g_iconOffDark = NULL;
static HICON g_iconOnLight = NULL;
static HICON g_iconOffLight = NULL;
static HMODULE g_wtsapi32 = NULL;
static bool g_wtsRegistered = false;
static UINT g_uTaskbarCreated = 0;
static bool g_lastCapsOn = false;
static bool g_lastLightTheme = false;
static UINT g_lastDpi = 0;
static bool g_hasState = false;
static bool g_nidAdded = false;
/* Icon theme override: 0 = follow system, 1 = force light-taskbar variant, 2 = force dark-taskbar variant */
static int g_themeOverride = 0;
/* Language override: -1 = follow system, 0 = en, 1 = zh, 2 = ja */
static int g_langOverride = -1;

static bool is_autostart_enabled(void);

typedef enum { UI_LANG_EN = 0, UI_LANG_ZH, UI_LANG_JA } UiLanguage;

typedef struct {
    const wchar_t *autostart;
    const wchar_t *theme_menu;
    const wchar_t *theme_auto;
    const wchar_t *theme_light;
    const wchar_t *theme_dark;
    const wchar_t *lang_menu;
    const wchar_t *lang_auto;
    const wchar_t *lang_en;
    const wchar_t *lang_zh;
    const wchar_t *lang_ja;
    const wchar_t *about;
    const wchar_t *about_title;
    const wchar_t *about_text;
    const wchar_t *exit_app;
    const wchar_t *tip_on;
    const wchar_t *tip_off;
} UiStrings;

static const UiStrings g_ui_en = {
    L"Start with Windows",
    L"Icon color",
    L"Auto (follow system)",
    L"Light taskbar",
    L"Dark taskbar",
    L"Language",
    L"Auto (follow system)",
    L"English",
    /* 中文 */
    L"\x4E2D\x6587",
    /* 日本語 */
    L"\x65E5\x672C\x8A9E",
    L"About...",
    L"About CapsTray",
    L"CapsTray\r\nVersion " APP_VERSION L"\r\n\r\nCaps Lock tray indicator for Windows.",
    L"Exit",
    L"Caps Lock: ON",
    L"Caps Lock: OFF"
};

static const UiStrings g_ui_zh = {
    /* 开机自启 */
    L"\x5F00\x673A\x81EA\x542F",
    /* 图标配色 */
    L"\x56FE\x6807\x914D\x8272",
    /* 自动（跟随系统） */
    L"\x81EA\x52A8\xFF08\x8DDF\x968F\x7CFB\x7EDF\xFF09",
    /* 浅色任务栏 */
    L"\x6D45\x8272\x4EFB\x52A1\x680F",
    /* 深色任务栏 */
    L"\x6DF1\x8272\x4EFB\x52A1\x680F",
    /* 语言 */
    L"\x8BED\x8A00",
    /* 自动（跟随系统） */
    L"\x81EA\x52A8\xFF08\x8DDF\x968F\x7CFB\x7EDF\xFF09",
    L"English",
    L"\x4E2D\x6587",
    L"\x65E5\x672C\x8A9E",
    /* 关于... */
    L"\x5173\x4E8E...",
    /* 关于 CapsTray */
    L"\x5173\x4E8E CapsTray",
    /* CapsTray / 版本 ... */
    L"CapsTray\r\n\x7248\x672C " APP_VERSION L"\r\n\r\nWindows Caps Lock \x6258\x76D8\x6307\x793A\x5668\x3002",
    /* 退出 */
    L"\x9000\x51FA",
    /* 大写锁定：开 */
    L"\x5927\x5199\x9501\x5B9A\xFF1A\x5F00",
    /* 大写锁定：关 */
    L"\x5927\x5199\x9501\x5B9A\xFF1A\x5173"
};

static const UiStrings g_ui_ja = {
    /* Windows と同時に起動 */
    L"Windows \x3068\x540C\x6642\x306B\x8D77\x52D5",
    /* アイコン配色 */
    L"\x30A2\x30A4\x30B3\x30F3\x914D\x8272",
    /* 自動（システムに合わせる） */
    L"\x81EA\x52D5\xFF08\x30B7\x30B9\x30C6\x30E0\x306B\x5408\x308F\x305B\x308B\xFF09",
    /* ライト（明るいタスクバー） */
    L"\x30E9\x30A4\x30C8\xFF08\x660E\x308B\x3044\x30BF\x30B9\x30AF\x30D0\x30FC\xFF09",
    /* ダーク（暗いタスクバー） */
    L"\x30C0\x30FC\x30AF\xFF08\x6697\x3044\x30BF\x30B9\x30AF\x30D0\x30FC\xFF09",
    /* 言語 */
    L"\x8A00\x8A9E",
    /* 自動（システムに合わせる） */
    L"\x81EA\x52D5\xFF08\x30B7\x30B9\x30C6\x30E0\x306B\x5408\x308F\x305B\x308B\xFF09",
    L"English",
    L"\x4E2D\x6587",
    L"\x65E5\x672C\x8A9E",
    /* バージョン情報... */
    L"\x30D0\x30FC\x30B8\x30E7\x30F3\x60C5\x5831...",
    /* CapsTray について */
    L"CapsTray \x306B\x3064\x3044\x3066",
    L"CapsTray\r\n\x30D0\x30FC\x30B8\x30E7\x30F3 " APP_VERSION L"\r\n\r\nWindows \x7528 Caps Lock \x30C8\x30EC\x30A4\x8868\x793A\x30C4\x30FC\x30EB\x3002",
    /* 終了 */
    L"\x7D42\x4E86",
    /* Caps Lock: オン */
    L"Caps Lock: \x30AA\x30F3",
    /* Caps Lock: オフ */
    L"Caps Lock: \x30AA\x30D5"
};
static const UiStrings *g_ui = &g_ui_en;
static UiLanguage g_uiLang = UI_LANG_EN;

static UiLanguage resolve_language(int override, LANGID lang) {
    if (override >= (int)UI_LANG_EN && override <= (int)UI_LANG_JA) {
        return (UiLanguage)override;
    }
    if (lang == 0) lang = GetUserDefaultUILanguage();
    if (lang == 0) lang = GetSystemDefaultUILanguage();
    switch (PRIMARYLANGID(lang)) {
    case LANG_CHINESE:  return UI_LANG_ZH;
    case LANG_JAPANESE: return UI_LANG_JA;
    default:            return UI_LANG_EN; /* no translation -> English */
    }
}

static UiLanguage detect_ui_language(void) {
#ifdef CAPSTRAY_TEST_LANG
    const wchar_t *forced = _wgetenv(L"CAPSTRAY_UI_LANG");
    if (forced) {
        if (!lstrcmpiW(forced, L"zh")) return UI_LANG_ZH;
        if (!lstrcmpiW(forced, L"ja")) return UI_LANG_JA;
        if (!lstrcmpiW(forced, L"en")) return UI_LANG_EN;
    }
#endif
    return resolve_language(g_langOverride, 0);
}

static void apply_language(void) {
    g_uiLang = detect_ui_language();
    g_ui = (g_uiLang == UI_LANG_ZH) ? &g_ui_zh : (g_uiLang == UI_LANG_JA) ? &g_ui_ja : &g_ui_en;
}

static bool is_caps_on(void) {
    /* Low-order bit of GetKeyState is the toggle state (1 = ON, 0 = OFF).
       Note: GetAsyncKeyState's low-order bit only indicates whether the key was
       pressed since the previous call, not the Caps Lock toggle state. */
    return (GetKeyState(VK_CAPITAL) & 0x0001) != 0;
}

static bool is_light_theme(void) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    HKEY hKey = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, THEME_KEY, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        if (RegQueryValueExW(hKey, THEME_VALUE, NULL, NULL, (LPBYTE)&value, &size) != ERROR_SUCCESS) {
            value = 0;
        }
        RegCloseKey(hKey);
    }
    return value == 1;
}

static bool effective_light_theme(void) {
    /* Manual override from the tray menu takes precedence over the system setting. */
    if (g_themeOverride == 1) return true;  /* force light taskbar variant */
    if (g_themeOverride == 2) return false; /* force dark taskbar variant */
    return is_light_theme();
}

static void load_theme_override(void) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    HKEY hKey = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        if (RegQueryValueExW(hKey, SETTINGS_THEME_VALUE, NULL, NULL, (LPBYTE)&value, &size) == ERROR_SUCCESS) {
            if (value <= 2) g_themeOverride = (int)value;
        }
        RegCloseKey(hKey);
    }
}

static void save_theme_override(void) {
    HKEY hKey = NULL;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &hKey, NULL) == ERROR_SUCCESS) {
        DWORD value = (DWORD)g_themeOverride;
        RegSetValueExW(hKey, SETTINGS_THEME_VALUE, 0, REG_DWORD, (const BYTE *)&value, sizeof(value));
        RegCloseKey(hKey);
    }
}

static void load_lang_override(void) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    HKEY hKey = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        if (RegQueryValueExW(hKey, SETTINGS_LANG_VALUE, NULL, NULL, (LPBYTE)&value, &size) == ERROR_SUCCESS) {
            /* stored as 0=en,1=zh,2=ja,3=auto */
            if (value <= 3) {
                g_langOverride = (value == 3) ? -1 : (int)value;
            }
        }
        RegCloseKey(hKey);
    }
}

static void save_lang_override(void) {
    HKEY hKey = NULL;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, SETTINGS_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &hKey, NULL) == ERROR_SUCCESS) {
        DWORD value = (g_langOverride < 0) ? 3u : (DWORD)g_langOverride;
        RegSetValueExW(hKey, SETTINGS_LANG_VALUE, 0, REG_DWORD, (const BYTE *)&value, sizeof(value));
        RegCloseKey(hKey);
    }
}

/* ---------------- Menu rendering ----------------
   Standard Win32 menus use the system menu font. On a Japanese Windows that is
   usually Yu Gothic UI, which lacks Simplified-Chinese-only characters such as
   U+542F / U+680F; GDI then falls back per character and the text looks uneven.
   Menus cannot take a font, so items are owner-drawn with one SC-capable UI
   font (Microsoft YaHei UI), giving consistent glyphs on any system language. */

static HFONT g_menuFont = NULL;

static bool font_face_available(const wchar_t *face) {
    HDC hdc = GetDC(NULL);
    if (!hdc) return false;
    LOGFONTW lf;
    ZeroMemory(&lf, sizeof(lf));
    lf.lfCharSet = DEFAULT_CHARSET;
    lstrcpynW(lf.lfFaceName, face, LF_FACESIZE);
    HFONT f = CreateFontIndirectW(&lf);
    bool ok = false;
    if (f) {
        HFONT old = SelectObject(hdc, f);
        wchar_t actual[LF_FACESIZE];
        actual[0] = 0;
        if (GetTextFaceW(hdc, LF_FACESIZE, actual) > 0) {
            ok = (lstrcmpiW(actual, face) == 0);
        }
        SelectObject(hdc, old);
        DeleteObject(f);
    }
    ReleaseDC(NULL, hdc);
    return ok;
}

static HFONT get_menu_font(void) {
    if (g_menuFont) return g_menuFont;

    LOGFONTW lf;
    ZeroMemory(&lf, sizeof(lf));
    NONCLIENTMETRICSW ncm;
    ncm.cbSize = sizeof(ncm);
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
        lf = ncm.lfMenuFont; /* keeps the system menu size / weight */
    } else {
        lf.lfHeight = -12;
        lf.lfWeight = FW_NORMAL;
        lf.lfCharSet = DEFAULT_CHARSET;
        lstrcpynW(lf.lfFaceName, L"Segoe UI", LF_FACESIZE);
    }

    /* Pick one font that covers the whole menu (menu mixes Latin + CJK because
       the language submenu always shows English/中文/日本語). Prefer a font that
       fits the active UI language, but fall back to any CJK-capable UI font. */
    const wchar_t *candidates[6];
    int count = 0;
    if (g_uiLang == UI_LANG_JA) {
        candidates[count++] = L"Yu Gothic UI";
        candidates[count++] = L"Meiryo UI";
        candidates[count++] = L"Microsoft YaHei UI";
    } else if (g_uiLang == UI_LANG_ZH) {
        candidates[count++] = L"Microsoft YaHei UI";
        candidates[count++] = L"Microsoft YaHei";
        candidates[count++] = L"Microsoft JhengHei UI";
    } else {
        /* English UI still needs CJK glyphs for the language names. */
        candidates[count++] = L"Microsoft YaHei UI";
        candidates[count++] = L"Yu Gothic UI";
        candidates[count++] = L"Segoe UI";
    }
    candidates[count++] = L"MS UI Gothic";
    for (int i = 0; i < count; i++) {
        if (font_face_available(candidates[i])) {
            lstrcpynW(lf.lfFaceName, candidates[i], LF_FACESIZE);
            lf.lfCharSet = DEFAULT_CHARSET;
            break;
        }
    }
    g_menuFont = CreateFontIndirectW(&lf);
    return g_menuFont;
}

static const wchar_t *menu_item_text(UINT id) {
    switch (id) {
    case IDM_AUTOSTART:   return g_ui->autostart;
    case IDM_THEME_MENU:  return g_ui->theme_menu;
    case IDM_THEME_AUTO:  return g_ui->theme_auto;
    case IDM_THEME_LIGHT: return g_ui->theme_light;
    case IDM_THEME_DARK:  return g_ui->theme_dark;
    case IDM_LANG_MENU:   return g_ui->lang_menu;
    case IDM_LANG_AUTO:   return g_ui->lang_auto;
    case IDM_LANG_EN:     return g_ui->lang_en;
    case IDM_LANG_ZH:     return g_ui->lang_zh;
    case IDM_LANG_JA:     return g_ui->lang_ja;
    case IDM_ABOUT:       return g_ui->about;
    case IDM_EXIT:        return g_ui->exit_app;
    default:              return L"";
    }
}

static UINT menu_item_id(UINT itemID, ULONG_PTR itemData) {
    /* For MF_OWNERDRAW popup items we pass our synthetic ID via dwItemData,
       because itemID may not be reliable for submenu parents. */
    if (itemData >= IDM_THEME_MENU && itemData <= IDM_LANG_MENU) return (UINT)itemData;
    return itemID;
}

static bool menu_item_checked(UINT id) {
    switch (id) {
    case IDM_AUTOSTART:   return is_autostart_enabled();
    case IDM_THEME_AUTO:  return g_themeOverride == 0;
    case IDM_THEME_LIGHT: return g_themeOverride == 1;
    case IDM_THEME_DARK:  return g_themeOverride == 2;
    case IDM_LANG_AUTO:   return g_langOverride < 0;
    case IDM_LANG_EN:     return g_langOverride == (int)UI_LANG_EN;
    case IDM_LANG_ZH:     return g_langOverride == (int)UI_LANG_ZH;
    case IDM_LANG_JA:     return g_langOverride == (int)UI_LANG_JA;
    default:              return false;
    }
}

static bool menu_item_disabled(UINT id) {
    (void)id;
    return false;
}


static bool menu_is_radio(UINT id) {
    return (id >= IDM_THEME_AUTO && id <= IDM_THEME_DARK) ||
           (id >= IDM_LANG_AUTO && id <= IDM_LANG_JA);
}

static bool menu_is_popup(UINT id) {
    return id == IDM_THEME_MENU || id == IDM_LANG_MENU;
}

static void draw_menu_check(HDC hdc, const RECT *rc, bool bullet, COLORREF color) {
    int itemH = rc->bottom - rc->top;
    int cx = (rc->left + rc->right) / 2;
    int cy = (rc->top + rc->bottom) / 2;
    int s = itemH / 5;
    if (s < 3) s = 3;

    if (bullet) {
        HPEN pen = CreatePen(PS_SOLID, 1, color);
        HBRUSH brush = CreateSolidBrush(color);
        HPEN oldPen = (HPEN)SelectObject(hdc, pen);
        HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, brush);
        Ellipse(hdc, cx - s, cy - s, cx + s + 1, cy + s + 1);
        SelectObject(hdc, oldBrush);
        SelectObject(hdc, oldPen);
        DeleteObject(brush);
        DeleteObject(pen);
    } else {
        HPEN pen = CreatePen(PS_SOLID, (s >= 5) ? 2 : 1, color);
        HPEN oldPen = (HPEN)SelectObject(hdc, pen);
        MoveToEx(hdc, cx - s, cy, NULL);
        LineTo(hdc, cx - s / 3, cy + s * 2 / 3);
        LineTo(hdc, cx + s, cy - s * 2 / 3);
        SelectObject(hdc, oldPen);
        DeleteObject(pen);
    }
}


static void menu_measure_item(HWND hwnd, MEASUREITEMSTRUCT *mis) {
    UINT id = menu_item_id(mis->itemID, mis->itemData);
    const wchar_t *text = menu_item_text(id);
    HFONT font = get_menu_font();
    int fontH = 14;
    int textW = 40;

    HDC hdc = GetDC(hwnd);
    if (hdc) {
        HFONT oldFont = (HFONT)SelectObject(hdc, font);
        TEXTMETRICW tm;
        if (GetTextMetricsW(hdc, &tm)) fontH = tm.tmHeight > 0 ? tm.tmHeight : fontH;
        SIZE sz;
        if (text && text[0] && GetTextExtentPoint32W(hdc, text, lstrlenW(text), &sz)) textW = sz.cx;
        SelectObject(hdc, oldFont);
        ReleaseDC(hwnd, hdc);
    }

    int padY = fontH / 4;
    if (padY < 3) padY = 3;
    int checkW = fontH + fontH / 2;
    int padX = fontH / 2;
    int rightPad = menu_is_popup(id) ? (fontH + fontH / 2) : (fontH / 3);

    mis->itemHeight = (UINT)(fontH + padY * 2);
    mis->itemWidth = (UINT)(checkW + textW + padX + rightPad);
}

static void menu_draw_item(HWND hwnd, const DRAWITEMSTRUCT *dis) {
    (void)hwnd;
    if (dis->itemID == (UINT)-1) return;
    UINT id = menu_item_id(dis->itemID, dis->itemData);

    const wchar_t *text = menu_item_text(id);
    bool selected = (dis->itemState & ODS_SELECTED) != 0;
    bool disabled = (dis->itemState & ODS_GRAYED) != 0 || menu_item_disabled(id);

    if (menu_item_disabled(id)) selected = false;
    FillRect(dis->hDC, &dis->rcItem, GetSysColorBrush(selected ? COLOR_HIGHLIGHT : COLOR_MENU));

    COLORREF color = GetSysColor(disabled ? COLOR_GRAYTEXT
                                         : (selected ? COLOR_HIGHLIGHTTEXT : COLOR_MENUTEXT));

    HFONT font = get_menu_font();
    HFONT oldFont = (HFONT)SelectObject(dis->hDC, font);
    TEXTMETRICW tm;
    if (!GetTextMetricsW(dis->hDC, &tm) || tm.tmHeight <= 0) tm.tmHeight = 14;
    int fontH = tm.tmHeight;
    int checkW = fontH + fontH / 2;
    int padX = fontH / 2;

    if (menu_item_checked(id)) {
        RECT rcCheck;
        rcCheck.left = dis->rcItem.left + (fontH / 4);
        rcCheck.top = dis->rcItem.top;
        rcCheck.right = rcCheck.left + fontH;
        rcCheck.bottom = dis->rcItem.bottom;
        draw_menu_check(dis->hDC, &rcCheck, menu_is_radio(id), color);
    }

    RECT rcText = dis->rcItem;
    rcText.left += checkW;
    rcText.right -= padX;
    SetBkMode(dis->hDC, TRANSPARENT);
    SetTextColor(dis->hDC, color);
    DrawTextW(dis->hDC, text, -1, &rcText, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX);

    /* Submenu arrow is drawn by Windows for popup items; don't double-draw. */

    SelectObject(dis->hDC, oldFont);
}

static UINT get_icon_dpi(HWND hwnd) {
    /* Prefer per-window DPI (Win10+). Fall back gracefully. */
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        typedef UINT (WINAPI *GetDpiForWindow_t)(HWND);
        GetDpiForWindow_t pGetDpiForWindow = (GetDpiForWindow_t)(void*)GetProcAddress(user32, "GetDpiForWindow");
        if (pGetDpiForWindow && hwnd) {
            UINT dpi = pGetDpiForWindow(hwnd);
            if (dpi > 0) return dpi;
        }
        typedef UINT (WINAPI *GetDpiForSystem_t)(void);
        GetDpiForSystem_t pGetDpiForSystem = (GetDpiForSystem_t)(void*)GetProcAddress(user32, "GetDpiForSystem");
        if (pGetDpiForSystem) {
            UINT dpi = pGetDpiForSystem();
            if (dpi > 0) return dpi;
        }
    }
    HDC hdc = GetDC(NULL);
    UINT dpi = 96;
    if (hdc) {
        dpi = (UINT)GetDeviceCaps(hdc, LOGPIXELSX);
        ReleaseDC(NULL, hdc);
    }
    return dpi ? dpi : 96;
}

static int get_icon_size_for_dpi(UINT dpi, int metric) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        typedef int (WINAPI *GetSystemMetricsForDpi_t)(int, UINT);
        GetSystemMetricsForDpi_t pGetSystemMetricsForDpi =
            (GetSystemMetricsForDpi_t)(void*)GetProcAddress(user32, "GetSystemMetricsForDpi");
        if (pGetSystemMetricsForDpi) {
            int v = pGetSystemMetricsForDpi(metric, dpi);
            if (v > 0) return v;
        }
    }
    int v = GetSystemMetrics(metric);
    return v > 0 ? v : 16;
}

static void enable_dpi_awareness(void) {
    /* Make process DPI-aware so tray/menu/icon rendering isn't bitmap-scaled by Windows.
       Manifest should also do this, but we set it programmatically as a robust fallback. */
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        typedef BOOL (WINAPI *SetProcessDpiAwarenessContext_t)(HANDLE);
        SetProcessDpiAwarenessContext_t pSetProcessDpiAwarenessContext =
            (SetProcessDpiAwarenessContext_t)(void*)GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        if (pSetProcessDpiAwarenessContext) {
            /* DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = ((HANDLE)-4) */
            if (pSetProcessDpiAwarenessContext((HANDLE)(intptr_t)-4)) return;
            /* DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V1 = ((HANDLE)-3) */
            if (pSetProcessDpiAwarenessContext((HANDLE)(intptr_t)-3)) return;
        }
        typedef BOOL (WINAPI *SetProcessDPIAware_t)(void);
        SetProcessDPIAware_t pSetProcessDPIAware =
            (SetProcessDPIAware_t)(void*)GetProcAddress(user32, "SetProcessDPIAware");
        /* keep going to shcore if needed */
        if (pSetProcessDPIAware) {
            /* only as last resort; don't return yet */
        }
    }

    HMODULE shcore = LoadLibraryW(L"shcore.dll");
    if (shcore) {
        typedef HRESULT (WINAPI *SetProcessDpiAwareness_t)(int);
        SetProcessDpiAwareness_t pSetProcessDpiAwareness =
            (SetProcessDpiAwareness_t)(void*)GetProcAddress(shcore, "SetProcessDpiAwareness");
        if (pSetProcessDpiAwareness) {
            /* PROCESS_PER_MONITOR_DPI_AWARE = 2 */
            HRESULT hr = pSetProcessDpiAwareness(2);
            if (hr == 0 /*S_OK*/ || hr == (HRESULT)0x80070005 /*E_ACCESSDENIED already set*/) {
                FreeLibrary(shcore);
                return;
            }
        }
        FreeLibrary(shcore);
    }

    if (user32) {
        typedef BOOL (WINAPI *SetProcessDPIAware_t)(void);
        SetProcessDPIAware_t pSetProcessDPIAware =
            (SetProcessDPIAware_t)(void*)GetProcAddress(user32, "SetProcessDPIAware");
        if (pSetProcessDPIAware) pSetProcessDPIAware();
    }
}

static void allow_taskbar_created_message(HWND hwnd, UINT msg) {
    if (!hwnd || !msg) return;
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) return;
    typedef BOOL (WINAPI *ChangeWindowMessageFilterEx_t)(HWND, UINT, DWORD, void *);
    ChangeWindowMessageFilterEx_t pFilterEx =
        (ChangeWindowMessageFilterEx_t)(void*)GetProcAddress(user32, "ChangeWindowMessageFilterEx");
    if (pFilterEx) {
        pFilterEx(hwnd, msg, MSGFLT_ALLOW, NULL);
    }
}

static void register_session_notifications(HWND hwnd) {
    if (!hwnd || g_wtsRegistered) return;
    if (!g_wtsapi32) {
        g_wtsapi32 = LoadLibraryW(L"wtsapi32.dll");
    }
    if (!g_wtsapi32) return;
    typedef BOOL (WINAPI *WTSRegisterSessionNotification_t)(HWND, DWORD);
    WTSRegisterSessionNotification_t pReg =
        (WTSRegisterSessionNotification_t)(void*)GetProcAddress(g_wtsapi32, "WTSRegisterSessionNotification");
    if (pReg && pReg(hwnd, NOTIFY_FOR_THIS_SESSION)) {
        g_wtsRegistered = true;
    }
}

static void unregister_session_notifications(HWND hwnd) {
    if (g_wtsRegistered && g_wtsapi32 && hwnd) {
        typedef BOOL (WINAPI *WTSUnRegisterSessionNotification_t)(HWND);
        WTSUnRegisterSessionNotification_t pUnreg =
            (WTSUnRegisterSessionNotification_t)(void*)GetProcAddress(g_wtsapi32, "WTSUnRegisterSessionNotification");
        if (pUnreg) {
            pUnreg(hwnd);
        }
    }
    g_wtsRegistered = false;
    if (g_wtsapi32) {
        FreeLibrary(g_wtsapi32);
        g_wtsapi32 = NULL;
    }
}

static HICON load_icon_for_dpi(int iconId, UINT dpi) {
    int cx = get_icon_size_for_dpi(dpi, SM_CXSMICON);
    int cy = get_icon_size_for_dpi(dpi, SM_CYSMICON);
    if (cx < 16) cx = 16;
    if (cy < 16) cy = 16;

    /* Load at exact DPI size. This avoids mismatch where a 32px frame gets
       resampled by the system to 28px (175% scaling), which looks blurry.
       Load dynamically to avoid an import-table dependency that can fail on
       some systems/toolchains. */
    HICON h = NULL;
    HMODULE comctl = GetModuleHandleW(L"comctl32.dll");
    if (!comctl) comctl = LoadLibraryW(L"comctl32.dll");
    if (comctl) {
        typedef HRESULT (WINAPI *LoadIconWithScaleDown_t)(HINSTANCE, PCWSTR, int, int, HICON *);
        LoadIconWithScaleDown_t pLoadIconWithScaleDown =
            (LoadIconWithScaleDown_t)(void*)GetProcAddress(comctl, "LoadIconWithScaleDown");
        if (pLoadIconWithScaleDown) {
            HRESULT hr = pLoadIconWithScaleDown(GetModuleHandleW(NULL), MAKEINTRESOURCEW(iconId), cx, cy, &h);
            if (hr == S_OK && h) {
                return h;
            }
            h = NULL;
        }
    }

    /* Fallback: ask for exact size (system will scale from best frame). */
    h = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(iconId),
        IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR);
    if (!h) {
        /* Last resort: nearest native frame. */
        static const int sizes[] = {16, 20, 24, 32, 48, 64};
        int size = sizes[5];
        int desired = cx > cy ? cx : cy;
        for (int i = 0; i < 6; i++) {
            if (sizes[i] >= desired) { size = sizes[i]; break; }
        }
        h = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(iconId),
            IMAGE_ICON, size, size, LR_DEFAULTCOLOR);
    }
    return h;
}

static void destroy_tray_icons(void) {
    if (g_iconOnDark)   { DestroyIcon(g_iconOnDark);   g_iconOnDark = NULL; }
    if (g_iconOffDark)  { DestroyIcon(g_iconOffDark);  g_iconOffDark = NULL; }
    if (g_iconOnLight)  { DestroyIcon(g_iconOnLight);  g_iconOnLight = NULL; }
    if (g_iconOffLight) { DestroyIcon(g_iconOffLight); g_iconOffLight = NULL; }
    g_hIcon = NULL;
}

static void load_tray_icons(UINT dpi) {
    /* Reload icons sized for current DPI. */
    destroy_tray_icons();
    g_iconOnDark   = load_icon_for_dpi(IDI_CAPS_ON_DARK, dpi);
    g_iconOffDark  = load_icon_for_dpi(IDI_CAPS_OFF_DARK, dpi);
    g_iconOnLight  = load_icon_for_dpi(IDI_CAPS_ON_LIGHT, dpi);
    g_iconOffLight = load_icon_for_dpi(IDI_CAPS_OFF_LIGHT, dpi);
}

static HICON pick_icon(bool capsOn, bool lightTheme) {
    /* lightTheme=true => light taskbar background => use DARK icon variant (dark glyph),
       which matches TrayStatus naming: "Dark Icons ..." are for light backgrounds. */
    if (lightTheme) {
        return capsOn ? g_iconOnDark : g_iconOffDark;
    }
    return capsOn ? g_iconOnLight : g_iconOffLight;
}

static bool is_autostart_enabled(void) {
    HKEY hKey = NULL;
    bool enabled = false;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        LONG r = RegQueryValueExW(hKey, RUN_VALUE_NAME, NULL, NULL, NULL, NULL);
        enabled = (r == ERROR_SUCCESS);
        RegCloseKey(hKey);
    }
    return enabled;
}

static void set_autostart(bool enable) {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_SET_VALUE | KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return;
    }
    if (enable) {
        wchar_t path[MAX_PATH];
        DWORD len = GetModuleFileNameW(NULL, path, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            /* Store quoted path */
            wchar_t value[MAX_PATH + 3];
            wsprintfW(value, L"\"%s\"", path);
            RegSetValueExW(hKey, RUN_VALUE_NAME, 0, REG_SZ, (const BYTE *)value, (DWORD)((lstrlenW(value) + 1) * sizeof(wchar_t)));
        }
    } else {
        RegDeleteValueW(hKey, RUN_VALUE_NAME);
    }
    RegCloseKey(hKey);
}

static void update_tooltip(bool capsOn) {
    const wchar_t *tip = capsOn ? g_ui->tip_on : g_ui->tip_off;
    lstrcpynW(g_nid.szTip, tip, (int)(sizeof(g_nid.szTip) / sizeof(g_nid.szTip[0])));
}

static void prepare_nid(void) {
    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = g_hIcon;
    update_tooltip(g_lastCapsOn);
}

static void remove_tray_icon(void) {
    if (!g_hwnd) {
        g_nidAdded = false;
        return;
    }
    NOTIFYICONDATAW nid;
    ZeroMemory(&nid, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hwnd;
    nid.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_nidAdded = false;
}

static bool try_add_tray_icon(void) {
    if (!g_hwnd) {
        g_nidAdded = false;
        return false;
    }
    prepare_nid();
    if (Shell_NotifyIconW(NIM_ADD, &g_nid)) {
        g_nidAdded = true;
        return true;
    }
    /* If a stale shell entry exists for this hwnd+id, NIM_ADD can fail.
       Try modify first; if that fails, recreate cleanly. */
    if (Shell_NotifyIconW(NIM_MODIFY, &g_nid)) {
        g_nidAdded = true;
        return true;
    }
    remove_tray_icon();
    prepare_nid();
    if (Shell_NotifyIconW(NIM_ADD, &g_nid)) {
        g_nidAdded = true;
        return true;
    }
    g_nidAdded = false;
    return false;
}

static void add_or_update_tray_icon(bool forceRecreate) {
    if (!g_hwnd) {
        g_nidAdded = false;
        return;
    }
    if (forceRecreate) {
        /* Re-create the icon (used on TaskbarCreated / RDP reconnect). */
        remove_tray_icon();
        try_add_tray_icon();
        return;
    }

    if (!g_nidAdded) {
        /* Try add; timer will retry if shell isn't ready. Avoid delete-spam. */
        try_add_tray_icon();
        return;
    }

    prepare_nid();
    if (!Shell_NotifyIconW(NIM_MODIFY, &g_nid)) {
        /* Icon missing/stale. Delete stale entry now (so NIM_ADD can succeed next
           tick) and let the next timer tick re-add it cleanly. */
        remove_tray_icon();
    }
}

static void refresh_icon(bool force) {
    if (!g_hwnd) {
        return;
    }
    bool capsOn = is_caps_on();
    bool lightTheme = effective_light_theme();
    UINT dpi = get_icon_dpi(g_hwnd);

    if (!g_hasState) {
        force = true;
    }

    bool dpiChanged = (dpi != g_lastDpi);
    if (dpiChanged || !g_iconOnDark || !g_iconOffDark || !g_iconOnLight || !g_iconOffLight) {
        load_tray_icons(dpi);
    }

    bool stateChanged = (!g_hasState || capsOn != g_lastCapsOn || lightTheme != g_lastLightTheme || dpiChanged);

    if (force || stateChanged) {
        HICON icon = pick_icon(capsOn, lightTheme);
        if (!icon) {
            return;
        }

        g_hIcon = icon; /* owned by load_tray_icons; do not DestroyIcon here */
        g_lastCapsOn = capsOn;
        g_lastLightTheme = lightTheme;
        g_lastDpi = dpi;
        g_hasState = true;

        /* State/icon changed (or first run): ensure icon exists/updated. */
        add_or_update_tray_icon(false);
        return;
    }

    /* No state change: only retry add if the icon is missing. */
    if (!g_nidAdded) {
        add_or_update_tray_icon(false);
    }
}

static void show_context_menu(HWND hwnd) {
    POINT pt;
    GetCursorPos(&pt);

    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    HMENU themeMenu = CreatePopupMenu();
    HMENU langMenu = CreatePopupMenu();
    if (!themeMenu || !langMenu) {
        if (themeMenu) DestroyMenu(themeMenu);
        if (langMenu) DestroyMenu(langMenu);
        DestroyMenu(menu);
        return;
    }

    /* Autostart toggle */
    AppendMenuW(menu, MF_OWNERDRAW, IDM_AUTOSTART, (LPCWSTR)(UINT_PTR)IDM_AUTOSTART);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);

    /* Theme submenu */
    AppendMenuW(themeMenu, MF_OWNERDRAW, IDM_THEME_AUTO, (LPCWSTR)(UINT_PTR)IDM_THEME_AUTO);
    AppendMenuW(themeMenu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(themeMenu, MF_OWNERDRAW, IDM_THEME_LIGHT, (LPCWSTR)(UINT_PTR)IDM_THEME_LIGHT);
    AppendMenuW(themeMenu, MF_OWNERDRAW, IDM_THEME_DARK, (LPCWSTR)(UINT_PTR)IDM_THEME_DARK);
    AppendMenuW(menu, MF_POPUP | MF_OWNERDRAW, (UINT_PTR)themeMenu, (LPCWSTR)(UINT_PTR)IDM_THEME_MENU);

    /* Language submenu */
    AppendMenuW(langMenu, MF_OWNERDRAW, IDM_LANG_AUTO, (LPCWSTR)(UINT_PTR)IDM_LANG_AUTO);
    AppendMenuW(langMenu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(langMenu, MF_OWNERDRAW, IDM_LANG_EN, (LPCWSTR)(UINT_PTR)IDM_LANG_EN);
    AppendMenuW(langMenu, MF_OWNERDRAW, IDM_LANG_ZH, (LPCWSTR)(UINT_PTR)IDM_LANG_ZH);
    AppendMenuW(langMenu, MF_OWNERDRAW, IDM_LANG_JA, (LPCWSTR)(UINT_PTR)IDM_LANG_JA);
    AppendMenuW(menu, MF_POPUP | MF_OWNERDRAW, (UINT_PTR)langMenu, (LPCWSTR)(UINT_PTR)IDM_LANG_MENU);

    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_OWNERDRAW, IDM_ABOUT, (LPCWSTR)(UINT_PTR)IDM_ABOUT);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_OWNERDRAW, IDM_EXIT, (LPCWSTR)(UINT_PTR)IDM_EXIT);

    /* Required to make menu dismiss properly */
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd, NULL);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu); /* also destroys submenus owned by this menu */
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        /* CreateWindowExW sends WM_CREATE before returning to g_hwnd.
           Assign g_hwnd here so NIM_ADD never registers a NULL-HWND ghost icon. */
        g_hwnd = hwnd;
        g_uTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        allow_taskbar_created_message(hwnd, g_uTaskbarCreated);
        register_session_notifications(hwnd);
        SetTimer(hwnd, TIMER_ID, TIMER_INTERVAL_MS, NULL);
        /* Force initial add so the icon appears immediately on startup. */
        g_nidAdded = false;
        g_hasState = false;
        refresh_icon(true);
        return 0;

    case WM_TIMER:
        if (wParam == TIMER_ID) {
            /* If explorer wasn't ready at startup, keep retrying until added. */
            if (!g_nidAdded) {
                g_hasState = false;
                refresh_icon(true);
            } else {
                refresh_icon(false);
            }
        }
        return 0;

    case WM_SETTINGCHANGE:
        /* Theme changes broadcast as "ImmersiveColorSet"; also refresh on other settings */
        refresh_icon(true);
        return 0;

    case WM_THEMECHANGED:
        refresh_icon(true);
        return 0;

    case WM_DPICHANGED:
    case WM_DISPLAYCHANGE:
        refresh_icon(true);
        return 0;

    case WM_WTSSESSION_CHANGE:
        /* Recreate/refresh tray icon on RDP reconnect or session unlock. */
        if (wParam == WTS_REMOTE_CONNECT ||
            wParam == WTS_CONSOLE_CONNECT ||
            wParam == WTS_SESSION_LOGON ||
            wParam == WTS_SESSION_UNLOCK) {
            remove_tray_icon();
            g_hasState = false;
            refresh_icon(true);
        }
        return 0;

    case WM_TRAYICON:
        /* lParam holds the mouse message */
        switch (LOWORD(lParam)) {
        case WM_RBUTTONUP:
        case WM_CONTEXTMENU:
            show_context_menu(hwnd);
            return 0;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK:
            /* Pure display: do nothing */
            return 0;
        default:
            return 0;
        }
        break;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDM_AUTOSTART:
            set_autostart(!is_autostart_enabled());
            return 0;
        case IDM_ABOUT:
            MessageBoxW(hwnd, g_ui->about_text, g_ui->about_title, MB_OK | MB_ICONINFORMATION);
            return 0;
        case IDM_EXIT:
            DestroyWindow(hwnd);
            return 0;
        case IDM_THEME_AUTO:
            g_themeOverride = 0;
            save_theme_override();
            refresh_icon(true);
            return 0;
        case IDM_THEME_LIGHT:
            g_themeOverride = 1;
            save_theme_override();
            refresh_icon(true);
            return 0;
        case IDM_THEME_DARK:
            g_themeOverride = 2;
            save_theme_override();
            refresh_icon(true);
            return 0;
        case IDM_LANG_AUTO:
            g_langOverride = -1;
            save_lang_override();
            apply_language();
            refresh_icon(true);
            return 0;
        case IDM_LANG_EN:
            g_langOverride = (int)UI_LANG_EN;
            save_lang_override();
            apply_language();
            refresh_icon(true);
            return 0;
        case IDM_LANG_ZH:
            g_langOverride = (int)UI_LANG_ZH;
            save_lang_override();
            apply_language();
            refresh_icon(true);
            return 0;
        case IDM_LANG_JA:
            g_langOverride = (int)UI_LANG_JA;
            save_lang_override();
            apply_language();
            refresh_icon(true);
            return 0;
        default:
            break;
        }
        break;

    case WM_MEASUREITEM:
        if (wParam == 0 && lParam) {
            MEASUREITEMSTRUCT *mis = (MEASUREITEMSTRUCT *)lParam;
            if (mis->CtlType == ODT_MENU) {
                menu_measure_item(hwnd, mis);
                return TRUE;
            }
        }
        break;

    case WM_DRAWITEM:
        if (wParam == 0 && lParam) {
            DRAWITEMSTRUCT *dis = (DRAWITEMSTRUCT *)lParam;
            if (dis->CtlType == ODT_MENU) {
                menu_draw_item(hwnd, dis);
                return TRUE;
            }
        }
        break;

    case WM_DESTROY:
        KillTimer(hwnd, TIMER_ID);
        unregister_session_notifications(hwnd);
        remove_tray_icon();
        destroy_tray_icons();
        if (g_menuFont) {
            DeleteObject(g_menuFont);
            g_menuFont = NULL;
        }
        g_hwnd = NULL;
        PostQuitMessage(0);
        return 0;

    default:
        if (msg != 0 && msg == g_uTaskbarCreated) {
            /* Explorer restarted - re-add tray icon cleanly. */
            remove_tray_icon();
            g_hasState = false;
            refresh_icon(true);
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)pCmdLine;
    (void)nCmdShow;

    /* Single-instance guard first to avoid duplicate processes/icons. */
    HANDLE hMutex = CreateMutexW(NULL, TRUE, MUTEX_NAME);
    if (!hMutex) {
        return 1;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(hMutex);
        return 0;
    }

    enable_dpi_awareness();
    load_theme_override();
    load_lang_override();
    apply_language();

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInstance;
    wc.lpszClassName = APP_NAME;

    if (!RegisterClassExW(&wc)) {
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }

    g_hwnd = CreateWindowExW(
        0, APP_NAME, APP_NAME, WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
        NULL, NULL, hInstance, NULL);

    if (!g_hwnd) {
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }

    /* Hidden window: do not ShowWindow */

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (hMutex) CloseHandle(hMutex);
    return (int)msg.wParam;
}