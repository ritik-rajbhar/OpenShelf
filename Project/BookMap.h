#pragma once
#include "Book.h"
#include <list>
#include <unordered_map>

// Counterpart of Java's LinkedHashMap<Integer, Book>: O(1) lookup, insert and remove,
// iterated in insertion order. It also tracks the table capacity a Java HashMap would
// have, because that number is part of the saved file.
class BookMap {
public:
    typedef std::list<BookPtr> Books;

private:
    Books order;
    std::unordered_map<int, Books::iterator> index;
    int capacity = 0;   // 0 = table not allocated yet
    int threshold = 0;

    int bucket(int key) const {
        unsigned h = (unsigned)key;
        return (int)((h ^ (h >> 16)) & (unsigned)(capacity - 1));
    }
    void grow() {
        capacity *= 2;
        threshold *= 2;
    }

public:
    const Books& values() const { return order; }
    size_t size() const { return order.size(); }
    int getCapacity() const { return capacity; }
    int getThreshold() const { return threshold; }

    // Sizes the table the way HashMap.readObject does for n stored entries.
    void presize(int n) {
        if (n <= 0) return;
        float wanted = (float)n / 0.75f + 1.0f;
        capacity = 16;
        while (capacity < (1 << 30) && capacity < (int)wanted) capacity *= 2;
        threshold = (int)(capacity * 0.75f);
        index.reserve(n);
    }

    BookPtr get(int id) const {
        auto it = index.find(id);
        return it == index.end() ? BookPtr() : *it->second;
    }
    bool containsKey(int id) const { return index.count(id) != 0; }

    void put(int id, BookPtr b) {
        auto it = index.find(id);
        if (it != index.end()) {
            *it->second = std::move(b);
            return;
        }
        if (capacity == 0) {
            capacity = 16;
            threshold = 12;
        }
        if (capacity < 64) {    // small tables also grow when one bucket gets its 9th entry
            int same = 0;
            for (auto& e : index) same += bucket(e.first) == bucket(id);
            if (same >= 8) grow();
        }
        index[id] = order.insert(order.end(), std::move(b));
        if ((int)order.size() > threshold) grow();
    }

    bool remove(int id) {
        auto it = index.find(id);
        if (it == index.end()) return false;
        order.erase(it->second);
        index.erase(it);
        return true;
    }
};
