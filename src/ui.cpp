// RockBox Launcher｜岩匣启动器 —— 界面层（Win32 原生，无第三方依赖）
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string>
#include <vector>

#include "core.h"
#include "net.h"
#include "auth.h"
#include "mc_install.h"
#include "mc_launch.h"
#include "mod_loader.h"
#include "modrinth.h"
#include "instance_pack.h"
#include "updater.h"
#include "i18n.h"

#ifdef _MSC_VER
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "crypt32.lib")
#endif

// ============================================================
// 常量
// ============================================================
using rb::T;
using rb::Ts;

// 窗口标题/弹窗标题：中文原文用 APP_TITLE_ZH，取译名走 TitleText()
#define APP_TITLE_ZH L"RockBox Launcher｜岩匣启动器"
static const wchar_t* TitleText() { return T(APP_TITLE_ZH); }
#define APP_VER    L"v0.7.0"

enum {
    ID_TAB = 100,
    ID_LV_INST = 101,
    ID_BTN_NEW = 102, ID_BTN_CLONE = 103, ID_BTN_DEL = 104, ID_BTN_OPEN = 105,
    ID_BTN_REFRESH = 106, ID_BTN_LAUNCH = 107,
    ID_BTN_EXPORT = 108, ID_BTN_IMPORT = 109,
    ID_CMB_MIRROR = 120, ID_BTN_FETCH = 121, ID_LST_VER = 122, ID_BTN_INSTALL = 123,
    ID_PRG = 124, ID_LBL_STATUS = 125, ID_LBL_NOTE = 126,
    ID_ED_JAVA = 140, ID_BTN_BROWSE = 141, ID_ED_JVM = 142, ID_BTN_SAVE = 143,
    ID_BTN_CACHE = 144, ID_LBL_ABOUT = 145,
    ID_CMB_LOADER = 130,
    ID_LV_ACC = 160, ID_BTN_ACC_OFF = 161, ID_BTN_ACC_SKIN = 162,
    ID_BTN_ACC_DEFAULT = 163, ID_BTN_ACC_DEL = 164, ID_LBL_ACC = 165,
    ID_ED_MODQ = 170, ID_CMB_MODTYPE = 171, ID_ED_MODVER = 172,
    ID_CMB_MODLOADER = 173, ID_BTN_MODSEARCH = 174, ID_LV_MOD = 175,
    ID_CMB_MODINST = 176, ID_BTN_MODINSTALL = 177, ID_BTN_MODPACK = 178,
    ID_PRG_MOD = 179, ID_LBL_MODST = 180,
    ID_CMB_DLTYPE = 181, ID_LBL_DLTYPE = 182,
    ID_CMB_LANG = 183,
    ID_ED_MSCID = 146, ID_BTN_MS_PUBLIC = 147, ID_CHK_DARK = 190,
    ID_BTN_UPNOTES = 149,
    ID_BTN_ACC_MS = 166, ID_BTN_MS_COPY = 148,
    IDP_OK = 200, IDP_CANCEL = 201,
    ID_UP_INSTALL = 210, ID_UP_LATER = 211,
    ID_UP_NOTES = 212, ID_UP_TITLE = 213, ID_UP_SUB = 214, ID_UP_STATUS = 215,
    ID_BTN_SITES = 150,
    ID_ST_TITLE = 300, ID_ST_SITE0 = 301, ID_ST_CLOSE = 320, ID_ST_HINT = 321
};

// ============================================================
// 全局
// ============================================================
static HINSTANCE g_hInst = nullptr;
static HFONT     g_font = nullptr;
static HFONT     g_fontBold = nullptr;   // 标题/主按钮用的半粗字体
static HFONT     g_fontNote14 = nullptr, g_fontNote12 = nullptr;  // 设置页说明文字，放不下时降一档
static std::wstring g_aboutStr;
// 设置页顶部那条「Win11 智能应用控制」提示
static std::wstring g_sacTitle, g_sacBody;
static HWND g_hSacNotice = nullptr;
static bool g_noticeOpen = false;    // 提示卡默认只露标题一行，点「展开说明」才铺开四条方案
static bool g_noticeHover = false;
static bool g_noticeTracked = false;
static RECT g_noticeBtn{};
static HWND      g_hMain = nullptr;
static HWND      g_hTab = nullptr;
static HWND      g_hPage[4] = {nullptr, nullptr, nullptr, nullptr};

static HWND g_lvInst = nullptr;
static HWND g_btnNew = nullptr, g_btnClone = nullptr, g_btnDel = nullptr;
static HWND g_btnOpen = nullptr, g_btnRefresh = nullptr, g_btnLaunch = nullptr;
static HWND g_btnExport = nullptr, g_btnImport = nullptr;

static HWND g_cmbMirror = nullptr, g_lblMirror = nullptr, g_btnFetch = nullptr;
static HWND g_lstVer = nullptr, g_btnInstall = nullptr, g_prg = nullptr;
static HWND g_lblStatus = nullptr, g_lblNote = nullptr;
static HWND g_cmbDlType = nullptr, g_lblDlType = nullptr;
static int  g_dlMode = 0;   // 0=原版游戏 1=模组 2=整合包 3=资源包 4=光影 5=全部类别

// 搜索结果与它的锁放在靠前的位置：列表自绘要按每一行自己的项目类型画图标
static std::vector<rb::ModHit> g_modHits;
static CRITICAL_SECTION        g_modCs;
static bool                    g_modCsInit = false;

static HWND g_cmbLoader = nullptr;
static HWND g_lvAcc = nullptr, g_btnAccOff = nullptr, g_btnAccSkin = nullptr;
static HWND g_btnAccDefault = nullptr, g_btnAccDel = nullptr, g_lblAcc = nullptr;
static HWND g_btnAccMs = nullptr, g_btnMsCopy = nullptr;
static std::wstring g_msUserCode;   // 最近一次拿到的 8 位设备代码
static HWND g_lblMsCid = nullptr, g_edMsClientId = nullptr, g_btnMsPublic = nullptr;

static HWND g_edModQ = nullptr, g_edModVer = nullptr, g_lblModVer = nullptr;
static HWND g_cmbModLoader = nullptr, g_btnModSearch = nullptr, g_lvMod = nullptr;
static HWND g_tipMod = nullptr;   // 模组列表截断列的悬停提示
static HWND g_cmbModInst = nullptr, g_btnModInstall = nullptr, g_btnModPack = nullptr;
static HWND g_prgMod = nullptr, g_lblModSt = nullptr;

static HWND g_lblJava = nullptr, g_edJava = nullptr, g_btnBrowse = nullptr;
static HWND g_lblJvm = nullptr, g_edJvm = nullptr, g_btnSave = nullptr;
static HWND g_btnCache = nullptr, g_lblAbout = nullptr, g_chkDark = nullptr;
static HWND g_btnUpNotes = nullptr;
static HWND g_btnSites = nullptr;
static HWND g_cmbLang = nullptr, g_lblLang = nullptr;

static rb::Config g_cfg;
static std::vector<rb::VersionEntry> g_versions;
static std::vector<rb::Account> g_accounts;

static int g_initTab = -1;      // --tab=N    启动时先切到的标签（0..3）
static int g_initDlType = -1;   // --dltype=N 下载中心的内容类型（0原版 1模组 2整合包）
static bool g_noUpdatePopup = false;  // --no-update-popup 启动时不弹更新提示（截图/自测用）

// 下载中心：同一页切换「原版游戏 / 模组 / 整合包」三种布局
static void LayoutDownload();
static void ApplyDownloadMode(int mode);
static void ShowPage(int idx);
static void BuildUI(HWND h);
static void OnLangChanged();
#define WM_APP_LANG_CHANGED (WM_APP + 15)

// ============================================================
// 小工具
// ============================================================
static void Info(const std::wstring& text) {
    MessageBoxW(g_hMain, text.c_str(), TitleText(), MB_OK | MB_ICONINFORMATION);
}

static void Warn(const std::wstring& text) {
    MessageBoxW(g_hMain, text.c_str(), TitleText(), MB_OK | MB_ICONWARNING);
}

static LRESULT CALLBACK BtnSub(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);

static HWND Mk(HWND parent, const wchar_t* cls, const wchar_t* text,
               DWORD style, DWORD exStyle, int id) {
    // 普通按钮统一走自绘（深色主题需要自己填底色；浅色由 DrawPushButton 画成系统外观）
    DWORD st = WS_CHILD | WS_VISIBLE | style;
    if (wcscmp(cls, L"BUTTON") == 0) {
        DWORD t = st & BS_TYPEMASK;
        if (t == BS_PUSHBUTTON || t == BS_DEFPUSHBUTTON)
            st = (st & ~BS_TYPEMASK) | BS_OWNERDRAW;
    }
    // 下拉列表型组合框也自绘：深色下系统会把文字画成黑色，等于看不见
    if (_wcsicmp(cls, L"ComboBox") == 0) {
        DWORD ct = st & 0x0000000Fu;
        if (ct == CBS_DROPDOWNLIST)
            st |= CBS_OWNERDRAWFIXED | CBS_HASSTRINGS;
    }
    HWND h = CreateWindowExW(exStyle, cls, text, st,
                             0, 0, 10, 10, parent, (HMENU)(LONG_PTR)id, g_hInst, nullptr);
    if (h && g_font) SendMessageW(h, WM_SETFONT, (WPARAM)g_font, TRUE);
    if (h && wcscmp(cls, L"BUTTON") == 0) SetWindowSubclass(h, BtnSub, 7, 0);
    return h;
}

// 把一段文字放进剪贴板（CF_UNICODETEXT）。剪贴板偶尔会被别的程序占着，试几次。
static bool CopyTextW(const std::wstring& text) {
    if (text.empty()) return false;
    for (int attempt = 0; attempt < 5; ++attempt) {
        if (OpenClipboard(g_hMain)) {
            bool ok = false;
            if (EmptyClipboard()) {
                size_t bytes = (text.size() + 1) * sizeof(wchar_t);
                HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
                if (h) {
                    void* p = GlobalLock(h);
                    if (p) {
                        memcpy(p, text.c_str(), bytes);
                        GlobalUnlock(h);
                        if (SetClipboardData(CF_UNICODETEXT, h)) ok = true;
                    }
                    if (!ok) GlobalFree(h);
                }
            }
            CloseClipboard();
            if (ok) return true;
        }
        Sleep(40);
    }
    return false;
}

// 按当前字体量一段文字的像素宽度，标签宽度跟着字号走，换字号不会被裁。
static int UiTextW(const wchar_t* text) {
    HDC dc = GetDC(g_hMain);
    HFONT old = (HFONT)SelectObject(dc, g_font);
    SIZE sz{};
    GetTextExtentPoint32W(dc, text, (int)wcslen(text), &sz);
    SelectObject(dc, old);
    ReleaseDC(g_hMain, dc);
    return sz.cx;
}

// ============================================================
// 主题（浅色 / 深色）
// ============================================================
static bool g_dark = false;
static HBRUSH g_brBg = nullptr;      // 窗口底色
static HBRUSH g_brPanel = nullptr;   // 列表/标签底、按钮底

// 石墨灰底 + 琥珀强调：深色像岩石，浅色像纸，强调色只有一个（琥珀）
static COLORREF T_Bg()      { return g_dark ? RGB(20, 21, 26)   : RGB(238, 240, 244); }
static COLORREF T_Card()    { return g_dark ? RGB(27, 29, 35)   : RGB(255, 255, 255); }
static COLORREF T_Elev()    { return g_dark ? RGB(35, 38, 46)   : RGB(247, 248, 251); }
static COLORREF T_Line()    { return g_dark ? RGB(49, 53, 63)   : RGB(219, 222, 230); }
static COLORREF T_Text()    { return g_dark ? RGB(233, 234, 240) : RGB(27, 29, 35); }
static COLORREF T_Sub()     { return g_dark ? RGB(139, 147, 161) : RGB(104, 112, 126); }
static COLORREF T_Accent()  { return RGB(240, 164, 60); }
static COLORREF T_AccentTx(){ return g_dark ? RGB(32, 23, 5) : RGB(255, 255, 255); }
static COLORREF T_Soft()    { return g_dark ? RGB(52, 40, 16) : RGB(252, 239, 216); }
static COLORREF T_SoftEdge(){ return g_dark ? RGB(96, 74, 30)  : RGB(238, 214, 176); }

#define CLR_BG     (T_Bg())
#define CLR_PANEL  (T_Card())
#define CLR_LINE   (T_Line())
#define CLR_TEXT   (T_Text())
#define CLR_SUB    (T_Sub())
#define CLR_ACCENT (T_Accent())

// DPI 缩放：清单里声明了 permonitorv2，所以程序里的坐标就是物理像素。
// 不按 DPI 自己放大，在 125% / 150% 的屏上整个界面就比系统里别的窗口小一号。
// 所有布局常量都过一遍 S()，字号、控件高、间距、圆角一起等比放大。
static int g_dpi = 96;
static int S(int v) { return MulDiv(v, g_dpi, 96); }

// 圆角矩形：填充 + 1px 描边一起画，省得每个控件自己算
static void RoundBox(HDC dc, RECT rc, int rad, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN   pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, pen);
    RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, rad * 2, rad * 2);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

// ============================================================
// 分类小图标：原版游戏 / 模组 / 整合包 / 资源包 / 光影
// 全部用 GDI 现画（不引外部图片，也不打包 ico），深浅两主题都能直接用
// ============================================================
enum CatKind { CAT_NONE = 0, CAT_VANILLA, CAT_MOD, CAT_MODPACK, CAT_RESOURCE, CAT_SHADER, CAT_ALL };

static CatKind DlModeKind(int mode) {
    switch (mode) {
        case 0: return CAT_VANILLA;
        case 1: return CAT_MOD;
        case 2: return CAT_MODPACK;
        case 3: return CAT_RESOURCE;
        case 4: return CAT_SHADER;
        case 5: return CAT_ALL;
        default: return CAT_NONE;
    }
}

// 项目自己的类型（mod / modpack / resourcepack / shader）→ 图标种类
static CatKind ProjectKind(const std::wstring& t) {
    if (t == L"mod")          return CAT_MOD;
    if (t == L"modpack")      return CAT_MODPACK;
    if (t == L"resourcepack") return CAT_RESOURCE;
    if (t == L"shader")       return CAT_SHADER;
    return CAT_NONE;
}

static void IconRect(HDC dc, RECT r, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

static void IconCircle(HDC dc, int cx, int cy, int r, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    HPEN   p = CreatePen(PS_SOLID, 1, c);
    HGDIOBJ ob = SelectObject(dc, b);
    HGDIOBJ op = SelectObject(dc, p);
    Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(p);
}

static void DrawCatIcon(HDC dc, int x, int y, int sz, CatKind k) {
    if (!dc || k == CAT_NONE || sz <= 4) return;
    const COLORREF W = RGB(255, 255, 255);
    RECT rc{x, y, x + sz, y + sz};

    switch (k) {
    case CAT_VANILLA: {                       // 草方块
        IconRect(dc, rc, RGB(126, 86, 58));
        RECT top{x, y, x + sz, y + (sz * 2) / 5};
        IconRect(dc, top, RGB(97, 166, 75));
        for (int i = 0; i + 2 < sz; i += 4) {  // 草根锯齿
            RECT t{x + i, y + (sz * 2) / 5, x + i + 2, y + (sz * 2) / 5 + 2};
            IconRect(dc, t, RGB(78, 138, 58));
        }
        HBRUSH e = CreateSolidBrush(CLR_LINE);
        FrameRect(dc, &rc, e);
        DeleteObject(e);
        break;
    }
    case CAT_MOD: {                           // 齿轮
        RoundBox(dc, rc, sz / 6, RGB(124, 92, 214), RGB(92, 66, 170));
        int cx = x + sz / 2, cy = y + sz / 2;
        int r = sz / 4, t = sz / 6;
        // 四颗齿：上下左右各一小块，比圆心稍微凸出去一点
        IconRect(dc, RECT{cx - t / 2, y + sz / 9, cx + t / 2, y + sz / 9 + sz / 7}, W);
        IconRect(dc, RECT{cx - t / 2, y + sz - sz / 9 - sz / 7, cx + t / 2, y + sz - sz / 9}, W);
        IconRect(dc, RECT{x + sz / 9, cy - t / 2, x + sz / 9 + sz / 7, cy + t / 2}, W);
        IconRect(dc, RECT{x + sz - sz / 9 - sz / 7, cy - t / 2, x + sz - sz / 9, cy + t / 2}, W);
        IconCircle(dc, cx, cy, r, W);
        IconCircle(dc, cx, cy, r * 2 / 5, RGB(124, 92, 214));
        break;
    }
    case CAT_MODPACK: {                       // 箱子
        RoundBox(dc, rc, sz / 6, RGB(186, 132, 74), RGB(140, 96, 52));
        int ix = x + sz / 5, iy = y + sz / 4, iw = sz - 2 * (sz / 5), ih = sz - 2 * (sz / 5);
        HBRUSH wb = CreateSolidBrush(RGB(255, 246, 232));
        RECT box{ix, iy, ix + iw, iy + ih};
        FrameRect(dc, &box, wb);
        RECT lid{ix, (iy + iy + ih) / 2, ix + iw, (iy + iy + ih) / 2 + 2};
        FillRect(dc, &lid, wb);
        DeleteObject(wb);
        break;
    }
    case CAT_RESOURCE: {                      // 画刷
        RoundBox(dc, rc, sz / 6, RGB(46, 158, 158), RGB(28, 118, 118));
        HPEN p = CreatePen(PS_SOLID, 2, W);
        HGDIOBJ op = SelectObject(dc, p);
        MoveToEx(dc, x + sz / 4, y + (sz * 3) / 4, nullptr);
        LineTo(dc, x + (sz * 3) / 4, y + sz / 4);
        SelectObject(dc, op);
        DeleteObject(p);
        RECT tip{x + (sz * 3) / 4 - 2, y + sz / 4 - 2, x + (sz * 3) / 4 + 4, y + sz / 4 + 4};
        IconRect(dc, tip, W);
        break;
    }
    case CAT_ALL: {                           // 四类合一的四宫格
        int h2 = sz / 2;
        IconRect(dc, RECT{x, y, x + h2, y + h2}, RGB(126, 86, 58));
        IconRect(dc, RECT{x + sz / 28, y + sz / 28, x + h2 - sz / 28, y + h2 - sz / 28},
                 RGB(97, 166, 75));
        IconRect(dc, RECT{x + h2, y, x + sz, y + h2}, RGB(124, 92, 214));
        IconRect(dc, RECT{x, y + h2, x + h2, y + sz}, RGB(186, 132, 74));
        IconRect(dc, RECT{x + h2, y + h2, x + sz, y + sz}, RGB(46, 158, 158));
        HBRUSH e = CreateSolidBrush(CLR_LINE);
        FrameRect(dc, &rc, e);
        DeleteObject(e);
        break;
    }
    case CAT_SHADER: {                        // 太阳
        RoundBox(dc, rc, sz / 6, RGB(232, 144, 31), RGB(186, 108, 18));
        int cx = x + sz / 2, cy = y + sz / 2;
        IconCircle(dc, cx, cy, sz / 4, W);
        // 八道短光：正上/下/左/右 + 四个斜角，缩到 16px 也能看出是太阳而不是加号
        int d1 = sz / 11, d2 = sz / 3;
        struct Pt { int dx, dy; } rays[8] = {
            {0, -1}, {0, 1}, {-1, 0}, {1, 0},
            {-1, -1}, {1, -1}, {-1, 1}, {1, 1}
        };
        for (int i = 0; i < 8; ++i) {
            int px = cx + rays[i].dx * d2, py = cy + rays[i].dy * d2;
            RECT t{px - d1 / 2, py - d1 / 2, px + d1 / 2, py + d1 / 2};
            IconRect(dc, t, W);
        }
        break;
    }
    default: break;
    }
}


// 主按钮（琥珀填充）用这几个 id，其余是次要按钮（描边）
static bool IsPrimaryBtn(int id) {
    switch (id) {
    case ID_BTN_LAUNCH: case ID_BTN_INSTALL: case ID_BTN_MODSEARCH:
    case ID_BTN_MODINSTALL: case IDP_OK: case ID_UP_INSTALL:
        return true;
    }
    return false;
}

static HWND g_hotBtn = nullptr;   // 当前鼠标悬停的按钮

static LRESULT CALLBACK BtnSub(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_MOUSEMOVE) {
        if (g_hotBtn != h) {
            HWND old = g_hotBtn;
            g_hotBtn = h;
            if (old) InvalidateRect(old, nullptr, TRUE);
            InvalidateRect(h, nullptr, TRUE);
        }
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, h, 0};
        TrackMouseEvent(&tme);
    } else if (msg == WM_MOUSELEAVE) {
        if (g_hotBtn == h) { g_hotBtn = nullptr; InvalidateRect(h, nullptr, TRUE); }
    }
    return DefSubclassProc(h, msg, wp, lp);
}

static HBRUSH ThemeBg() {
    if (g_dark) return g_brBg ? g_brBg : (HBRUSH)GetStockObject(WHITE_BRUSH);
    return (HBRUSH)GetStockObject(WHITE_BRUSH);
}

// 所有按钮在 Mk() 里就建成了 BS_OWNERDRAW，这里统一画：
// 浅色走系统按钮外观，深色自己填底色 + 细边框。
static void DrawPushButton(const DRAWITEMSTRUCT* d) {
    if (!d || d->CtlType != ODT_BUTTON) return;
    HDC dc = d->hDC;
    RECT rc = d->rcItem;
    bool pressed  = (d->itemState & ODS_SELECTED) != 0;
    bool disabled = (d->itemState & ODS_DISABLED) != 0;
    bool focused  = (d->itemState & ODS_FOCUS) != 0;

    wchar_t text[256] = L"";
    GetWindowTextW(d->hwndItem, text, 255);
    bool isCheck = (GetDlgCtrlID(d->hwndItem) == ID_CHK_DARK);

    HFONT old = (HFONT)SelectObject(dc, g_font ? g_font : (HFONT)GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);

    if (isCheck) {
        // 主题开关：自绘方框 + 琥珀勾
        // 从父窗口把这块背景拷过来：页面卡片是浅一层的，直接填纯色会留一块方疤
        // rc 是按钮自己的客户坐标，要换成父窗口客户坐标才能取到正确的那块背景，
        // 否则会把页面左上角（标签文字）拷进来，文字底下就会出现一堆碎线
        HWND par = GetParent(d->hwndItem);
        RECT crc = rc;
        MapWindowPoints(d->hwndItem, par, (POINT*)&crc, 2);
        HDC pdc = GetDC(par);
        if (pdc) {
            BitBlt(dc, 0, 0, rc.right, rc.bottom, pdc, crc.left, crc.top, SRCCOPY);
            ReleaseDC(par, pdc);
        } else {
            HBRUSH bg = CreateSolidBrush(CLR_PANEL);
            FillRect(dc, &rc, bg);
            DeleteObject(bg);
        }
        RECT box{rc.left + S(2), (rc.top + rc.bottom) / 2 - S(8),
                 rc.left + S(18), (rc.top + rc.bottom) / 2 + S(8)};
        RoundBox(dc, box, S(4), g_dark ? CLR_ACCENT : CLR_PANEL,
                 g_dark ? CLR_ACCENT : CLR_LINE);
        if (g_dark) {
            HPEN pen = CreatePen(PS_SOLID, S(2), T_AccentTx());
            HPEN op = (HPEN)SelectObject(dc, pen);
            MoveToEx(dc, box.left + S(3), (box.top + box.bottom) / 2, nullptr);
            LineTo(dc, box.left + S(7), box.bottom - S(5));
            LineTo(dc, box.right - S(3), box.top + S(5));
            SelectObject(dc, op);
            DeleteObject(pen);
        }
        RECT trc = rc;
        trc.left += S(24);
        SetTextColor(dc, disabled ? CLR_SUB : CLR_TEXT);
        DrawTextW(dc, text, -1, &trc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        SelectObject(dc, old);
        return;
    }

    int id = GetDlgCtrlID(d->hwndItem);
    bool primary = IsPrimaryBtn(id);
    bool hot = (g_hotBtn == d->hwndItem) && !disabled;
    COLORREF fill, border, tcolor;

    if (disabled) {
        fill = primary ? T_Soft() : CLR_PANEL;
        border = CLR_LINE;
        tcolor = CLR_SUB;
    } else if (primary) {
        fill = pressed ? RGB(211, 138, 42) : (hot ? RGB(247, 178, 84) : CLR_ACCENT);
        border = fill;
        tcolor = T_AccentTx();
    } else {
        fill = pressed ? T_Elev() : (hot ? T_Soft() : CLR_PANEL);
        border = hot ? CLR_ACCENT : CLR_LINE;
        tcolor = hot ? CLR_ACCENT : CLR_TEXT;
    }
    if (focused && !primary) border = CLR_ACCENT;

    RoundBox(dc, rc, S(8), fill, border);
    if (primary && g_fontBold) SelectObject(dc, g_fontBold);
    RECT trc = rc;
    if (pressed) OffsetRect(&trc, 0, S(1));
    SetTextColor(dc, tcolor);
    DrawTextW(dc, text, -1, &trc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(dc, old);
}

// 下拉框的条目（含收起时的选中项）自绘
static LRESULT CALLBACK ComboSub(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    WNDPROC old = (WNDPROC)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (msg == WM_PAINT) {
        LRESULT r = CallWindowProcW(old, h, msg, wp, lp);
        HDC dc = GetDC(h);
        RECT crc; GetClientRect(h, &crc);
        int aw = GetSystemMetrics(SM_CXVSCROLL) + 2;
        RECT arc = crc; arc.left = crc.right - aw;
        HBRUSH ab = CreateSolidBrush(CLR_PANEL);
        FillRect(dc, &arc, ab);
        DeleteObject(ab);
        int cx = (arc.left + crc.right) / 2, cy = (crc.top + crc.bottom) / 2;
        HPEN pen = CreatePen(PS_SOLID, 1, CLR_SUB);
        HPEN op = (HPEN)SelectObject(dc, pen);
        MoveToEx(dc, cx - 4, cy - 2, nullptr);
        LineTo(dc, cx, cy + 2);
        LineTo(dc, cx + 4, cy - 2);
        SelectObject(dc, op);
        DeleteObject(pen);
        HBRUSH lb = CreateSolidBrush(CLR_LINE);
        FrameRect(dc, &crc, lb);
        DeleteObject(lb);
        ReleaseDC(h, dc);
        return r;
    }
    if (msg == WM_NCPAINT) {
        HDC dc = GetWindowDC(h);
        RECT rc; GetWindowRect(h, &rc);
        OffsetRect(&rc, -rc.left, -rc.top);
        HBRUSH b = CreateSolidBrush(CLR_LINE);
        FrameRect(dc, &rc, b);
        DeleteObject(b);
        ReleaseDC(h, dc);
        return 0;
    }
    return CallWindowProcW(old, h, msg, wp, lp);
}

static void DarkenComboFrame(HWND cb) {
    if (!cb || GetWindowLongPtrW(cb, GWLP_USERDATA)) return;
    WNDPROC old = (WNDPROC)SetWindowLongPtrW(cb, GWLP_WNDPROC, (LONG_PTR)ComboSub);
    SetWindowLongPtrW(cb, GWLP_USERDATA, (LONG_PTR)old);
}

static void DrawComboItem(const DRAWITEMSTRUCT* d) {
    if (!d || d->CtlType != ODT_COMBOBOX) return;
    wchar_t text[256] = L"";
    if (d->itemID == (UINT)-1) GetWindowTextW(d->hwndItem, text, 255);
    else SendMessageW(d->hwndItem, CB_GETLBTEXT, (WPARAM)d->itemID, (LPARAM)text);

    bool sel = (d->itemState & ODS_SELECTED) != 0;
    COLORREF bg = sel ? T_Soft() : CLR_PANEL;
    HBRUSH b = CreateSolidBrush(bg);
    FillRect(d->hDC, &d->rcItem, b);
    DeleteObject(b);

    RECT trc = d->rcItem;
    trc.left += S(6);
    if (d->hwndItem == g_cmbDlType && d->itemID != (UINT)-1) {
        int isz = S(16);
        int iy = (d->rcItem.top + d->rcItem.bottom) / 2 - isz / 2;
        DrawCatIcon(d->hDC, trc.left, iy, isz, DlModeKind((int)d->itemID));
        trc.left += isz + S(6);
    }
    HFONT old = (HFONT)SelectObject(d->hDC, g_font ? g_font : (HFONT)GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, sel ? CLR_ACCENT : CLR_TEXT);
    DrawTextW(d->hDC, text, -1, &trc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(d->hDC, old);


    if (d->itemState & ODS_FOCUS) DrawFocusRect(d->hDC, &d->rcItem);
}

// 标签条：胶囊页签 + 圆角页面卡片，深浅两套都自绘
static LRESULT CALLBACK TabSub(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_ERASEBKGND) return 1;

    if (msg == WM_PAINT) {
        LRESULT r = DefSubclassProc(h, msg, wp, lp);
        HDC dc = GetDC(h);
        if (dc) {
            RECT rc;
            GetClientRect(h, &rc);
            HBRUSH bgb = CreateSolidBrush(CLR_BG);
            FillRect(dc, &rc, bgb);
            DeleteObject(bgb);
            HFONT of = (HFONT)SelectObject(dc, g_fontBold ? g_fontBold : g_font);
            SetBkMode(dc, TRANSPARENT);

            int cur = TabCtrl_GetCurSel(h);
            int n = TabCtrl_GetItemCount(h);
            RECT body{0, 0, rc.right, rc.bottom};
            TabCtrl_AdjustRect(h, FALSE, &body);

            int lastRight = 0;
            for (int i = 0; i < n; ++i) {
                RECT ir{};
                if (!TabCtrl_GetItemRect(h, i, &ir)) continue;
                if (ir.right > lastRight) lastRight = ir.right;

                wchar_t tbuf[128] = L"";
                TCITEMW ti{};
                ti.mask = TCIF_TEXT;
                ti.pszText = tbuf;
                ti.cchTextMax = 128;
                TabCtrl_GetItem(h, i, &ti);

                // 胶囊按文字实际宽高撑，不跟着页签项按比例缩：
                // 项宽本身只比字宽一点，再往里缩就会把字贴到胶囊边上
                RECT tb = ir;
                DrawTextW(dc, tbuf, -1, &tb, DT_CALCRECT | DT_SINGLELINE);
                int th = tb.bottom - tb.top, tw = tb.right - tb.left;
                int cx = (ir.left + ir.right) / 2, mid = (ir.top + ir.bottom) / 2;
                RECT pill{cx - tw / 2 - S(9), 0, cx + tw / 2 + S(9), 0};
                pill.top = mid - th / 2 - S(4);
                pill.bottom = mid + th / 2 + S(4);
                if (i == cur) RoundBox(dc, pill, S(11), T_Soft(), CLR_ACCENT);
                SetTextColor(dc, i == cur ? CLR_ACCENT : CLR_SUB);
                DrawTextW(dc, tbuf, -1, &pill, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }

            // 右上角记号：琥珀方块 + RockBox，属于 RBL 自己的角标
            int rowH = body.top > 0 ? body.top : 30;
            int bx = rc.right - S(68);
            if (bx > lastRight + S(26)) {
                RECT mk{bx, (rowH - S(18)) / 2, bx + S(18), (rowH - S(18)) / 2 + S(18)};
                RoundBox(dc, mk, S(4), CLR_ACCENT, CLR_ACCENT);
                SetTextColor(dc, T_AccentTx());
                DrawTextW(dc, L"R", -1, &mk, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                RECT tv{bx + S(22), 0, rc.right - S(6), rowH};
                SetTextColor(dc, CLR_SUB);
                DrawTextW(dc, L"RBL", -1, &tv, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }

            RoundBox(dc, body, S(12), T_Card(), CLR_LINE);
            SelectObject(dc, of);
            ReleaseDC(h, dc);
        }
        return r;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

// 列表表头：扁平、浅底、细分隔线
static LRESULT CALLBACK HeaderSub(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_ERASEBKGND) return 1;
    // 表头从隐藏变可见时，SysHeader32 不一定补发 WM_PAINT，这里收到显示消息后
    // 主动失效一次，保证标题行一出来就是画好的，不用等鼠标悬停才刷。
    if (msg == WM_SHOWWINDOW) {
        if (wp) InvalidateRect(h, nullptr, TRUE);
    }
    // 列表被 MoveWindow、改列宽之后，表头才跟着落到真实尺寸/位置；这个落定过程
    // 常常不补发 WM_PAINT，自绘标题行就一直空着，直到鼠标悬停触发热追踪才刷出来。
    // 尺寸或位置一变就整行失效重画。
    if (msg == WM_SIZE || msg == WM_WINDOWPOSCHANGED) {
        InvalidateRect(h, nullptr, FALSE);
    }
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(h, &ps);
        if (dc) {
            RECT rc;
            GetClientRect(h, &rc);
            HBRUSH pb = CreateSolidBrush(T_Elev());
            FillRect(dc, &rc, pb);
            DeleteObject(pb);
            SelectObject(dc, g_font);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, CLR_SUB);
            int n = Header_GetItemCount(h);
            for (int i = 0; i < n; ++i) {
                RECT ir{};
                if (!Header_GetItemRect(h, i, &ir) || ir.right <= ir.left) {
                    // 布局尚未落定时按总宽均分，避免这一列的标题被整块跳过
                    int slot = n > 0 ? rc.right / n : rc.right;
                    ir.left = i * slot;
                    ir.right = (i + 1) * slot;
                    ir.top = rc.top;
                    ir.bottom = rc.bottom;
                }
                wchar_t tbuf[128] = L"";
                HDITEMW it{};
                it.mask = HDI_TEXT;
                it.pszText = tbuf;
                it.cchTextMax = 128;
                Header_GetItem(h, i, &it);
                RECT trc = ir;
                trc.left += S(10);
                DrawTextW(dc, tbuf, -1, &trc,
                          DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                if (i + 1 < n) {
                    HPEN pen = CreatePen(PS_SOLID, 1, CLR_LINE);
                    HPEN op = (HPEN)SelectObject(dc, pen);
                    MoveToEx(dc, ir.right - 1, ir.top + S(5), nullptr);
                    LineTo(dc, ir.right - 1, ir.bottom - S(5));
                    SelectObject(dc, op);
                    DeleteObject(pen);
                }
            }
            HPEN pen = CreatePen(PS_SOLID, 1, CLR_LINE);
            HPEN op = (HPEN)SelectObject(dc, pen);
            MoveToEx(dc, 0, rc.bottom - 1, nullptr);
            LineTo(dc, rc.right, rc.bottom - 1);
            SelectObject(dc, op);
            DeleteObject(pen);
        }
        EndPaint(h, &ps);
        return 0;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

// 动态取 uxtheme 的 SetWindowTheme，避免为它多挂一个导入依赖
typedef HRESULT(WINAPI* FnSetWindowTheme)(HWND, LPCWSTR, LPCWSTR);
static void ThemeSetWindow(HWND h, LPCWSTR theme) {
    static FnSetWindowTheme fn = (FnSetWindowTheme)-1;
    if (fn == (FnSetWindowTheme)-1) {
        HMODULE ux = LoadLibraryW(L"uxtheme.dll");
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
        fn = ux ? (FnSetWindowTheme)(void*)GetProcAddress(ux, "SetWindowTheme") : nullptr;
#pragma GCC diagnostic pop
    }
    if (fn && h) fn(h, theme, nullptr);
}

// 列表的非客户区：系统会画一圈 3D 深灰边，这里只把那一圈改成细描边
static bool IsOurList(HWND h);
static void ModTipOnMove(HWND lv, int x, int y);

static LRESULT CALLBACK ListSub(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    // 背景和每一行都在 CDDS_PREPAINT 的离屏位图里一次性画完再上屏，这里不再单独
    // 擦背景——否则失效重绘时先把整块刷成面板色、再逐行出字，中间那一帧就是肉眼
    // 可见的"白一下"（尤其搜索结果一多、整列重绘时）。
    if (msg == WM_ERASEBKGND && IsOurList(h)) return 1;
    if (msg == WM_MOUSEMOVE && h == g_lvMod) {
        POINT pt{(int)(short)LOWORD(lp), (int)(short)HIWORD(lp)};
        ModTipOnMove(h, pt.x, pt.y);
    }
    if (msg == WM_NCPAINT) {
        HDC dc = GetWindowDC(h);
        if (dc) {
            RECT wr;
            GetWindowRect(h, &wr);
            OffsetRect(&wr, -wr.left, -wr.top);
            HBRUSH b = CreateSolidBrush(CLR_LINE);
            RECT e[4] = {
                {0, 0, wr.right, 1},
                {0, wr.bottom - 1, wr.right, wr.bottom},
                {0, 1, 1, wr.bottom - 1},
                {wr.right - 1, 1, wr.right, wr.bottom - 1}
            };
            for (int i = 0; i < 4; ++i) FillRect(dc, &e[i], b);
            DeleteObject(b);
            ReleaseDC(h, dc);
        }
        return 0;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

// 列表自绘
// Windows 11 的 ListView 会在列之间画一条浅蓝色细线（不是 LVS_EX_GRIDLINES，
// 扩展样式里查过是 0x10020，纯粹是系统主题行为），关不掉，也和 RBL 的扁平风格冲突。
// 所以列表背景 + 每一行内容全部自己画：NM_CUSTOMDRAW 里返回 CDRF_SKIPDEFAULT。
static bool IsOurList(HWND h) {
    return h && (h == g_lvInst || h == g_lvMod || h == g_lvAcc);
}

static void DrawListRow(HDC dc, HWND lv, int idx, bool sel) {
    RECT ir{};
    ir.left = LVIR_BOUNDS;
    if (!SendMessageW(lv, LVM_GETITEMRECT, (WPARAM)idx, (LPARAM)&ir)) return;

    if (sel) {
        RECT cr;
        GetClientRect(lv, &cr);
        RECT sr{0, ir.top, cr.right, ir.bottom};
        HBRUSH b = CreateSolidBrush(T_Soft());
        FillRect(dc, &sr, b);
        DeleteObject(b);
    }

    HWND hdr = ListView_GetHeader(lv);
    int n = hdr ? Header_GetItemCount(hdr) : 1;
    if (n <= 0) n = 1;

    SetTextColor(dc, sel ? CLR_ACCENT : CLR_TEXT);
    SetBkMode(dc, TRANSPARENT);
    for (int c = 0; c < n; ++c) {
        RECT r{};
        r.left = LVIR_BOUNDS;
        r.top = c;                      // LVM_GETSUBITEMRECT 用 top 传子列序号
        if (!SendMessageW(lv, LVM_GETSUBITEMRECT, (WPARAM)idx, (LPARAM)&r)) {
            if (c == 0) r = ir; else continue;
        }
        wchar_t buf[512] = L"";
        LVITEMW it{};
        it.mask = LVIF_TEXT;
        it.iSubItem = c;
        it.pszText = buf;
        it.cchTextMax = 512;
        if (!SendMessageW(lv, LVM_GETITEMTEXT, (WPARAM)idx, (LPARAM)&it)) continue;
        if (c == 0 && lv == g_lvMod) {
            // 先按这一行自己的项目类型取图标（「全部类别」下每行可能不一样）
            CatKind kind = CAT_NONE;
            if (g_modCsInit) {
                EnterCriticalSection(&g_modCs);
                if (idx >= 0 && (size_t)idx < g_modHits.size())
                    kind = ProjectKind(g_modHits[(size_t)idx].projectType);
                LeaveCriticalSection(&g_modCs);
            }
            if (kind == CAT_NONE)
                kind = DlModeKind(g_dlMode == 5 ? 1 : g_dlMode);
            int isz = S(16);
            int iy = (r.top + r.bottom) / 2 - isz / 2;
            DrawCatIcon(dc, r.left + S(4), iy, isz, kind);
            r.left += S(4) + isz + S(7);
        } else {
            r.left += S(10);
        }
        r.right -= S(4);
        if (r.right <= r.left) continue;
        DrawTextW(dc, buf, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}

// 下载量统一格式：>=1 亿用「x.xx 亿」，>=1 万用「x.x 万」，不足一万显示原始数字
static void FormatDownloads(long long dl, wchar_t* buf, int cap) {
    if (rb::IsEnglish()) {
        // 英文习惯用 K / M，且进位是 1000 不是 1 万
        if (dl >= 1000000LL)      swprintf_s(buf, cap, L"%.2fM", (double)dl / 1000000.0);
        else if (dl >= 1000LL)    swprintf_s(buf, cap, L"%.1fK", (double)dl / 1000.0);
        else                      swprintf_s(buf, cap, L"%lld", dl);
        return;
    }
    if (dl >= 100000000LL) {
        swprintf_s(buf, cap, T(L"%.2f 亿"), (double)dl / 100000000.0);
    } else if (dl >= 10000LL) {
        swprintf_s(buf, cap, T(L"%.1f 万"), (double)dl / 10000.0);
    } else {
        swprintf_s(buf, cap, L"%lld", dl);
    }
}

// 模组列表悬停：某一格文字被省略号截断时，弹出完整文字的小提示
static void ModTipOnMove(HWND lv, int x, int y) {
    if (!g_tipMod || !lv) return;
    LVHITTESTINFO ht{};
    ht.pt = {x, y};
    int row = (int)SendMessageW(lv, LVM_HITTEST, 0, (LPARAM)&ht);
    HWND hdr = ListView_GetHeader(lv);
    int nCol = hdr ? Header_GetItemCount(hdr) : 1;

    wchar_t tip[512] = L"";
    RECT cell{};
    if (row >= 0 && (ht.flags & LVHT_ONITEM)) {
        for (int col = 0; col < nCol; ++col) {
            RECT rc{};
            rc.left = LVIR_BOUNDS;
            rc.top = col;
            if (!SendMessageW(lv, LVM_GETSUBITEMRECT, (WPARAM)row, (LPARAM)&rc)) continue;
            if (x < rc.left || x >= rc.right || y < rc.top || y >= rc.bottom) continue;
            wchar_t buf[512] = L"";
            LVITEMW it{};
            it.mask = LVIF_TEXT;
            it.iSubItem = col;
            it.pszText = buf;
            it.cchTextMax = 512;
            SendMessageW(lv, LVM_GETITEMTEXT, (WPARAM)row, (LPARAM)&it);

            HDC dc = GetDC(lv);
            HFONT of = (HFONT)SelectObject(dc, g_font);
            SIZE sz{};
            GetTextExtentPoint32W(dc, buf, (int)wcslen(buf), &sz);
            SelectObject(dc, of);
            ReleaseDC(lv, dc);

            // 比单元格内可用宽度窄就不算截断，不弹提示
            if (sz.cx <= (rc.right - rc.left) - S(14)) buf[0] = L'\0';
            wcscpy_s(tip, buf);
            cell = rc;
            break;
        }
    }

    TOOLINFOW ti{};
    ti.cbSize = sizeof(ti);
    ti.hwnd = lv;
    ti.uId = (UINT_PTR)lv;
    ti.lpszText = tip;
    SendMessageW(g_tipMod, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
    if (tip[0]) SendMessageW(g_tipMod, TTM_NEWTOOLRECTW, 0, (LPARAM)&cell);
}

static LRESULT OnListCustomDraw(LPNMLVCUSTOMDRAW cd) {
    if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
        HDC target = cd->nmcd.hdc;
        HWND lv = cd->nmcd.hdr.hwndFrom;
        RECT rc;
        GetClientRect(lv, &rc);
        int w = rc.right, hgt = rc.bottom;
        if (w <= 0 || hgt <= 0) return CDRF_SKIPDEFAULT;

        // 表头是独立的子控件，占着客户区顶部一条。整块铺底/BitBlt 时只处理列表
        // 正文区，别把表头那条也刷成列表底色——否则自绘表头刚画好的底色和标题
        // 会被列表背景盖回去，表现就是"表头要等下一次悬停重绘才看得见"。
        int hdrTop = 0;
        if (HWND hdr = ListView_GetHeader(lv)) {
            RECT hr{};
            if (GetWindowRect(hdr, &hr)) {
                POINT pb{hr.left, hr.bottom};
                MapWindowPoints(nullptr, lv, &pb, 1);
                hdrTop = pb.y;
            }
        }
        if (hdrTop < 0) hdrTop = 0;
        RECT body = rc;
        body.top = hdrTop;

        // 整块先画到离屏位图，最后一次性 BitBlt 上去。
        // 老写法是先 FillRect 把整个客户区刷成底色、再让控件逐行回调画字，
        // 这两帧之间就是一块"白板"——搜索结果一多，肉眼看到的就是"白一下、
        // 字才出来"，像在闪。现在背景和每一行都在内存里画完才上屏，中间态不上屏。
        HDC mem = CreateCompatibleDC(target);
        HBITMAP bmp = mem ? CreateCompatibleBitmap(target, w, hgt) : nullptr;
        if (mem) {
            if (bmp) {
                HBITMAP oldBmp = (HBITMAP)SelectObject(mem, bmp);
                HBRUSH b = CreateSolidBrush(CLR_PANEL);
                FillRect(mem, &body, b);
                DeleteObject(b);
                SelectObject(mem, g_font ? g_font : (HFONT)GetStockObject(DEFAULT_GUI_FONT));
                int n = ListView_GetItemCount(lv);
                for (int i = 0; i < n; ++i) {
                    // 不能信 nmcd.uItemState：Windows 上它给每一行都带 CDIS_SELECTED，
                    // 结果整列都画成选中色；直接向控件查真实选中状态
                    bool sel = (ListView_GetItemState(lv, i, LVIS_SELECTED) & LVIS_SELECTED) != 0;
                    DrawListRow(mem, lv, i, sel);
                }
                BitBlt(target, 0, hdrTop, w, hgt - hdrTop, mem, 0, hdrTop, SRCCOPY);
                SelectObject(mem, oldBmp);
                DeleteObject(bmp);
            } else {
                HBRUSH b = CreateSolidBrush(CLR_PANEL);
                FillRect(target, &body, b);
                DeleteObject(b);
            }
            DeleteDC(mem);
        } else {
            HBRUSH b = CreateSolidBrush(CLR_PANEL);
            FillRect(target, &rc, b);
            DeleteObject(b);
        }
        // 背景和所有行都已经画完，控件不要再画任何东西
        return CDRF_SKIPDEFAULT;
    }
    return CDRF_DODEFAULT;
}

static void InvalidateListViewHeader(HWND lv);
static void ApplyOneListView(HWND lv) {
    if (!lv) return;
    ListView_SetBkColor(lv, CLR_PANEL);
    ListView_SetTextBkColor(lv, CLR_PANEL);
    ListView_SetTextColor(lv, CLR_TEXT);
    ThemeSetWindow(lv, g_dark ? L"DarkMode_Explorer" : L"Explorer");
    SetWindowSubclass(lv, ListSub, 9, 0);
    HWND hdr = ListView_GetHeader(lv);
    if (hdr) {
        SetWindowSubclass(hdr, HeaderSub, 1, 0);
        ThemeSetWindow(hdr, g_dark ? L"DarkMode_Explorer" : L"Explorer");
    }
    InvalidateListViewHeader(lv);
}

// 表头是独立的子控件：列表从隐藏变可见、列宽被重设之后，SysHeader32 常常不会
// 主动补发 WM_PAINT，自绘的表头就一直空着，直到鼠标移上去触发热追踪才刷出来。
// 这里手动失效并同步更新一次，保证标题行一开始就在。
static void InvalidateListViewHeader(HWND lv) {
    HWND hdr = lv ? ListView_GetHeader(lv) : nullptr;
    if (hdr) RedrawWindow(hdr, nullptr, nullptr,
                          RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
}

// 递归把页面里的输入框、下拉框挂上深色主题（老系统上这个主题不存在，会自动忽略）
static void ThemeWalkChildren(HWND parent) {
    EnumChildWindows(
        parent,
        [](HWND child, LPARAM) -> BOOL {
            wchar_t cls[64] = L"";
            GetClassNameW(child, cls, 64);
            if (_wcsicmp(cls, L"Edit") == 0 || _wcsicmp(cls, L"ComboBox") == 0) {
                ThemeSetWindow(child, g_dark ? L"DarkMode_CFD" : L"");
                InvalidateRect(child, nullptr, TRUE);
            }
            return TRUE;
        },
        0);
}

static void ApplyTheme() {
    if (g_brBg) DeleteObject(g_brBg);
    g_brBg = CreateSolidBrush(CLR_BG);
    if (g_brPanel) DeleteObject(g_brPanel);
    g_brPanel = CreateSolidBrush(CLR_PANEL);
    ApplyOneListView(g_lvInst);
    ApplyOneListView(g_lvMod);
    ApplyOneListView(g_lvAcc);

    HWND prgs[] = {g_prg, g_prgMod};
    for (HWND pb : prgs) {
        if (!pb) continue;
        SendMessageW(pb, PBM_SETBKCOLOR, 0, (COLORREF)CLR_PANEL);
        SendMessageW(pb, PBM_SETBARCOLOR, 0, (COLORREF)CLR_ACCENT);
    }

    if (g_hTab) {
        SetWindowSubclass(g_hTab, TabSub, 2, 0);
        InvalidateRect(g_hTab, nullptr, TRUE);
    }
    ThemeWalkChildren(g_hTab);
    if (g_chkDark) InvalidateRect(g_chkDark, nullptr, TRUE);
    if (g_hMain)
        RedrawWindow(g_hMain, nullptr, nullptr,
                     RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

// ============================================================
// 顶部提示条：Win11 智能应用控制把无签名 exe 直接拦掉这件事
// 自绘一个小卡片：琥珀底 + 左侧色条 + 标题 + 两行说明
// ============================================================
// 提示卡里的正文：一行一块。以「【」开头的是小节标题（琥珀、加粗），其余是正文。
// draw=false 时只量高度；draw=true 时按同样规则画出来，两边用的是同一套字体和间距，
// 所以卡片高度和实际排版永远对得上，不会出现文字被切。
static void LayoutHome();
static int NoticeBody(HDC dc, int textW, int x, int y, bool draw);

// 卡片里标题和正文各自要占多高：LayoutHome 与 NoticeProc 都走这一份，尺寸永远一致
static void NoticeMetrics(HDC dc, int textW, int& hTitle, int& hBody) {
    hTitle = S(22); hBody = S(40);
    if (!dc) return;
    HGDIOBJ of = SelectObject(dc, g_fontBold ? g_fontBold : g_font);
    RECT t{0, 0, textW, 0};
    DrawTextW(dc, g_sacTitle.c_str(), -1, &t,
              DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    hTitle = t.bottom - t.top;
    SelectObject(dc, of);
    hBody = NoticeBody(dc, textW, 0, 0, false);
}

static int NoticeHeight(HWND hw, int nw) {
    int textW = nw - S(32);
    int hTitle = S(22), hBody = S(40);
    if (hw) { HDC dc = GetDC(hw); NoticeMetrics(dc, textW, hTitle, hBody); if (dc) ReleaseDC(hw, dc); }
    int nh = S(8) + hTitle + (g_noticeOpen ? S(6) + hBody : 0) + S(8) + S(26) + S(10);
    if (nh < S(52)) nh = S(52);
    return nh;
}

static int NoticeBody(HDC dc, int textW, int x, int y, bool draw) {
    COLORREF bodyColor = g_dark ? RGB(214, 205, 188) : RGB(92, 62, 20);
    int h = 0;
    size_t pos = 0;
    while (pos < g_sacBody.size()) {
        size_t e = g_sacBody.find(L'\n', pos);
        std::wstring line = g_sacBody.substr(
            pos, (e == std::wstring::npos ? g_sacBody.size() : e) - pos);
        pos = (e == std::wstring::npos) ? g_sacBody.size() : e + 1;
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ')) line.pop_back();
        if (line.empty()) continue;
        bool head = line[0] == L'【';
        HFONT f = head ? (g_fontNote14 ? g_fontNote14 : g_font)
                       : (g_fontNote12 ? g_fontNote12 : g_font);
        if (head && g_fontBold) f = g_fontBold;
        HGDIOBJ of = SelectObject(dc, f);
        RECT r{x, y + h, x + textW, 0};
        DrawTextW(dc, line.c_str(), -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        int lh = r.bottom - r.top;
        if (draw) {
            SetTextColor(dc, head ? CLR_ACCENT : bodyColor);
            RECT rr{x, y + h, x + textW, y + h + lh + S(2)};
            DrawTextW(dc, line.c_str(), -1, &rr, DT_WORDBREAK | DT_NOPREFIX);
        }
        h += lh + (head ? S(1) : S(3));
        SelectObject(dc, of);
    }
    return h;
}

static void NoticePaint(HDC dc, RECT rc) {
        HBRUSH bg = CreateSolidBrush(CLR_BG);
        FillRect(dc, &rc, bg);
        DeleteObject(bg);

        RECT box = rc;
        InflateRect(&box, -1, -1);
        RoundBox(dc, box, S(8), T_Soft(), T_SoftEdge());

        // 左侧 3px 色条，让这块在一堆白底里一眼能看见
        RECT bar{box.left + S(3), box.top + S(10), box.left + S(3) + S(3), box.bottom - S(10)};
        HBRUSH bb = CreateSolidBrush(CLR_ACCENT);
        FillRect(dc, &bar, bb);
        DeleteObject(bb);

        SetBkMode(dc, TRANSPARENT);
        int pad = S(16);
        int textW = (box.right - pad) - (box.left + pad);
        int ty = box.top + S(8);
        HGDIOBJ of = SelectObject(dc, g_fontBold ? g_fontBold : g_font);
        SetTextColor(dc, CLR_ACCENT);
        RECT t{box.left + pad, ty, box.left + pad + textW, 0};
        DrawTextW(dc, g_sacTitle.c_str(), -1, &t,
                  DT_LEFT | DT_NOPREFIX | DT_WORDBREAK | DT_CALCRECT);
        RECT tDraw = t;
        tDraw.right = box.left + pad + textW;
        DrawTextW(dc, g_sacTitle.c_str(), -1, &tDraw,
                  DT_LEFT | DT_NOPREFIX | DT_WORDBREAK);
        SelectObject(dc, of);
        int hTitle = S(22), hBody = S(40);
        NoticeMetrics(dc, textW, hTitle, hBody);
        int by = box.top + S(8) + hTitle + S(8);
        if (g_noticeOpen) {
            NoticeBody(dc, textW, box.left + pad, tDraw.bottom + S(6), true);
            by = tDraw.bottom + S(6) + hBody + S(8);
        }

        // 展开 / 收起：自己画的胶囊按钮，跟着卡片一起走，不用另外的 owner-draw
        RECT pb{box.left + pad, by, box.left + pad + S(104), by + S(26)};
        g_noticeBtn = pb;
        COLORREF pillBg = g_noticeHover
            ? (g_dark ? RGB(76, 60, 24) : RGB(247, 226, 187))
            : (g_dark ? RGB(48, 40, 22) : RGB(255, 250, 238));
        RoundBox(dc, pb, S(6), pillBg, T_SoftEdge());
        HGDIOBJ of2 = SelectObject(dc, g_fontNote12 ? g_fontNote12 : g_font);
        SetTextColor(dc, CLR_ACCENT);
        RECT tr{pb.left + S(12), pb.top, pb.right - S(20), pb.bottom};
        DrawTextW(dc, g_noticeOpen ? T(L"收起") : T(L"展开说明"), -1, &tr,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        // 右侧小三角：展开时朝上
        int cx = pb.right - S(13), cy = pb.top + S(13), d = S(4);
        POINT tri[3];
        if (g_noticeOpen) {
            tri[0] = {cx - d, cy + d / 2}; tri[1] = {cx + d, cy + d / 2}; tri[2] = {cx, cy - d / 2};
        } else {
            tri[0] = {cx - d, cy - d / 2}; tri[1] = {cx + d, cy - d / 2}; tri[2] = {cx, cy + d / 2};
        }
        HBRUSH tb = CreateSolidBrush(CLR_ACCENT);
        HGDIOBJ ob = SelectObject(dc, tb);
        HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
        Polygon(dc, tri, 3);
        SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(tb);
        SelectObject(dc, of2);
}

static LRESULT CALLBACK NoticeProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        int w = rc.right, hgt = rc.bottom;
        if (w > 0 && hgt > 0) {
            // 双缓冲：整卡先画进内存位图，再一次性贴到屏幕，避免「先填底再出字」那一帧
            HDC mem = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, w, hgt);
            HGDIOBJ obm = SelectObject(mem, bmp);
            NoticePaint(mem, rc);
            int pw = ps.rcPaint.right - ps.rcPaint.left;
            int ph = ps.rcPaint.bottom - ps.rcPaint.top;
            if (pw > 0 && ph > 0)
                BitBlt(dc, ps.rcPaint.left, ps.rcPaint.top, pw, ph,
                       mem, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
            SelectObject(mem, obm);
            DeleteObject(bmp);
            DeleteDC(mem);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (!g_noticeTracked) {
            g_noticeTracked = true;
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, h, 0};
            TrackMouseEvent(&tme);
        }
        // 只有真的压在胶囊上才高亮，而且只失效胶囊那一小块，整卡不重画
        bool inBtn = PtInRect(&g_noticeBtn,
                              POINT{(int)(short)LOWORD(lp), (int)(short)HIWORD(lp)}) != FALSE;
        if (inBtn != g_noticeHover) {
            g_noticeHover = inBtn;
            RECT r = g_noticeBtn;
            InflateRect(&r, S(2), S(2));
            InvalidateRect(h, &r, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_noticeTracked = false;
        if (g_noticeHover) {
            g_noticeHover = false;
            RECT r = g_noticeBtn;
            InflateRect(&r, S(2), S(2));
            InvalidateRect(h, &r, FALSE);
        }
        return 0;
    case WM_SETCURSOR: {
        // 光标统一在这里定，别在 WM_MOUSEMOVE 里设：那样会被 DefWindowProc 的箭头反复覆盖，看着就是闪
        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(h, &pt);
        bool inBtn = PtInRect(&g_noticeBtn, pt) != FALSE;
        SetCursor(LoadCursorW(nullptr, inBtn ? IDC_HAND : IDC_ARROW));
        return TRUE;
    }
    case WM_LBUTTONUP: {
        POINT pt{(int)(short)LOWORD(lp), (int)(short)HIWORD(lp)};
        if (PtInRect(&g_noticeBtn, pt)) {
            g_noticeOpen = !g_noticeOpen;
            g_cfg.noticeOpen = g_noticeOpen ? L"1" : L"0";
            g_cfg.Save();
            InvalidateRect(h, nullptr, TRUE);
            LayoutHome();
            if (g_hPage[0]) InvalidateRect(g_hPage[0], nullptr, FALSE);
        }
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void PumpMessages() {
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
}

// ============================================================
// 字体：优先挑一个带中文字形的 UI 字体（英文版 Windows 也不会变方块）
// ============================================================
static int CALLBACK FontEnumCb(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lp) {
    *(bool*)lp = true;
    return 0;
}

static bool FontExists(const wchar_t* face) {
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    lstrcpynW(lf.lfFaceName, face, LF_FACESIZE);
    bool found = false;
    HDC dc = GetDC(nullptr);
    EnumFontFamiliesExW(dc, &lf, FontEnumCb, (LPARAM)&found, 0);
    ReleaseDC(nullptr, dc);
    return found;
}

static HFONT PickUiFont() {
    NONCLIENTMETRICSW ncm{};
    ncm.cbSize = sizeof(ncm);
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);

    const wchar_t* prefer[] = {L"Microsoft YaHei UI", L"Microsoft YaHei",
                               L"SimHei", L"SimSun",
                               L"Noto Sans CJK SC", L"Segoe UI"};
    for (const wchar_t* face : prefer) {
        if (!FontExists(face)) continue;
        LOGFONTW lf = ncm.lfMessageFont;
        lf.lfHeight = -S(16);
        lstrcpynW(lf.lfFaceName, face, LF_FACESIZE);
        lf.lfWeight = FW_NORMAL;
        HFONT f = CreateFontIndirectW(&lf);
        if (f) return f;
    }
    return CreateFontIndirectW(&ncm.lfMessageFont);
}

// ============================================================
// 提示框（自绘的小模态窗，取一个字符串）
// ============================================================
struct PromptState {
    bool done = false;
    bool ok = false;
    HWND edit = nullptr;
};
static PromptState* g_prompt = nullptr;

static LRESULT CALLBACK PromptProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lp;
        if (d && d->CtlType == ODT_BUTTON) { DrawPushButton(d); return TRUE; }
        if (d && d->CtlType == ODT_COMBOBOX) { DrawComboItem(d); return TRUE; }
        break;
    }
    case WM_COMMAND:
        if (!g_prompt) break;
        if (LOWORD(wp) == IDP_OK)     { g_prompt->ok = true; g_prompt->done = true; return 0; }
        if (LOWORD(wp) == IDP_CANCEL) { g_prompt->done = true; return 0; }
        break;
    case WM_CLOSE:
        if (g_prompt) g_prompt->done = true;
        return 0;
    default:
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static bool PromptText(HWND parent, const std::wstring& title, const std::wstring& label,
                       const std::wstring& initial, std::wstring& out, bool password = false) {
    PromptState st;
    g_prompt = &st;

    RECT pr; GetWindowRect(parent, &pr);
    int w = S(440), h = S(190);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"RockBoxDlg", title.c_str(),
                               WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                               x, y, w, h, parent, nullptr, g_hInst, nullptr);
    if (!dlg) { g_prompt = nullptr; return false; }

    HWND lbl = Mk(dlg, L"STATIC", label.c_str(), SS_LEFT, 0, 0);
    HWND ed  = Mk(dlg, L"EDIT", initial.c_str(),
                  WS_TABSTOP | ES_AUTOHSCROLL | (password ? ES_PASSWORD : 0),
                  WS_EX_CLIENTEDGE, IDP_OK + 1000);
    HWND ok  = Mk(dlg, L"BUTTON", T(L"确定"), WS_TABSTOP | BS_DEFPUSHBUTTON, 0, IDP_OK);
    HWND cc  = Mk(dlg, L"BUTTON", T(L"取消"), WS_TABSTOP | BS_PUSHBUTTON, 0, IDP_CANCEL);

    SendMessageW(ok, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE);

    MoveWindow(lbl, S(18), S(16), w - S(36), S(32), TRUE);
    MoveWindow(ed, S(18), S(52), w - S(36), S(26), TRUE);
    MoveWindow(ok, w - S(210), S(108), S(90), S(30), TRUE);
    MoveWindow(cc, w - S(110), S(108), S(90), S(30), TRUE);
    SendMessageW(ed, EM_SETSEL, 0, -1);

    st.edit = ed;

    EnableWindow(parent, FALSE);
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);
    SetFocus(ed);

    MSG msg;
    while (!st.done) {
        if (GetMessageW(&msg, nullptr, 0, 0) <= 0) break;
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && msg.hwnd == ed) {
            st.ok = true;
            st.done = true;
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE && msg.hwnd == ed) {
            st.done = true;
            continue;
        }
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (st.ok) {
        wchar_t buf[512] = {0};
        GetWindowTextW(ed, buf, 512);
        out = buf;
    }
    EnableWindow(parent, TRUE);
    DestroyWindow(dlg);
    SetActiveWindow(parent);
    g_prompt = nullptr;
    return st.ok;
}

// ============================================================
// 启动更新提示（每次启动都弹一次）
// ============================================================
#define WM_APP_UP_PROGRESS (WM_APP + 20)
#define WM_APP_UP_DONE     (WM_APP + 21)

struct UpDlgState {
    bool done = false;
    bool applied = false;        // 已交给更新助手替换，主程序应当退出
    bool downloading = false;
    bool hasNewer = false;       // 清单版本比当前新
    HWND dlg = nullptr, btnInstall = nullptr, btnLater = nullptr;
    HWND edNotes = nullptr, lblStatus = nullptr;
    HBRUSH brBg = nullptr, brPanel = nullptr;
    std::wstring url, dest;
};
static UpDlgState* g_upd = nullptr;

struct UpDoneMsg {
    bool ok = false;
    std::wstring err;
};

static void UpdStatus(const std::wstring& text) {
    if (g_upd && g_upd->lblStatus) SetWindowTextW(g_upd->lblStatus, text.c_str());
}

// 下载跑在工作线程里；进度只往窗口投消息，不直接碰控件
static DWORD WINAPI UpdateDownloadProc(LPVOID param) {
    UpDlgState* st = (UpDlgState*)param;
    std::wstring err;
    bool ok = rb::HttpDownload(st->url, st->dest, [st](int pct, const std::wstring&) {
        if (st->dlg) PostMessageW(st->dlg, WM_APP_UP_PROGRESS, (WPARAM)pct, 0);
    }, err);
    UpDoneMsg* m = new UpDoneMsg{ok, err};
    if (st->dlg) PostMessageW(st->dlg, WM_APP_UP_DONE, 0, (LPARAM)m);
    else delete m;
    return 0;
}

// ============================================================
// 全局设置 →「必备网站」：一列可以点的 MC 常用站点
// 整块自己画（不用 SysLink，免得不同系统/翻译版控件行为不一致），
// 点名字直接叫系统默认浏览器打开
// ============================================================
struct WebSite { const wchar_t* name; const wchar_t* url; };
static const WebSite kSites[] = {
    { L"我的世界 Wiki（中文）",  L"https://zh.minecraft.wiki" },
    { L"Minecraft 官网",        L"https://www.minecraft.net/zh-hans" },
    { L"Modrinth 模组站",       L"https://modrinth.com" },
    { L"CurseForge",            L"https://www.curseforge.com/minecraft" },
    { L"MC 百科（中文）",       L"https://www.mcmod.cn" },
    { L"Forge 官网",            L"https://files.minecraftforge.net" },
    { L"Fabric 官网",           L"https://fabricmc.net" },
    { L"OptiFine 官网",         L"https://optifine.net/downloads" },
    { L"LittleSkin 皮肤站",     L"https://littleskin.cn" },
};
static const int kSiteCount = (int)(sizeof(kSites) / sizeof(kSites[0]));

static HWND   g_sitesDlg = nullptr;
static HBRUSH g_sitesBrBg = nullptr;
static int    g_siteHover = -1;
static bool   g_siteTracking = false;

// 各式布局：一个地方算，画和点都用同一套数
static int SiteMargin()  { return S(20); }
static int SiteRowH()    { return S(28); }
static int SiteTop()     { return S(72); }
static int SiteDlgH()    { return SiteTop() + kSiteCount * SiteRowH() + S(10) + S(22) + S(40) + S(14); }

static COLORREF SiteLinkColor() { return g_dark ? RGB(122, 172, 255) : RGB(0, 102, 204); }

// 从控件 id / 命中点拿到是第几行
static int SiteHitFromPoint(HWND h, int x, int y) {
    int m = SiteMargin(), rowH = SiteRowH();
    int y0 = SiteTop();
    RECT cr; GetClientRect(h, &cr);
    if (x < m || x > cr.right - m) return -1;
    if (y < y0) return -1;
    int idx = (y - y0) / rowH;
    if (idx < 0 || idx >= kSiteCount) return -1;
    if (y > y0 + kSiteCount * rowH) return -1;
    return idx;
}

static void PaintSites(HWND h) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(h, &ps);
    RECT cr; GetClientRect(h, &cr);
    HBRUSH bg = CreateSolidBrush(T_Bg());
    FillRect(dc, &cr, bg);
    DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT);

    int m = SiteMargin(), rowH = SiteRowH();
    HFONT of = (HFONT)SelectObject(dc, g_fontBold ? g_fontBold : g_font);
    SetTextColor(dc, CLR_ACCENT);
    RECT tr{m, S(16), cr.right - m, S(16) + S(26)};
    DrawTextW(dc, T(L"我的世界必备网站"), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, of);

    HFONT nh = (HFONT)SelectObject(dc, g_font ? g_font : (HFONT)GetStockObject(DEFAULT_GUI_FONT));
    SetTextColor(dc, T_Sub());
    RECT sr{m, S(16) + S(26), cr.right - m, S(16) + S(26) + S(20)};
    DrawTextW(dc, T(L"点名字用系统默认浏览器打开（这里只是清单，不需要联网也能看）"),
              -1, &sr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(dc, nh);

    HFONT nf = g_font ? g_font : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    of = (HFONT)SelectObject(dc, nf);
    int y = SiteTop();
    for (int i = 0; i < kSiteCount; ++i) {
        bool hover = (i == g_siteHover);
        SIZE nsz{};
        const wchar_t* nm = T(kSites[i].name);
        GetTextExtentPoint32W(dc, nm, (int)wcslen(nm), &nsz);
        int nx = m + S(4);
        RECT nr{nx, y, nx + nsz.cx, y + rowH};
        SetTextColor(dc, hover ? (g_dark ? RGB(170, 200, 255) : RGB(0, 78, 168)) : SiteLinkColor());
        DrawTextW(dc, nm, -1, &nr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        // 手画一条下划线：比自带下划线字体稳，缩放后也一致
        int uy = y + rowH / 2 + nsz.cy / 2 + S(1);
        HPEN pen = CreatePen(PS_SOLID, 1, hover ? (g_dark ? RGB(170, 200, 255) : RGB(0, 78, 168))
                                                : SiteLinkColor());
        HGDIOBJ op = SelectObject(dc, pen);
        MoveToEx(dc, nx, uy, nullptr);
        LineTo(dc, nx + nsz.cx, uy);
        SelectObject(dc, op);
        DeleteObject(pen);

        SetTextColor(dc, T_Sub());
        RECT ur{nx + nsz.cx + S(18), y, cr.right - m - S(4), y + rowH};
        DrawTextW(dc, kSites[i].url, -1, &ur,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        y += rowH;
    }
    SelectObject(dc, of);
    EndPaint(h, &ps);
}

static void SiteOpen(int idx) {
    if (idx < 0 || idx >= kSiteCount) return;
    ShellExecuteW(g_sitesDlg, L"open", kSites[idx].url, nullptr, nullptr, SW_SHOWNORMAL);
}

static LRESULT CALLBACK SitesDlgProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;                       // 底色在 WM_PAINT 里铺，避免闪
    case WM_PAINT:
        PaintSites(h);
        return 0;
    case WM_MOUSEMOVE: {
        if (!g_siteTracking) {
            TRACKMOUSEEVENT t{};
            t.cbSize = sizeof(t);
            t.dwFlags = TME_LEAVE;
            t.hwndTrack = h;
            TrackMouseEvent(&t);
            g_siteTracking = true;
        }
        int hit = SiteHitFromPoint(h, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        if (hit != g_siteHover) {
            g_siteHover = hit;
            InvalidateRect(h, nullptr, FALSE);
        }
        SetCursor(LoadCursorW(nullptr, hit >= 0 ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        g_siteTracking = false;
        if (g_siteHover != -1) {
            g_siteHover = -1;
            InvalidateRect(h, nullptr, FALSE);
        }
        return 0;
    case WM_SETCURSOR: {
        POINT pt{};
        GetCursorPos(&pt);
        ScreenToClient(h, &pt);
        if (SiteHitFromPoint(h, pt.x, pt.y) >= 0)
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
        else
            SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        return TRUE;
    }
    case WM_LBUTTONUP: {
        int hit = SiteHitFromPoint(h, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        SiteOpen(hit);
        return 0;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lp;
        if (d && d->CtlType == ODT_BUTTON) { DrawPushButton(d); return TRUE; }
        break;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { DestroyWindow(h); return 0; }
        break;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_ST_CLOSE) { DestroyWindow(h); return 0; }
        break;
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        g_sitesDlg = nullptr;
        g_siteHover = -1;
        g_siteTracking = false;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void ShowSitesDialog(HWND parent) {
    if (g_sitesDlg && IsWindow(g_sitesDlg)) { SetForegroundWindow(g_sitesDlg); return; }
    if (!g_sitesBrBg) g_sitesBrBg = CreateSolidBrush(CLR_BG);

    int w = S(620), hgt = SiteDlgH();
    RECT pr{0, 0, S(960), S(620)};
    if (parent) GetWindowRect(parent, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - hgt) / 2;

    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"RockBoxSites", T(L"我的世界必备网站"),
                               WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                               x, y, w, hgt, parent, nullptr, g_hInst, nullptr);
    if (!dlg) return;
    g_sitesDlg = dlg;

    Mk(dlg, L"BUTTON", T(L"关闭"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_ST_CLOSE);
    MoveWindow(GetDlgItem(dlg, ID_ST_CLOSE), w - SiteMargin() - S(100),
               hgt - S(40) - S(14), S(100), S(30), TRUE);
}

static LRESULT CALLBACK UpdDlgProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND: {
        RECT rc; GetClientRect(h, &rc);
        HBRUSH b = CreateSolidBrush(CLR_BG);
        FillRect((HDC)wp, &rc, b);
        DeleteObject(b);
        return 1;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        HWND child = (HWND)lp;
        int id = child ? GetDlgCtrlID(child) : 0;
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, CLR_BG);
        SetTextColor(dc, id == ID_UP_TITLE ? CLR_ACCENT : (id == ID_UP_STATUS ? CLR_SUB : CLR_TEXT));
        return (LRESULT)(g_upd && g_upd->brBg ? g_upd->brBg : GetStockObject(WHITE_BRUSH));
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, CLR_PANEL);
        SetTextColor(dc, CLR_TEXT);
        return (LRESULT)(g_upd && g_upd->brPanel ? g_upd->brPanel : GetStockObject(WHITE_BRUSH));
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lp;
        if (d && d->CtlType == ODT_BUTTON) { DrawPushButton(d); return TRUE; }
        break;
    }
    case WM_COMMAND: {
        if (!g_upd) break;
        int id = LOWORD(wp);
        if (id == ID_UP_LATER || id == IDCANCEL) {
            if (!g_upd->downloading) g_upd->done = true;
            return 0;
        }
        if (id == ID_UP_INSTALL) {
            if (g_upd->downloading) return 0;
            const rb::UpdateInfo& u = rb::BuiltinUpdate();
            if (u.url.empty()) {
                UpdStatus(g_upd->hasNewer
                              ? T(L"清单里有新版本，但这次构建没写下载地址，只能手动下载最新版。")
                              : T(L"当前已是最新版本，不用重复安装。"));
                return 0;
            }
            g_upd->downloading = true;
            EnableWindow(g_upd->btnInstall, FALSE);
            EnableWindow(g_upd->btnLater, FALSE);
            UpdStatus(T(L"正在连接下载地址…"));
            HANDLE th = CreateThread(nullptr, 0, UpdateDownloadProc, g_upd, 0, nullptr);
            if (th) CloseHandle(th);
            else {
                g_upd->downloading = false;
                EnableWindow(g_upd->btnInstall, TRUE);
                EnableWindow(g_upd->btnLater, TRUE);
                UpdStatus(T(L"开不了下载线程，更新失败。"));
            }
            return 0;
        }
        break;
    }
    case WM_APP_UP_PROGRESS: {
        int pct = (int)wp;
        wchar_t buf[128];
        swprintf_s(buf, T(L"正在下载新版本… %d%%"), pct);
        UpdStatus(buf);
        return 0;
    }
    case WM_APP_UP_DONE: {
        UpDoneMsg* m = (UpDoneMsg*)lp;
        if (!g_upd) { delete m; return 0; }
        g_upd->downloading = false;
        EnableWindow(g_upd->btnInstall, TRUE);
        EnableWindow(g_upd->btnLater, TRUE);
        bool ok = m && m->ok;
        std::wstring err = m ? m->err : T(L"下载失败");
        delete m;
        if (ok) {
            const rb::UpdateInfo& u = rb::BuiltinUpdate();
            long long bytes = 0;
            if (!rb::PeInfo(g_upd->dest, &bytes)) {
                ok = false;
                err = T(L"下回来的文件不像程序本体（可能是错误页），已放弃替换");
            } else if (u.bytes > 0 && bytes != u.bytes) {
                ok = false;
                err = T(L"包大小对不上（期望 ") + std::to_wstring(u.bytes) +
                      T(L" 字节，实际 ") + std::to_wstring(bytes) + T(L" 字节），已放弃替换");
            }
        }
        if (!ok) {
            UpdStatus(T(L"更新失败：") + err + T(L"。可以点「稍后提醒」先继续用旧版。"));
            return 0;
        }
        UpdStatus(T(L"下载完成，正在替换程序并重启…"));
        std::wstring herr;
        if (rb::LaunchUpdateHelper(g_upd->dest, herr)) {
            g_upd->applied = true;
            g_upd->done = true;
        } else {
            UpdStatus(T(L"替换失败：") + herr + L"。");
        }
        return 0;
    }
    case WM_CLOSE:
        if (g_upd && !g_upd->downloading) g_upd->done = true;
        return 0;
    default:
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static bool ShowUpdateDialog(HWND parent, const std::wstring& curVer) {
    const rb::UpdateInfo& u = rb::BuiltinUpdate();
    UpDlgState st;
    st.hasNewer = (rb::CompareVersion(u.version, curVer) > 0);
    st.url = u.url;
    st.dest = rb::CacheDir() + L"\\update\\RockBox-new.exe";
    st.brBg = CreateSolidBrush(CLR_BG);
    st.brPanel = CreateSolidBrush(CLR_PANEL);
    g_upd = &st;

    RECT pr{0, 0, S(960), S(620)};
    if (parent) GetWindowRect(parent, &pr);
    int w = S(620), h = S(480);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    st.dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"RockBoxUpd", T(L"更新提示"),
                             WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                             x, y, w, h, parent, nullptr, g_hInst, nullptr);
    if (!st.dlg) { DeleteObject(st.brBg); DeleteObject(st.brPanel); g_upd = nullptr; return false; }

    HWND lblTitle = Mk(st.dlg, L"STATIC", (u.version + T(L" 更新说明")).c_str(), SS_LEFT, 0, ID_UP_TITLE);
    HWND lblSub = Mk(st.dlg, L"STATIC",
                     st.hasNewer
                         ? (T(L"当前版本 ") + curVer + T(L"　→　可更新到 ") + u.version).c_str()
                         : (T(L"当前已是最新版本（") + curVer + L"）").c_str(),
                     SS_LEFT, 0, ID_UP_SUB);
    // 多行 EDIT 只认 \r\n，清单里存的是 \n：真机上不转成 CRLF 会被并成一段
    const std::wstring& notesRaw = (rb::IsEnglish() && !u.notesEn.empty()) ? u.notesEn : u.notes;
    std::wstring notesCrlf;
    notesCrlf.reserve(notesRaw.size() * 2);
    for (wchar_t c : notesRaw) {
        if (c == L'\n') notesCrlf += L"\r\n";
        else notesCrlf += c;
    }
    HWND edNotes = Mk(st.dlg, L"EDIT", notesCrlf.c_str(),
                      WS_VSCROLL | ES_MULTILINE | ES_READONLY,
                      WS_EX_CLIENTEDGE, ID_UP_NOTES);
    HWND lblStatus = Mk(st.dlg, L"STATIC",
                        st.hasNewer
                            ? T(L"点「安装更新」自动下载并替换，或「稍后提醒」下次启动再说。")
                            : T(L"已经是最新版本，点「知道了」进入主界面。"),
                        SS_LEFT, 0, ID_UP_STATUS);
    HWND btnInstall = Mk(st.dlg, L"BUTTON", T(L"安装更新"), WS_TABSTOP | BS_DEFPUSHBUTTON, 0, ID_UP_INSTALL);
    HWND btnLater = Mk(st.dlg, L"BUTTON", T(L"稍后提醒"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_UP_LATER);

    st.btnInstall = btnInstall;
    st.btnLater = btnLater;
    st.edNotes = edNotes;
    st.lblStatus = lblStatus;

    int m = S(22);
    MoveWindow(lblTitle, m, S(18), w - m * 2, S(32), TRUE);
    MoveWindow(lblSub, m, S(54), w - m * 2, S(24), TRUE);
    int notesTop = S(86);
    int btnTop = h - S(76);
    MoveWindow(edNotes, m, notesTop, w - m * 2, btnTop - S(46) - notesTop, TRUE);
    MoveWindow(lblStatus, m, btnTop - S(40), w - m * 2, S(34), TRUE);

    int bw1 = S(120), bw2 = S(110), bh = S(32);
    MoveWindow(btnLater, w - m - bw2, btnTop, bw2, bh, TRUE);
    MoveWindow(btnInstall, w - m - bw2 - S(14) - bw1, btnTop, bw1, bh, TRUE);

    SendMessageW(lblTitle, WM_SETFONT, (WPARAM)(g_fontBold ? g_fontBold : g_font), TRUE);
    SendMessageW(edNotes, WM_SETFONT, (WPARAM)(g_fontNote14 ? g_fontNote14 : g_font), TRUE);
    SendMessageW(lblStatus, WM_SETFONT, (WPARAM)(g_fontNote12 ? g_fontNote12 : g_font), TRUE);

    if (!st.hasNewer) {
        // 已经是最新版本：没有可装的东西，索性不摆「安装更新」，只留一个「知道了」
        ShowWindow(btnInstall, SW_HIDE);
        SetWindowTextW(btnLater, T(L"知道了"));
        MoveWindow(btnLater, w - m - bw2, btnTop, bw2, bh, TRUE);
        SendMessageW(btnLater, WM_SETFONT, (WPARAM)(g_font ? g_font : GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    }

    if (parent) EnableWindow(parent, FALSE);
    ShowWindow(st.dlg, SW_SHOW);
    UpdateWindow(st.dlg);
    SetFocus(st.hasNewer ? btnInstall : btnLater);

    MSG msg;
    while (!st.done) {
        if (GetMessageW(&msg, nullptr, 0, 0) <= 0) break;
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE && msg.hwnd == st.dlg) {
            if (!st.downloading) st.done = true;
            continue;
        }
        if (!st.hasNewer && msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            st.done = true;
            continue;
        }
        if (!IsDialogMessageW(st.dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (parent) EnableWindow(parent, TRUE);
    HWND hDlg = st.dlg;
    st.dlg = nullptr;                 // 线程若还在跑，后续投消息只会落空，不会出事
    g_upd = nullptr;
    if (hDlg) DestroyWindow(hDlg);
    DeleteObject(st.brBg);
    DeleteObject(st.brPanel);
    if (parent) SetActiveWindow(parent);
    return st.applied;
}

// ============================================================
// 实例列表
// ============================================================
static void RefreshInstances() {
    if (!g_lvInst) return;
    SendMessageW(g_lvInst, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g_lvInst);

    auto list = rb::ListInstances();
    for (size_t i = 0; i < list.size(); ++i) {
        LVITEMW it{};
        it.mask = LVIF_TEXT;
        it.iItem = (int)i;
        it.iSubItem = 0;
        it.pszText = (LPWSTR)list[i].name.c_str();
        ListView_InsertItem(g_lvInst, &it);

        std::wstring ver = list[i].version.empty() ? L"—" : list[i].version;
        std::wstring loader = list[i].loader.empty() ? L"Vanilla" : list[i].loader;
        ListView_SetItemText(g_lvInst, (int)i, 1, (LPWSTR)ver.c_str());
        ListView_SetItemText(g_lvInst, (int)i, 2, (LPWSTR)loader.c_str());
    }

    SendMessageW(g_lvInst, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_lvInst, nullptr, FALSE);
}

static bool SelectedInstance(std::wstring& name) {
    if (!g_lvInst) return false;
    int sel = ListView_GetNextItem(g_lvInst, (int)-1, LVNI_SELECTED);
    if (sel < 0) return false;
    wchar_t buf[256] = {0};
    ListView_GetItemText(g_lvInst, sel, 0, buf, 256);
    name = buf;
    return !name.empty();
}

// ============================================================
// 动作
// ============================================================
static void OnNewInstance() {
    std::wstring name;
    if (!PromptText(g_hMain, T(L"新建实例"),
                    T(L"输入实例名（例如：原版生存 / 天境模组）："), T(L"新实例"), name))
        return;

    std::wstring safe, err;
    if (!rb::SanitizeName(name, safe, err)) { Warn(err); return; }

    std::wstring ver;
    PromptText(g_hMain, T(L"游戏版本"), T(L"这个实例记录的游戏版本（可先留空，例如 1.21.4）："), L"", ver);

    if (!rb::CreateInstance(safe, ver, L"Vanilla", err)) { Warn(err); return; }
    RefreshInstances();
    Info(T(L"实例创建完成：") + safe + T(L"\n\n目录：") + rb::InstanceDir(safe));
}

static void OnCloneInstance() {
    std::wstring src;
    if (!SelectedInstance(src)) { Warn(T(L"请先在列表里选中一个实例。")); return; }

    std::wstring dst;
    if (!PromptText(g_hMain, T(L"复制实例"), T(L"新实例名："), src + T(L"-副本"), dst)) return;

    std::wstring err;
    if (!rb::CloneInstance(src, dst, err)) { Warn(err); return; }
    RefreshInstances();
    Info(T(L"已复制：") + src + L" → " + dst);
}

static void OnDeleteInstance() {
    std::wstring name;
    if (!SelectedInstance(name)) { Warn(T(L"请先在列表里选中一个实例。")); return; }

    std::wstring ask = T(L"确定删除实例【") + name + T(L"】吗？\n\n该实例的 mods、存档、配置会一起删除，且无法恢复。");
    if (MessageBoxW(g_hMain, ask.c_str(), T(L"删除实例"),
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
        return;

    std::wstring err;
    if (!rb::DeleteInstance(name, err)) { Warn(err); return; }
    RefreshInstances();
}

static void OnExportInstance() {
    std::wstring name;
    if (!SelectedInstance(name)) { Warn(T(L"请先在列表里选中一个实例。")); return; }

    wchar_t path[MAX_PATH] = {0};
    lstrcpynW(path, (name + L".zip").c_str(), MAX_PATH);

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hMain;
    ofn.lpstrFilter = T(L"压缩包 (*.zip)\0*.zip\0所有文件 (*.*)\0*.*\0");
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = T(L"导出实例为 zip");
    ofn.lpstrDefExt = L"zip";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return;

    std::wstring err;
    if (!rb::ZipExportInstance(rb::InstanceDir(name), path, err)) { Warn(err); return; }
    Info(T(L"已导出实例：") + std::wstring(path));
}

static void OnImportInstance() {
    wchar_t path[MAX_PATH] = {0};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hMain;
    ofn.lpstrFilter = T(L"压缩包 (*.zip)\0*.zip\0所有文件 (*.*)\0*.*\0");
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = T(L"从 zip 导入实例");
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) return;

    std::wstring out, err;
    if (!rb::ZipImportInstance(path, out, err)) { Warn(err); return; }
    RefreshInstances();
    Info(T(L"已导入实例：") + out);
}

static void OnOpenInstanceFolder() {
    std::wstring name;
    std::wstring dir = SelectedInstance(name) ? rb::InstanceDir(name) : rb::InstancesDir();
    rb::EnsureDir(dir);
    ShellExecuteW(g_hMain, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

static std::wstring GetEditText(HWND h) {
    wchar_t buf[1024] = {0};
    if (h) GetWindowTextW(h, buf, 1024);
    return buf;
}

static void OnLaunchInstance() {
    std::wstring name;
    if (!SelectedInstance(name)) { Warn(T(L"请先在列表里选中一个实例。")); return; }

    rb::Instance inst;
    rb::ReadInstance(name, inst);
    if (inst.version.empty()) {
        Warn(T(L"这个实例还没记录游戏版本。\n\n先到「下载中心」安装版本，再在实例里填上版本号。"));
        return;
    }

    std::wstring versionId = inst.version;
    if (!rb::IsVersionInstalled(versionId)) {
        Warn(T(L"版本 ") + versionId + T(L" 还没装好。\n\n到「下载中心」选中它并点「安装此版本」，装完再启动。"));
        return;
    }

    // ---------- 账号 ----------
    rb::Account acc;
    if (!rb::GetDefaultAccount(acc)) {
        std::wstring ask = T(L"还没有任何账号。\n\n先用离线账号「Player」进游戏吗？\n（之后可以在「账号」页改成 LittleSkin 账号）");
        if (MessageBoxW(g_hMain, ask.c_str(), T(L"没有账号"),
                        MB_YESNO | MB_ICONQUESTION) != IDYES)
            return;
        std::wstring err;
        rb::MakeOfflineAccount(L"Player", acc, err);
        rb::AddAccount(acc, err);
    }

    // 第三方账号：先校验令牌，过期就静默续期
    if (acc.type == rb::AccountType::Authlib && !acc.accessToken.empty()) {
        int st = 0;
        if (!rb::AuthlibValidate(acc, &st) || st != 204) {
            rb::AuthResult r = rb::AuthlibRefresh(acc);
            if (r.ok) {
                acc = r.account;
                std::wstring e;
                rb::UpdateAccount(acc, e);
            } else {
                std::wstring ask = T(L"账号【") + acc.name + T(L"】的登录状态已过期：\n") +
                                   r.errorMsg + T(L"\n\n要不要先用离线身份启动？");
                if (MessageBoxW(g_hMain, ask.c_str(), T(L"登录已过期"),
                                MB_YESNO | MB_ICONWARNING) != IDYES)
                    return;
                acc.accessToken.clear();   // 退回离线参数
            }
        }
        if (!acc.accessToken.empty()) {
            std::wstring e;
            if (!rb::EnsureAuthlibInjector(false, e)) {
                Warn(T(L"皮肤站插件（authlib-injector）准备失败：\n") + e +
                     T(L"\n\n这次会按离线身份启动，皮肤可能显示不出来。"));
                acc.accessToken.clear();
            }
        }
    }

    // 微软账号：每次启动前用 refresh_token 换新的 Minecraft 令牌
    if (acc.type == rb::AccountType::Microsoft) {
        std::wstring clientId = GetEditText(g_edMsClientId);
        if (clientId.empty()) clientId = g_cfg.msClientId;
        rb::Account fresh = acc;
        std::wstring e;
        if (rb::MicrosoftEnsureFresh(fresh, clientId, e)) {
            acc = fresh;
            std::wstring e2;
            rb::UpdateAccount(acc, e2);
        } else {
            std::wstring ask = T(L"微软账号【") + acc.name + T(L"】的登录状态续期失败：\n") + e +
                               T(L"\n\n要不要先用离线身份启动？");
            if (MessageBoxW(g_hMain, ask.c_str(), T(L"微软登录已失效"),
                            MB_YESNO | MB_ICONWARNING) != IDYES)
                return;
            acc.accessToken.clear();   // 退回离线参数
        }
    }

    // 取界面上最新的 Java / JVM 参数
    g_cfg.javaPath = GetEditText(g_edJava);
    g_cfg.jvmArgs = GetEditText(g_edJvm);
    if (g_cfg.jvmArgs.empty()) g_cfg.jvmArgs = L"-Xmx2G -Xms1G";

    rb::LaunchPlan plan;
    std::wstring err;
    if (!rb::BuildLaunchPlan(versionId, name, acc, g_cfg, plan, err)) {
        Warn(err);
        return;
    }
    // 先把界面状态存好，再拉起游戏；日志写到 rb-data/logs/game.log
    g_cfg.lastInstance = name;
    g_cfg.Save();

    std::wstring logPath = rb::DefaultGameLogPath();
    HANDLE hProc = nullptr;
    if (!rb::LaunchGameLogged(plan, logPath, err, 10000, &hProc)) {
        Warn(T(L"游戏没能起来：\n") + err);
        return;
    }
    if (hProc) CloseHandle(hProc);

    Info(T(L"已启动 ") + versionId + T(L"（账号：") + acc.name + L"，" +
         rb::AccountTypeText(acc.type) + T(L"）\n\n游戏窗口会单独弹出来；如果没出来，日志在：\n") + logPath);
}

// ============================================================
// 下载中心
// ============================================================
static int CurrentMirrorIndex() {
    int sel = (int)SendMessageW(g_cmbMirror, CB_GETCURSEL, 0, 0);
    if (sel < 0 || sel >= (int)rb::Mirrors().size()) return 0;
    return sel;
}

static void OnMirrorChanged() {
    int idx = CurrentMirrorIndex();
    const rb::Mirror& m = rb::Mirrors()[(size_t)idx];
    g_cfg.mirrorId = m.id;
    // 自动模式先沿用上次实测的基址，等这次拉取完再更新
    rb::SetMirrorBase(m.base ? rb::Utf8ToWide(m.base)
                             : (std::wstring(m.id) == L"auto" ? g_cfg.sourceBase : L""));
    g_cfg.Save();
    SetWindowTextW(g_lblStatus, T(L"镜像源已切换，下次拉取生效"));
}

// 版本清单放到工作线程拉：网络慢或 DNS 卡住时，UI 线程不许陪着等。
// 只用 Win32 原语（CreateThread + CRITICAL_SECTION），不引入 <thread>/<mutex>：
// mingw-w64 默认 win32 线程模型下 std::thread 不一定可用。
#define WM_APP_FETCH_DONE (WM_APP + 10)

struct FetchResult {
    bool ok = false;
    std::string body;
    std::wstring err;
    std::wstring usedName;   // 实际用上的源
    std::wstring usedBase;   // 该源的资源基址（空 = 官方）
};

static volatile LONG g_fetching = 0;
static CRITICAL_SECTION g_fetchCs;
static bool g_fetchCsReady = false;
static FetchResult g_fetchRes;

static void FetchEnsureCs() {
    if (!g_fetchCsReady) {
        InitializeCriticalSection(&g_fetchCs);
        g_fetchCsReady = true;
    }
}

// 解析出"这次到底用哪个源"。auto = 依次短预算探测，第一个通的就是本次源。
static bool ResolveManifest(const std::wstring& mirrorId, std::string& body, std::wstring& err,
                            std::wstring& usedName, std::wstring& usedBase) {
    if (mirrorId == L"auto") {
        std::vector<rb::Mirror> cand;
        for (const rb::Mirror& m : rb::Mirrors())
            if (m.id && std::wstring(m.id) != L"auto") cand.push_back(m);

        std::wstring report;
        for (const rb::Mirror& m : cand) {
            std::string b;
            std::wstring e;
            DWORD ms = 0;
            bool ok = rb::HttpGetQuick(rb::Utf8ToWide(m.manifestUrl), b, e, &ms);
            wchar_t line[256];
            swprintf_s(line, L"%ls %u.%us %ls", m.name, (unsigned)(ms / 1000),
                       (unsigned)(ms % 1000 / 100), ok ? T(L"可用") : T(L"不通"));
            if (!report.empty()) report += L"\n";
            report += line;
            if (ok) {
                body.swap(b);
                usedName = m.name;
                usedBase = m.base ? rb::Utf8ToWide(m.base) : L"";
                err.clear();
                return true;
            }
        }
        err = T(L"所有来源都连不上：\n") + report;
        return false;
    }

    const rb::Mirror& m = rb::MirrorById(mirrorId);
    if (!m.manifestUrl) return ResolveManifest(L"auto", body, err, usedName, usedBase);
    bool ok = rb::HttpGet(rb::Utf8ToWide(m.manifestUrl), body, err);
    if (ok) {
        usedName = m.name;
        usedBase = m.base ? rb::Utf8ToWide(m.base) : L"";
    }
    return ok;
}

static DWORD WINAPI FetchThreadProc(LPVOID param) {
    std::wstring mirrorId = *(std::wstring*)param;
    delete (std::wstring*)param;

    std::string body;
    std::wstring err, usedName, usedBase;
    bool ok = ResolveManifest(mirrorId, body, err, usedName, usedBase);

    EnterCriticalSection(&g_fetchCs);
    g_fetchRes.ok = ok;
    g_fetchRes.body.swap(body);
    g_fetchRes.err = err;
    g_fetchRes.usedName = usedName;
    g_fetchRes.usedBase = usedBase;
    LeaveCriticalSection(&g_fetchCs);

    PostMessageW(g_hMain, WM_APP_FETCH_DONE, 0, 0);
    return 0;
}

static void OnFetchDone() {
    bool ok;
    std::string body;
    std::wstring err, usedName, usedBase;
    EnterCriticalSection(&g_fetchCs);
    ok = g_fetchRes.ok;
    body.swap(g_fetchRes.body);
    err = g_fetchRes.err;
    usedName = g_fetchRes.usedName;
    usedBase = g_fetchRes.usedBase;
    LeaveCriticalSection(&g_fetchCs);
    InterlockedExchange(&g_fetching, 0);
    EnableWindow(g_btnFetch, TRUE);

    if (!ok) {
        SetWindowTextW(g_lblStatus, T(L"拉取失败"));
        std::wstring msg = err.empty()
            ? T(L"拉取版本清单失败，请检查网络连接。")
            : T(L"拉取版本清单失败：\n") + err;
        msg += T(L"\n\n镜像源下拉里选「自动择优」会逐个试（官方源 / BMCLAPI 主域名 / 备用域名）；开了代理的话确认代理还活着（系统代理或 TUN 模式）。");
        Warn(msg);
        return;
    }

    // 记住这次实测可用的源，安装阶段直接用它下载，不再重试坏域名
    rb::SetMirrorBase(usedBase);
    g_cfg.sourceBase = usedBase;
    g_cfg.Save();

    g_versions.clear();
    if (!rb::ParseVersionManifest(body, g_versions)) {
        SetWindowTextW(g_lblStatus, T(L"解析失败"));
        Warn(T(L"版本清单解析失败（服务器返回的内容格式可能变了）。"));
        return;
    }

    SendMessageW(g_lstVer, LB_RESETCONTENT, 0, 0);
    size_t limit = g_versions.size() > 800 ? 800 : g_versions.size();
    for (size_t i = 0; i < limit; ++i) {
        std::wstring line = g_versions[i].id;
        if (!g_versions[i].type.empty()) line += L"   [" + g_versions[i].type + L"]";
        SendMessageW(g_lstVer, LB_ADDSTRING, 0, (LPARAM)line.c_str());
    }

    wchar_t st[256];
    swprintf_s(st, T(L"共 %u 个版本，已列出前 %u 个（来源：%ls）"),
               (unsigned)g_versions.size(), (unsigned)limit,
               usedName.empty() ? T(L"(未记录)") : usedName.c_str());
    SetWindowTextW(g_lblStatus, st);
}

static void OnFetchVersions() {
    if (InterlockedCompareExchange(&g_fetching, 1, 0) != 0) return;
    FetchEnsureCs();
    EnableWindow(g_btnFetch, FALSE);
    SetWindowTextW(g_lblStatus, T(L"正在拉取版本清单…（界面不会卡，可以切页）"));

    const rb::Mirror& m = rb::Mirrors()[(size_t)CurrentMirrorIndex()];
    std::wstring* src = new std::wstring(m.id);
    if (!CreateThread(nullptr, 0, FetchThreadProc, src, 0, nullptr)) {
        delete src;
        InterlockedExchange(&g_fetching, 0);
        EnableWindow(g_btnFetch, TRUE);
        SetWindowTextW(g_lblStatus, T(L"无法创建下载线程"));
    }
}

static void OnInstallVersion() {
    int sel = (int)SendMessageW(g_lstVer, LB_GETCURSEL, 0, 0);
    if (sel < 0 || sel >= (int)g_versions.size()) {
        Warn(T(L"请先在列表里选中一个版本。"));
        return;
    }
    const rb::VersionEntry& v = g_versions[(size_t)sel];

    int loaderIdx = (int)SendMessageW(g_cmbLoader, CB_GETCURSEL, 0, 0);
    if (loaderIdx < 0) loaderIdx = 0;

    SetWindowTextW(g_lblStatus, (T(L"开始安装 ") + v.id).c_str());
    SendMessageW(g_prg, PBM_SETPOS, 0, 0);
    UpdateWindow(g_hMain);

    auto progress = [](int pct, const std::wstring& note) {
        SendMessageW(g_prg, PBM_SETPOS, pct, 0);
        SetWindowTextW(g_lblStatus, note.c_str());
        UpdateWindow(g_hMain);
        PumpMessages();
    };

    // 还没拉过清单时先给个默认基址；拉过就用那次实测能通的源
    if (rb::GetMirrorBase().empty() && std::wstring(rb::Mirrors()[(size_t)CurrentMirrorIndex()].id) == L"auto")
        rb::SetMirrorBase(L"https://bmclapi.bangbang93.com");

    rb::InstallOptions opt;
    opt.useMirror = !rb::GetMirrorBase().empty();
    opt.verifyHash = true;

    rb::InstallReport rep;
    std::wstring err;
    if (!rb::InstallVersion(v.id, opt, progress, rep, err)) {
        SetWindowTextW(g_lblStatus, T(L"安装失败"));
        Warn(T(L"安装 ") + v.id + T(L" 失败：\n") + err);
        return;
    }

    std::wstring finalId = v.id;
    if (loaderIdx == 1) {
        SetWindowTextW(g_lblStatus, T(L"安装 Fabric…"));
        UpdateWindow(g_hMain);
        if (!rb::InstallFabric(v.id, L"", progress, finalId, err)) {
            SetWindowTextW(g_lblStatus, T(L"Fabric 安装失败"));
            Warn(err);
            return;
        }
    } else if (loaderIdx == 2) {
        SetWindowTextW(g_lblStatus, T(L"安装 Forge（要等一会儿）…"));
        UpdateWindow(g_hMain);
        if (!rb::InstallForge(v.id, L"", g_cfg.javaPath, progress, finalId, err)) {
            SetWindowTextW(g_lblStatus, T(L"Forge 安装失败"));
            Warn(err);
            return;
        }
    } else if (loaderIdx == 3) {
        SetWindowTextW(g_lblStatus, T(L"安装 NeoForge（要等一会儿）…"));
        UpdateWindow(g_hMain);
        if (!rb::InstallNeoForge(v.id, L"", g_cfg.javaPath, progress, finalId, err)) {
            SetWindowTextW(g_lblStatus, T(L"NeoForge 安装失败"));
            Warn(err);
            return;
        }
    } else if (loaderIdx == 4) {
        SetWindowTextW(g_lblStatus, T(L"安装 Quilt（要等一会儿）…"));
        UpdateWindow(g_hMain);
        if (!rb::InstallQuilt(v.id, L"", g_cfg.javaPath, progress, finalId, err)) {
            SetWindowTextW(g_lblStatus, T(L"Quilt 安装失败"));
            Warn(err);
            return;
        }
    }

    wchar_t st[512];
    swprintf_s(st, T(L"安装完成：%ls（下载 %d 个文件，跳过 %d 个）"),
               finalId.c_str(), rep.downloaded, rep.skipped);
    SetWindowTextW(g_lblStatus, st);
    SendMessageW(g_prg, PBM_SETPOS, 100, 0);

    std::wstring msg = T(L"版本 ") + finalId + T(L" 装好了。\n\n下载 ") + std::to_wstring(rep.downloaded) + T(L" 个文件，跳过 ") + std::to_wstring(rep.skipped) + T(L" 个已存在的，");
    if (rep.failed > 0) msg += L"，" + std::to_wstring(rep.failed) + T(L" 个失败（不影响启动的会被忽略）");
    msg += T(L"。\n\n新建实例时把「游戏版本」填成：\n") + finalId +
           T(L"\n然后回「实例首页」点启动就行。");

    if (rep.failed > 0) msg += T(L"\n\n有文件下载失败，如果启动时报缺文件，重新点一次安装会续传。");
    Info(msg);
}

// ============================================================
// 全局设置
// ============================================================
static void OnBrowseJava() {
    wchar_t path[MAX_PATH] = {0};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hMain;
    ofn.lpstrFilter = T(L"Java 程序 (java.exe;javaw.exe)\0java.exe;javaw.exe\0所有文件 (*.*)\0*.*\0");
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = T(L"选择 java.exe");
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) {
        SetWindowTextW(g_edJava, path);
    }
}

static void OnSaveSettings() {
    wchar_t b[1024] = {0};
    GetWindowTextW(g_edJava, b, 1024);
    g_cfg.javaPath = b;
    GetWindowTextW(g_edJvm, b, 1024);
    g_cfg.jvmArgs = b;
    GetWindowTextW(g_edMsClientId, b, 1024);
    g_cfg.msClientId = b;
    g_cfg.Save();
    Info(T(L"设置已保存到：\n") + rb::Join(rb::DataDir(), L"config.ini"));
}

static void OnClearCache() {
    std::wstring dir = rb::CacheDir();
    rb::EnsureDir(dir);
    std::wstring pat = rb::Join(dir, L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    int n = 0;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            std::wstring name = fd.cFileName;
            if (name == L"." || name == L"..") continue;
            std::wstring full = rb::Join(dir, name);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            SetFileAttributesW(full.c_str(), FILE_ATTRIBUTE_NORMAL);
            if (DeleteFileW(full.c_str())) ++n;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    wchar_t st[128];
    swprintf_s(st, T(L"已清理缓存文件 %d 个"), n);
    Info(st);
}

// ============================================================
// 命令分发
// ============================================================
// ============================================================
// 账号页
// ============================================================
static void RefreshAccounts() {
    if (!g_lvAcc) return;
    g_accounts = rb::LoadAccounts();
    std::wstring defId = rb::DefaultAccountId();

    SendMessageW(g_lvAcc, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g_lvAcc);

    for (size_t i = 0; i < g_accounts.size(); ++i) {
        const rb::Account& a = g_accounts[i];
        LVITEMW it{};
        it.mask = LVIF_TEXT;
        it.iItem = (int)i;
        it.pszText = (LPWSTR)a.name.c_str();
        ListView_InsertItem(g_lvAcc, &it);

        std::wstring type = rb::AccountTypeText(a.type);
        std::wstring server = a.authserver.empty() ? L"—" : a.authserver;
        std::wstring isDef = (a.id == defId) ? T(L"是") : L"";
        ListView_SetItemText(g_lvAcc, (int)i, 1, (LPWSTR)type.c_str());
        ListView_SetItemText(g_lvAcc, (int)i, 2, (LPWSTR)server.c_str());
        ListView_SetItemText(g_lvAcc, (int)i, 3, (LPWSTR)isDef.c_str());
    }

    SendMessageW(g_lvAcc, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_lvAcc, nullptr, FALSE);

    if (g_lblAcc) {
        wchar_t st[256];
        swprintf_s(st, T(L"共 %u 个账号；启动游戏时使用默认账号（标「是」的那个）"),
                   (unsigned)g_accounts.size());
        SetWindowTextW(g_lblAcc, g_accounts.empty() ? T(L"还没有账号，先建一个离线账号就能进游戏") : st);
    }
}

static bool SelectedAccount(size_t& index) {
    if (!g_lvAcc) return false;
    int sel = ListView_GetNextItem(g_lvAcc, (int)-1, LVNI_SELECTED);
    if (sel < 0 || sel >= (int)g_accounts.size()) return false;
    index = (size_t)sel;
    return true;
}

static void OnNewOfflineAccount() {
    std::wstring name;
    if (!PromptText(g_hMain, T(L"新建离线账号"),
                    T(L"玩家名（1-16 个字符，建议英文、数字、下划线）："), L"Steve", name))
        return;

    rb::Account acc;
    std::wstring err;
    if (!rb::MakeOfflineAccount(name, acc, err)) { Warn(err); return; }
    if (!rb::AddAccount(acc, err)) { Warn(err); return; }

    RefreshAccounts();
    Info(T(L"离线账号已创建：\n") + acc.name + L"\nUUID：" + acc.uuid +
         T(L"\n\n离线 UUID 和单机/离线服务器用的算法一致，联机能对上号。"));
}

static void OnNewSkinAccount() {
    std::wstring server;
    if (!PromptText(g_hMain, T(L"第三方皮肤站"),
                    T(L"皮肤站 API 地址（LittleSkin 就是下面这个，回车即可）："),
                    rb::LittleSkinApiRoot(), server))
        return;
    server = server.empty() ? rb::LittleSkinApiRoot() : server;

    std::wstring user;
    if (!PromptText(g_hMain, T(L"登录"), T(L"用户名 / 邮箱："), L"", user)) return;
    std::wstring pass;
    if (!PromptText(g_hMain, T(L"登录"), T(L"密码："), L"", pass, true)) return;

    SetWindowTextW(g_lblStatus, T(L"正在向皮肤站登录…"));
    UpdateWindow(g_hMain);
    PumpMessages();

    rb::AuthResult r = rb::AuthlibLogin(server, user, pass);
    if (!r.ok) {
        Warn(T(L"登录失败：\n") + r.errorMsg);
        SetWindowTextW(g_lblStatus, T(L"登录失败"));
        return;
    }

    rb::Account acc = r.account;
    acc.id = rb::NewAccountId();
    acc.type = rb::AccountType::Authlib;
    acc.authserver = server;
    acc.note = L"Youggdrasil";

    // 顺手读一下站名，写进备注更直观
    std::wstring site;
    if (rb::AuthlibFetchServerName(server, site) && !site.empty()) acc.note = site;

    std::wstring err;
    if (!rb::AddAccount(acc, err)) { Warn(err); return; }

    RefreshAccounts();
    Info(T(L"登录成功：") + acc.name + L"\nUUID：" + acc.uuid +
         T(L"\n皮肤站：") + acc.note +
         T(L"\n\n启动时会自动加 authlib-injector，皮肤和披风会生效。"));
}

static void OnSetDefaultAccount() {
    size_t idx = 0;
    if (!SelectedAccount(idx)) { Warn(T(L"请先在列表里选中一个账号。")); return; }

    std::wstring err;
    if (!rb::SetDefaultAccountId(g_accounts[idx].id, err)) { Warn(err); return; }
    RefreshAccounts();
}

static void OnDeleteAccount() {
    size_t idx = 0;
    if (!SelectedAccount(idx)) { Warn(T(L"请先在列表里选中一个账号。")); return; }

    rb::Account acc = g_accounts[idx];
    std::wstring ask = T(L"确定删除账号【") + acc.name + T(L"】吗？\n\n只删本地记录，不会注销皮肤站上的账号。");
    if (MessageBoxW(g_hMain, ask.c_str(), T(L"删除账号"),
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
        return;

    std::wstring err;
    if (!rb::RemoveAccount(acc.id, err)) { Warn(err); return; }
    RefreshAccounts();
}


// ============================================================
// 模组 / 整合包（Modrinth）
// ============================================================
#define WM_APP_MOD_SEARCH  (WM_APP + 11)
#define WM_APP_MOD_INSTALL (WM_APP + 12)
#define TIMER_MOD_PROGRESS 1
#define TIMER_HDR_REPAINT  2

static volatile LONG           g_modBusy   = 0;   // 0 空闲 / 1 搜索中 / 2 下载中
static volatile LONG           g_modPct    = 0;
static std::wstring            g_modNote;         // 受 g_modCs 保护

struct ModSearchRes { bool ok = false; std::wstring err; std::vector<rb::ModHit> hits; };
static ModSearchRes g_modSr;

struct ModInstallRes {
    int kind = 0;                  // 1 模组 / 2 整合包
    bool ok = false;
    std::wstring err, detail, inst;
    std::wstring subDir = L"mods"; // mods / resourcepacks / shaderpacks
};
static ModInstallRes g_modIr;

struct ModSearchJob {
    std::wstring query, type, ver, loader;
};

struct ModInstallJob {
    int kind = 0;
    std::wstring projectId, inst, ver, loader, title;
    std::wstring subDir = L"mods";   // mods / resourcepacks / shaderpacks
};

static void ModEnsureCs() {
    if (!g_modCsInit) { InitializeCriticalSection(&g_modCs); g_modCsInit = true; }
}

static void ModProgress(int pct, const std::wstring& note) {
    InterlockedExchange(&g_modPct, pct);
    ModEnsureCs();
    EnterCriticalSection(&g_modCs);
    g_modNote = note;
    LeaveCriticalSection(&g_modCs);
}

static void ModSetStatus(const std::wstring& text) {
    if (g_lblModSt) SetWindowTextW(g_lblModSt, text.c_str());
}

// 加载器下拉里第 n 项的 Modrinth 加载器 id（第 0 项为"不限"）
static const wchar_t* ModLoaderId(int idx) {
    switch (idx) {
    case 1: return L"fabric";
    case 2: return L"forge";
    case 3: return L"neoforge";
    case 4: return L"quilt";
    default: return L"";
    }
}

static std::wstring ModSourceLabel() {
    std::wstring base = rb::ModApiBase();
    return base.find(L"mcimirror") != std::wstring::npos ? T(L"国内镜像") : T(L"官方");
}

static std::wstring ModVersionText() {
    wchar_t buf[64] = L"";
    if (g_edModVer) GetWindowTextW(g_edModVer, buf, 63);
    return std::wstring(buf);
}

static void RefreshModInstances() {
    if (!g_cmbModInst) return;
    std::wstring keep;
    wchar_t cur[256] = L"";
    int sel = (int)SendMessageW(g_cmbModInst, CB_GETCURSEL, 0, 0);
    if (sel >= 0) { GetWindowTextW(g_cmbModInst, cur, 255); keep = cur; }

    SendMessageW(g_cmbModInst, CB_RESETCONTENT, 0, 0);
    auto list = rb::ListInstances();
    if (list.empty()) {
        SendMessageW(g_cmbModInst, CB_ADDSTRING, 0,
                     (LPARAM)T(L"（还没有实例）"));
        SendMessageW(g_cmbModInst, CB_SETCURSEL, 0, 0);
        if (g_edModVer) {
            wchar_t b[64] = L"";
            GetWindowTextW(g_edModVer, b, 63);
            if (b[0] == 0) SetWindowTextW(g_edModVer, L"1.21.4");
        }
        return;
    }
    int pick = -1;
    for (size_t i = 0; i < list.size(); ++i) {
        std::wstring line = list[i].name;
        if (!list[i].version.empty()) line += L"  (" + list[i].version + L")";
        SendMessageW(g_cmbModInst, CB_ADDSTRING, 0, (LPARAM)line.c_str());
        if (!keep.empty() && list[i].name == keep) pick = (int)i;
    }
    if (pick < 0) pick = list.empty() ? -1 : 0;
    SendMessageW(g_cmbModInst, CB_SETCURSEL, pick, 0);

    // 默认版本跟着实例走
    if (pick >= 0 && pick < (int)list.size() && !list[(size_t)pick].version.empty()) {
        std::wstring v = list[(size_t)pick].version;
        // Fabric 实例的 version 可能带 "fabric-loader-x-y"，只取 MC 版本段
        size_t pos = v.find_last_of(L'-');
        if (v.find(L"fabric") != std::wstring::npos && pos != std::wstring::npos) v = v.substr(pos + 1);
        if (g_edModVer) SetWindowTextW(g_edModVer, v.c_str());
    }
    if (list.empty() && g_edModVer) {
        wchar_t b[64] = L"";
        GetWindowTextW(g_edModVer, b, 63);
        if (b[0] == 0) SetWindowTextW(g_edModVer, L"1.21.4");
    }
}

static std::wstring ModInstanceFromCombo() {
    if (!g_cmbModInst) return L"";
    int idx = (int)SendMessageW(g_cmbModInst, CB_GETCURSEL, 0, 0);
    if (idx < 0) return L"";
    wchar_t buf[256] = L"";
    GetWindowTextW(g_cmbModInst, buf, 255);
    std::wstring s = buf;
    // 去掉后面拼的 "  (1.21.4)"
    if (s.find(T(L"（还没有实例")) == 0) return L"";
    size_t p = s.find(L"  (");
    if (p != std::wstring::npos) s = s.substr(0, p);
    return s;
}

static void ModFillList() {
    if (!g_lvMod) return;
    SendMessageW(g_lvMod, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g_lvMod);
    for (size_t i = 0; i < g_modHits.size(); ++i) {
        const rb::ModHit& h = g_modHits[i];
        LVITEMW it{};
        it.mask = LVIF_TEXT;
        it.iItem = (int)i;
        it.iSubItem = 0;
        it.pszText = (LPWSTR)h.title.c_str();
        ListView_InsertItem(g_lvMod, &it);

        wchar_t dl[64];
        FormatDownloads(h.downloads, dl, 64);
        ListView_SetItemText(g_lvMod, (int)i, 1, (LPWSTR)dl);

        std::wstring meta = h.versionsText.empty() ? L"—" : h.versionsText;
        ListView_SetItemText(g_lvMod, (int)i, 2, (LPWSTR)meta.c_str());
    }
    SendMessageW(g_lvMod, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_lvMod, nullptr, FALSE);
    InvalidateListViewHeader(g_lvMod);
}

static DWORD WINAPI ModSearchThread(LPVOID param) {
    ModSearchJob* job = (ModSearchJob*)param;
    bool ok = false;
    std::wstring err;
    std::vector<rb::ModHit> hits;

    ok = rb::SearchProjects(job->query, job->type, job->ver, job->loader, 30, hits, err);

    ModEnsureCs();
    EnterCriticalSection(&g_modCs);
    g_modSr.ok = ok;
    g_modSr.err = err;
    g_modSr.hits.swap(hits);
    LeaveCriticalSection(&g_modCs);

    delete job;
    PostMessageW(g_hMain, WM_APP_MOD_SEARCH, 0, 0);
    return 0;
}

static void OnModSearch() {
    if (InterlockedCompareExchange(&g_modBusy, 1, 0) != 0) return;
    ModEnsureCs();

    wchar_t q[256] = L"";
    if (g_edModQ) GetWindowTextW(g_edModQ, q, 255);

    ModSearchJob* job = new ModSearchJob;
    job->query = q;
    job->type = (g_dlMode == 5) ? L""            // 全部类别：四类一起搜
              : (g_dlMode == 2) ? L"modpack"
              : (g_dlMode == 3) ? L"resourcepack"
              : (g_dlMode == 4) ? L"shader"
                                : L"mod";
    job->ver = ModVersionText();
    // 资源包 / 光影没有加载器概念，只在装模组时按加载器过滤
    if (g_dlMode == 1) {
        int li = (int)SendMessageW(g_cmbModLoader, CB_GETCURSEL, 0, 0);
        job->loader = ModLoaderId(li < 0 ? 0 : li);
    } else {
        job->loader.clear();
    }

    EnableWindow(g_btnModSearch, FALSE);
    EnableWindow(g_btnModInstall, FALSE);
    EnableWindow(g_btnModPack, FALSE);
    ModSetStatus(T(L"正在搜索…（走国内镜像 Modrinth，界面不会卡）"));

    if (!CreateThread(nullptr, 0, ModSearchThread, job, 0, nullptr)) {
        delete job;
        InterlockedExchange(&g_modBusy, 0);
        EnableWindow(g_btnModSearch, TRUE);
        ModSetStatus(T(L"无法创建搜索线程"));
    }
}

static void OnModSearchDone() {
    EnterCriticalSection(&g_modCs);
    bool ok = g_modSr.ok;
    std::wstring err = g_modSr.err;
    g_modHits = g_modSr.hits;
    LeaveCriticalSection(&g_modCs);
    InterlockedExchange(&g_modBusy, 0);
    EnableWindow(g_btnModSearch, TRUE);

    if (!ok) {
        ModSetStatus(T(L"搜索失败"));
        ModFillList();
        Warn(T(L"搜索失败：\n") + err);
        return;
    }

    ModFillList();
    wchar_t st[240];
    if (g_dlMode == 5) {
        int cm = 0, cp = 0, cr = 0, cs = 0;
        for (const rb::ModHit& h : g_modHits) {
            if (h.projectType == L"modpack")            ++cp;
            else if (h.projectType == L"resourcepack")  ++cr;
            else if (h.projectType == L"shader")        ++cs;
            else                                        ++cm;
        }
        // 这一行只有 200 多像素宽，先给总数，再给分类，截断时也不会丢掉关键信息
        swprintf_s(st, T(L"共 %u 个 · 模组 %d / 整合包 %d / 资源包 %d / 光影 %d"),
                   (unsigned)g_modHits.size(), cm, cp, cr, cs);
    } else {
        swprintf_s(st, T(L"命中 %u 个 · 源：%ls"), (unsigned)g_modHits.size(),
                   ModSourceLabel().c_str());
    }
    ModSetStatus(st);
    // 有结果就点亮当前模式用得上的按钮；点下去时再校验是否选了项目
    if (!g_modHits.empty()) {
        if (g_dlMode == 2) EnableWindow(g_btnModPack, TRUE);
        else               EnableWindow(g_btnModInstall, TRUE);
    }
}

static DWORD WINAPI ModInstallThread(LPVOID param) {
    ModInstallJob* job = (ModInstallJob*)param;
    bool ok = false;
    std::wstring err, detail, newInst;

    if (job->kind == 1) {
        rb::ModFile f;
        std::wstring perr;
        if (!rb::PickProjectFile(job->projectId, job->ver, job->loader, false, f, perr)) {
            err = perr;
        } else {
            detail = f.filename;
            ok = rb::InstallFileToInstance(job->inst, f, job->subDir, err);
        }
    } else {
        rb::ModFile f;
        std::wstring perr;
        if (!rb::PickProjectFile(job->projectId, job->ver, job->loader, true, f, perr)) {
            err = perr;
        } else {
            detail = f.filename;
            std::wstring pv, pl;
            ok = rb::InstallModpack(job->inst, f, ModProgress, pv, pl, err);
            if (ok && !pv.empty()) {
                wchar_t buf[200];
                swprintf_s(buf, T(L"已建实例「%ls」：%ls / %ls"), job->inst.c_str(), pv.c_str(),
                           pl.empty() ? L"Vanilla" : pl.c_str());
                newInst = buf;
            }
        }
    }
    if (!ok && err.empty()) err = T(L"未知错误");

    ModEnsureCs();
    EnterCriticalSection(&g_modCs);
    g_modIr.kind = job->kind;
    g_modIr.ok = ok;
    g_modIr.err = err;
    g_modIr.detail = detail;
    g_modIr.inst = job->inst;
    g_modIr.subDir = job->subDir;
    g_modIr.detail = newInst.empty() ? g_modIr.detail : newInst;
    LeaveCriticalSection(&g_modCs);

    delete job;
    PostMessageW(g_hMain, WM_APP_MOD_INSTALL, 0, 0);
    return 0;
}

static void StartModInstall(int kind) {
    if (InterlockedCompareExchange(&g_modBusy, 2, 0) != 0) return;
    ModEnsureCs();

    int sel = (int)SendMessageW(g_lvMod, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
    if (sel < 0 || sel >= (int)g_modHits.size()) {
        InterlockedExchange(&g_modBusy, 0);
        Warn(T(L"请先在列表里选中一个项目。"));
        return;
    }

    const rb::ModHit& h = g_modHits[(size_t)sel];
    // 全部类别模式：这一行是整合包就按整合包装，其余按文件装
    if (g_dlMode == 5) kind = (h.projectType == L"modpack") ? 2 : 1;
    std::wstring inst;

    if (kind == 1) {
        inst = ModInstanceFromCombo();
        if (inst.empty()) {
            InterlockedExchange(&g_modBusy, 0);
            Warn(T(L"没有可用的实例。\n\n请先到「实例首页」点「新建实例」，或在「下载中心」装一个版本（勾上 Fabric 或 Forge），再回来装模组。"));
            return;
        }
    } else {
        std::wstring def = h.title.empty() ? T(L"新整合包") : h.title;
        if (!PromptText(g_hMain, T(L"安装整合包"),
                        T(L"整合包会新建一个实例，起个名字（会下载它自带的模组和配置）："),
                        def, inst)) {
            InterlockedExchange(&g_modBusy, 0);
            return;
        }
        std::wstring clean, nameErr;
        if (!rb::SanitizeName(inst, clean, nameErr) || clean.empty()) {
            InterlockedExchange(&g_modBusy, 0);
            Warn(T(L"实例名不可用：") + (nameErr.empty() ? std::wstring(T(L"不能为空")) : nameErr));
            return;
        }
        inst = clean;
    }

    int li = 0;
    if (g_dlMode == 1) li = (int)SendMessageW(g_cmbModLoader, CB_GETCURSEL, 0, 0);

    ModInstallJob* job = new ModInstallJob;
    job->kind = kind;
    job->projectId = h.id;
    job->inst = inst;
    job->ver = ModVersionText();
    job->loader = (g_dlMode == 1) ? ModLoaderId(li < 0 ? 0 : li) : L"";
    job->subDir = (g_dlMode == 3 || h.projectType == L"resourcepack") ? L"resourcepacks"
                : (g_dlMode == 4 || h.projectType == L"shader")       ? L"shaderpacks"
                                                                      : L"mods";
    job->title = h.title;

    InterlockedExchange(&g_modPct, 0);
    SendMessageW(g_prgMod, PBM_SETPOS, 0, 0);
    EnableWindow(g_btnModInstall, FALSE);
    EnableWindow(g_btnModPack, FALSE);
    ModSetStatus(kind == 1
                 ? ((job->subDir == L"resourcepacks") ? T(L"正在下载资源包…")
                    : (job->subDir == L"shaderpacks") ? T(L"正在下载光影…") : T(L"正在安装模组…"))
                 : T(L"正在安装整合包…（先下载 .mrpack，再逐个拉文件）"));
    SetTimer(g_hMain, TIMER_MOD_PROGRESS, 200, nullptr);

    if (!CreateThread(nullptr, 0, ModInstallThread, job, 0, nullptr)) {
        delete job;
        KillTimer(g_hMain, TIMER_MOD_PROGRESS);
        InterlockedExchange(&g_modBusy, 0);
        EnableWindow(g_btnModInstall, TRUE);
        EnableWindow(g_btnModPack, TRUE);
        ModSetStatus(T(L"无法创建下载线程"));
    }
}

static void OnModInstallDone() {
    KillTimer(g_hMain, TIMER_MOD_PROGRESS);

    EnterCriticalSection(&g_modCs);
    ModInstallRes r = g_modIr;
    LeaveCriticalSection(&g_modCs);
    InterlockedExchange(&g_modBusy, 0);
    EnableWindow(g_btnModInstall, TRUE);
    EnableWindow(g_btnModPack, TRUE);

    if (!r.ok) {
        SendMessageW(g_prgMod, PBM_SETPOS, 0, 0);
        ModSetStatus(T(L"安装失败"));
        Warn(T(L"安装失败：\n") + r.err);
        return;
    }

    SendMessageW(g_prgMod, PBM_SETPOS, 100, 0);
    if (r.kind == 1) {
        std::wstring sub = r.subDir.empty() ? L"mods" : r.subDir;
        std::wstring what = (sub == L"resourcepacks") ? T(L"资源包")
                          : (sub == L"shaderpacks")   ? T(L"光影") : T(L"模组");
        ModSetStatus(T(L"已装入 ") + r.inst + L"：" + sub + L"\\" + r.detail);
        Info(what + T(L"已装好：\n") + r.inst + L"\\" + sub + L"\\" + r.detail +
             T(L"\n\n下次在「实例首页」启动这个实例时生效。"));
    } else {
        ModSetStatus(r.detail);
        RefreshInstances();
        RefreshModInstances();
        Info(T(L"整合包安装完成。\n") + r.detail +
             T(L"\n\n已创建新实例，回到「实例首页」选中它，点「启动游戏」即可。"));
    }
}


// ============================================================
// 微软登录（异步：申请设备码 → 轮询 → 换 Minecraft 令牌）
// ============================================================
#define WM_APP_MS_CODE (WM_APP + 13)
#define WM_APP_MS_DONE (WM_APP + 14)

struct MsCodeMsg { rb::MsDeviceCode dc; };
struct MsDoneMsg { bool ok = false; std::wstring err; rb::Account acc; };

static volatile LONG g_msCancel = 0;
static volatile LONG g_msBusy   = 0;   // 0 空闲 / 1 登录中

static bool MsCanceled() { return InterlockedCompareExchange(&g_msCancel, 0, 0) != 0; }

static void MsShowCode(const rb::MsDeviceCode& dc) {
    g_msUserCode = dc.userCode;
    bool copied = CopyTextW(dc.userCode);
    if (g_btnMsCopy) EnableWindow(g_btnMsCopy, TRUE);
    std::wstring line = T(L"等待微软授权：浏览器打开 ") + dc.verificationUri +
                        T(L" → 输入代码 ") + dc.userCode +
                        (copied ? T(L"（已自动复制到剪贴板，网页里 Ctrl+V 粘贴）")
                                : T(L"（自动复制失败，点右侧「复制登录代码」）")) +
                        T(L"    输完自动继续，不用再点按钮");
    SetWindowTextW(g_lblAcc, line.c_str());
    ShellExecuteW(nullptr, L"open", dc.verificationUri.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    SetForegroundWindow(g_hMain);
}

static void OnMsCode(MsCodeMsg* m) {
    if (!m) return;
    MsShowCode(m->dc);
    delete m;
}

static void OnMsDone(MsDoneMsg* d) {
    if (!d) return;
    InterlockedExchange(&g_msBusy, 0);
    g_msUserCode.clear();
    if (g_btnMsCopy) EnableWindow(g_btnMsCopy, FALSE);
    if (d->ok) {
        rb::Account acc = d->acc;
        acc.id = rb::NewAccountId();
        std::wstring err;
        if (rb::AddAccount(acc, err)) {
            RefreshAccounts();
            Info(T(L"微软账号登录成功：") + acc.name + L"\nUUID：" + acc.uuid +
                 T(L"\n\n启动时会用正版身份（官方皮肤）；令牌已保存，下次启动自动续期。"));
        } else {
            Warn(err);
        }
    } else {
        Warn(T(L"微软登录失败：\n") + d->err);
        SetWindowTextW(g_lblAcc, T(L"微软登录失败，可以再点一次「微软登录」"));
    }
    delete d;
}

static DWORD WINAPI MsLoginThread(LPVOID p) {
    std::wstring clientId = *(std::wstring*)p;
    delete (std::wstring*)p;

    MsDoneMsg* done = new MsDoneMsg();
    rb::Account acc;
    auto onCode = [](const rb::MsDeviceCode& dc) {
        MsCodeMsg* m = new MsCodeMsg();
        m->dc = dc;
        PostMessageW(g_hMain, WM_APP_MS_CODE, 0, (LPARAM)m);
    };
    done->ok = rb::MicrosoftLogin(clientId, onCode, MsCanceled, acc, done->err);
    done->acc = acc;
    PostMessageW(g_hMain, WM_APP_MS_DONE, 0, (LPARAM)done);
    return 0;
}

static void StartMicrosoftLogin() {
    std::wstring clientId = GetEditText(g_edMsClientId);
    if (clientId.empty()) clientId = g_cfg.msClientId;
    if (clientId.empty()) {
        std::wstring guide =
            T(L"还没有填微软登录的 client ID。\n\n这个 ID 现在基本只能来自「已注册好的老应用」：个人微软账号从 2025 年起\n不能再注册应用，新应用还要过 Minecraft 官方审核，自己现注册走不通。\n\n有可用的 ID：粘到「全局设置 → 微软 client ID」，点「保存设置」，\n并确认那个应用「身份验证」页开着「允许公共客户端流」。\n\n没有的话不用折腾：用「新建离线账号」或「登录皮肤站」都能正常玩。\n\n现在跳到「全局设置」页。");
        Warn(guide);
        TabCtrl_SetCurSel(g_hTab, 2);
        ShowPage(2);
        SetFocus(g_edMsClientId);
        return;
    }

    if (InterlockedCompareExchange(&g_msBusy, 0, 0) != 0) {
        Warn(T(L"微软登录已经在进行中，稍等一下。"));
        return;
    }
    InterlockedExchange(&g_msBusy, 1);
    InterlockedExchange(&g_msCancel, 0);
    SetWindowTextW(g_lblAcc, T(L"正在申请微软登录代码…"));
    CreateThread(nullptr, 0, MsLoginThread, new std::wstring(clientId), 0, nullptr);
}

// 公开可用的第三方 client ID：Prism Launcher（原 PolyMC）的老应用，
// 2023 年审核规则之前注册，公开写在它的 CMakeLists.txt 里。
static const wchar_t* kPublicMsClientId = L"c36a9fb6-4f2a-41ff-90bd-ae7cc92031eb";

static void OnFillPublicClientId() {
    SetWindowTextW(g_edMsClientId, kPublicMsClientId);
    MessageBoxW(g_hMain,
        T(L"已填入这个 ID：\r\nc36a9fb6-4f2a-41ff-90bd-ae7cc92031eb\r\n\r\n它是 Prism Launcher（原 PolyMC）在 2023 年审核规则之前注册的应用 ID，\r\n公开写在它的源码里，不少启动器都在用同一个。\r\n\r\n注意：这不是你的应用。哪天它被封，用它的启动器会一起登录失败。\r\n填好记得点「保存设置」，再去「账号」页点「微软登录」。"),
        T(L"填入公开 client ID"), MB_OK | MB_ICONINFORMATION);
    SetFocus(g_edMsClientId);
}

static void OnCommand(WPARAM wp, LPARAM lp) {
    int id = LOWORD(wp);
    switch (id) {
    case ID_BTN_NEW:      OnNewInstance(); break;
    case ID_BTN_CLONE:    OnCloneInstance(); break;
    case ID_BTN_DEL:      OnDeleteInstance(); break;
    case ID_BTN_OPEN:     OnOpenInstanceFolder(); break;
    case ID_BTN_REFRESH:  RefreshInstances(); break;
    case ID_BTN_EXPORT:   OnExportInstance(); break;
    case ID_BTN_IMPORT:   OnImportInstance(); break;
    case ID_BTN_LAUNCH:   OnLaunchInstance(); break;

    case ID_CMB_LANG:
        if (HIWORD(wp) == CBN_SELCHANGE) OnLangChanged();
        break;
    case ID_CMB_MIRROR:
        if (HIWORD(wp) == CBN_SELCHANGE) OnMirrorChanged();
        break;
    case ID_CMB_DLTYPE:
        if (HIWORD(wp) == CBN_SELCHANGE) {
            int sel = (int)SendMessageW(g_cmbDlType, CB_GETCURSEL, 0, 0);
            ApplyDownloadMode(sel);
        }
        break;
    case ID_BTN_FETCH:    OnFetchVersions(); break;
    case ID_BTN_INSTALL:  OnInstallVersion(); break;

    case ID_BTN_BROWSE:   OnBrowseJava(); break;
    case ID_BTN_SAVE:     OnSaveSettings(); break;
    case ID_BTN_CACHE:    OnClearCache(); break;
    case ID_BTN_UPNOTES:  ShowUpdateDialog(g_hMain, APP_VER); break;
    case ID_BTN_SITES:    ShowSitesDialog(g_hMain); break;
    case ID_CHK_DARK: {
        g_dark = !g_dark;
        g_cfg.theme = g_dark ? L"dark" : L"light";
        g_cfg.Save();
        ApplyTheme();
        break;
    }
    case ID_BTN_MS_PUBLIC: OnFillPublicClientId(); break;
    case ID_BTN_MS_COPY:
        if (g_msUserCode.empty()) {
            Info(T(L"还没有登录代码。先点「微软登录」，等状态行出现 8 位代码后再点这里。"));
        } else {
            bool ok = CopyTextW(g_msUserCode);
            std::wstring msg = ok ? (T(L"代码 ") + g_msUserCode +
                                     T(L" 已复制到剪贴板，去网页里 Ctrl+V 粘贴"))
                                  : std::wstring(T(L"复制失败：剪贴板被别的程序占着，稍后再点一次"));
            SetWindowTextW(g_lblAcc, msg.c_str());
        }
        break;

    case ID_BTN_ACC_OFF:     OnNewOfflineAccount(); break;
    case ID_BTN_ACC_MS:      StartMicrosoftLogin(); break;
    case ID_BTN_ACC_SKIN:    OnNewSkinAccount(); break;
    case ID_BTN_ACC_DEFAULT: OnSetDefaultAccount(); break;
    case ID_BTN_ACC_DEL:     OnDeleteAccount(); break;

    case ID_BTN_MODSEARCH:   OnModSearch(); break;
    case ID_BTN_MODINSTALL:  StartModInstall(1); break;
    case ID_BTN_MODPACK:     StartModInstall(2); break;
    case ID_CMB_MODINST:     break;
    case ID_LV_MOD:          break;

    default:
        (void)lp;
        break;
    }
}

// ============================================================
// 页面布局
// ============================================================
static void LayoutHome() {
    if (!g_hPage[0]) return;
    RECT rc; GetClientRect(g_hPage[0], &rc);
    const int m = S(12), bw = S(152), bh = S(32), gap = S(8);

    // 顶部提示条高度按文字实际行数算，下面的列表和按钮列整体下移让开
    int dy = S(0);
    if (g_hSacNotice) {
        int nw = rc.right - m * 2;
        int nh = NoticeHeight(g_hSacNotice, nw);
        MoveWindow(g_hSacNotice, m, m, nw, nh, TRUE);
        dy = nh + S(8);
    }

    int listW = rc.right - m * 3 - bw;
    if (listW < S(200)) listW = S(200);
    MoveWindow(g_lvInst, m, m + dy, listW, rc.bottom - m - (m + dy), TRUE);

    // 三列按比例撑满：最后一列吃掉误差，右侧不会留下空表头
    RECT lr{};
    GetClientRect(g_lvInst, &lr);
    int w = lr.right;
    if (w > 80) {
        int c0 = w * 45 / 100;
        int c1 = w * 28 / 100;
        int c2 = w - c0 - c1 - GetSystemMetrics(SM_CXVSCROLL) - 2;
        if (c2 < S(60)) c2 = S(60);
        SendMessageW(g_lvInst, LVM_SETCOLUMNWIDTH, 0, c0);
        SendMessageW(g_lvInst, LVM_SETCOLUMNWIDTH, 1, c1);
        SendMessageW(g_lvInst, LVM_SETCOLUMNWIDTH, 2, c2);
    }

    int x = rc.right - m - bw;
    int y = m + dy;
    // 提示卡展开时上方变高，右边这列按钮得跟着压缩，否则会被窗口底边切掉
    int lh = S(46);
    int ly = rc.bottom - m - lh;
    int avail = ly - S(8) - y;
    int gap2 = gap, bh2 = bh;
    int need = 7 * bh2 + 6 * gap2;
    if (need > avail) {
        gap2 = S(4); bh2 = S(30);
        need = 7 * bh2 + 6 * gap2;
        if (need > avail) {
            bh2 = (avail - 6 * gap2) / 7;
            if (bh2 < S(20)) bh2 = S(20);
        }
    }
    HWND btns[] = {g_btnNew, g_btnImport, g_btnExport, g_btnClone, g_btnDel, g_btnOpen, g_btnRefresh};
    for (HWND b : btns) {
        MoveWindow(b, x, y, bw, bh2, TRUE);
        y += bh2 + gap2;
    }
    // 启动按钮压在右下角做成大按钮：这是 PCL 那边最显眼的动作
    MoveWindow(g_btnLaunch, x, ly, bw, lh, TRUE);
}

static void Sm(HWND h, BOOL show) {
    if (h) ShowWindow(h, show ? SW_SHOW : SW_HIDE);
}

static void ApplyDownloadMode(int mode) {
    if (mode < 0 || mode > 5) mode = 0;
    int old = g_dlMode;
    g_dlMode = mode;
    if (g_cmbDlType) SendMessageW(g_cmbDlType, CB_SETCURSEL, (WPARAM)mode, 0);

    BOOL van  = (mode == 0) ? TRUE : FALSE;
    BOOL any  = (mode != 0) ? TRUE : FALSE;
    BOOL mod  = (mode == 1) ? TRUE : FALSE;
    BOOL pack = (mode == 2) ? TRUE : FALSE;
    BOOL file = (mode == 1 || mode == 3 || mode == 4 || mode == 5) ? TRUE : FALSE;

    Sm(g_lblMirror, van); Sm(g_cmbMirror, van); Sm(g_btnFetch, van);
    Sm(g_lblNote, van);   Sm(g_lstVer, van);    Sm(g_btnInstall, van);
    Sm(g_cmbLoader, van); Sm(g_prg, van);       Sm(g_lblStatus, van);

    Sm(g_edModQ, any); Sm(g_lblModVer, any); Sm(g_edModVer, any); Sm(g_cmbModLoader, mod);
    Sm(g_btnModSearch, any); Sm(g_lblModSt, any); Sm(g_lvMod, any); Sm(g_prgMod, any);
    Sm(g_cmbModInst, file); Sm(g_btnModInstall, file); Sm(g_btnModPack, pack);

    // 同一个页面装四类东西，按钮和提示文字跟着切
    if (g_btnModInstall)
        SetWindowTextW(g_btnModInstall,
                       mode == 3 ? T(L"安装资源包到实例")
                     : mode == 4 ? T(L"安装光影到实例")
                     : mode == 5 ? T(L"安装到实例")
                                 : T(L"安装模组到实例"));
    if (g_edModQ) {
        const wchar_t* cue = mode == 2 ? T(L"搜整合包")
                          : mode == 3 ? T(L"搜资源包")
                          : mode == 4 ? T(L"搜光影")
                          : mode == 5 ? T(L"搜模组 / 整合包 / 光影等")
                                      : T(L"搜模组 / 整合包");
        SendMessageW(g_edModQ, EM_SETCUEBANNER, TRUE, (LPARAM)cue);
    }

    // 换类别就把上一类别的搜索结果清掉：免得「资源包」模式下还挂着模组列表
    if (old != mode && g_modCsInit) {
        EnterCriticalSection(&g_modCs);
        g_modHits.clear();
        LeaveCriticalSection(&g_modCs);
        if (g_lvMod) SendMessageW(g_lvMod, LVM_DELETEALLITEMS, 0, 0);
        if (g_lblModSt) SetWindowTextW(g_lblModSt, L"");
    }

    LayoutDownload();
    // 表头尺寸/列宽可能晚一拍才落定，挂一个一次性定时器补刷一次标题行，兜住异步落定
    KillTimer(g_hMain, TIMER_HDR_REPAINT);
    SetTimer(g_hMain, TIMER_HDR_REPAINT, 120, nullptr);
    if (any && old != mode) RefreshModInstances();
}

static void LayoutDownload() {
    if (!g_hPage[1]) return;
    RECT rc; GetClientRect(g_hPage[1], &rc);
    const int m = S(12), eh = S(26), bh = S(30);

    // 第 0 行左侧：内容类型（原版游戏 / 模组 / 整合包）
    int tw = UiTextW(T(L"下载内容：")) + S(8);
    if (tw < S(60)) tw = S(60);
    int cwT = UiTextW(T(L"整合包"));
    if (UiTextW(T(L"全部类别")) > cwT) cwT = UiTextW(T(L"全部类别"));
    int cw = cwT + S(80);                        // 组合框要放得下图标 + 最长的选项
    if (cw < S(96)) cw = S(96);
    MoveWindow(g_lblDlType, m, m + S(2), tw, S(22), TRUE);
    MoveWindow(g_cmbDlType, m + tw, m, cw, S(200), TRUE);
    int x = m + tw + cw + S(10);

    if (g_dlMode == 0) {
        int mw = UiTextW(T(L"镜像源：")) + S(8);
        if (mw < S(48)) mw = S(48);
        MoveWindow(g_lblMirror, x, m + S(2), mw, S(22), TRUE);
        x += mw + S(4);
        int mwC = 0;
        for (const rb::Mirror& mi : rb::Mirrors()) {
            int t = UiTextW(mi.name);
            if (t > mwC) mwC = t;
        }
        mwC += GetSystemMetrics(SM_CXVSCROLL) + S(16);   // 下拉箭头 + 内边距
        if (mwC < S(196)) mwC = S(196);
        MoveWindow(g_cmbMirror, x, m, mwC, S(222), TRUE);
        x += mwC + S(10);
        MoveWindow(g_btnFetch, x, m, S(126), eh, TRUE);
        x += S(126) + S(10);
        int nw = rc.right - m - x;
        MoveWindow(g_lblNote, x, m + S(2), nw > S(40) ? nw : S(40), S(22), TRUE);
    } else {
        int edW = S(190);
        MoveWindow(g_edModQ, x, m, edW, eh, TRUE); x += edW + S(10);
        int vw = UiTextW(T(L"版本：")) + S(2);
        MoveWindow(g_lblModVer, x, m + S(2), vw, S(22), TRUE); x += vw;
        MoveWindow(g_edModVer, x, m, S(84), eh, TRUE); x += S(84) + S(8);
        if (g_dlMode == 1) {
            MoveWindow(g_cmbModLoader, x, m, S(120), S(200), TRUE); x += S(120) + S(8);
        }
        MoveWindow(g_btnModSearch, x, m, S(68), eh, TRUE); x += S(68) + S(10);
        int stW = rc.right - m - x;
        MoveWindow(g_lblModSt, x, m + S(2), stW > S(60) ? stW : S(60), S(22), TRUE);
    }

    int top = m + eh + S(10);
    int listH = rc.bottom - top - S(88);
    if (listH < S(80)) listH = S(80);

    if (g_dlMode == 0) {
        MoveWindow(g_lstVer, m, top, rc.right - m * 2, listH, TRUE);

        int by = top + listH + S(12);
        MoveWindow(g_btnInstall, m, by, S(140), bh, TRUE);
        MoveWindow(g_cmbLoader, m + S(152), by, S(150), S(222), TRUE);
        int px = m + S(152) + S(150) + S(12);
        MoveWindow(g_prg, px, by + S(8), rc.right - m - px, S(16), TRUE);
        MoveWindow(g_lblStatus, m, by + S(36), rc.right - m * 2, S(22), TRUE);
    } else {
        MoveWindow(g_lvMod, m, top, rc.right - m * 2, listH, TRUE);
        {
            RECT lr{}; GetClientRect(g_lvMod, &lr);
            int w = lr.right;
            if (w > 120) {
                int c0 = w * 46 / 100, c1 = w * 14 / 100;
                int c2 = w - c0 - c1 - GetSystemMetrics(SM_CXVSCROLL) - 2;
                if (c2 < S(80)) c2 = S(80);
                SendMessageW(g_lvMod, LVM_SETCOLUMNWIDTH, 0, c0);
                SendMessageW(g_lvMod, LVM_SETCOLUMNWIDTH, 1, c1);
                SendMessageW(g_lvMod, LVM_SETCOLUMNWIDTH, 2, c2);
            }
        }
        InvalidateListViewHeader(g_lvMod);

        int by = top + listH + S(12);
        if (g_dlMode != 2) {
            int iw = S(220);
            MoveWindow(g_cmbModInst, m, by, iw, S(200), TRUE);
            MoveWindow(g_btnModInstall, m + iw + S(8), by, S(150), bh, TRUE);
            int px = m + iw + S(8) + S(150) + S(14);
            MoveWindow(g_prgMod, px, by + S(8), rc.right - m - px, S(16), TRUE);
        } else {
            MoveWindow(g_btnModPack, m, by, S(152), bh, TRUE);
            int px = m + S(152) + S(14);
            MoveWindow(g_prgMod, px, by + S(8), rc.right - m - px, S(16), TRUE);
        }
    }
}

static void LayoutSettings() {
    if (!g_hPage[2]) return;
    RECT rc; GetClientRect(g_hPage[2], &rc);
    const int m = S(12), eh = S(26);

    int lw = UiTextW(T(L"微软 client ID："));
    int wJava = UiTextW(T(L"Java 路径：")), wJvm = UiTextW(T(L"JVM 参数："));
    if (wJava > lw) lw = wJava;
    if (wJvm > lw) lw = wJvm;
    lw += S(10);

    // 竖向行距按窗口高度自适应：窗口够高用宽松行距，偏矮就压紧三行输入框和按钮行，
    // 把省出来的高度让给下面那段长说明，避免最后一行被底边切掉。
    int pitch = S(40);
    if (rc.bottom < S(640)) pitch = S(36);
    int y0 = m;
    int y1 = y0 + pitch;
    int y2 = y1 + pitch;
    // 按钮行要紧接第三行输入框下方（输入框高 eh），不能只给固定小间距，否则矮窗会叠上去
    int yLang = y2 + eh + S(10);
    int yBtn = yLang + S(30) + S(10);
    int yAbout = yBtn + S(36);

    MoveWindow(g_lblJava, m, y0 + S(3), lw, S(22), TRUE);
    MoveWindow(g_edJava, m + lw, y0, rc.right - m * 2 - lw - S(96), eh, TRUE);
    MoveWindow(g_btnBrowse, rc.right - m - S(90), y0, S(90), eh, TRUE);

    MoveWindow(g_lblMsCid, m, y1 + S(3), lw, S(22), TRUE);
    MoveWindow(g_edMsClientId, m + lw, y1, rc.right - m * 2 - lw - S(116), eh, TRUE);
    MoveWindow(g_btnMsPublic, rc.right - m - S(110), y1, S(110), eh, TRUE);

    MoveWindow(g_lblJvm, m, y2 + S(3), lw, S(22), TRUE);
    MoveWindow(g_edJvm, m + lw, y2, rc.right - m * 2 - lw, eh, TRUE);

    if (g_lblLang) MoveWindow(g_lblLang, m, yLang + S(4), S(88), S(22), TRUE);
    if (g_cmbLang) MoveWindow(g_cmbLang, m + S(92), yLang, S(180), S(240), TRUE);

    MoveWindow(g_btnSave, m, yBtn, S(130), S(30), TRUE);
    MoveWindow(g_btnCache, m + S(142), yBtn, S(130), S(30), TRUE);
    MoveWindow(g_chkDark, m + S(292), yBtn + S(4), S(130), S(24), TRUE);
    if (g_btnSites) MoveWindow(g_btnSites, m + S(434), yBtn, S(110), S(30), TRUE);
    MoveWindow(g_btnUpNotes, rc.right - m - S(110), yBtn, S(110), S(30), TRUE);
    // 这段说明是整页最长的一块。字号跟着 DPI 变大后可能顶出页面，
    // 所以按实际可用高度量一下：放不下就换小一号字体，保证最后几行不被切。
    int availH = rc.bottom - m - yAbout;
    if (availH < S(28)) availH = S(28);
    int textW = rc.right - m * 2;
    if (g_lblAbout && !g_aboutStr.empty()) {
        HFONT cand[3] = {g_font, g_fontNote14, g_fontNote12};
        HFONT fit = g_font;
        HDC dc = GetDC(g_lblAbout);
        if (dc) {
            for (int i = 0; i < 3; ++i) {
                if (!cand[i]) continue;
                HGDIOBJ of = SelectObject(dc, cand[i]);
                RECT mr{0, 0, textW, 0};
                DrawTextW(dc, g_aboutStr.c_str(), -1, &mr,
                          DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_LEFT);
                SelectObject(dc, of);
                fit = cand[i];
                if (mr.bottom <= availH) break;
            }
            ReleaseDC(g_lblAbout, dc);
        }
        SendMessageW(g_lblAbout, WM_SETFONT, (WPARAM)fit, TRUE);
    }
    MoveWindow(g_lblAbout, m, yAbout, rc.right - m * 2, availH, TRUE);
}

static void LayoutAccounts() {
    if (!g_hPage[3]) return;
    RECT rc; GetClientRect(g_hPage[3], &rc);
    const int m = S(12), bw = S(152), bh = S(32), gap = S(8);

    int listW = rc.right - m * 3 - bw;
    if (listW < S(200)) listW = S(200);
    MoveWindow(g_lvAcc, m, m, listW, rc.bottom - m - S(52), TRUE);

    RECT lr{};
    GetClientRect(g_lvAcc, &lr);
    int w = lr.right;
    if (w > 80) {
        int c0 = w * 32 / 100, c1 = w * 20 / 100, c2 = w * 36 / 100;
        int c3 = w - c0 - c1 - c2 - GetSystemMetrics(SM_CXVSCROLL) - 2;
        if (c3 < S(40)) c3 = S(40);
        SendMessageW(g_lvAcc, LVM_SETCOLUMNWIDTH, 0, c0);
        SendMessageW(g_lvAcc, LVM_SETCOLUMNWIDTH, 1, c1);
        SendMessageW(g_lvAcc, LVM_SETCOLUMNWIDTH, 2, c2);
        SendMessageW(g_lvAcc, LVM_SETCOLUMNWIDTH, 3, c3);
    }

    int x = rc.right - m - bw;
    int y = m;
    HWND btns[] = {g_btnAccOff, g_btnAccMs, g_btnMsCopy, g_btnAccSkin, g_btnAccDefault, g_btnAccDel};
    for (HWND b : btns) {
        MoveWindow(b, x, y, bw, bh, TRUE);
        y += bh + gap;
    }

    MoveWindow(g_lblAcc, m, rc.bottom - m - S(40), rc.right - m * 2, S(36), TRUE);
}


static void LayoutAll() {
    if (!g_hMain || !g_hTab) return;
    RECT rc; GetClientRect(g_hMain, &rc);
    int w = rc.right - S(20), h = rc.bottom - S(20);
    if (w < S(100) || h < S(100)) return;

    MoveWindow(g_hTab, S(10), S(10), w, h, TRUE);

    RECT dr = {0, 0, w, h};
    TabCtrl_AdjustRect(g_hTab, FALSE, &dr);
    RECT trc; GetClientRect(g_hTab, &trc);
    int pw = dr.right - dr.left, ph = dr.bottom - dr.top;
    // 页面不能比标签控件还大，否则底部那排控件（大启动按钮）会被窗口边缘切掉
    if (dr.left + pw > trc.right) pw = trc.right - dr.left;
    if (dr.top + ph > trc.bottom) ph = trc.bottom - dr.top;
    if (pw < S(80) || ph < S(80)) return;

    for (int i = 0; i < 4; ++i)
        if (g_hPage[i])
            MoveWindow(g_hPage[i], dr.left, dr.top, pw, ph, TRUE);

    LayoutHome();
    LayoutDownload();
    LayoutSettings();
    LayoutAccounts();
}

static void ShowPage(int idx) {
    for (int i = 0; i < 4; ++i) {
        if (g_hPage[i]) ShowWindow(g_hPage[i], i == idx ? SW_SHOW : SW_HIDE);
    }
    if (idx == 1) ApplyDownloadMode(g_dlMode);
}

// ============================================================
// 页面窗口过程
// ============================================================
static LRESULT CALLBACK PageProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NOTIFY: {
        LPNMHDR nh = (LPNMHDR)lp;
        if (nh && nh->code == NM_CUSTOMDRAW && IsOurList(nh->hwndFrom))
            return OnListCustomDraw((LPNMLVCUSTOMDRAW)lp);
        break;
    }
    case WM_COMMAND:
        OnCommand(wp, lp);
        return 0;
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lp;
        if (d && d->CtlType == ODT_BUTTON) { DrawPushButton(d); return TRUE; }
        if (d && d->CtlType == ODT_COMBOBOX) { DrawComboItem(d); return TRUE; }
        break;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORBTN: {
        HDC dc = (HDC)wp;
        if (g_dark) {
            // 输入框/下拉框必须用不透明背景，否则它不会填底色（会留一块白）
            SetBkMode(dc, OPAQUE);
            SetBkColor(dc, CLR_BG);
            SetTextColor(dc, CLR_TEXT);
            return (LRESULT)(g_brBg ? g_brBg : GetStockObject(BLACK_BRUSH));
        }
        SetBkMode(dc, TRANSPARENT);
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    }
    case WM_ERASEBKGND: {
        RECT rc; GetClientRect(h, &rc);
        FillRect((HDC)wp, &rc, ThemeBg());
        return 1;
    }
    default:
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// ============================================================
// 主窗口
// ============================================================
// 换语言后整块界面按新语言重建：页签上挂着四个页面，销毁页签等于把控件一起丢掉，
// 再走一遍 BuildUI 就全换成译文了。当前页签、下载类别这些现场状态要接着。
static void RebuildUiForLanguage() {
    if (!g_hMain) return;
    int tab = g_hTab ? TabCtrl_GetCurSel(g_hTab) : 0;
    if (tab < 0 || tab > 3) tab = 0;
    int dl = g_dlMode;
    g_initTab = tab;
    g_initDlType = dl;

    if (g_hTab) {
        DestroyWindow(g_hTab);
        g_hTab = nullptr;
    }
    for (int i = 0; i < 4; ++i) g_hPage[i] = nullptr;

    BuildUI(g_hMain);

    std::wstring t = std::wstring(TitleText()) + L"  " + APP_VER;
    SetWindowTextW(g_hMain, t.c_str());
    RECT rc; GetClientRect(g_hMain, &rc);
    SendMessageW(g_hMain, WM_SIZE, SIZE_RESTORED, MAKELPARAM(rc.right, rc.bottom));
}

static void OnLangChanged() {
    if (!g_cmbLang) return;
    int sel = (int)SendMessageW(g_cmbLang, CB_GETCURSEL, 0, 0);
    rb::Lang want = (sel == 1) ? rb::Lang::En : rb::Lang::Zh;
    if (want == rb::GetLang()) return;
    rb::SetLang(want);
    g_cfg.lang = (want == rb::Lang::En) ? L"en" : L"zh";
    g_cfg.Save();
    // 这里还站在下拉框自己的 CBN_SELCHANGE 里，直接销毁它会用到已释放的内存，
    // 所以排到消息循环下一轮再重建整块界面
    PostMessageW(g_hMain, WM_APP_LANG_CHANGED, 0, 0);
}

static void BuildHome(HWND page) {
    const DWORD lvs = WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS;

    g_lvInst = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", lvs,
                               0, 0, 10, 10, page, (HMENU)(LONG_PTR)ID_LV_INST, g_hInst, nullptr);
    SendMessageW(g_lvInst, WM_SETFONT, (WPARAM)g_font, TRUE);
    ListView_SetExtendedListViewStyle(g_lvInst, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

    struct Col { const wchar_t* t; int w; };
    Col cols[] = {{T(L"实例名"), 260}, {T(L"游戏版本"), 130}, {T(L"加载器"), 110}};
    for (int i = 0; i < 3; ++i) {
        LVCOLUMNW c{};
        c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        c.pszText = (LPWSTR)cols[i].t;
        c.cx = cols[i].w;
        c.iSubItem = i;
        ListView_InsertColumn(g_lvInst, i, &c);
    }

    g_btnNew     = Mk(page, L"BUTTON", T(L"新建实例"),     WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_NEW);
    g_btnImport  = Mk(page, L"BUTTON", T(L"导入实例"),     WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_IMPORT);
    g_btnExport  = Mk(page, L"BUTTON", T(L"导出实例"),     WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_EXPORT);
    g_btnClone   = Mk(page, L"BUTTON", T(L"复制实例"),     WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_CLONE);
    g_btnDel     = Mk(page, L"BUTTON", T(L"删除实例"),     WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_DEL);
    g_btnOpen    = Mk(page, L"BUTTON", T(L"打开实例目录"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_OPEN);
    g_btnRefresh = Mk(page, L"BUTTON", T(L"刷新列表"),     WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_REFRESH);
    g_btnLaunch  = Mk(page, L"BUTTON", T(L"启动游戏"),     WS_TABSTOP | BS_DEFPUSHBUTTON, 0, ID_BTN_LAUNCH);

    // 入口页顶上那块「Win11 智能应用控制」提示：一打开程序就能看到
    g_sacTitle = T(L"打不开？按顺序试（前三条所有 Windows 通用，最后一条是 Win11 专属）");
    g_sacBody =
        T(L"【方案 1 · 先试这个，不关安全】\r\n右键 RockBox.exe →「属性」→「常规」最底部有「解除锁定 / 取消阻止」就勾上 → 应用 → 确定，再双击打开；没有这个勾选框，说明不是这个标记问题。\r\n弹蓝色「Windows 已保护你的电脑」框：点「更多信息」→「仍要运行」（单次放行）。\r\n【方案 2 · 添加 Defender 排除项（开发调试推荐）】\r\n安全中心 → 病毒和威胁防护 → 管理设置 → 排除项 → 添加或删除排除项 → 添加「文件」选中 RockBox.exe，或直接排除整个文件夹。\r\n【方案 3 · PowerShell 清掉「来自互联网」标记】\r\n管理员终端执行：Unblock-File -Path \"D:\\RockBox\\RockBox.exe\"（换成真实路径）。\r\n【独属于 Win11 的解决方案 · 智能应用控制（SAC）】\r\n它比 SmartScreen 更严：无签名、无信誉的程序直接拦，点「更多信息」也没有放行选项。\r\n安全中心 →「应用和浏览器控制」→「智能应用控制设置」，改成「关闭」后重启电脑（不做这步，程序会被直接杀掉，连报错都没有）。");
    g_hSacNotice = CreateWindowExW(0, L"RockBoxNotice", L"", WS_CHILD | WS_VISIBLE,
                                   0, 0, 10, 10, page, nullptr, g_hInst, nullptr);
}

static void BuildDownload(HWND page) {
    g_lblDlType = Mk(page, L"STATIC", T(L"下载内容："), SS_LEFT, 0, ID_LBL_DLTYPE);

    g_cmbDlType = CreateWindowExW(0, WC_COMBOBOXW, L"",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL,
                                  0, 0, 10, 220, page, (HMENU)(LONG_PTR)ID_CMB_DLTYPE, g_hInst, nullptr);
    SendMessageW(g_cmbDlType, WM_SETFONT, (WPARAM)g_font, TRUE);
    SendMessageW(g_cmbDlType, CB_ADDSTRING, 0, (LPARAM)T(L"原版游戏"));
    SendMessageW(g_cmbDlType, CB_ADDSTRING, 0, (LPARAM)T(L"模组"));
    SendMessageW(g_cmbDlType, CB_ADDSTRING, 0, (LPARAM)T(L"整合包"));
    SendMessageW(g_cmbDlType, CB_ADDSTRING, 0, (LPARAM)T(L"资源包"));
    SendMessageW(g_cmbDlType, CB_ADDSTRING, 0, (LPARAM)T(L"光影"));
    SendMessageW(g_cmbDlType, CB_ADDSTRING, 0, (LPARAM)T(L"全部类别"));
    SendMessageW(g_cmbDlType, CB_SETCURSEL, 0, 0);

    g_lblMirror = Mk(page, L"STATIC", T(L"镜像源："), SS_LEFT, 0, 0);

    g_cmbMirror = CreateWindowExW(0, WC_COMBOBOXW, L"",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL,
                                  0, 0, 10, 10, page, (HMENU)(LONG_PTR)ID_CMB_MIRROR, g_hInst, nullptr);
    SendMessageW(g_cmbMirror, WM_SETFONT, (WPARAM)g_font, TRUE);

    for (const rb::Mirror& m : rb::Mirrors())
        SendMessageW(g_cmbMirror, CB_ADDSTRING, 0, (LPARAM)m.name);

    int idx = 0;
    for (size_t i = 0; i < rb::Mirrors().size(); ++i)
        if (rb::Mirrors()[i].id == g_cfg.mirrorId) idx = (int)i;
    SendMessageW(g_cmbMirror, CB_SETCURSEL, idx, 0);

    g_btnFetch = Mk(page, L"BUTTON", T(L"拉取版本列表"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_FETCH);

    g_lblNote = Mk(page, L"STATIC",
                   T(L"会下载 client.jar、libraries、natives 和资源文件"),
                   SS_LEFT | SS_ENDELLIPSIS, 0, ID_LBL_NOTE);

    g_lstVer = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                               WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
                               LBS_NOINTEGRALHEIGHT | LBS_NOTIFY,
                               0, 0, 10, 10, page, (HMENU)(LONG_PTR)ID_LST_VER, g_hInst, nullptr);
    SendMessageW(g_lstVer, WM_SETFONT, (WPARAM)g_font, TRUE);

    g_btnInstall = Mk(page, L"BUTTON", T(L"安装此版本"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_INSTALL);

    g_cmbLoader = CreateWindowExW(0, WC_COMBOBOXW, L"",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL,
                                  0, 0, 10, 220, page, (HMENU)(LONG_PTR)ID_CMB_LOADER, g_hInst, nullptr);
    SendMessageW(g_cmbLoader, WM_SETFONT, (WPARAM)g_font, TRUE);
    SendMessageW(g_cmbLoader, CB_ADDSTRING, 0, (LPARAM)T(L"原版 Vanilla"));
    SendMessageW(g_cmbLoader, CB_ADDSTRING, 0, (LPARAM)L"Fabric");
    SendMessageW(g_cmbLoader, CB_ADDSTRING, 0, (LPARAM)L"Forge");
    SendMessageW(g_cmbLoader, CB_ADDSTRING, 0, (LPARAM)L"NeoForge");
    SendMessageW(g_cmbLoader, CB_ADDSTRING, 0, (LPARAM)L"Quilt");
    SendMessageW(g_cmbLoader, CB_SETCURSEL, 0, 0);

    g_prg = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE,
                            0, 0, 10, 16, page, (HMENU)(LONG_PTR)ID_PRG, g_hInst, nullptr);
    SendMessageW(g_prg, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

    g_lblStatus = Mk(page, L"STATIC", T(L"待机"), SS_LEFT | SS_ENDELLIPSIS, 0, ID_LBL_STATUS);
}


static void BuildMods(HWND page) {
    g_edModQ = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                               WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                               0, 0, 10, 10, page, (HMENU)(LONG_PTR)ID_ED_MODQ, g_hInst, nullptr);
    SendMessageW(g_edModQ, WM_SETFONT, (WPARAM)g_font, TRUE);
    SendMessageW(g_edModQ, EM_SETCUEBANNER, TRUE, (LPARAM)T(L"搜模组 / 整合包"));

    g_lblModVer = Mk(page, L"STATIC", T(L"版本："), SS_LEFT, 0, 0);

    g_edModVer = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"1.21.4",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                 0, 0, 10, 10, page, (HMENU)(LONG_PTR)ID_ED_MODVER, g_hInst, nullptr);
    SendMessageW(g_edModVer, WM_SETFONT, (WPARAM)g_font, TRUE);
    SendMessageW(g_edModVer, EM_SETCUEBANNER, TRUE, (LPARAM)T(L"MC 版本"));

    g_cmbModLoader = CreateWindowExW(0, WC_COMBOBOXW, L"",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
                                     0, 0, 10, 200, page, (HMENU)(LONG_PTR)ID_CMB_MODLOADER, g_hInst, nullptr);
    SendMessageW(g_cmbModLoader, WM_SETFONT, (WPARAM)g_font, TRUE);
    SendMessageW(g_cmbModLoader, CB_ADDSTRING, 0, (LPARAM)T(L"不限加载器"));
    SendMessageW(g_cmbModLoader, CB_ADDSTRING, 0, (LPARAM)L"Fabric");
    SendMessageW(g_cmbModLoader, CB_ADDSTRING, 0, (LPARAM)L"Forge");
    SendMessageW(g_cmbModLoader, CB_ADDSTRING, 0, (LPARAM)L"NeoForge");
    SendMessageW(g_cmbModLoader, CB_ADDSTRING, 0, (LPARAM)L"Quilt");
    SendMessageW(g_cmbModLoader, CB_SETCURSEL, 0, 0);

    g_btnModSearch = Mk(page, L"BUTTON", T(L"搜索"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_MODSEARCH);

    g_lvMod = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                              WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT |
                              LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                              0, 0, 10, 10, page, (HMENU)(LONG_PTR)ID_LV_MOD, g_hInst, nullptr);
    ListView_SetExtendedListViewStyle(g_lvMod, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    SendMessageW(g_lvMod, WM_SETFONT, (WPARAM)g_font, TRUE);
    {
        LVCOLUMNW c{};
        c.mask = LVCF_TEXT | LVCF_WIDTH;
        c.pszText = (LPWSTR)T(L"项目");      c.cx = 300; ListView_InsertColumn(g_lvMod, 0, &c);
        c.pszText = (LPWSTR)T(L"下载量");    c.cx = 100; ListView_InsertColumn(g_lvMod, 1, &c);
        c.pszText = (LPWSTR)T(L"版本 / 加载器"); c.cx = 240; ListView_InsertColumn(g_lvMod, 2, &c);
    }
    g_tipMod = CreateWindowExW(0, TOOLTIPS_CLASSW, L"",
                               TTS_ALWAYSTIP | TTS_NOPREFIX,
                               0, 0, 0, 0, g_hMain, nullptr, g_hInst, nullptr);
    if (g_tipMod) {
        SendMessageW(g_tipMod, TTM_SETMAXTIPWIDTH, 0, (LPARAM)S(360));
        TOOLINFOW ti{};
        ti.cbSize = sizeof(ti);
        ti.hwnd = g_lvMod;
        ti.uId = (UINT_PTR)g_lvMod;
        ti.uFlags = TTF_SUBCLASS;
        static wchar_t emptyTip[] = L"";
        ti.lpszText = emptyTip;
        SendMessageW(g_tipMod, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }

    g_cmbModInst = CreateWindowExW(0, WC_COMBOBOXW, L"",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL,
                                   0, 0, 10, 200, page, (HMENU)(LONG_PTR)ID_CMB_MODINST, g_hInst, nullptr);
    SendMessageW(g_cmbModInst, WM_SETFONT, (WPARAM)g_font, TRUE);

    g_btnModInstall = Mk(page, L"BUTTON", T(L"安装模组到实例"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_MODINSTALL);
    g_btnModPack    = Mk(page, L"BUTTON", T(L"安装为整合包"),   WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_MODPACK);
    EnableWindow(g_btnModInstall, FALSE);
    EnableWindow(g_btnModPack, FALSE);

    g_prgMod = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE,
                               0, 0, 10, 16, page, (HMENU)(LONG_PTR)ID_PRG_MOD, g_hInst, nullptr);
    SendMessageW(g_prgMod, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

    g_lblModSt = Mk(page, L"STATIC", T(L"输入关键词后点「搜索」（国内镜像加速）"),
                    SS_LEFT | SS_ENDELLIPSIS, 0, ID_LBL_MODST);
}

static void BuildSettings(HWND page) {
    g_lblJava = Mk(page, L"STATIC", T(L"Java 路径："), SS_LEFT, 0, 0);
    g_edJava = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", g_cfg.javaPath.c_str(),
                               WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                               0, 0, 10, 10, page, (HMENU)(LONG_PTR)ID_ED_JAVA, g_hInst, nullptr);
    SendMessageW(g_edJava, WM_SETFONT, (WPARAM)g_font, TRUE);

    g_btnBrowse = Mk(page, L"BUTTON", T(L"浏览…"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_BROWSE);

    g_lblMsCid = Mk(page, L"STATIC", T(L"微软 client ID："), SS_LEFT, 0, 0);
    g_edMsClientId = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", g_cfg.msClientId.c_str(),
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                     0, 0, 10, 10, page, (HMENU)(LONG_PTR)ID_ED_MSCID, g_hInst, nullptr);
    SendMessageW(g_edMsClientId, WM_SETFONT, (WPARAM)g_font, TRUE);
    g_btnMsPublic = Mk(page, L"BUTTON", T(L"填入公开 ID"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_MS_PUBLIC);

    g_lblJvm = Mk(page, L"STATIC", T(L"JVM 参数："), SS_LEFT, 0, 0);
    g_edJvm = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", g_cfg.jvmArgs.c_str(),
                              WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                              0, 0, 10, 10, page, (HMENU)(LONG_PTR)ID_ED_JVM, g_hInst, nullptr);
    SendMessageW(g_edJvm, WM_SETFONT, (WPARAM)g_font, TRUE);

    g_btnSave  = Mk(page, L"BUTTON", T(L"保存设置"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_SAVE);
    g_btnCache = Mk(page, L"BUTTON", T(L"清理缓存"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_CACHE);
    g_chkDark  = Mk(page, L"BUTTON", T(L"深色主题"), WS_TABSTOP | BS_OWNERDRAW, 0, ID_CHK_DARK);
    g_btnUpNotes = Mk(page, L"BUTTON", T(L"更新说明"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_UPNOTES);
    g_btnSites    = Mk(page, L"BUTTON", T(L"必备网站"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_SITES);

    // 语言选择：两个名字各用本语言写（中文写「简体中文」，英文写 English），不做翻译
    g_lblLang = Mk(page, L"STATIC", T(L"界面语言："), SS_LEFT, 0, 0);
    g_cmbLang = CreateWindowExW(0, L"COMBOBOX", L"",
                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                                0, 0, 10, S(200), page, (HMENU)(LONG_PTR)ID_CMB_LANG, g_hInst, nullptr);
    if (g_cmbLang) {
        SendMessageW(g_cmbLang, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(g_cmbLang, CB_ADDSTRING, 0, (LPARAM)L"简体中文");
        SendMessageW(g_cmbLang, CB_ADDSTRING, 0, (LPARAM)L"English");
        SendMessageW(g_cmbLang, CB_SETCURSEL, rb::IsEnglish() ? 1 : 0, 0);
    }

    std::wstring about =
        T(L"数据目录：") + rb::DataDir() + T(L"\r\n实例目录：") + rb::InstancesDir() + T(L"\r\n版本缓存：") + rb::VersionsDir() + T(L"\r\n\r\n整个 rb-data 文件夹可以直接拷走，换电脑、换 U 盘都能接着用。\r\n程序本身不写注册表、不开机自启，删掉 RockBox.exe 就等于卸载。\r\n\r\n【微软正版登录：实验性功能，需自备 client ID】\r\n流程是通的，卡点在 client ID 从哪来：\r\n· 2023 年起，新注册的应用要先过 Minecraft 官方审核；\r\n· 2025 年起，个人微软账号已不能注册应用，得先有 Entra 目录，\r\n  而建目录（租户）需要验证信用卡。\r\nPCL / HMCL 开箱即用，是因为它们的 client ID 属于审核前注册的\r\n老应用（免审核）——这是时代差，不是技术差。\r\n点「填入公开 ID」会用 Prism 那套老应用 ID——不是你的，被封会一起失效。\r\n已有自己的 ID：粘上去 →「保存设置」，并确认「允许公共客户端流」为「是」。\r\n再到「账号」页点「微软登录」，去 microsoft.com/link 输 8 位代码。\r\n没有 ID 不必纠结：离线账号 / 皮肤站，单机、私服、换皮肤照常。");

    g_aboutStr = about;
    g_lblAbout = Mk(page, L"STATIC", about.c_str(), SS_LEFT, 0, ID_LBL_ABOUT);
}

static void BuildAccounts(HWND page) {
    const DWORD lvs = WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS;

    g_lvAcc = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", lvs,
                              0, 0, 10, 10, page, (HMENU)(LONG_PTR)ID_LV_ACC, g_hInst, nullptr);
    SendMessageW(g_lvAcc, WM_SETFONT, (WPARAM)g_font, TRUE);
    ListView_SetExtendedListViewStyle(g_lvAcc, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

    struct Col { const wchar_t* t; int w; };
    Col cols[] = {{T(L"玩家名"), 150}, {T(L"类型"), 90}, {T(L"认证服务器"), 180}, {T(L"默认"), 50}};
    for (int i = 0; i < 4; ++i) {
        LVCOLUMNW c{};
        c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        c.pszText = (LPWSTR)cols[i].t;
        c.cx = cols[i].w;
        c.iSubItem = i;
        ListView_InsertColumn(g_lvAcc, i, &c);
    }

    g_btnAccOff     = Mk(page, L"BUTTON", T(L"新建离线账号"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_ACC_OFF);
    g_btnAccMs      = Mk(page, L"BUTTON", T(L"微软登录"),     WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_ACC_MS);
    g_btnMsCopy     = Mk(page, L"BUTTON", T(L"复制登录代码"), WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_MS_COPY);
    EnableWindow(g_btnMsCopy, FALSE);
    g_btnAccSkin    = Mk(page, L"BUTTON", T(L"登录皮肤站"),   WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_ACC_SKIN);
    g_btnAccDefault = Mk(page, L"BUTTON", T(L"设为默认"),     WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_ACC_DEFAULT);
    g_btnAccDel     = Mk(page, L"BUTTON", T(L"删除账号"),     WS_TABSTOP | BS_PUSHBUTTON, 0, ID_BTN_ACC_DEL);

    g_lblAcc = Mk(page, L"STATIC", T(L"还没有账号"), SS_LEFT, 0, ID_LBL_ACC);
}

static void BuildUI(HWND h) {
    g_hTab = CreateWindowExW(0, WC_TABCONTROLW, L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPCHILDREN | TCS_HOTTRACK,
                             0, 0, 10, 10, h, (HMENU)(LONG_PTR)ID_TAB, g_hInst, nullptr);
    SendMessageW(g_hTab, WM_SETFONT, (WPARAM)g_font, TRUE);
    // 页签项左右留内边距：不设的话项宽只比字宽多一点，胶囊一画就贴边
    SendMessageW(g_hTab, TCM_SETPADDING, 0, MAKELPARAM(S(16), S(9)));
    SendMessageW(g_hTab, TCM_SETITEMSIZE, 0, MAKELPARAM(0, S(40)));

    TCITEMW ti{};
    ti.mask = TCIF_TEXT;
    ti.pszText = (LPWSTR)T(L"实例首页");   TabCtrl_InsertItem(g_hTab, 0, &ti);
    ti.pszText = (LPWSTR)T(L"下载中心");   TabCtrl_InsertItem(g_hTab, 1, &ti);
    ti.pszText = (LPWSTR)T(L"全局设置");   TabCtrl_InsertItem(g_hTab, 2, &ti);
    ti.pszText = (LPWSTR)T(L"账号");       TabCtrl_InsertItem(g_hTab, 3, &ti);

    for (int i = 0; i < 4; ++i) {
        g_hPage[i] = CreateWindowExW(0, L"RockBoxPage", L"",
                                     WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
                                     0, 0, 10, 10, g_hTab, nullptr, g_hInst, nullptr);
        if (g_font) SendMessageW(g_hPage[i], WM_SETFONT, (WPARAM)g_font, TRUE);
    }

    BuildHome(g_hPage[0]);
    BuildDownload(g_hPage[1]);
    BuildSettings(g_hPage[2]);
    BuildAccounts(g_hPage[3]);
    BuildMods(g_hPage[1]);          // 模组 / 整合包控件挂在下载中心页上
    ApplyDownloadMode(5);           // 默认「全部类别」：一进来点搜索就能看到模组/整合包/资源包/光影

    ShowPage(0);
    RefreshInstances();
    RefreshAccounts();

    if (g_initTab >= 0 && g_initTab < 4) {
        TabCtrl_SetCurSel(g_hTab, g_initTab);
        ShowPage(g_initTab);
    }
    if (g_initDlType >= 0) ApplyDownloadMode(g_initDlType);
    ApplyTheme();                  // 按配置里的 theme 把深色/浅色刷上去

    HWND combos[] = {g_cmbDlType, g_cmbMirror, g_cmbLoader, g_cmbModLoader, g_cmbModInst, g_cmbLang};
    for (HWND cb : combos) {
        if (!cb) continue;
        SendMessageW(cb, CB_SETITEMHEIGHT, 0, S(24));
        SendMessageW(cb, CB_SETITEMHEIGHT, (WPARAM)-1, S(24));
        DarkenComboFrame(cb);
    }
}

static LRESULT CALLBACK MainWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        BuildUI(h);
        return 0;

    case WM_SIZE:
        LayoutAll();
        return 0;

    case WM_ERASEBKGND: {
        if (g_dark) {
            RECT rc; GetClientRect(h, &rc);
            FillRect((HDC)wp, &rc, g_brBg ? g_brBg : (HBRUSH)GetStockObject(BLACK_BRUSH));
            return 1;
        }
        break;
    }

    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lp;
        if (d && d->CtlType == ODT_BUTTON) { DrawPushButton(d); return TRUE; }
        if (d && d->CtlType == ODT_COMBOBOX) { DrawComboItem(d); return TRUE; }
        break;
    }

    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORBTN: {
        if (g_dark) {
            HDC dc = (HDC)wp;
            SetBkMode(dc, OPAQUE);
            SetBkColor(dc, CLR_BG);
            SetTextColor(dc, CLR_TEXT);
            return (LRESULT)(g_brBg ? g_brBg : GetStockObject(BLACK_BRUSH));
        }
        break;
    }

    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        mm->ptMinTrackSize.x = S(820);
        mm->ptMinTrackSize.y = S(560);
        return 0;
    }

    case WM_NOTIFY: {
        LPNMHDR nh = (LPNMHDR)lp;
        if (nh && nh->hwndFrom == g_hTab && nh->code == TCN_SELCHANGE) {
            ShowPage(TabCtrl_GetCurSel(g_hTab));
            return 0;
        }
        break;
    }

    case WM_COMMAND:
        OnCommand(wp, lp);
        return 0;

    case WM_APP_LANG_CHANGED:
        RebuildUiForLanguage();
        return 0;

    case WM_APP_FETCH_DONE:
        OnFetchDone();
        return 0;

    case WM_APP_MOD_SEARCH:
        OnModSearchDone();
        return 0;

    case WM_APP_MOD_INSTALL:
        OnModInstallDone();
        return 0;

    case WM_APP_MS_CODE:
        OnMsCode((MsCodeMsg*)lp);
        return 0;

    case WM_APP_MS_DONE:
        OnMsDone((MsDoneMsg*)lp);
        return 0;

    case WM_TIMER:
        if (wp == TIMER_HDR_REPAINT) {
            KillTimer(g_hMain, TIMER_HDR_REPAINT);
            InvalidateListViewHeader(g_lvInst);
            InvalidateListViewHeader(g_lvMod);
            InvalidateListViewHeader(g_lvAcc);
            return 0;
        }
        if (wp == TIMER_MOD_PROGRESS) {
            ModEnsureCs();
            EnterCriticalSection(&g_modCs);
            std::wstring note = g_modNote;
            LeaveCriticalSection(&g_modCs);
            SendMessageW(g_prgMod, PBM_SETPOS, (WPARAM)InterlockedCompareExchange(&g_modPct, 0, 0), 0);
            if (!note.empty()) ModSetStatus(note);
            return 0;
        }
        break;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// ============================================================
// 入口
// ============================================================
int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int) {
    g_hInst = hInstance;

    // 自替换助手模式：不建界面，只等父进程退出 → 换文件 → 重启
    {
        int argc = 0;
        wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argv && rb::IsUpdateHelperMode(argc, argv)) {
            int rc = rb::RunUpdateHelper(argc, argv);
            LocalFree(argv);
            return rc;
        }
        if (argv) LocalFree(argv);
    }

    {
        const wchar_t* cmd = GetCommandLineW();
        const wchar_t* q = wcsstr(cmd, L"--tab=");
        if (q) g_initTab = _wtoi(q + 6);
        q = wcsstr(cmd, L"--dltype=");
        if (q) g_initDlType = _wtoi(q + 9);
        if (wcsstr(cmd, L"--no-update-popup")) g_noUpdatePopup = true;
    }

    // 上次自更新留下的 RockBox.exe.old：换文件助手删不掉时（文件仍被短暂占用），
    // 让新进程启动时再清一次，别让它一直躺在目录里。
    {
        wchar_t me[MAX_PATH]{};
        if (GetModuleFileNameW(nullptr, me, MAX_PATH)) {
            std::wstring bak = std::wstring(me) + L".old";
            if (GetFileAttributesW(bak.c_str()) != INVALID_FILE_ATTRIBUTES)
                DeleteFileW(bak.c_str());
        }
    }

    rb::EnsureDir(rb::DataDir());
    rb::EnsureDir(rb::InstancesDir());
    rb::EnsureDir(rb::VersionsDir());
    rb::EnsureDir(rb::CacheDir());
    g_cfg.Load();
    g_dark = (g_cfg.theme == L"dark");
    g_noticeOpen = (g_cfg.noticeOpen == L"1");
    rb::SetMirrorBase(g_cfg.sourceBase);   // 沿用上次实测可用的源
    rb::SetLang(g_cfg.lang == L"en" ? rb::Lang::En : rb::Lang::Zh);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_TAB_CLASSES | ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    // 先把系统 DPI 量出来，后面所有 S() 都靠它；字体也在这一步按 DPI 定高
    {
        HDC sc = GetDC(nullptr);
        if (sc) {
            int d = GetDeviceCaps(sc, LOGPIXELSY);
            ReleaseDC(nullptr, sc);
            if (d >= 72 && d <= 480) g_dpi = d;
        }
    }

    g_font = PickUiFont();
    {
        LOGFONTW lf{};
        if (g_font && GetObjectW(g_font, sizeof(lf), &lf)) {
            lf.lfWeight = FW_SEMIBOLD;
            g_fontBold = CreateFontIndirectW(&lf);
        }
    }
    if (!g_font) g_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    {
        LOGFONTW lf{};
        if (GetObjectW(g_font, sizeof(lf), &lf)) {
            lf.lfHeight = -S(14);
            g_fontNote14 = CreateFontIndirectW(&lf);
            lf.lfHeight = -S(12);
            g_fontNote12 = CreateFontIndirectW(&lf);
        }
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"RockBoxMain";
    // 用自己的图标（资源 id 1），取大/小两号；资源缺失时退回系统默认
    wc.hIcon = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON),
                                 LR_DEFAULTCOLOR);
    if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hIconSm = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                   LR_DEFAULTCOLOR);
    if (!wc.hIconSm) wc.hIconSm = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassExW(&wc);

    WNDCLASSEXW pc{};
    pc.cbSize = sizeof(pc);
    pc.lpfnWndProc = PageProc;
    pc.hInstance = hInstance;
    pc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    pc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    pc.lpszClassName = L"RockBoxPage";
    RegisterClassExW(&pc);

    WNDCLASSEXW nc{};
    nc.cbSize = sizeof(nc);
    nc.lpfnWndProc = NoticeProc;
    nc.hInstance = hInstance;
    nc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    nc.hbrBackground = nullptr;   // 自己画底和描边
    nc.lpszClassName = L"RockBoxNotice";
    RegisterClassExW(&nc);

    WNDCLASSEXW dc{};
    dc.cbSize = sizeof(dc);
    dc.lpfnWndProc = PromptProc;
    dc.hInstance = hInstance;
    dc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    dc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    dc.lpszClassName = L"RockBoxDlg";
    RegisterClassExW(&dc);

    WNDCLASSEXW uc{};
    uc.cbSize = sizeof(uc);
    uc.lpfnWndProc = UpdDlgProc;
    uc.hInstance = hInstance;
    uc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    uc.hIcon = wc.hIcon;
    uc.hbrBackground = nullptr;   // 自己按主题铺底
    uc.lpszClassName = L"RockBoxUpd";
    RegisterClassExW(&uc);

    WNDCLASSEXW sc{};
    sc.cbSize = sizeof(sc);
    sc.lpfnWndProc = SitesDlgProc;
    sc.hInstance = hInstance;
    sc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    sc.hIcon = wc.hIcon;
    sc.hbrBackground = nullptr;   // 自己按主题铺底
    sc.lpszClassName = L"RockBoxSites";
    RegisterClassExW(&sc);

    int w = S(960), hgt = S(620);
    // 缩放后窗口等比变大，小屏幕上别开得比工作区还大
    RECT wa{};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0)) {
        int aw = wa.right - wa.left, ah = wa.bottom - wa.top;
        if (aw > 0 && w > aw - S(16)) w = aw - S(16);
        if (ah > 0 && hgt > ah - S(16)) hgt = ah - S(16);
        if (w < S(820)) w = S(820);
        if (hgt < S(560)) hgt = S(560);
    }
    RECT wr = {0, 0, w, hgt};
    AdjustWindowRectEx(&wr, WS_OVERLAPPEDWINDOW, FALSE, 0);

    std::wstring winTitle = std::wstring(TitleText()) + L"  " + APP_VER;
    g_hMain = CreateWindowExW(0, L"RockBoxMain",
                              winTitle.c_str(),
                              WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                              CW_USEDEFAULT, CW_USEDEFAULT,
                              wr.right - wr.left, wr.bottom - wr.top,
                              nullptr, nullptr, hInstance, nullptr);
    if (!g_hMain) return 1;

    ShowWindow(g_hMain, SW_SHOW);
    UpdateWindow(g_hMain);

    // 只有内置清单里确实有更高版本时才弹提示，同版本/更新后不再每次启动都挡一下；
    // 想看更新内容可以到「全局设置」页点「更新说明」。
    // 点了「安装更新」并成功交给助手替换，就退出让助手换文件
    if (!g_noUpdatePopup && rb::CompareVersion(rb::BuiltinUpdate().version, APP_VER) > 0) {
        if (ShowUpdateDialog(g_hMain, APP_VER)) {
            DestroyWindow(g_hMain);
            return 0;
        }
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (g_font) DeleteObject(g_font);
    if (g_fontBold) DeleteObject(g_fontBold);
    if (g_fontNote14) DeleteObject(g_fontNote14);
    if (g_fontNote12) DeleteObject(g_fontNote12);
    return (int)msg.wParam;
}
