#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <utility>
#include <string>
#include <vector>

#include "token.hpp"
#include "value.hpp"  // NativeError

namespace ms {

// Objects of the VM heap. Every object starts with the Obj header and is owned
// by the Heap, never by smart pointers: references between objects are plain
// pointers, so cycles are fine and reclaiming them is the collector's job.
enum class ObjType : std::uint8_t { String, List, Map, Function, Closure, Upvalue, Native };

struct Obj {
    explicit Obj(ObjType t) : type(t) {}
    ObjType type;
    bool marked = false;
    Obj* next = nullptr;  // intrusive list of every allocated object
};

struct VValue {
    enum class Tag : std::uint8_t { Nil, Bool, Number, Object };

    Tag tag = Tag::Nil;
    union {
        bool boolean;
        double number;
        Obj* obj;
    } as = {};

    static VValue fromBool(bool b) {
        VValue v;
        v.tag = Tag::Bool;
        v.as.boolean = b;
        return v;
    }
    static VValue fromNumber(double d) {
        VValue v;
        v.tag = Tag::Number;
        v.as.number = d;
        return v;
    }
    static VValue fromObj(Obj* o) {
        VValue v;
        v.tag = Tag::Object;
        v.as.obj = o;
        return v;
    }

    bool isNil() const { return tag == Tag::Nil; }
    bool isBool() const { return tag == Tag::Bool; }
    bool isNumber() const { return tag == Tag::Number; }
    bool isObj() const { return tag == Tag::Object; }
    bool isObjType(ObjType t) const { return tag == Tag::Object && as.obj->type == t; }
};

// Compiled code of one function.
struct Chunk {
    std::vector<std::uint8_t> code;
    std::vector<Span> spans;  // source span of every code byte (same length as code)
    std::vector<VValue> constants;
};

struct ObjString : Obj {
    explicit ObjString(std::string s) : Obj(ObjType::String), text(std::move(s)) {}
    std::string text;
};

struct ObjList : Obj {
    ObjList() : Obj(ObjType::List) {}
    std::vector<VValue> items;
};

struct ObjMap : Obj {
    ObjMap() : Obj(ObjType::Map) {}
    std::map<std::string, VValue> entries;  // sorted keys: deterministic output
};

struct ObjFunction : Obj {
    ObjFunction(std::string n, std::size_t a) : Obj(ObjType::Function), name(std::move(n)), arity(a) {}
    std::string name;  // "<script>" for the top level, empty for anonymous functions
    std::size_t arity;
    std::size_t upvalueCount = 0;
    Chunk chunk;
};

struct ObjUpvalue : Obj {
    explicit ObjUpvalue(VValue* slot) : Obj(ObjType::Upvalue), location(slot) {}
    VValue* location;           // points into the VM stack while open, at `closed` afterwards
    VValue closed;
    ObjUpvalue* nextOpen = nullptr;
};

struct ObjClosure : Obj {
    explicit ObjClosure(ObjFunction* f) : Obj(ObjType::Closure), function(f), upvalues(f->upvalueCount, nullptr) {}
    ObjFunction* function;
    std::vector<ObjUpvalue*> upvalues;
};

class Heap;
using VmNativeImpl = VValue (*)(Heap& heap, VValue* args);

struct ObjNative : Obj {
    ObjNative(std::string n, std::size_t a, VmNativeImpl f) : Obj(ObjType::Native), name(std::move(n)), arity(a), impl(f) {}
    std::string name;
    std::size_t arity;
    VmNativeImpl impl;
};

class Heap {
public:
    Heap() = default;
    ~Heap();
    Heap(const Heap&) = delete;
    Heap& operator=(const Heap&) = delete;

    ObjString* newString(std::string text) { return allocate<ObjString>(std::move(text)); }
    ObjList* newList() { return allocate<ObjList>(); }
    ObjMap* newMap() { return allocate<ObjMap>(); }
    ObjFunction* newFunction(std::string name, std::size_t arity) { return allocate<ObjFunction>(std::move(name), arity); }
    ObjClosure* newClosure(ObjFunction* f) { return allocate<ObjClosure>(f); }
    ObjUpvalue* newUpvalue(VValue* slot) { return allocate<ObjUpvalue>(slot); }
    ObjNative* newNative(std::string name, std::size_t arity, VmNativeImpl impl) {
        return allocate<ObjNative>(std::move(name), arity, impl);
    }

    std::size_t objectCount() const { return count_; }
    std::size_t collections() const { return collections_; }

    // Stress mode: a collection is requested after every allocation. Used by tests and CI
    // to flush out objects that are reachable but not registered as roots.
    void setStress(bool on) { stress_ = on; }

    // The VM asks this at instruction boundaries, where every live value is in a root.
    bool shouldCollect() const { return stress_ ? allocatedSinceGc_ > 0 : count_ >= nextGc_; }

    // Mark-and-sweep. markRoots must call mark() for every root; everything not
    // reachable from them is freed.
    void collect(const std::function<void(Heap&)>& markRoots);

    void mark(Obj* obj);
    void mark(const VValue& value) {
        if (value.isObj()) {
            mark(value.as.obj);
        }
    }

private:
    template <class T, class... Args>
    T* allocate(Args&&... args) {
        T* obj = new T(std::forward<Args>(args)...);
        obj->next = objects_;
        objects_ = obj;
        ++count_;
        ++allocatedSinceGc_;
        return obj;
    }

    void blacken(Obj* obj);
    void sweep();

    Obj* objects_ = nullptr;
    std::size_t count_ = 0;
    std::size_t nextGc_ = 1024;
    std::size_t allocatedSinceGc_ = 0;
    std::size_t collections_ = 0;
    bool stress_ = false;
    std::vector<Obj*> gray_;  // marked objects whose children are not yet marked
};

bool isTruthy(const VValue& v);
const char* typeName(const VValue& v);
std::string display(const VValue& v);
std::string repr(const VValue& v);
bool valuesEqual(const VValue& a, const VValue& b);

}  // namespace ms
