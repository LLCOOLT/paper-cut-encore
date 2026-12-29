// Low-level callee-saved register + stack switch for POSIX fibers (Linux, macOS, Android, iOS).
// Signature: extern "C" void pce_fiber_switch(void** fromSp, void* toSp);

#if !defined(_WIN32)

#if defined(__APPLE__)
#define SYM(name) _##name
#else
#define SYM(name) name
#endif

.text
.align 4
.globl SYM(pce_fiber_switch)
#if !defined(__APPLE__)
.type SYM(pce_fiber_switch), %function
#endif
SYM(pce_fiber_switch):

#if defined(__x86_64__)
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    subq $8, %rsp
    stmxcsr (%rsp)
    fnstcw 4(%rsp)

    movq %rsp, (%rdi)
    movq %rsi, %rsp

    fldcw 4(%rsp)
    ldmxcsr (%rsp)
    addq $8, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    ret

#elif defined(__aarch64__)
    // Save callee-saved GPRs (x19-x30) and FP/SIMD registers (d8-d15), plus 16-byte alignment.
    sub sp, sp, #160
    stp x19, x20, [sp, #0]
    stp x21, x22, [sp, #16]
    stp x23, x24, [sp, #32]
    stp x25, x26, [sp, #48]
    stp x27, x28, [sp, #64]
    stp x29, x30, [sp, #80]
    stp d8,  d9,  [sp, #96]
    stp d10, d11, [sp, #112]
    stp d12, d13, [sp, #128]
    stp d14, d15, [sp, #144]

    mov x9, sp
    str x9, [x0]
    mov sp, x1

    ldp d14, d15, [sp, #144]
    ldp d12, d13, [sp, #128]
    ldp d10, d11, [sp, #112]
    ldp d8,  d9,  [sp, #96]
    ldp x29, x30, [sp, #80]
    ldp x27, x28, [sp, #64]
    ldp x25, x26, [sp, #48]
    ldp x23, x24, [sp, #32]
    ldp x21, x22, [sp, #16]
    ldp x19, x20, [sp, #0]
    add sp, sp, #160
    ret

#else
#error "Unsupported architecture for pce_fiber_switch"
#endif

#if !defined(__APPLE__)
.size SYM(pce_fiber_switch), .-SYM(pce_fiber_switch)
.section .note.GNU-stack,"",%progbits
#endif

#endif
