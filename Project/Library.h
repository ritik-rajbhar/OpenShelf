#pragma once
#include "BookMap.h"
#include <vector>

class Library {
    BookMap books;

public:
    Library();

    std::vector<BookPtr> getAll() const;
    std::vector<BookPtr> search(const std::wstring& kw) const;
    bool add(BookPtr b);
    bool remove(int id);        // "delete" is a reserved word in C++
    bool issue(int id);
    bool returnBook(int id);
};
