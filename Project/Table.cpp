#include "Table.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>

using namespace metal;

namespace {

const int ROW = 16, HEADER = 20, BAR = 15, MIN_COLUMN = 15, MIN_THUMB = 17;
const int VIEW_TOP = 1 + HEADER;
const UINT_PTR REPEAT_TIMER = 1;

struct Span { int lower, upper, size; };

// JTable.adjustSizes: shares target out between the spans in proportion to their ranges.
void share(long long target, std::vector<Span>& s) {
    long long lower = 0, upper = 0;
    for (const Span& e : s) { lower += e.lower; upper += e.upper; }
    for (Span& e : s) {
        if (lower == upper) e.size = e.lower;
        else {
            double f = (double)(target - lower) / (upper - lower);
            e.size = (int)std::floor(e.lower + f * ((double)e.upper - e.lower) + 0.5);
        }
        target -= e.size;
        lower -= e.lower;
        upper -= e.upper;
    }
}

int clamp(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }
bool down(int key) { return GetKeyState(key) < 0; }

} // namespace

Table::Table(BookTableModel& m) : model(m), selected(m.getRowCount(), 0) {
    for (int i = 0; i < BookTableModel::getColumnCount(); i++) columns.push_back({i, 75, 75});
    model.onDataChanged = [this] { dataChanged(); };
}

void Table::create(HWND parent, int id) {
    RECT r = {0, 0, 0, 0};
    Window::create(L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP | WS_CLIPSIBLINGS, 0, r, parent, id);
}

// ---------------------------------------------------------------- geometry

bool Table::hasScrollBar() const { return model.getRowCount() * ROW > viewHeight(); }
int Table::viewHeight() const { return std::max(0, height - VIEW_TOP - 2); }
int Table::viewWidth() const { return std::max(0, width - 3 - (hasScrollBar() ? BAR : 0)); }
int Table::maxScroll() const { return std::max(0, model.getRowCount() * ROW - viewHeight()); }

int Table::thumbSize() const {
    const int track = viewHeight() - 2 * BAR;
    const double part = (double)viewHeight() / std::max(1, model.getRowCount() * ROW);
    return std::min(track, std::max(MIN_THUMB, (int)std::floor(track * part + 0.5)));
}

int Table::thumbTop() const {
    const int room = viewHeight() - 2 * BAR - thumbSize();
    return VIEW_TOP + BAR + (maxScroll() ? (int)((double)room * scrollY / maxScroll() + 0.5) : 0);
}

int Table::columnLeft(int col) const {
    int x = 1;
    for (int i = 0; i < col; i++) x += columns[i].width;
    return x;
}

int Table::columnAt(int x) const {
    int left = 1;
    for (size_t i = 0; i < columns.size(); i++) {
        if (x >= left && x < left + columns[i].width) return (int)i;
        left += columns[i].width;
    }
    return -1;
}

int Table::rowAt(int y) const {
    int row = (int)std::floor((double)(y - VIEW_TOP + scrollY) / ROW);
    return row >= 0 && row < model.getRowCount() ? row : -1;
}

// The column whose right edge is within three pixels of x, or -1.
int Table::resizeColumnAt(int x) const {
    int col = columnAt(x);
    if (col < 0) return -1;
    int left = columnLeft(col), w = columns[col].width;
    if (x >= left + 3 && x < left + w - 3) return -1;
    return x < left + w / 2 ? col - 1 : col;
}

void Table::layout() {
    RECT r;
    GetClientRect(hwnd, &r);
    width = unscale(r.right);
    height = unscale(r.bottom);
    scrollY = clamp(scrollY, 0, maxScroll());
    layoutColumns();
}

// Fits the columns to the available width in proportion to their preferred widths.
void Table::layoutColumns() {
    long long preferred = 0;
    for (const Column& c : columns) preferred += c.preferred;
    const int target = std::max(viewWidth(), MIN_COLUMN * (int)columns.size());
    std::vector<Span> s;
    for (const Column& c : columns)
        s.push_back(target < preferred ? Span{MIN_COLUMN, c.preferred, 0} : Span{c.preferred, INT_MAX, 0});
    share(target, s);
    for (size_t i = 0; i < columns.size(); i++) columns[i].width = s[i].size;
}

// Resizing takes the space from (or gives it to) the columns on the right.
void Table::resizeColumn(int col, int newWidth) {
    int used = 0;
    long long rest = 0;
    for (int i = 0; i < col; i++) used += columns[i].width;
    const int following = (int)columns.size() - 1 - col;
    const int room = viewWidth() - used;
    if (following == 0) newWidth = room;        // the last column always reaches the edge
    newWidth = clamp(newWidth, MIN_COLUMN, std::max(MIN_COLUMN, room - following * MIN_COLUMN));
    columns[col].width = newWidth;
    std::vector<Span> s;
    for (size_t i = col + 1; i < columns.size(); i++) rest += columns[i].width;
    for (size_t i = col + 1; i < columns.size(); i++)
        s.push_back(room - newWidth < rest ? Span{MIN_COLUMN, columns[i].width, 0} : Span{columns[i].width, INT_MAX, 0});
    share(room - newWidth, s);
    for (size_t i = 0; i < s.size(); i++) columns[col + 1 + i].width = s[i].size;
    for (Column& c : columns) c.preferred = c.width;
    InvalidateRect(hwnd, NULL, FALSE);
}

// ---------------------------------------------------------------- state

void Table::dataChanged() {
    selected.assign(model.getRowCount(), 0);
    anchor = leadRow = leadColumn = -1;
    if (hwnd) relayout();
}

void Table::scrollTo(int y) {
    y = clamp(y, 0, maxScroll());
    if (y == scrollY) return;
    scrollY = y;
    InvalidateRect(hwnd, NULL, FALSE);
}

void Table::scrollToLead() {
    const int top = leadRow * ROW;
    if (top < scrollY) scrollTo(top);
    else if (top + ROW > scrollY + viewHeight()) scrollTo(top + ROW - viewHeight());
}

void Table::selectRange(int a, int b) {
    for (int i = std::min(a, b); i <= std::max(a, b); i++) selected[i] = 1;
}

int Table::selectedCount() const { return (int)std::count(selected.begin(), selected.end(), 1); }

void Table::changeSelection(int row, int col, bool toggle, bool extend) {
    const int rows = model.getRowCount();
    if (rows == 0) return;
    row = clamp(row, 0, rows - 1);
    col = clamp(col, 0, (int)columns.size() - 1);
    if (extend) {
        if (anchor < 0) anchor = row;
        const char state = toggle ? selected[anchor] : 1;
        if (!toggle) std::fill(selected.begin(), selected.end(), 0);
        if (state) selectRange(anchor, row);
        else std::fill(selected.begin() + std::min(anchor, row), selected.begin() + std::max(anchor, row) + 1, 0);
    } else {
        if (toggle) selected[row] = !selected[row];
        else {
            std::fill(selected.begin(), selected.end(), 0);
            selected[row] = 1;
        }
        anchor = row;
    }
    leadRow = row;
    leadColumn = col;
    scrollToLead();
    InvalidateRect(hwnd, NULL, FALSE);
}

// Tab and Enter: next cell with wrap-around, staying inside a selection of several rows.
void Table::nextCell(int dRow, int dCol) {
    const int rows = model.getRowCount(), cols = (int)columns.size();
    if (rows == 0) return;
    if (leadRow < 0) {
        changeSelection(0, 0, false, false);
        return;
    }
    const bool several = selectedCount() > 1;
    int r = leadRow, c = leadColumn;
    do {
        if (dCol) {
            c += dCol;
            if (c < 0 || c >= cols) {
                c = (c + cols) % cols;
                r = (r + dCol + rows) % rows;
            }
        } else {
            r += dRow;
            if (r < 0 || r >= rows) {
                r = (r + rows) % rows;
                c = (c + dRow + cols) % cols;
            }
        }
    } while (several && !selected[r]);
    if (!several) {
        changeSelection(r, c, false, false);
        return;
    }
    leadRow = r;
    leadColumn = c;
    scrollToLead();
    InvalidateRect(hwnd, NULL, FALSE);
}

void Table::copySelection() const {
    std::wstring s;
    for (int r = 0; r < model.getRowCount(); r++) {
        if (!selected[r]) continue;
        if (!s.empty()) s += L"\r\n";
        for (size_t c = 0; c < columns.size(); c++) {
            if (c) s += L'\t';
            s += model.getValueAt(r, columns[c].model);
        }
    }
    if (s.empty() || !OpenClipboard(hwnd)) return;
    EmptyClipboard();
    const size_t bytes = (s.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        memcpy(GlobalLock(g), s.c_str(), bytes);
        GlobalUnlock(g);
        if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
    }
    CloseClipboard();
}

// ---------------------------------------------------------------- input

void Table::mouseDown(int x, int y) {
    SetFocus(hwnd);
    if (hasScrollBar() && x >= 1 + viewWidth() && x < 1 + viewWidth() + BAR && y >= VIEW_TOP) {
        const int page = viewHeight(), bottom = VIEW_TOP + page;
        if (y >= bottom) return;
        SetCapture(hwnd);
        dragStart = y;
        if (y >= thumbTop() && y < thumbTop() + thumbSize()) {
            drag = THUMB;
            dragValue = thumbTop();
            return;
        }
        drag = REPEAT;
        repeatDelta = y < VIEW_TOP + BAR ? -ROW : y >= bottom - BAR ? ROW : y < thumbTop() ? -page : page;
        scrollTo(scrollY + repeatDelta);
        SetTimer(hwnd, REPEAT_TIMER, 300, NULL);
        return;
    }
    if (x < 1 || x >= 1 + viewWidth()) return;
    if (y >= 1 && y < VIEW_TOP) {
        const int resize = resizeColumnAt(x);
        if (resize >= 0) {
            drag = RESIZE;
            dragColumn = resize;
            dragValue = columns[resize].width;
        } else if ((dragColumn = columnAt(x)) >= 0) {
            drag = MOVE;
            dragOffset = 0;
        } else return;
        dragStart = x;
        SetCapture(hwnd);
        return;
    }
    const int row = rowAt(y), col = columnAt(x);
    if (y < VIEW_TOP + viewHeight() && row >= 0 && col >= 0) {
        changeSelection(row, col, down(VK_CONTROL), down(VK_SHIFT));
        drag = ROWS;
        SetCapture(hwnd);
    }
}

void Table::mouseMove(int x, int y) {
    switch (drag) {
        case ROWS: {
            const int row = clamp((int)std::floor((double)(y - VIEW_TOP + scrollY) / ROW), 0, model.getRowCount() - 1);
            const int col = x < 1 ? 0 : columnAt(x) < 0 ? (int)columns.size() - 1 : columnAt(x);
            if (row != leadRow || col != leadColumn) changeSelection(row, col, down(VK_CONTROL), true);
            break;
        }
        case RESIZE:
            resizeColumn(dragColumn, dragValue + x - dragStart);
            break;
        case MOVE: {
            dragOffset = x - dragStart;
            const int dir = dragOffset < 0 ? -1 : 1, other = dragColumn + dir;
            if (other >= 0 && other < (int)columns.size() && std::abs(dragOffset) > columns[other].width / 2) {
                const int step = dir * columns[other].width;
                std::swap(columns[dragColumn], columns[other]);
                dragColumn = other;
                dragStart += step;
                dragOffset -= step;
            }
            InvalidateRect(hwnd, NULL, FALSE);
            break;
        }
        case THUMB: {
            const int room = viewHeight() - 2 * BAR - thumbSize();
            const int top = clamp(dragValue + y - dragStart - VIEW_TOP - BAR, 0, room);
            if (room > 0) scrollTo((int)((double)top * maxScroll() / room + 0.5));
            break;
        }
        case REPEAT:
            dragStart = y;
            break;
        case NONE:
            break;
    }
}

void Table::repeatScroll() {
    const bool paging = std::abs(repeatDelta) != ROW;
    const bool reached = repeatDelta < 0 ? dragStart >= thumbTop() : dragStart < thumbTop() + thumbSize();
    if (paging && reached) return;      // the thumb has arrived under the mouse
    scrollTo(scrollY + repeatDelta);
}

bool Table::keyDown(int key) {
    const bool ctrl = down(VK_CONTROL), shift = down(VK_SHIFT);
    const int rows = model.getRowCount(), last = (int)columns.size() - 1;
    int row = leadRow, col = leadColumn;
    switch (key) {
        case VK_UP: row--; break;
        case VK_DOWN: row++; break;
        case VK_LEFT: col--; break;
        case VK_RIGHT: col++; break;
        case VK_HOME: if (ctrl) row = 0; else col = 0; break;
        case VK_END: if (ctrl) row = rows - 1; else col = last; break;
        case VK_PRIOR: if (ctrl) col = 0; else row -= std::max(1, viewHeight() / ROW - 1); break;
        case VK_NEXT: if (ctrl) col = last; else row += std::max(1, viewHeight() / ROW - 1); break;
        case VK_TAB:
            if (ctrl) SetFocus(GetNextDlgTabItem(GetAncestor(hwnd, GA_ROOT), hwnd, shift));
            else nextCell(0, shift ? -1 : 1);
            return true;
        case VK_RETURN: nextCell(shift ? -1 : 1, 0); return true;
        case VK_SPACE:
            if (leadRow >= 0) changeSelection(leadRow, leadColumn, ctrl, shift);
            return true;
        case 'A':
            if (!ctrl || rows == 0) return false;
            selected.assign(rows, 1);
            if (leadRow < 0) anchor = leadRow = leadColumn = 0;
            InvalidateRect(hwnd, NULL, FALSE);
            return true;
        case 'C': case VK_INSERT:
            if (!ctrl) return false;
            copySelection();
            return true;
        default: return false;
    }
    if (rows == 0) return true;
    if (ctrl && !shift && (key == VK_UP || key == VK_DOWN || key == VK_LEFT || key == VK_RIGHT)) {
        leadRow = clamp(row, 0, rows - 1);      // moves the focus only
        leadColumn = clamp(col, 0, last);
        scrollToLead();
        InvalidateRect(hwnd, NULL, FALSE);
    } else {
        changeSelection(row, col, false, shift);
    }
    return true;
}

LRESULT Table::handle(UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
        case WM_GETDLGCODE:
            return DLGC_WANTALLKEYS;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_KEYDOWN:
            if (keyDown((int)w)) return 0;
            break;
        case WM_LBUTTONDOWN:
            mouseDown(unscale(GET_X_LPARAM(l)), unscale(GET_Y_LPARAM(l)));
            return 0;
        case WM_MOUSEMOVE:
            mouseMove(unscale(GET_X_LPARAM(l)), unscale(GET_Y_LPARAM(l)));
            return 0;
        case WM_LBUTTONUP:
            if (GetCapture() == hwnd) ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED:
            KillTimer(hwnd, REPEAT_TIMER);
            drag = NONE;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_TIMER:
            repeatScroll();
            SetTimer(hwnd, REPEAT_TIMER, 60, NULL);
            return 0;
        case WM_MOUSEWHEEL:
            wheelRest += -GET_WHEEL_DELTA_WPARAM(w) * 3 * ROW;
            scrollTo(scrollY + wheelRest / WHEEL_DELTA);
            wheelRest %= WHEEL_DELTA;
            return 0;
        case WM_SETCURSOR: {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            const int x = unscale(p.x), y = unscale(p.y);
            const bool header = y >= 1 && y < VIEW_TOP && x >= 1 && x < 1 + viewWidth();
            if (LOWORD(l) == HTCLIENT && (drag == RESIZE || (drag == NONE && header && resizeColumnAt(x) >= 0))) {
                SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_SIZEWE));
                return TRUE;
            }
            break;
        }
    }
    return Window::handle(msg, w, l);
}

// ---------------------------------------------------------------- painting

void Table::paintColumn(HDC dc, int col, int left) {
    const int t = line(), right = left + columns[col].width;
    // Header cell: raised, with a grey line on the right and at the bottom.
    RECT h = toDevice({left, 1, right - left, HEADER});
    fill(dc, h, BACKGROUND);
    fill(dc, {h.left, h.top, h.right, h.top + t}, WHITE);
    fill(dc, {h.left, h.top, h.left + t, h.bottom}, WHITE);
    fill(dc, {h.left, h.bottom - t, h.right, h.bottom}, BORDER);
    fill(dc, {h.right - t, h.top, h.right, h.bottom}, BORDER);
    RECT label = {h.left + scale(2), h.top, h.right - scale(2), h.bottom};
    text(dc, BookTableModel::getColumnName(columns[col].model), label, 14, false, CENTER);

    const int saved = SaveDC(dc);
    RECT view = toDevice({1, VIEW_TOP, viewWidth(), viewHeight()});
    IntersectClipRect(dc, view.left, view.top, view.right, view.bottom);
    const int first = scrollY / ROW;
    const int end = std::min(model.getRowCount(), (scrollY + viewHeight() + ROW - 1) / ROW);
    const bool focused = GetFocus() == hwnd;
    for (int row = first; row < end; row++) {
        RECT c = toDevice({left, VIEW_TOP + row * ROW - scrollY, right - left, ROW});
        fill(dc, c, BORDER);            // grid lines: what the cell leaves uncovered
        c.right -= t;
        c.bottom -= t;
        fill(dc, c, selected[row] ? SELECTION : WHITE);
        if (focused && row == leadRow && col == leadColumn) frame(dc, c, ACCENT);
        RECT inner = {c.left + t, c.top, c.right - t, c.bottom};
        text(dc, model.getValueAt(row, columns[col].model), inner, 12, false, LEFT);
    }
    RestoreDC(dc, saved);
}

void Table::paintScrollBar(HDC dc) {
    const int t = line(), x = 1 + viewWidth(), bottom = VIEW_TOP + viewHeight();
    RECT bar = toDevice({x, VIEW_TOP, BAR, viewHeight()});
    fill(dc, bar, BACKGROUND);
    fill(dc, {bar.left, bar.top, bar.left + t, bar.bottom}, BORDER);

    const int button = std::min(BAR, viewHeight() / 2);
    for (int i = 0; i < 2; i++) {
        RECT b = toDevice({x, i ? bottom - button : VIEW_TOP, BAR, button});
        const bool pressed = drag == REPEAT && repeatDelta == (i ? ROW : -ROW);
        if (i) fill(dc, {b.left, b.top - t, b.right, b.top}, BORDER);
        fill(dc, {b.left + t, b.top, b.right, b.bottom}, pressed ? SELECTION : BACKGROUND);
        fill(dc, {b.left + t, b.top, b.right, b.top + t}, WHITE);
        fill(dc, {b.left + t, b.top, b.left + 2 * t, b.bottom}, WHITE);
        if (i) fill(dc, {b.left, b.bottom - t, b.right, b.bottom}, BORDER);
        if (button < BAR) continue;
        for (int k = 0; k < 4; k++) {   // arrow
            const int y = i ? bottom - BAR + 5 + (3 - k) : VIEW_TOP + 5 + k;
            fill(dc, toDevice({x + 7 - k, y, 2 * k + 1, 1}), TEXT);
        }
    }
    if (viewHeight() - 2 * BAR < MIN_THUMB) return;
    RECT thumb = toDevice({x, thumbTop(), BAR, thumbSize()});
    RECT in = {thumb.left + 2 * t, thumb.top + 2 * t, thumb.right, thumb.bottom - t};
    fill(dc, thumb, SELECTION);
    gradient(dc, in, false);
    fill(dc, {thumb.left, thumb.top, thumb.right, thumb.top + t}, ACCENT);
    fill(dc, {thumb.left, thumb.bottom - t, thumb.right, thumb.bottom}, ACCENT);
    fill(dc, {thumb.left, thumb.top, thumb.left + t, thumb.bottom}, ACCENT);
    const int gx = thumb.left + scale(4), gy = (thumb.top + thumb.bottom) / 2 - 3 * t, gw = scale(9);
    for (int i = 0; i < 3; i++) {       // grip
        fill(dc, {gx, gy + 2 * i * t, gx + gw, gy + (2 * i + 1) * t}, ACCENT);
        fill(dc, {gx + t, gy + (2 * i + 1) * t, gx + gw + t, gy + (2 * i + 2) * t}, WHITE);
    }
}

void Table::paint(HDC dc, const RECT& r) {
    fill(dc, r, BACKGROUND);
    RECT inside = toDevice({1, 1, viewWidth(), VIEW_TOP + viewHeight() - 1});
    const int saved = SaveDC(dc);
    IntersectClipRect(dc, inside.left, inside.top, inside.right, inside.bottom);
    for (int i = 0; i < (int)columns.size(); i++) {
        if (drag == MOVE && i == dragColumn) continue;
        paintColumn(dc, i, columnLeft(i));
    }
    if (drag == MOVE) {
        const int left = columnLeft(dragColumn), w = columns[dragColumn].width;
        const int rowsHeight = std::min(viewHeight(), model.getRowCount() * ROW - scrollY);
        fill(dc, toDevice({left, 1, w, HEADER + rowsHeight}), BACKGROUND);
        paintColumn(dc, dragColumn, left + dragOffset);
    }
    RestoreDC(dc, saved);
    if (hasScrollBar()) paintScrollBar(dc);
    etchedFrame(dc, r);
}
