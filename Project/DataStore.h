#pragma once
#include "BookMap.h"

// Reads and writes library.dat in the Java serialization format used by the original
// application, so data files can be exchanged with it in both directions.
class DataStore {
public:
    static void save(const BookMap& books);
    static BookMap load();
};
