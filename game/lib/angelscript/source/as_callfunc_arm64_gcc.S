//
//  AngelCode Scripting Library
//  Copyright (c) 2020-2020 Andreas Jonsson
//
//  This software is provided 'as-is', without any express or implied
//  warranty. In no event will the authors be held liable for any
//  damages arising from the use of this software.
//
//  Permission is granted to anyone to use this software for any
//  purpose, including commercial applications, and to alter it and
//  redistribute it freely, subject to the following restrictions:
//
//  1. The origin of this software must not be misrepresented// you
//     must not claim that you wrote the original software. If you use
//     this software in a product, an acknowledgment in the product
//     documentation would be appreciated but is not required.
//
//  2. Altered source versions must be plainly marked as such, and
//     must not be misrepresented as being the original software.
//
//  3. This notice may not be removed or altered from any source
//     distribution.
//
//  The original version of this library can be located at:
//  http://www.angelcode.com/angelscript/
//
//  Andreas Jonsson
//  andreas@angelcode.com
//


// Assembly routines for the ARM64/AArch64 call convention used for Linux
// Written by Max Waine in July 2020, based on as_callfunc_arm_msvc.asm,
// with assistance & guidance provided by Sir Kane

// Compile with GCC/GAS

#ifdef __APPLE__
#define AS_SYM(x) _##x
#define AS_CFI(...)
#else
#define AS_SYM(x) x
#define AS_CFI(...) __VA_ARGS__
.arch armv8-a
#endif
.text

.global AS_SYM(GetHFAReturnDouble)
.global AS_SYM(GetHFAReturnFloat)
.global AS_SYM(CallARM64Ret128)
.global AS_SYM(CallARM64RetInMemory)
.global AS_SYM(CallARM64Double)
.global AS_SYM(CallARM64Float)
.global AS_SYM(CallARM64)

#if !defined(__APPLE__) && !defined(_WIN32)
.type GetHFAReturnDouble, %function
.type GetHFAReturnFloat, %function
.type CallARM64Ret128, %function
.type CallARM64RetInMemory, %function
.type CallARM64Double, %function
.type CallARM64Float, %function
.type CallARM64, %function
#endif

.align  2
AS_SYM(GetHFAReturnDouble):
    adr     x9, populateDoubles
    sub     x9, x9, x1, lsr 1 // x9 -= returnSize >> 1; (/2 because double is 2x instruction size)
    br      x9

    str     d3, [x0, #0x18]
    str     d2, [x0, #0x10]
    str     d1, [x1]
    str     d0, [x0]
populateDoubles:

    ret

.align  2
AS_SYM(GetHFAReturnFloat):
    adr     x9, populateFloats
    sub     x9, x9, x2 // x9 -= returnSize; (already 4 bytes per return)
    br      x9

    str     s3, [x1, #0x4]
    str     s2, [x1]
    str     s1, [x0, #0x4]
    str     s0, [x0]
populateFloats:

    ret


//[returnType] CallARM64[type](
//    const asQWORD *gpRegArgs,    asQWORD numGPRegArgs,
//    const asQWORD *floatRegArgs, asQWORD numFloatRegArgs,
//    const asQWORD *stackArgs,    asQWORD numStackArgs,
//    asFUNCTION_t func
//)
.align  2
AS_SYM(CallARM64Double):
AS_SYM(CallARM64Float):
AS_SYM(CallARM64):
    AS_CFI(.cfi_startproc)
    stp     fp, lr, [sp,#-0x20]!
    str     x20, [sp,#0x10]
    AS_CFI(.cfi_def_cfa_offset 0x20)
    AS_CFI(.cfi_offset 20,  0x10)
    AS_CFI(.cfi_offset fp, -0x20)
    AS_CFI(.cfi_offset lr, -0x18)
    mov     fp, sp

    mov     x20, #0

    cbz     x5, stackArgsLoopEnd

    // Align count to 2, then multiply by 8, resulting in a size aligned to 16
    add x20, x5,  #1
    lsl x20, x20, #3
    and x20, x20, #-0x10
    // Multiply count by 8
    lsl x10, x5, #3
    sub sp, sp, x20
stackArgsLoopStart:
    ldp     x9,x11, [x4],#16
    stp     x9,x11, [sp],#16
    subs    x10, x10, #16
    bgt     stackArgsLoopStart
stackArgsLoopEnd:

    // Calculate amount to jump forward, avoiding pointless instructions
    adr     x9, populateFloatRegisterArgsEnd
    sub     x9, x9, x3, lsl 2 // x9 -= numFloatRegArgs * 4
    br      x9

    ldr     d7, [x2, #0x38]
    ldr     d6, [x2, #0x30]
    ldr     d5, [x2, #0x28]
    ldr     d4, [x2, #0x20]
    ldr     d3, [x2, #0x18]
    ldr     d2, [x2, #0x10]
    ldr     d1, [x2, #0x08]
    ldr     d0, [x2]
populateFloatRegisterArgsEnd:

    mov     x15, x6
    // Calculate amount to jump forward, avoiding pointless instructions
    adr     x9, populateGPRegisterArgsEnd
    sub     x9, x9, x1, lsl 2 // x9 -= numGPRegArgs * 4
    br      x9

    ldr     x7, [x0, #0x38]
    ldr     x6, [x0, #0x30]
    ldr     x5, [x0, #0x28]
    ldr     x4, [x0, #0x20]
    ldr     x3, [x0, #0x18]
    ldr     x2, [x0, #0x10]
    ldr     x1, [x0, #0x08]
    ldr     x0, [x0]
populateGPRegisterArgsEnd:

    // Actually call function
    sub     sp, sp, x20
    blr     x15
    add     sp, sp, x20

    ldr     x20, [sp,#0x10]
    ldp     fp, lr, [sp],#0x20

    AS_CFI(.cfi_restore lr)
    AS_CFI(.cfi_restore fp)
    AS_CFI(.cfi_restore 20)
    AS_CFI(.cfi_def_cfa_offset 0)
    ret
    AS_CFI(.cfi_endproc)

.align  2
AS_SYM(CallARM64Ret128):
    AS_CFI(.cfi_startproc)
    stp     fp, lr, [sp,#-0x20]!
    str     x20, [sp,#0x10]
    AS_CFI(.cfi_def_cfa_offset 0x20)
    AS_CFI(.cfi_offset 20,  0x10)
    AS_CFI(.cfi_offset fp, -0x20)
    AS_CFI(.cfi_offset lr, -0x18)
    mov     fp, sp

    mov     x20, x6
    mov     x6, x7
    mov     x7, #0
    bl      AS_SYM(CallARM64)

    str     x1, [x20]

    ldr     x20, [sp,#0x10]
    ldp     fp, lr, [sp],#0x20

    AS_CFI(.cfi_restore lr)
    AS_CFI(.cfi_restore fp)
    AS_CFI(.cfi_restore 20)
    AS_CFI(.cfi_def_cfa_offset 0)
    ret
    AS_CFI(.cfi_endproc)

.align  2
AS_SYM(CallARM64RetInMemory):
    AS_CFI(.cfi_startproc)
    stp     fp, lr, [sp,#-0x10]!
    mov     fp, sp
    AS_CFI(.cfi_def_cfa_offset 0x10)
    AS_CFI(.cfi_offset fp, -0x10)
    AS_CFI(.cfi_offset lr, -0x08)

    mov     x8, x6
    mov     x6, x7
    mov     x7, #0
    bl      AS_SYM(CallARM64)

    mov     x0, x8

    ldp     fp, lr, [sp],#0x10

    AS_CFI(.cfi_restore lr)
    AS_CFI(.cfi_restore fp)
    AS_CFI(.cfi_def_cfa_offset 0)
    ret
    AS_CFI(.cfi_endproc)

// Encore: clean ARM64 native call thunk for iOS, macOS ARM64, Android ARM64, and Linux ARM64.
// asQWORD pce_CallARM64(const asQWORD* gpArgs,      // x0: 8 x 64-bit regs (x0..x7)
//                       const asQWORD* fpArgs,      // x1: 8 x 128-bit regs (q0..q7, 16 bytes each)
//                       const void* stackBytes,     // x2: stacked args buffer (16-byte padded)
//                       asQWORD stackByteSize,      // x3: bytes to copy onto callee sp
//                       asFUNCTION_t func,          // x4: target function pointer
//                       void* sretPtr,              // x5: indirect result pointer (x8)
//                       asQWORD* outX1,             // x6: receives x1 return value
//                       asQWORD* outV0to3);         // x7: receives q0..q3 (64 bytes)
.global AS_SYM(pce_CallARM64)
#ifndef __APPLE__
#ifndef _WIN32
.type pce_CallARM64, %function
#endif
#endif
.align  2
AS_SYM(pce_CallARM64):
    AS_CFI(.cfi_startproc)
    stp     fp, lr, [sp, #-0x30]!
    stp     x19, x20, [sp, #0x10]
    str     x21, [sp, #0x20]
    AS_CFI(.cfi_def_cfa_offset 0x30)
    AS_CFI(.cfi_offset fp, -0x30)
    AS_CFI(.cfi_offset lr, -0x28)
    AS_CFI(.cfi_offset 19, -0x20)
    AS_CFI(.cfi_offset 20, -0x18)
    AS_CFI(.cfi_offset 21, -0x10)
    mov     fp, sp

    mov     x19, x6
    mov     x20, x7
    mov     x15, x4
    mov     x8, x5

    // Allocate 16-byte aligned stack argument area and copy in 16-byte chunks.
    add     x21, x3, #15
    and     x21, x21, #-16
    cbz     x21, pce_arm64_no_stack
    sub     sp, sp, x21
    mov     x9, sp
    mov     x10, x2
    mov     x11, x21
pce_arm64_copy_stack:
    ldp     x12, x13, [x10], #16
    stp     x12, x13, [x9], #16
    subs    x11, x11, #16
    bgt     pce_arm64_copy_stack
pce_arm64_no_stack:

    // Load float/SIMD argument registers q0..q7.
    ldp     q0, q1, [x1, #0]
    ldp     q2, q3, [x1, #32]
    ldp     q4, q5, [x1, #64]
    ldp     q6, q7, [x1, #96]

    // Load integer/pointer argument registers x0..x7 (x0/x1 last).
    ldp     x6, x7, [x0, #48]
    ldp     x4, x5, [x0, #32]
    ldp     x2, x3, [x0, #16]
    ldp     x0, x1, [x0, #0]

    blr     x15

    str     x1, [x19]
    stp     q0, q1, [x20, #0]
    stp     q2, q3, [x20, #32]

    mov     sp, fp
    ldr     x21, [sp, #0x20]
    ldp     x19, x20, [sp, #0x10]
    ldp     fp, lr, [sp], #0x30
    AS_CFI(.cfi_restore 21)
    AS_CFI(.cfi_restore 20)
    AS_CFI(.cfi_restore 19)
    AS_CFI(.cfi_restore lr)
    AS_CFI(.cfi_restore fp)
    AS_CFI(.cfi_def_cfa_offset 0)
    ret
    AS_CFI(.cfi_endproc)
