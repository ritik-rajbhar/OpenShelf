#include "Library.h"
#include "DataStore.h"
#include "JavaText.h"
#include <algorithm>

Library::Library() : books(DataStore::load()) {}

std::vector<BookPtr> Library::getAll() const {
    return std::vector<BookPtr>(books.values().begin(), books.values().end());
}

std::vector<BookPtr> Library::search(const std::wstring& kw) const {
    std::vector<BookPtr> result;
    const std::wstring needle = toLowerCase(kw);
    std::wstring title;
    for (const BookPtr& b : books.values()) {
        toLowerCase(b->getTitle(), title);
        if (std::search(title.begin(), title.end(), needle.begin(), needle.end()) != title.end() || needle.empty())
            result.push_back(b);
    }
    return result;
}

bool Library::add(BookPtr b) {
    int id = b->getId();
    if (books.containsKey(id)) return false;
    books.put(id, std::move(b));
    DataStore::save(books);
    return true;
}

bool Library::remove(int id) {
    if (books.remove(id)) {
        DataStore::save(books);
        return true;
    }
    return false;
}

bool Library::issue(int id) {
    BookPtr b = books.get(id);
    if (b && b->getRemainingCopies() > 0 && b->issue()) {
        DataStore::save(books);
        return true;
    }
    return false;
}

bool Library::returnBook(int id) {
    BookPtr b = books.get(id);
    if (b && b->getIssuedCopies() > 0 && b->returnBook()) {
        DataStore::save(books);
        return true;
    }
    return false;
}
