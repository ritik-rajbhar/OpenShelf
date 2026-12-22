#pragma once
#include "Library.h"
#include "Table.h"

class ViewPanel : public metal::Window {
    Library& lib;
    BookTableModel model;
    Table table;
    metal::TextField search;
    HWND button = NULL;

protected:
    void paint(HDC dc, const RECT& r) override;
    void layout() override;
    LRESULT handle(UINT msg, WPARAM w, LPARAM l) override;

public:
    ViewPanel(Library& lib, HWND parent);
    void refresh();
};
