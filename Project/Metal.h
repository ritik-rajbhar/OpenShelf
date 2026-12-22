#pragma once
// The small part of Swing's "Metal" look this application needs, drawn with plain Win32/GDI.
// Layout is done in logical pixels (1/96 inch, as in Swing) and scaled to the monitor's DPI.

#undef _WIN32_WINNT             // MinGW.org's standard headers preset this to an older version
#define _WIN32_WINNT 0x0600
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <string>
#include <vector>
#include <windows.h>
#include <windowsx.h>

namespace metal {

const COLORREF BACKGROUND = RGB(238, 238, 238);
const COLORREF TEXT = RGB(51, 51, 51);
const COLORREF BORDER = RGB(122, 138, 153);
const COLORREF ACCENT = RGB(99, 130, 191);
const COLORREF SELECTION = RGB(184, 207, 229);
const COLORREF TAB_FILL = RGB(200, 221, 242);
const COLORREF FOCUS = RGB(163, 184, 204);
const COLORREF WHITE = RGB(255, 255, 255);

struct Box { int x, y, w, h; };     // logical pixels

void init();                        // DPI awareness; call before creating windows
void setDpi(int dpi);
int dpiOf(HWND window);
int scale(int logical);             // position: logical -> device
int unscale(int device);
int line();                         // thickness of a one pixel line on this display
RECT toDevice(const Box& b);

enum Align { LEFT, CENTER };
void fill(HDC dc, const RECT& r, COLORREF c);
void frame(HDC dc, const RECT& r, COLORREF c);
void etchedFrame(HDC dc, RECT r);   // text field / scroll pane border: grey with a white lower right edge
void gradient(HDC dc, const RECT& r, bool vertical);
// Single line text with its baseline at a logical offset below r.top; "..." is added if it does not fit.
void text(HDC dc, const std::wstring& s, const RECT& r, int baseline, bool bold, Align align);
int textWidth(HDC dc, const std::wstring& s, bool bold);
// Sizes Swing derives from the text, in logical pixels; they vary slightly with the display scale.
int labelWidth(const std::wstring& s, bool bold = true);
SIZE buttonSize(const std::wstring& s);
SIZE fieldSize(int columns);

// Swing's FlowLayout, centred with gaps of 5. Returns positions relative to the container.
std::vector<Box> flowLayout(const std::vector<SIZE>& sizes, int width);

// Base for the application's own window classes. Painting is double buffered.
class Window {
protected:
    HWND hwnd = NULL;
    HWND create(const wchar_t* title, DWORD style, DWORD exStyle, const RECT& r, HWND parent, int id = 0);
    virtual void paint(HDC, const RECT&) {}
    virtual void layout() {}
    virtual LRESULT handle(UINT msg, WPARAM w, LPARAM l);

public:
    virtual ~Window() {}
    HWND window() const { return hwnd; }
    void relayout() { layout(); InvalidateRect(hwnd, NULL, TRUE); }

private:
    static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l);
};

HWND createButton(HWND parent, int id, const wchar_t* text, bool isDefault = false);
void place(HWND control, const Box& b);

class TextField {
    HWND edit = NULL;
    Box box = {0, 0, 0, 0};

public:
    void create(HWND parent, int id);
    void setBounds(const Box& b);       // the parent must call paint() from its own paint()
    void paint(HDC dc) const;
    std::wstring getText() const;
    HWND window() const { return edit; }
};

// JOptionPane.showMessageDialog: modal, centred over a window, closed by OK, Enter or Escape.
void showMessage(HWND over, const wchar_t* message);

// Keyboard navigation (Tab, Enter, Escape) and dispatch for one message.
void dispatch(HWND top, MSG& msg);

} // namespace metal
