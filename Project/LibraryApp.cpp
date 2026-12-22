#include "Library.h"
#include "ManagePanel.h"
#include "Metal.h"
#include "ViewPanel.h"
#include <cstdio>
#include <memory>

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

using namespace metal;

namespace {

const int STRIP = 25;       // height of the tab row including the line below it

// The row of tabs. It can take the keyboard focus; the arrow keys then switch tabs.
class TabStrip : public Window {
    struct Tab { const wchar_t* title; int left, right; };
    Tab tabs[2] = {{L"View/Search", 2, 0}, {L"Manage", 0, 0}};
    int current = 0;

    static void outline(HDC dc, const Tab& tab, int inset, COLORREF c) {
        const int t = line(), d = inset * t;
        const int l = scale(tab.left) + d, r = scale(tab.right), top = scale(2) + d;
        const int bottom = scale(21) + t, cut = scale(6);
        fill(dc, {l + cut, top, r + (inset ? 0 : t), top + t}, c);
        fill(dc, {l, top + cut, l + t, bottom}, c);
        if (!inset) fill(dc, {r, top, r + t, bottom}, c);
        for (int i = 0; i < cut; i++) fill(dc, {l + i, top + cut - i, l + i + t, top + cut - i + t}, c);
    }

protected:
    void layout() override {
        tabs[0].right = tabs[1].left = 2 + labelWidth(tabs[0].title) + 21;
        tabs[1].right = tabs[1].left + labelWidth(tabs[1].title) + 20;
    }

    void paint(HDC dc, const RECT& r) override {
        const int t = line(), base = scale(21);
        fill(dc, r, BACKGROUND);
        for (int i = 0; i < 2; i++)
            if (i != current) outline(dc, tabs[i], 0, BORDER);
        // Top edge of the page area.
        fill(dc, {0, base + t, r.right, r.bottom}, TAB_FILL);
        fill(dc, {0, base, r.right, base + t}, ACCENT);
        fill(dc, {t, base + t, r.right - t, base + 2 * t}, WHITE);
        fill(dc, {0, base, t, r.bottom}, ACCENT);
        fill(dc, {r.right - t, base + t, r.right, r.bottom}, BORDER);

        // The selected tab is open towards the page.
        const Tab& s = tabs[current];
        const int left = scale(s.left), right = scale(s.right), top = scale(2), cut = scale(6);
        for (int y = top; y < base + 2 * t; y++) {
            int in = y < top + cut ? top + cut - y : 0;
            fill(dc, {left + in, y, right, y + 1}, TAB_FILL);
        }
        outline(dc, s, 0, ACCENT);
        outline(dc, s, 1, WHITE);
        if (GetFocus() == hwnd) {
            const int l = left + 2 * t, tp = top + 2 * t, b = scale(20);
            fill(dc, {l + cut, tp, right, tp + t}, ACCENT);
            fill(dc, {right - t, tp, right, b}, ACCENT);
            fill(dc, {l, b - t, right, b}, ACCENT);
            fill(dc, {l, tp + cut, l + t, b}, ACCENT);
            for (int i = 0; i < cut; i++) fill(dc, {l + i, tp + cut - i, l + i + t, tp + cut - i + t}, ACCENT);
        }
        for (const Tab& tab : tabs) {
            RECT label = {scale(tab.left + 10), 0, scale(tab.right) + t, base};
            text(dc, tab.title, label, 16, true, LEFT);
        }
    }

    LRESULT handle(UINT msg, WPARAM w, LPARAM l) override {
        switch (msg) {
            case WM_GETDLGCODE:
                return DLGC_WANTARROWS;
            case WM_SETFOCUS:
            case WM_KILLFOCUS:
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            case WM_KEYDOWN:
                if (w == VK_LEFT || w == VK_RIGHT) onSelect(1 - current);
                return 0;
            case WM_LBUTTONDOWN: {
                const int x = unscale(GET_X_LPARAM(l)), y = unscale(GET_Y_LPARAM(l));
                for (int i = 0; i < 2; i++) {
                    if (x < tabs[i].left || x >= tabs[i].right + i || y < 2 || y >= 21) continue;
                    if (i == current) SetFocus(hwnd);
                    else onSelect(i);
                    break;
                }
                return 0;
            }
        }
        return Window::handle(msg, w, l);
    }

public:
    std::function<void(int)> onSelect;

    explicit TabStrip(HWND parent) {
        create(L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP, 0, RECT{0, 0, 0, 0}, parent);
    }
    int selected() const { return current; }
    void setSelected(int i) {
        current = i;
        InvalidateRect(hwnd, NULL, FALSE);
    }
};

class MainFrame : public Window {
    Library lib;
    std::unique_ptr<TabStrip> tabs;
    std::unique_ptr<ViewPanel> viewPanel;
    std::unique_ptr<ManagePanel> managePanel;
    HWND lastFocus = NULL;

    HWND page(int i) const { return i ? managePanel->window() : viewPanel->window(); }

    void select(int i) {
        const HWND old = page(tabs->selected()), shown = page(i);
        const bool moveFocus = IsChild(old, GetFocus()) != 0;
        tabs->setSelected(i);
        if (i == 0) viewPanel->refresh();       // refresh the list when its tab is selected
        ShowWindow(shown, SW_SHOW);
        if (moveFocus) SetFocus(GetNextDlgTabItem(shown, NULL, FALSE));
        ShowWindow(old, SW_HIDE);
    }

protected:
    void layout() override {
        if (!managePanel) return;
        RECT r;
        GetClientRect(hwnd, &r);
        const int left = scale(2), top = scale(STRIP), edge = scale(3);
        MoveWindow(tabs->window(), 0, 0, r.right, top, TRUE);
        for (int i = 0; i < 2; i++)
            MoveWindow(page(i), left, top, std::max(0L, r.right - left - edge), std::max(0L, r.bottom - top - edge),
                       TRUE);
    }

    void paint(HDC dc, const RECT& r) override {    // border around the page area
        const int t = line();
        fill(dc, r, TAB_FILL);
        fill(dc, {0, 0, t, r.bottom}, ACCENT);
        fill(dc, {r.right - t, 0, r.right, r.bottom}, BORDER);
        fill(dc, {0, r.bottom - t, r.right, r.bottom}, BORDER);
    }

    LRESULT handle(UINT msg, WPARAM w, LPARAM l) override {
        switch (msg) {
            case WM_ACTIVATE:
                if (LOWORD(w) == WA_INACTIVE) lastFocus = GetFocus();
                else if (IsWindowEnabled(hwnd) && lastFocus) SetFocus(lastFocus);
                return 0;
            case WM_DPICHANGED: {
                const RECT& r = *(const RECT*)l;
                setDpi(LOWORD(w));
                SetWindowPos(hwnd, NULL, r.left, r.top, r.right - r.left, r.bottom - r.top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
                relayout();
                for (Window* p : {(Window*)viewPanel.get(), (Window*)managePanel.get(), (Window*)tabs.get()})
                    p->relayout();
                return 0;
            }
            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;
        }
        return Window::handle(msg, w, l);
    }

public:
    void show(int cmd) {
        // 700 x 500 including the window frame, centred on the primary screen.
        const int w = scale(700), h = scale(500);
        const int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
        create(L"Library Management", WS_OVERLAPPEDWINDOW, WS_EX_CONTROLPARENT, RECT{x, y, x + w, y + h}, NULL);
        tabs.reset(new TabStrip(hwnd));
        viewPanel.reset(new ViewPanel(lib, hwnd));
        managePanel.reset(new ManagePanel(lib, *viewPanel, hwnd));
        tabs->onSelect = [this](int i) { select(i); };
        layout();
        ShowWindow(viewPanel->window(), SW_SHOW);
        lastFocus = tabs->window();
        ShowWindow(hwnd, cmd);
    }

    // Ctrl+PageUp / Ctrl+PageDown switch tabs from anywhere except inside the table.
    bool switchTab(const MSG& msg) {
        if (msg.message != WM_KEYDOWN || (msg.wParam != VK_PRIOR && msg.wParam != VK_NEXT)) return false;
        if (GetKeyState(VK_CONTROL) >= 0 || !IsChild(hwnd, msg.hwnd)) return false;
        if (SendMessageW(msg.hwnd, WM_GETDLGCODE, 0, 0) == DLGC_WANTALLKEYS) return false;
        select(1 - tabs->selected());
        return true;
    }
};

// A windowed program has no console of its own: when started from one, report errors there.
void attachConsole() {
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    if (err && err != INVALID_HANDLE_VALUE) return;
    if (AttachConsole(ATTACH_PARENT_PROCESS)) freopen("CONOUT$", "w", stderr);
}

} // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int show) {
    attachConsole();
    init();
    MainFrame frame;
    frame.show(show);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!frame.switchTab(msg)) dispatch(frame.window(), msg);
    }
    return (int)msg.wParam;
}
