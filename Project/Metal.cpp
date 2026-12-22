#include "Metal.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace metal {

namespace {

int currentDpi = 96;
HFONT plainFont = NULL, boldFont = NULL;
HWND hovered = NULL;
WNDPROC originalButtonProc = NULL, originalEditProc = NULL;

template <class F> F systemFunction(const wchar_t* dll, const char* name) {
    FARPROC p = GetProcAddress(GetModuleHandleW(dll), name);
    F f;
    static_assert(sizeof f == sizeof p, "function pointer size");
    memcpy(&f, &p, sizeof f);
    return f;
}

HFONT makeFont(bool bold) {
    return CreateFontW(-scale(12), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                       L"Arial");
}

RECT inset(RECT r, int d) {
    InflateRect(&r, -d, -d);
    return r;
}

COLORREF mix(COLORREF a, COLORREF b, double t) {
    auto channel = [t](int x, int y) { return (int)(x + (y - x) * t + 0.5); };
    return RGB(channel(GetRValue(a), GetRValue(b)), channel(GetGValue(a), GetGValue(b)),
               channel(GetBValue(a), GetBValue(b)));
}

void drawButton(const DRAWITEMSTRUCT& d) {
    wchar_t label[64];
    GetWindowTextW(d.hwndItem, label, 64);
    const bool pressed = d.itemState & ODS_SELECTED;
    const RECT& r = d.rcItem;
    const int t = line();
    if (pressed) {
        fill(d.hDC, r, BORDER);
        RECT in = {r.left + 2 * t, r.top + 2 * t, r.right - t, r.bottom - t};
        fill(d.hDC, in, SELECTION);
    } else {
        gradient(d.hDC, r, true);
        if (GetWindowLongPtrW(d.hwndItem, GWLP_USERDATA)) {     // default button
            frame(d.hDC, r, BORDER);
            frame(d.hDC, inset(r, t), BORDER);
        } else if (hovered == d.hwndItem) {
            frame(d.hDC, r, SELECTION);
            frame(d.hDC, inset(r, t), BORDER);
            frame(d.hDC, inset(r, 2 * t), SELECTION);
        } else {
            frame(d.hDC, r, BORDER);
        }
    }
    text(d.hDC, label, r, 18, true, CENTER);
    if (d.itemState & ODS_FOCUS) {
        int w = textWidth(d.hDC, label, true);
        int x = (r.left + r.right - w) / 2;
        RECT f = {x - t, r.top + scale(5) - t, x + w + t, r.top + scale(21) + t};
        frame(d.hDC, f, FOCUS);
    }
}

LRESULT CALLBACK buttonProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
        case WM_LBUTTONDBLCLK:      // two quick clicks are two clicks
            msg = WM_LBUTTONDOWN;
            break;
        case WM_MOUSEMOVE:
            if (hovered != h) {
                HWND old = hovered;
                hovered = h;
                if (old) InvalidateRect(old, NULL, FALSE);
                InvalidateRect(h, NULL, FALSE);
                TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
                TrackMouseEvent(&t);
            }
            break;
        case WM_MOUSELEAVE:
        case WM_DESTROY:
            if (hovered == h) hovered = NULL;
            InvalidateRect(h, NULL, FALSE);
            break;
    }
    return CallWindowProcW(originalButtonProc, h, msg, w, l);
}

// Pasted line breaks become spaces, as in JTextField.
void pasteSingleLine(HWND edit) {
    if (!OpenClipboard(edit)) return;
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* p = (const wchar_t*)GlobalLock(data)) {
            std::wstring s;
            for (; *p; p++)
                if (*p != L'\r') s += *p == L'\n' ? L' ' : *p;
            GlobalUnlock(data);
            SendMessageW(edit, EM_REPLACESEL, TRUE, (LPARAM)s.c_str());
        }
    }
    CloseClipboard();
}

LRESULT CALLBACK editProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
        case WM_GETDLGCODE:         // moving into a field with Tab does not select its text
            return CallWindowProcW(originalEditProc, h, msg, w, l) & ~DLGC_HASSETSEL;
        case WM_PASTE:
            pasteSingleLine(h);
            return 0;
        case WM_CHAR:
            if (w == 1) {           // Ctrl+A
                SendMessageW(h, EM_SETSEL, 0, -1);
                return 0;
            }
            if (w == 0x7F) {        // Ctrl+Backspace deletes the word before the caret
                DWORD from, to;
                SendMessageW(h, EM_GETSEL, (WPARAM)&from, (LPARAM)&to);
                if (from == to) {
                    std::wstring s(GetWindowTextLengthW(h) + 1, L'\0');
                    GetWindowTextW(h, &s[0], (int)s.size());
                    while (from > 0 && iswspace(s[from - 1])) from--;
                    while (from > 0 && !iswspace(s[from - 1])) from--;
                    SendMessageW(h, EM_SETSEL, from, to);
                }
                SendMessageW(h, EM_REPLACESEL, TRUE, (LPARAM)L"");
                return 0;
            }
            break;
    }
    return CallWindowProcW(originalEditProc, h, msg, w, l);
}

// The round information icon, anti-aliased by sampling each device pixel 4 x 4 times.
void drawInfoIcon(HDC dc, int left, int top) {
    const int size = scale(32), n = 4;
    for (int py = 0; py < size; py++) {
        for (int px = 0; px < size; px++) {
            double rgb[3] = {0, 0, 0};
            for (int s = 0; s < n * n; s++) {
                double x = (px + (s % n + 0.5) / n) * 32 / size, y = (py + (s / n + 0.5) / n) * 32 / size;
                double d = std::sqrt((x - 14) * (x - 14) + (y - 13) * (y - 13));
                double shadow = std::sqrt((x - 16) * (x - 16) + (y - 16) * (y - 16));
                COLORREF c;
                if (d > 13)
                    c = mix(BACKGROUND, RGB(0, 0, 0), 0.38 * std::min(1.0, std::max(0.0, (15 - shadow) / 5)));
                else if (d > 12 || (x > 12 && x < 16 && ((y > 5 && y < 8) || (y > 9 && y < 20))))
                    c = RGB(102, 102, 153);
                else if (x > 11 && x < 17 && y > 4 && y < 21)
                    c = RGB(238, 238, 255);
                else
                    c = RGB(204, 204, 255);
                rgb[0] += GetRValue(c); rgb[1] += GetGValue(c); rgb[2] += GetBValue(c);
            }
            SetPixelV(dc, left + px, top + py,
                      RGB((int)(rgb[0] / (n * n)), (int)(rgb[1] / (n * n)), (int)(rgb[2] / (n * n))));
        }
    }
}

class MessageBoxWindow : public Window {
    std::wstring message;
    bool open = true;

    void paint(HDC dc, const RECT& r) override {
        fill(dc, r, BACKGROUND);
        drawInfoIcon(dc, scale(10), scale(11));
        RECT t = toDevice({57, 18, 195, 16});
        text(dc, message, t, 12, true, LEFT);
    }
    LRESULT handle(UINT msg, WPARAM w, LPARAM l) override {
        if (msg == WM_CLOSE || (msg == WM_COMMAND && (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL))) {
            open = false;
            return 0;
        }
        if (msg == DM_GETDEFID) return MAKELRESULT(IDOK, DC_HASDEFID);
        return Window::handle(msg, w, l);
    }

public:
    explicit MessageBoxWindow(const wchar_t* m) : message(m) {}

    void show(HWND over) {
        HWND owner = GetAncestor(over, GA_ROOT);
        const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU, ex = WS_EX_DLGMODALFRAME;
        RECT r = {0, 0, scale(262), scale(90)}, base;
        AdjustWindowRectEx(&r, style, FALSE, ex);
        GetWindowRect(over, &base);
        const int w = r.right - r.left, h = r.bottom - r.top;
        MONITORINFO mi;
        mi.cbSize = sizeof mi;
        GetMonitorInfoW(MonitorFromWindow(over, MONITOR_DEFAULTTONEAREST), &mi);
        int x = std::max(mi.rcWork.left, std::min(mi.rcWork.right - w, (base.left + base.right - w) / 2));
        int y = std::max(mi.rcWork.top, std::min(mi.rcWork.bottom - h, (base.top + base.bottom - h) / 2));
        RECT at = {x, y, x + w, y + h};
        create(L"Message", style, ex, at, owner);
        HWND ok = createButton(hwnd, IDOK, L"OK", true);
        place(ok, {111, 51, 39, 26});

        HWND focus = GetFocus();
        EnableWindow(owner, FALSE);
        ShowWindow(hwnd, SW_SHOW);
        SetFocus(ok);
        MSG msg;
        while (open) {
            int got = GetMessageW(&msg, NULL, 0, 0);
            if (got <= 0) {
                PostQuitMessage((int)msg.wParam);
                break;
            }
            dispatch(hwnd, msg);
        }
        EnableWindow(owner, TRUE);      // before the dialog goes away, so the owner is activated again
        DestroyWindow(hwnd);
        SetFocus(focus);
    }
};

} // namespace

// ---------------------------------------------------------------- scaling

void init() {
    // Per-monitor awareness (Windows 10) with a fallback for older systems.
    typedef BOOL(WINAPI * SetContext)(HANDLE);
    SetContext set = systemFunction<SetContext>(L"user32.dll", "SetProcessDpiAwarenessContext");
    if (!set || !set((HANDLE)-4)) {
        typedef BOOL(WINAPI * SetAware)();
        if (SetAware aware = systemFunction<SetAware>(L"user32.dll", "SetProcessDPIAware")) aware();
    }
    HDC dc = GetDC(NULL);
    setDpi(GetDeviceCaps(dc, LOGPIXELSX));
    ReleaseDC(NULL, dc);
}

void setDpi(int dpi) {
    currentDpi = dpi;
    HFONT oldPlain = plainFont, oldBold = boldFont;
    plainFont = makeFont(false);
    boldFont = makeFont(true);
    if (oldPlain) DeleteObject(oldPlain);
    if (oldBold) DeleteObject(oldBold);
}

int dpiOf(HWND window) {
    typedef UINT(WINAPI * GetDpi)(HWND);
    static GetDpi get = systemFunction<GetDpi>(L"user32.dll", "GetDpiForWindow");
    return get ? (int)get(window) : currentDpi;
}

int scale(int v) { return (int)std::floor(v * currentDpi / 96.0 + 0.5); }
int unscale(int v) { return (int)std::floor(v * 96.0 / currentDpi); }
int line() { return std::max(1, currentDpi / 96); }
RECT toDevice(const Box& b) {
    RECT r = {scale(b.x), scale(b.y), scale(b.x + b.w), scale(b.y + b.h)};
    return r;
}

// ---------------------------------------------------------------- drawing

void fill(HDC dc, const RECT& r, COLORREF c) {
    if (r.right <= r.left || r.bottom <= r.top) return;
    SetBkColor(dc, c);
    ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &r, NULL, 0, NULL);
}

void frame(HDC dc, const RECT& r, COLORREF c) {
    const int t = line();
    fill(dc, {r.left, r.top, r.right, r.top + t}, c);
    fill(dc, {r.left, r.bottom - t, r.right, r.bottom}, c);
    fill(dc, {r.left, r.top, r.left + t, r.bottom}, c);
    fill(dc, {r.right - t, r.top, r.right, r.bottom}, c);
}

void etchedFrame(HDC dc, RECT r) {
    const int t = line();
    fill(dc, {r.left + t, r.bottom - t, r.right, r.bottom}, WHITE);
    fill(dc, {r.right - t, r.top + t, r.right, r.bottom}, WHITE);
    r.right -= t;
    r.bottom -= t;
    frame(dc, r, BORDER);
}

void gradient(HDC dc, const RECT& r, bool vertical) {
    const COLORREF light = RGB(221, 232, 243);
    const int n = vertical ? r.bottom - r.top : r.right - r.left;
    const int part = std::max(1, (int)(n * 0.3));
    for (int i = 0; i < n; i++) {
        COLORREF c = i < part       ? mix(light, WHITE, (double)i / part)
                     : i < 2 * part ? mix(WHITE, light, (double)(i - part) / part)
                                    : mix(light, SELECTION, (double)(i - 2 * part) / (n - 2 * part));
        RECT s = vertical ? RECT{r.left, r.top + i, r.right, r.top + i + 1}
                          : RECT{r.left + i, r.top, r.left + i + 1, r.bottom};
        fill(dc, s, c);
    }
}

int textWidth(HDC dc, const std::wstring& s, bool bold) {
    SIZE size = {0, 0};
    HGDIOBJ old = SelectObject(dc, bold ? boldFont : plainFont);
    GetTextExtentPoint32W(dc, s.data(), (int)s.size(), &size);
    SelectObject(dc, old);
    return size.cx;
}

int labelWidth(const std::wstring& s, bool bold) {
    HDC dc = GetDC(NULL);
    const int w = textWidth(dc, s, bold);
    ReleaseDC(NULL, dc);
    return (int)std::floor(w * 96.0 / currentDpi + 0.5);
}
SIZE buttonSize(const std::wstring& s) { return SIZE{labelWidth(s) + 34, 26}; }
SIZE fieldSize(int columns) { return SIZE{columns * labelWidth(L"m", false) + 4, 20}; }

void text(HDC dc, const std::wstring& s, const RECT& r, int baseline, bool bold, Align align) {
    const int room = r.right - r.left;
    if (s.empty() || room <= 0) return;
    HGDIOBJ old = SelectObject(dc, bold ? boldFont : plainFont);
    std::wstring shortened;
    const std::wstring* shown = &s;
    SIZE size;
    GetTextExtentPoint32W(dc, s.data(), (int)std::min<size_t>(s.size(), 8192), &size);
    if (size.cx > room) {
        SIZE dots;
        GetTextExtentPoint32W(dc, L"...", 3, &dots);
        int fit = 0;
        GetTextExtentExPointW(dc, s.data(), (int)std::min<size_t>(s.size(), 8192), std::max(0, room - (int)dots.cx),
                              &fit, NULL, &size);
        shortened = s.substr(0, fit) + L"...";
        shown = &shortened;
        GetTextExtentPoint32W(dc, shown->data(), (int)shown->size(), &size);
    }
    int x = r.left + (align == CENTER ? std::max(0, (room - (int)size.cx) / 2) : 0);
    SetTextColor(dc, TEXT);
    SetBkMode(dc, TRANSPARENT);
    UINT oldAlign = SetTextAlign(dc, TA_BASELINE | TA_LEFT);
    ExtTextOutW(dc, x, r.top + scale(baseline), ETO_CLIPPED, &r, shown->data(), (UINT)shown->size(), NULL);
    SetTextAlign(dc, oldAlign);
    SelectObject(dc, old);
}

std::vector<Box> flowLayout(const std::vector<SIZE>& sizes, int width) {
    const int gap = 5, room = width - 2 * gap;
    std::vector<Box> out;
    int y = gap;
    for (size_t i = 0; i < sizes.size();) {
        int rowWidth = 0, rowHeight = 0;
        size_t end = i;
        while (end < sizes.size() && (rowWidth == 0 || rowWidth + sizes[end].cx <= room)) {
            rowWidth += (rowWidth ? gap : 0) + sizes[end].cx;
            rowHeight = std::max(rowHeight, (int)sizes[end].cy);
            end++;
        }
        int x = gap + (room - rowWidth) / 2;
        for (; i < end; i++) {
            out.push_back({x, y + (rowHeight - (int)sizes[i].cy) / 2, (int)sizes[i].cx, (int)sizes[i].cy});
            x += sizes[i].cx + gap;
        }
        y += rowHeight + gap;
    }
    return out;
}

// ---------------------------------------------------------------- windows

HWND Window::create(const wchar_t* title, DWORD style, DWORD exStyle, const RECT& r, HWND parent, int id) {
    static const wchar_t* const CLASS = L"OpenShelfWindow";
    static bool registered = false;
    HINSTANCE instance = GetModuleHandleW(NULL);
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = proc;
        wc.hInstance = instance;
        wc.hIcon = LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = CLASS;
        RegisterClassExW(&wc);
        registered = true;
    }
    return CreateWindowExW(exStyle, CLASS, title, style | WS_CLIPCHILDREN, r.left, r.top, r.right - r.left,
                           r.bottom - r.top, parent, (HMENU)(INT_PTR)id, instance, this);
}

LRESULT CALLBACK Window::proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    Window* self = (Window*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        self = (Window*)((CREATESTRUCTW*)l)->lpCreateParams;
        self->hwnd = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
    }
    return self ? self->handle(msg, w, l) : DefWindowProcW(h, msg, w, l);
}

LRESULT Window::handle(UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            layout();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_DRAWITEM:
            drawButton(*(const DRAWITEMSTRUCT*)l);
            return TRUE;
        case WM_CTLCOLOREDIT:
            SetTextColor((HDC)w, TEXT);
            SetBkColor((HDC)w, WHITE);
            return (LRESULT)GetStockObject(WHITE_BRUSH);
        case WM_PRINTCLIENT:
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = msg == WM_PAINT ? BeginPaint(hwnd, &ps) : (HDC)w;
            RECT r;
            GetClientRect(hwnd, &r);
            HDC memory = CreateCompatibleDC(dc);
            HBITMAP bitmap = CreateCompatibleBitmap(dc, std::max(1L, r.right), std::max(1L, r.bottom));
            HGDIOBJ old = SelectObject(memory, bitmap);
            paint(memory, r);
            BitBlt(dc, 0, 0, r.right, r.bottom, memory, 0, 0, SRCCOPY);
            SelectObject(memory, old);
            DeleteObject(bitmap);
            DeleteDC(memory);
            if (msg == WM_PAINT) EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, w, l);
}

// ---------------------------------------------------------------- controls

HWND createButton(HWND parent, int id, const wchar_t* label, bool isDefault) {
    HWND h = CreateWindowExW(0, L"BUTTON", label, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP | BS_OWNERDRAW,
                             0, 0, 0, 0, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SetWindowLongPtrW(h, GWLP_USERDATA, isDefault);
    originalButtonProc = (WNDPROC)SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)buttonProc);
    return h;
}

void place(HWND control, const Box& b) {
    RECT r = toDevice(b);
    MoveWindow(control, r.left, r.top, r.right - r.left, r.bottom - r.top, TRUE);
}

void TextField::create(HWND parent, int id) {
    edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP | ES_AUTOHSCROLL,
                           0, 0, 0, 0, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    originalEditProc = (WNDPROC)SetWindowLongPtrW(edit, GWLP_WNDPROC, (LONG_PTR)editProc);
    SendMessageW(edit, EM_SETLIMITTEXT, 0, 0);
}

void TextField::setBounds(const Box& b) {
    box = b;
    SendMessageW(edit, WM_SETFONT, (WPARAM)plainFont, TRUE);
    SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    RECT r = toDevice(b);
    const int side = scale(2), top = scale(3), bottom = scale(2);
    MoveWindow(edit, r.left + side, r.top + top, std::max(0L, r.right - r.left - 2 * side),
               std::max(0L, r.bottom - r.top - top - bottom), TRUE);
}

void TextField::paint(HDC dc) const {
    if (box.w <= 0 || box.h <= 0) return;
    RECT r = toDevice(box);
    fill(dc, r, WHITE);
    etchedFrame(dc, r);
}

std::wstring TextField::getText() const {
    std::wstring s(GetWindowTextLengthW(edit) + 1, L'\0');
    s.resize(GetWindowTextW(edit, &s[0], (int)s.size()));
    return s;
}

void showMessage(HWND over, const wchar_t* message) { MessageBoxWindow(message).show(over); }

void dispatch(HWND top, MSG& msg) {
    if (!IsDialogMessageW(top, &msg)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

} // namespace metal
