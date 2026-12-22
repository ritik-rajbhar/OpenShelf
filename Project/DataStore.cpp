#include "DataStore.h"
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace {

const char* const DATA_FILE = "library.dat";

// Java Object Serialization Stream Protocol constants.
enum {
    TC_NULL = 0x70, TC_REFERENCE, TC_CLASSDESC, TC_OBJECT, TC_STRING, TC_ARRAY, TC_CLASS,
    TC_BLOCKDATA, TC_ENDBLOCKDATA, TC_RESET, TC_BLOCKDATALONG, TC_EXCEPTION, TC_LONGSTRING
};
const uint32_t BASE_HANDLE = 0x7E0000;
const int SC_WRITE_METHOD = 1, SC_SERIALIZABLE = 2;
const uint64_t UID_LINKED_HASH_MAP = 0x34C04E5C106CC0FBull;
const uint64_t UID_HASH_MAP = 0x0507DAC1C31660D1ull;
const uint64_t UID_INTEGER = 0x12E2A0A4F7818738ull;
const uint64_t UID_NUMBER = 0x86AC951D0B94E08Bull;
const uint64_t UID_BOOK = 1;

struct FileCloser {
    void operator()(FILE* f) const { fclose(f); }
};
typedef std::unique_ptr<FILE, FileCloser> File;

// ---------------------------------------------------------------- writing

class Writer {
    std::vector<uint8_t> out;
    uint32_t nextHandle = BASE_HANDLE;
    std::unordered_map<const std::wstring*, uint32_t> strings;
    uint32_t integerDesc = 0, bookDesc = 0;

    void u1(int v) { out.push_back((uint8_t)v); }
    void u2(int v) { u1(v >> 8); u1(v); }
    void i4(uint32_t v) { u2(v >> 16); u2(v & 0xFFFF); }
    void i8(uint64_t v) { i4((uint32_t)(v >> 32)); i4((uint32_t)v); }
    void name(const char* s) {
        size_t n = strlen(s);
        u2((int)n);
        out.insert(out.end(), s, s + n);
    }
    void reference(uint32_t h) { u1(TC_REFERENCE); i4(h); }

    uint32_t classDesc(const char* cls, uint64_t uid, int flags, int fields) {
        u1(TC_CLASSDESC);
        name(cls);
        i8(uid);
        u1(flags);
        u2(fields);
        return nextHandle++;
    }
    void field(char type, const char* n) { u1(type); name(n); }
    void endDesc(bool noSuper) {
        u1(TC_ENDBLOCKDATA);
        if (noSuper) u1(TC_NULL);
    }

    // "Modified UTF-8": UTF-16 units encoded one by one, NUL as two bytes.
    void string(const StringPtr& s) {
        if (!s) { u1(TC_NULL); return; }
        auto it = strings.find(s.get());
        if (it != strings.end()) { reference(it->second); return; }
        strings[s.get()] = nextHandle++;

        uint64_t len = 0;
        for (wchar_t c : *s) len += (c >= 1 && c <= 0x7F) ? 1 : c > 0x7FF ? 3 : 2;
        if (len <= 0xFFFF) { u1(TC_STRING); u2((int)len); }
        else { u1(TC_LONGSTRING); i8(len); }
        for (wchar_t c : *s) {
            if (c >= 1 && c <= 0x7F) u1(c);
            else if (c > 0x7FF) { u1(0xE0 | (c >> 12)); u1(0x80 | ((c >> 6) & 0x3F)); u1(0x80 | (c & 0x3F)); }
            else { u1(0xC0 | (c >> 6)); u1(0x80 | (c & 0x3F)); }
        }
    }

    void integer(int v) {
        u1(TC_OBJECT);
        if (integerDesc) reference(integerDesc);
        else {
            integerDesc = classDesc("java.lang.Integer", UID_INTEGER, SC_SERIALIZABLE, 1);
            field('I', "value");
            endDesc(false);
            classDesc("java.lang.Number", UID_NUMBER, SC_SERIALIZABLE, 0);
            endDesc(true);
        }
        nextHandle++;
        i4(v);
    }

    void book(const Book& b) {
        u1(TC_OBJECT);
        if (bookDesc) reference(bookDesc);
        else {
            bookDesc = classDesc("Book", UID_BOOK, SC_SERIALIZABLE, 5);
            field('I', "id");
            field('I', "issuedCopies");
            field('I', "totalCopies");
            field('L', "author");
            uint32_t type = nextHandle++;
            u1(TC_STRING);
            name("Ljava/lang/String;");
            field('L', "title");
            reference(type);
            endDesc(true);
        }
        nextHandle++;
        i4(b.getId());
        i4(b.getIssuedCopies());
        i4(b.getTotalCopies());
        string(b.getAuthorPtr());
        string(b.getTitlePtr());
    }

public:
    const std::vector<uint8_t>& write(const BookMap& books) {
        out.reserve(256 + books.size() * 96);
        i4(0xACED0005);
        u1(TC_OBJECT);
        classDesc("java.util.LinkedHashMap", UID_LINKED_HASH_MAP, SC_SERIALIZABLE, 1);
        field('Z', "accessOrder");
        endDesc(false);
        classDesc("java.util.HashMap", UID_HASH_MAP, SC_SERIALIZABLE | SC_WRITE_METHOD, 2);
        field('F', "loadFactor");
        field('I', "threshold");
        endDesc(true);
        nextHandle++;

        i4(0x3F400000);     // loadFactor 0.75f
        i4(books.getThreshold());
        u1(TC_BLOCKDATA);
        u1(8);
        i4(books.getCapacity());
        i4((uint32_t)books.size());
        for (const BookPtr& b : books.values()) {
            integer(b->getId());
            book(*b);
        }
        u1(TC_ENDBLOCKDATA);
        u1(0);              // accessOrder = false
        return out;
    }
};

// ---------------------------------------------------------------- reading

struct ClassDesc;
typedef std::shared_ptr<ClassDesc> DescPtr;

struct ClassDesc {
    std::string name;
    int flags = 0;
    std::vector<std::pair<char, std::string>> fields;
    DescPtr super;
};

// Any object found in the stream; only the member matching its type is set.
struct Object {
    DescPtr desc;
    StringPtr string;
    BookPtr book;
    std::shared_ptr<BookMap> map;
    int integer = 0;
    bool isInteger = false;
};
typedef std::shared_ptr<Object> ObjectPtr;

class Reader {
    const std::vector<uint8_t>& in;
    size_t pos = 0;
    std::vector<ObjectPtr> handles;

    [[noreturn]] static void corrupt(const std::string& why) { throw std::runtime_error(why); }

    void need(uint64_t n) const { if (n > in.size() - pos) corrupt("unexpected end of file"); }
    int u1() { need(1); return in[pos++]; }
    int u2() { int h = u1(); return h << 8 | u1(); }
    uint32_t i4() { uint32_t h = u2(); return h << 16 | u2(); }
    uint64_t i8() { uint64_t h = i4(); return h << 32 | i4(); }

    std::wstring utf(uint64_t len) {
        need(len);
        size_t end = pos + (size_t)len;
        std::wstring s;
        s.reserve((size_t)len);
        while (pos < end) {
            int c = in[pos++];
            int more = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : -1;
            if (more < 0 || end - pos < (size_t)more) corrupt("malformed string");
            int v = more == 0 ? c : more == 1 ? c & 0x1F : c & 0x0F;
            while (more--) {
                int d = in[pos++];
                if ((d & 0xC0) != 0x80) corrupt("malformed string");
                v = v << 6 | (d & 0x3F);
            }
            s += (wchar_t)v;
        }
        return s;
    }
    std::string name() {
        std::wstring w = utf(u2());
        return std::string(w.begin(), w.end());
    }

    ObjectPtr newHandle() {
        handles.push_back(std::make_shared<Object>());
        return handles.back();
    }
    ObjectPtr reference() {
        uint32_t h = i4() - BASE_HANDLE;
        if (h >= handles.size()) corrupt("invalid handle");
        return handles[h];
    }

    ObjectPtr string(int tag) {
        // Java loads every empty string as the same object, which matters when saving again.
        static const StringPtr empty = std::make_shared<const std::wstring>();
        ObjectPtr o = newHandle();
        std::wstring s = utf(tag == TC_STRING ? u2() : i8());
        o->string = s.empty() ? empty : std::make_shared<const std::wstring>(std::move(s));
        return o;
    }

    DescPtr classDesc(int depth = 0) {
        int tag = u1();
        if (tag == TC_NULL) return DescPtr();
        if (tag == TC_REFERENCE) {
            DescPtr d = reference()->desc;
            if (!d) corrupt("invalid class reference");
            return d;
        }
        if (tag != TC_CLASSDESC || depth > 8) corrupt("invalid class descriptor");
        DescPtr d = std::make_shared<ClassDesc>();
        d->name = name();
        uint64_t uid = i8();
        newHandle()->desc = d;
        d->flags = u1();
        for (int n = u2(); n > 0; n--) {
            char type = (char)u1();
            std::string field = name();
            if (type == 'L' || type == '[') object();   // the field's type name
            d->fields.emplace_back(type, field);
        }
        if (u1() != TC_ENDBLOCKDATA) corrupt("unexpected class annotation");
        d->super = classDesc(depth + 1);

        const struct { const char* name; uint64_t uid; } known[] = {
            {"java.util.LinkedHashMap", UID_LINKED_HASH_MAP}, {"java.util.HashMap", UID_HASH_MAP},
            {"java.lang.Integer", UID_INTEGER}, {"java.lang.Number", UID_NUMBER}, {"Book", UID_BOOK}};
        for (auto& k : known)
            if (d->name == k.name) {
                if (uid != k.uid) corrupt("incompatible version of class " + d->name);
                return d;
            }
        corrupt("unknown class " + d->name);
    }

    struct Fields {
        std::unordered_map<std::string, int> ints;
        std::unordered_map<std::string, StringPtr> strings;
    };
    void fields(const ClassDesc& d, Fields& f) {
        for (auto& e : d.fields) {
            switch (e.first) {
                case 'Z': case 'B': f.ints[e.second] = u1(); break;
                case 'C': case 'S': f.ints[e.second] = u2(); break;
                case 'I': case 'F': f.ints[e.second] = (int)i4(); break;
                case 'J': case 'D': i8(); break;
                case 'L': {
                    ObjectPtr o = object();
                    if (o && !o->string) corrupt("field " + e.second + " is not a string");
                    if (o) f.strings[e.second] = o->string;
                    break;
                }
                default: corrupt("unsupported field type");
            }
        }
    }

    void mapEntries(BookMap& map) {
        if (u1() != TC_BLOCKDATA || u1() != 8) corrupt("invalid map data");
        i4();               // capacity, recomputed from the size as Java does
        int n = (int)i4();
        if (n < 0 || (size_t)n > in.size()) corrupt("invalid map size");
        map.presize(n);
        while (n--) {
            ObjectPtr key = object(), value = object();
            if (!key || !key->isInteger || !value || !value->book) corrupt("unexpected map entry");
            map.put(key->integer, value->book);
        }
        if (u1() != TC_ENDBLOCKDATA) corrupt("invalid map data");
    }

    ObjectPtr object() {
        int tag = u1();
        switch (tag) {
            case TC_NULL: return ObjectPtr();
            case TC_REFERENCE: return reference();
            case TC_STRING: case TC_LONGSTRING: return string(tag);
            case TC_OBJECT: break;
            default: corrupt("unexpected data");
        }
        DescPtr d = classDesc();
        if (!d) corrupt("object without class");
        ObjectPtr o = newHandle();
        if (d->name == "java.util.LinkedHashMap" || d->name == "java.util.HashMap") {
            // The only map in a valid file is the outermost object.
            if (handles[0]->map || handles.size() > 3) corrupt("unexpected nested map");
            o->map = std::make_shared<BookMap>();
        }
        std::vector<const ClassDesc*> chain;        // data is stored superclass first
        for (const ClassDesc* c = d.get(); c; c = c->super.get()) chain.insert(chain.begin(), c);
        Fields f;
        for (const ClassDesc* c : chain) {
            fields(*c, f);
            if (c->name == "java.util.HashMap") mapEntries(*o->map);
            else if (c->flags & SC_WRITE_METHOD) corrupt("unexpected custom data");
        }
        if (d->name == "java.lang.Integer") {
            o->isInteger = true;
            o->integer = f.ints["value"];
        } else if (d->name == "Book") {
            o->book = std::make_shared<Book>(f.ints["id"], f.strings["title"], f.strings["author"],
                                             f.ints["totalCopies"], f.ints["issuedCopies"]);
        }
        return o;
    }

public:
    explicit Reader(const std::vector<uint8_t>& data) : in(data) {}

    BookMap read() {
        if (i4() != 0xACED0005) corrupt("invalid stream header");
        ObjectPtr o = object();
        if (!o || !o->map) corrupt("file does not contain a library");
        return std::move(*o->map);
    }
};

} // namespace

void DataStore::save(const BookMap& books) {
    Writer writer;
    const std::vector<uint8_t>& data = writer.write(books);
    File f(fopen(DATA_FILE, "wb"));
    if (!f) {
        perror(DATA_FILE);
        return;
    }
    if (fwrite(data.data(), 1, data.size(), f.get()) != data.size() || fflush(f.get()) != 0)
        perror(DATA_FILE);
}

BookMap DataStore::load() {
    File f(fopen(DATA_FILE, "rb"));
    if (!f) {
        if (errno != ENOENT) perror(DATA_FILE);
        return BookMap();
    }
    std::vector<uint8_t> data;
    uint8_t buf[65536];
    for (size_t n; (n = fread(buf, 1, sizeof buf, f.get())) > 0;) data.insert(data.end(), buf, buf + n);
    try {
        if (ferror(f.get())) throw std::runtime_error("read error");
        return Reader(data).read();
    } catch (const std::exception& e) {
        fprintf(stderr, "%s: %s\n", DATA_FILE, e.what());
        return BookMap();
    }
}
