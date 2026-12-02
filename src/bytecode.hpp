#pragma once

#include <cstdint>

namespace ms {

// One byte per opcode, followed by 0-3 operand bytes (see docs/bytecode.md).
// Operand legend: u8 = one byte, u16 = two bytes big-endian.
enum class OpCode : std::uint8_t {
    Constant,       // u16 constant index          push constants[i]
    Nil,            //                             push nil
    True,           //                             push true
    False,          //                             push false
    Pop,            //                             discard the top value
    GetLocal,       // u8 slot                     push stack[base + slot]
    SetLocal,       // u8 slot                     stack[base + slot] = top (value stays)
    GetGlobal,      // u16 name constant           push globals[name]
    DefineGlobal,   // u16 name constant           globals[name] = pop
    SetGlobal,      // u16 name constant           globals[name] = top (value stays)
    GetUpvalue,     // u8 index                    push *closure.upvalues[i]
    SetUpvalue,     // u8 index                    *closure.upvalues[i] = top (value stays)
    Add, Sub, Mul, Div, Mod,                       // pop b, pop a, push a op b
    Eq, Ne, Lt, Le, Gt, Ge,                        // pop b, pop a, push bool
    Neg,            //                             numeric negation
    Not,            //                             logical not
    Print,          //                             pop and print
    Jump,           // u16 offset                  ip += offset
    JumpIfFalse,    // u16 offset                  if top is falsy: ip += offset (top stays)
    JumpIfTrue,     // u16 offset                  if top is truthy: ip += offset (top stays)
    Loop,           // u16 offset                  ip -= offset
    IterPrep,       //                             top: list/string stay, map becomes list of keys
    ForNext,        // u8 slot, u16 offset         loop step over iterable at slot (index at slot+1)
    Call,           // u8 argc                     call stack[sp - argc - 1]
    Closure,        // u16 function const, then (u8 isLocal, u8 index) per upvalue
    CloseUpvalue,   //                             close the upvalue for the top slot, pop it
    Return,         //                             return top of stack to the caller
    BuildList,      // u16 count                   pop count values, push a list
    BuildMap,       // u16 count                   pop count (key, value) pairs, push a map
    GetIndex,       //                             pop key, pop object, push object[key]
    SetIndex        //                             pop value, key, object; object[key] = value; push value
};

const char* opName(OpCode op);

}  // namespace ms
