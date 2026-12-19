#pragma once
#include <signal.h>
struct stack_t { void* ss_sp; int ss_flags; size_t ss_size; };
struct mcontext_t { unsigned long long fault_address, regs[31], sp, pc, pstate; unsigned char reserved[4096] __attribute__((aligned(16))); } __attribute__((aligned(16)));
struct ucontext_t { unsigned long uc_flags; ucontext_t* uc_link; stack_t uc_stack; sigset_t uc_sigmask; char pad[128 - sizeof(sigset_t)]; mcontext_t uc_mcontext; };
static_assert(__builtin_offsetof(ucontext_t, uc_mcontext) == 176, "ucontext");
