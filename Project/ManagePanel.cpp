#include "ManagePanel.h"
#include "JavaText.h"
#include <cstdio>

using namespace metal;

namespace {

enum { ID_FIELDS = 100, ID_ADD = 110, ID_DELETE, ID_ISSUE, ID_RETURN };

const wchar_t* const LABELS[] = {L"ID:", L"Title:", L"Author:", L"Total Copies:"};
const wchar_t* const BUTTONS[] = {L"Add", L"Delete", L"Issue", L"Return"};

// Parts that stick out at the top or left of a small panel are cut off there.
Box clip(int x, int y, int w, int h) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (w <= 0 || h <= 0) return {0, 0, 0, 0};
    return {x, y, w, h};
}

} // namespace

ManagePanel::ManagePanel(Library& lib, ViewPanel& view, HWND parent) : lib(lib), view(view) {
    create(L"", WS_CHILD, WS_EX_CONTROLPARENT, RECT{0, 0, 0, 0}, parent);
    int id = ID_FIELDS;
    for (TextField* f : {&idF, &tF, &aF, &cF}) f->create(hwnd, id++);
    id = ID_ADD;
    for (const wchar_t* name : BUTTONS) buttons.push_back(createButton(hwnd, id++, name));
}

// The form is centred: four rows of a label and a field, 30 high each, above a row of
// buttons that sets the overall width, with a margin of 5 around everything.
void ManagePanel::layout() {
    if (buttons.size() < 4) return;     // first WM_SIZE, sent while the panel is being created
    RECT r;
    GetClientRect(hwnd, &r);
    std::vector<SIZE> sizes;
    int rowWidth = 5;
    for (const wchar_t* name : BUTTONS) {
        sizes.push_back(buttonSize(name));
        rowWidth += sizes.back().cx + 5;
    }
    const int labelColumn = labelWidth(LABELS[3]);
    const int x = (unscale(r.right) - rowWidth - 10) / 2 + 5, y = (unscale(r.bottom) - 166) / 2 + 5;

    TextField* const fields[] = {&idF, &tF, &aF, &cF};
    labels.clear();
    for (int i = 0; i < 4; i++) {
        labels.emplace_back(LABELS[i], clip(x, y + 30 * i + 2, labelColumn, 16));
        fields[i]->setBounds(clip(x + labelColumn + 10, y + 30 * i, rowWidth - labelColumn - 10, 20));
    }

    const Box row = clip(x, y + 120, rowWidth, 36);
    std::vector<Box> b = flowLayout(sizes, row.w);
    for (size_t i = 0; i < b.size(); i++) {
        ShowWindow(buttons[i], b[i].y < row.h ? SW_SHOWNA : SW_HIDE);
        place(buttons[i], {row.x + b[i].x, row.y + b[i].y, b[i].w, b[i].h});
    }
}

void ManagePanel::paint(HDC dc, const RECT& r) {
    fill(dc, r, BACKGROUND);
    for (auto& l : labels) {
        RECT box = toDevice(l.second);
        if (box.right > box.left) box.right += scale(2);    // rounding must not shorten the text
        text(dc, l.first, box, 12, true, LEFT);
    }
    for (const TextField* f : {&idF, &tF, &aF, &cF}) f->paint(dc);
}

void ManagePanel::add() {
    try {
        int id = parseInt(idF.getText());
        std::wstring title = tF.getText();
        std::wstring author = aF.getText();
        int totalCopies = parseInt(cF.getText());
        bool ok = lib.add(std::make_shared<Book>(id, title, author, totalCopies, 0));
        showMessage(hwnd, ok ? L"Added" : L"ID exists");
        view.refresh();
    } catch (const std::exception&) {
        showMessage(hwnd, L"Invalid input");
    }
}

// Delete, Issue and Return. As in the Java version, an ID that is not a number shows no
// message; the error only goes to the console.
void ManagePanel::withId(bool (Library::*action)(int), const wchar_t* done, const wchar_t* failed) {
    try {
        bool ok = (lib.*action)(parseInt(idF.getText()));
        showMessage(hwnd, ok ? done : failed);
        view.refresh();
    } catch (const NumberFormatException& e) {
        fprintf(stderr, "%s\n", e.what());
    }
}

LRESULT ManagePanel::handle(UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_COMMAND && HIWORD(w) == BN_CLICKED) {
        switch (LOWORD(w)) {
            case ID_ADD: add(); return 0;
            case ID_DELETE: withId(&Library::remove, L"Deleted", L"Not found"); return 0;
            case ID_ISSUE: withId(&Library::issue, L"Issued", L"Cannot issue"); return 0;
            case ID_RETURN: withId(&Library::returnBook, L"Returned", L"Cannot return"); return 0;
        }
    }
    return Window::handle(msg, w, l);
}
