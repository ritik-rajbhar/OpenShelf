#pragma once
#include "Library.h"
#include "Metal.h"
#include "ViewPanel.h"

class ManagePanel : public metal::Window {
    Library& lib;
    ViewPanel& view;
    metal::TextField idF, tF, aF, cF;
    std::vector<HWND> buttons;
    std::vector<std::pair<const wchar_t*, metal::Box>> labels;

    void add();
    void withId(bool (Library::*action)(int), const wchar_t* done, const wchar_t* failed);

protected:
    void paint(HDC dc, const RECT& r) override;
    void layout() override;
    LRESULT handle(UINT msg, WPARAM w, LPARAM l) override;

public:
    ManagePanel(Library& lib, ViewPanel& view, HWND parent);
};
