#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
typedef long ssize_t; typedef long time_t; typedef unsigned uid_t; typedef long pthread_t; typedef int clockid_t;
struct timespec{time_t tv_sec; long tv_nsec;};
struct tm{int tm_sec,tm_min,tm_hour,tm_mday,tm_mon,tm_year,tm_wday,tm_yday,tm_isdst; long tm_gmtoff; const char*tm_zone;};
struct Dl_info{const char*dli_fname;void*dli_fbase;const char*dli_sname;void*dli_saddr;};
#define RTLD_NOW 2
#define RTLD_NOLOAD 4
#define RTLD_DEFAULT ((void*)0)
#define CLOCK_MONOTONIC 1
#define CLOCK_REALTIME 0
#define SYS_gettid 178
#define ANDROID_LOG_INFO 4
struct FILE; struct pthread_attr_t;
struct dirent{uint64_t d_ino;int64_t d_off;unsigned short d_reclen;unsigned char d_type;char d_name[256];}; struct DIR;
#define PROT_READ 1
#define MAP_PRIVATE 2
#define MAP_ANONYMOUS 0x20
#define MAP_FAILED ((void*)-1)
extern "C" { void* mmap(void*,size_t,int,int,int,long); int munmap(void*,size_t); unsigned long strtoul(const char*,char**,int); long strtol(const char*,char**,int); int fscanf(FILE*,const char*,...); char*strncpy(char*,const char*,size_t);  void free(void*); int memcmp(const void*,const void*,size_t); int strncmp(const char*,const char*,size_t); void*memcpy(void*,const void*,size_t); }
#define PROT_WRITE 2
#define PROT_EXEC 4
#define __NR_sched_setaffinity 122
#define __NR_clock_nanosleep 115
#define __NR_prctl 167
extern "C"{
DIR*opendir(const char*);struct dirent*readdir(DIR*);int closedir(DIR*);int mprotect(void*,size_t,int);int getpagesize();long syscall(long,...);int remove(const char*);void*malloc(size_t);void*calloc(size_t,size_t);size_t strlen(const char*);size_t fwrite(const void*,size_t,size_t,FILE*);
FILE*fopen(const char*,const char*);int fclose(FILE*);int fflush(FILE*);char*fgets(char*,int,FILE*);int fputs(const char*,FILE*);size_t fread(void*,size_t,size_t,FILE*);
int fprintf(FILE*,const char*,...);int snprintf(char*,size_t,const char*,...);int vsnprintf(char*,size_t,const char*,va_list);int rename(const char*,const char*);
int atoi(const char*);char*getenv(const char*);int setenv(const char*,const char*,int);char*strchr(const char*,int);char*strstr(const char*,const char*);int strcmp(const char*,const char*);
time_t time(time_t*);struct tm*localtime_r(const time_t*,struct tm*);int clock_gettime(clockid_t,struct timespec*);
int usleep(unsigned);uid_t getuid();int pipe(int*);ssize_t read(int,void*,size_t);ssize_t write(int,const void*,size_t);
int pthread_create(pthread_t*,const pthread_attr_t*,void*(*)(void*),void*);int pthread_detach(pthread_t);pthread_t pthread_self(void);int pthread_equal(pthread_t,pthread_t);
void*dlopen(const char*,int);void*dlsym(void*,const char*);int dladdr(const void*,Dl_info*);
int __android_log_print(int,const char*,const char*,...);void*memset(void*,int,size_t);void*memcpy(void*,const void*,size_t);}
