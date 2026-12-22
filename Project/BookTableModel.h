#pragma once
#include "Book.h"
#include <functional>
#include <vector>

class BookTableModel {
    std::vector<BookPtr> books;

public:
    std::function<void()> onDataChanged;    // set by the table showing this model

    explicit BookTableModel(std::vector<BookPtr> books) : books(std::move(books)) {}

    void setBooks(std::vector<BookPtr> b) {
        books = std::move(b);
        if (onDataChanged) onDataChanged();
    }

    int getRowCount() const { return (int)books.size(); }
    static int getColumnCount() { return 6; }
    static const wchar_t* getColumnName(int col) {
        static const wchar_t* const cols[] = {L"ID", L"Title", L"Author",
                                              L"Total Copies", L"Issued Copies", L"Remaining Copies"};
        return cols[col];
    }
    std::wstring getValueAt(int row, int col) const {
        const Book& b = *books[row];
        switch (col) {
            case 0: return number(b.getId());
            case 1: return b.getTitle();
            case 2: return b.getAuthor();
            case 3: return number(b.getTotalCopies());
            case 4: return number(b.getIssuedCopies());
            case 5: return number(b.getRemainingCopies());
            default: return std::wstring();
        }
    }

private:
    static std::wstring number(int v) {     // std::to_wstring is missing in MinGW.org GCC
        std::wstring s;
        unsigned u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
        do s.insert(s.begin(), (wchar_t)(L'0' + u % 10)); while (u /= 10);
        if (v < 0) s.insert(s.begin(), L'-');
        return s;
    }
};
