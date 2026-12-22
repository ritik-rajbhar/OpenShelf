#include "ViewPanel.h"

using namespace metal;

namespace {
enum { ID_SEARCH_FIELD = 100, ID_SEARCH, ID_TABLE };
const int TOP_HEIGHT = 36;
}

ViewPanel::ViewPanel(Library& lib, HWND parent) : lib(lib), model(lib.getAll()), table(model) {
    create(L"", WS_CHILD, WS_EX_CONTROLPARENT, RECT{0, 0, 0, 0}, parent);
    search.create(hwnd, ID_SEARCH_FIELD);
    button = createButton(hwnd, ID_SEARCH, L"Search");
    table.create(hwnd, ID_TABLE);
}

void ViewPanel::refresh() { model.setBooks(lib.getAll()); }

void ViewPanel::layout() {
    if (!table.window()) return;        // first WM_SIZE, sent while the panel is being created
    RECT r;
    GetClientRect(hwnd, &r);
    const int w = unscale(r.right), h = unscale(r.bottom);
    std::vector<Box> top = flowLayout({fieldSize(20), buttonSize(L"Search")}, w);
    search.setBounds(top[0]);
    // A button wrapped to a second row is cut off at the bottom of the search bar.
    if (top[1].y + top[1].h > TOP_HEIGHT) top[1].h = TOP_HEIGHT - top[1].y;
    place(button, top[1]);
    place(table.window(), {0, TOP_HEIGHT, w, h > TOP_HEIGHT ? h - TOP_HEIGHT : 0});
}

void ViewPanel::paint(HDC dc, const RECT& r) {
    fill(dc, r, BACKGROUND);
    search.paint(dc);
}

LRESULT ViewPanel::handle(UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_COMMAND && LOWORD(w) == ID_SEARCH && HIWORD(w) == BN_CLICKED) {
        model.setBooks(lib.search(search.getText()));
        return 0;
    }
    return Window::handle(msg, w, l);
}
