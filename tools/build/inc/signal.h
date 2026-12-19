#pragma once
#include <b.h>
#define SIGILL 4
#define SIGTRAP 5
#define SIGABRT 6
#define SIGBUS 7
#define SIGFPE 8
#define SIGSEGV 11
#define SA_SIGINFO 4
#define SA_ONSTACK 0x08000000
#define SA_NODEFER 0x40000000
typedef unsigned long sigset_t; typedef void (*sighandler_t)(int);
#define SIG_DFL ((sighandler_t)0)
#define SIG_IGN ((sighandler_t)1)
struct siginfo_t { int si_signo, si_errno, si_code, pad; void* si_addr; char rest[104]; };
struct sigaction { int sa_flags; union { sighandler_t sa_handler; void (*sa_sigaction)(int, siginfo_t*, void*); }; sigset_t sa_mask; void (*sa_restorer)(void); };
extern "C" int sigaction(int, const struct sigaction*, struct sigaction*);
