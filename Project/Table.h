#pragma once
#include "BookTableModel.h"
#include "Metal.h"

// JTable inside a JScrollPane: header with resizable and movable columns, row selection,
// keyboard navigation and a vertical scroll bar. Only visible rows are ever drawn.
class Table : public metal::Window {
    struct Column {
        int model;          // column index in the model
        int preferred, width;
    };
    enum Drag { NONE, ROWS, RESIZE, MOVE, THUMB, REPEAT };

    BookTableModel& model;
    std::vector<Column> columns;
    int width = 0, height = 0;          // whole control, logical pixels
    int scrollY = 0;
    std::vector<char> selected;         // per row
    int anchor = -1, leadRow = -1, leadColumn = -1;

    Drag drag = NONE;
    int dragColumn = -1, dragStart = 0, dragValue = 0, dragOffset = 0;
    int repeatDelta = 0;
    int wheelRest = 0;

    int viewWidth() const;
    int viewHeight() const;
    int maxScroll() const;
    bool hasScrollBar() const;
    int thumbSize() const;
    int thumbTop() const;
    int columnLeft(int col) const;
    int columnAt(int x) const;
    int rowAt(int y) const;
    int resizeColumnAt(int x) const;

    void layoutColumns();
    void resizeColumn(int col, int newWidth);
    void scrollTo(int y);
    void scrollToLead();
    void changeSelection(int row, int col, bool toggle, bool extend);
    void selectRange(int a, int b);
    int selectedCount() const;
    void nextCell(int dRow, int dCol);
    void copySelection() const;
    void dataChanged();

    void mouseDown(int x, int y);
    void mouseMove(int x, int y);
    void repeatScroll();
    bool keyDown(int key);
    void paintColumn(HDC dc, int col, int left);
    void paintScrollBar(HDC dc);

protected:
    void paint(HDC dc, const RECT& r) override;
    void layout() override;
    LRESULT handle(UINT msg, WPARAM w, LPARAM l) override;

public:
    explicit Table(BookTableModel& model);
    void create(HWND parent, int id);
};
