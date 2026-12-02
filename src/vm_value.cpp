#include "vm_value.hpp"

#include <algorithm>

#include "bytecode.hpp"
#include "format.hpp"

namespace ms {
namespace {

constexpr int kMaxPrintDepth = 8;

std::string render(const VValue& v, bool quoteStrings, int depth) {
    switch (v.tag) {
        case VValue::Tag::Nil: return "nil";
        case VValue::Tag::Bool: return v.as.boolean ? "true" : "false";
        case VValue::Tag::Number: return formatNumber(v.as.number);
        case VValue::Tag::Object: break;
    }
    const Obj* obj = v.as.obj;
    std::string out;
    switch (obj->type) {
        case ObjType::String: {
            const std::string& text = static_cast<const ObjString*>(obj)->text;
            out = quoteStrings ? quoteString(text) : text;
            break;
        }
        case ObjType::List: {
            if (depth >= kMaxPrintDepth) {
                out = "[...]";
                break;
            }
            out = "[";
            bool first = true;
            for (const VValue& item : static_cast<const ObjList*>(obj)->items) {
                if (!first) {
                    out += ", ";
                }
                first = false;
                out += render(item, true, depth + 1);
            }
            out += "]";
            break;
        }
        case ObjType::Map: {
            if (depth >= kMaxPrintDepth) {
                out = "{...}";
                break;
            }
            out = "{";
            bool first = true;
            for (const auto& entry : static_cast<const ObjMap*>(obj)->entries) {
                if (!first) {
                    out += ", ";
                }
                first = false;
                out += quoteString(entry.first) + ": " + render(entry.second, true, depth + 1);
            }
            out += "}";
            break;
        }
        case ObjType::Function: {
            const std::string& name = static_cast<const ObjFunction*>(obj)->name;
            out = name.empty() ? "<fn>" : "<fn " + name + ">";
            break;
        }
        case ObjType::Closure: {
            const std::string& name = static_cast<const ObjClosure*>(obj)->function->name;
            out = name.empty() ? "<fn>" : "<fn " + name + ">";
            break;
        }
        case ObjType::Native:
            out = "<native " + static_cast<const ObjNative*>(obj)->name + ">";
            break;
        case ObjType::Upvalue:
            out = "<upvalue>";
            break;
    }
    return out;
}

}  // namespace

namespace {

void destroyObject(Obj* obj) {
    switch (obj->type) {
        case ObjType::String: delete static_cast<ObjString*>(obj); break;
        case ObjType::List: delete static_cast<ObjList*>(obj); break;
        case ObjType::Map: delete static_cast<ObjMap*>(obj); break;
        case ObjType::Function: delete static_cast<ObjFunction*>(obj); break;
        case ObjType::Closure: delete static_cast<ObjClosure*>(obj); break;
        case ObjType::Upvalue: delete static_cast<ObjUpvalue*>(obj); break;
        case ObjType::Native: delete static_cast<ObjNative*>(obj); break;
    }
}

}  // namespace

Heap::~Heap() {
    Obj* obj = objects_;
    while (obj != nullptr) {
        Obj* next = obj->next;
        destroyObject(obj);
        obj = next;
    }
}

void Heap::mark(Obj* obj) {
    if (obj == nullptr || obj->marked) {
        return;
    }
    obj->marked = true;
    gray_.push_back(obj);
}

// Marks everything that obj points to.
void Heap::blacken(Obj* obj) {
    switch (obj->type) {
        case ObjType::String:
        case ObjType::Native:
            break;
        case ObjType::List:
            for (const VValue& item : static_cast<ObjList*>(obj)->items) {
                mark(item);
            }
            break;
        case ObjType::Map:
            for (const auto& entry : static_cast<ObjMap*>(obj)->entries) {
                mark(entry.second);
            }
            break;
        case ObjType::Function:
            for (const VValue& c : static_cast<ObjFunction*>(obj)->chunk.constants) {
                mark(c);
            }
            break;
        case ObjType::Closure: {
            ObjClosure* closure = static_cast<ObjClosure*>(obj);
            mark(closure->function);
            for (ObjUpvalue* up : closure->upvalues) {
                mark(up);
            }
            break;
        }
        case ObjType::Upvalue:
            // The value of an open upvalue lives on the VM stack, which is a root.
            mark(static_cast<ObjUpvalue*>(obj)->closed);
            break;
    }
}

void Heap::sweep() {
    Obj** link = &objects_;
    while (*link != nullptr) {
        Obj* obj = *link;
        if (obj->marked) {
            obj->marked = false;
            link = &obj->next;
        } else {
            *link = obj->next;
            destroyObject(obj);
            --count_;
        }
    }
}

void Heap::collect(const std::function<void(Heap&)>& markRoots) {
    markRoots(*this);
    while (!gray_.empty()) {
        Obj* obj = gray_.back();
        gray_.pop_back();
        blacken(obj);
    }
    sweep();
    allocatedSinceGc_ = 0;
    nextGc_ = std::max<std::size_t>(1024, count_ * 2);
    ++collections_;
}

bool isTruthy(const VValue& v) {
    if (v.isNil()) {
        return false;
    }
    if (v.isBool()) {
        return v.as.boolean;
    }
    return true;
}

const char* typeName(const VValue& v) {
    const char* name = "function";
    switch (v.tag) {
        case VValue::Tag::Nil: name = "nil"; break;
        case VValue::Tag::Bool: name = "bool"; break;
        case VValue::Tag::Number: name = "number"; break;
        case VValue::Tag::Object:
            if (v.as.obj->type == ObjType::String) {
                name = "string";
            } else if (v.as.obj->type == ObjType::List) {
                name = "list";
            } else if (v.as.obj->type == ObjType::Map) {
                name = "map";
            }
            break;
    }
    return name;
}

std::string display(const VValue& v) {
    return render(v, false, 0);
}

std::string repr(const VValue& v) {
    return render(v, true, 0);
}

bool valuesEqual(const VValue& a, const VValue& b) {
    if (a.tag != b.tag) {
        return false;
    }
    bool equal = false;
    switch (a.tag) {
        case VValue::Tag::Nil: equal = true; break;
        case VValue::Tag::Bool: equal = a.as.boolean == b.as.boolean; break;
        case VValue::Tag::Number: equal = a.as.number == b.as.number; break;
        case VValue::Tag::Object:
            if (a.as.obj->type == ObjType::String && b.as.obj->type == ObjType::String) {
                equal = static_cast<const ObjString*>(a.as.obj)->text == static_cast<const ObjString*>(b.as.obj)->text;
            } else {
                equal = a.as.obj == b.as.obj;  // lists, maps, functions: identity
            }
            break;
    }
    return equal;
}

const char* opName(OpCode op) {
    const char* name = "?";
    switch (op) {
        case OpCode::Constant: name = "CONSTANT"; break;
        case OpCode::Nil: name = "NIL"; break;
        case OpCode::True: name = "TRUE"; break;
        case OpCode::False: name = "FALSE"; break;
        case OpCode::Pop: name = "POP"; break;
        case OpCode::GetLocal: name = "GET_LOCAL"; break;
        case OpCode::SetLocal: name = "SET_LOCAL"; break;
        case OpCode::GetGlobal: name = "GET_GLOBAL"; break;
        case OpCode::DefineGlobal: name = "DEFINE_GLOBAL"; break;
        case OpCode::SetGlobal: name = "SET_GLOBAL"; break;
        case OpCode::GetUpvalue: name = "GET_UPVALUE"; break;
        case OpCode::SetUpvalue: name = "SET_UPVALUE"; break;
        case OpCode::Add: name = "ADD"; break;
        case OpCode::Sub: name = "SUB"; break;
        case OpCode::Mul: name = "MUL"; break;
        case OpCode::Div: name = "DIV"; break;
        case OpCode::Mod: name = "MOD"; break;
        case OpCode::Eq: name = "EQ"; break;
        case OpCode::Ne: name = "NE"; break;
        case OpCode::Lt: name = "LT"; break;
        case OpCode::Le: name = "LE"; break;
        case OpCode::Gt: name = "GT"; break;
        case OpCode::Ge: name = "GE"; break;
        case OpCode::Neg: name = "NEG"; break;
        case OpCode::Not: name = "NOT"; break;
        case OpCode::Print: name = "PRINT"; break;
        case OpCode::Jump: name = "JUMP"; break;
        case OpCode::JumpIfFalse: name = "JUMP_IF_FALSE"; break;
        case OpCode::JumpIfTrue: name = "JUMP_IF_TRUE"; break;
        case OpCode::Loop: name = "LOOP"; break;
        case OpCode::IterPrep: name = "ITER_PREP"; break;
        case OpCode::ForNext: name = "FOR_NEXT"; break;
        case OpCode::Call: name = "CALL"; break;
        case OpCode::Closure: name = "CLOSURE"; break;
        case OpCode::CloseUpvalue: name = "CLOSE_UPVALUE"; break;
        case OpCode::Return: name = "RETURN"; break;
        case OpCode::BuildList: name = "BUILD_LIST"; break;
        case OpCode::BuildMap: name = "BUILD_MAP"; break;
        case OpCode::GetIndex: name = "GET_INDEX"; break;
        case OpCode::SetIndex: name = "SET_INDEX"; break;
    }
    return name;
}

}  // namespace ms
