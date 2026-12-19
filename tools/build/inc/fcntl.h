#pragma once
#include <b.h>
#define O_RDONLY 0
#define O_WRONLY 1
#define O_CREAT 0100
#define O_TRUNC 01000
#define O_APPEND 02000
#define O_CLOEXEC 02000000
#define F_SETFD 2
#define FD_CLOEXEC 1
extern "C" { int open(const char*, int, ...); int fcntl(int, int, ...); int close(int); unsigned long long strtoull(const char*, char**, int); }
