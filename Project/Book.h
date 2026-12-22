#pragma once
#include <memory>
#include <string>

// Strings are shared so that identity survives a load/save round trip: the data file
// stores a string object once and refers back to it (see DataStore.cpp).
typedef std::shared_ptr<const std::wstring> StringPtr;

class Book {
    int id;
    StringPtr title;
    StringPtr author;
    int totalCopies;
    int issuedCopies;

    static const std::wstring& text(const StringPtr& s) {
        static const std::wstring empty;
        return s ? *s : empty;
    }

public:
    Book(int id, StringPtr title, StringPtr author, int totalCopies = 1, int issuedCopies = 0)
        : id(id), title(std::move(title)), author(std::move(author)),
          totalCopies(totalCopies), issuedCopies(issuedCopies) {}

    Book(int id, const std::wstring& title, const std::wstring& author, int totalCopies = 1, int issuedCopies = 0)
        : Book(id, std::make_shared<const std::wstring>(title), std::make_shared<const std::wstring>(author),
               totalCopies, issuedCopies) {}

    int getId() const { return id; }
    const std::wstring& getTitle() const { return text(title); }
    const std::wstring& getAuthor() const { return text(author); }
    const StringPtr& getTitlePtr() const { return title; }
    const StringPtr& getAuthorPtr() const { return author; }
    int getTotalCopies() const { return totalCopies; }
    int getIssuedCopies() const { return issuedCopies; }
    // Unsigned arithmetic: wraps on overflow as Java does, instead of being undefined.
    int getRemainingCopies() const { return (int)((unsigned)totalCopies - (unsigned)issuedCopies); }

    bool isIssued() const { return issuedCopies > 0; }

    bool issue() {
        if (issuedCopies < totalCopies) {
            issuedCopies++;
            return true;
        }
        return false;
    }

    bool returnBook() {
        if (issuedCopies > 0) {
            issuedCopies--;
            return true;
        }
        return false;
    }

    void setTotalCopies(int n) { totalCopies = n; }
    void setIssuedCopies(int n) { issuedCopies = n; }
};

typedef std::shared_ptr<Book> BookPtr;
