/* SPDX-License-Identifier: GPL-3.0-or-later
 * MIPS glibc startup based on Diamond Bond's Q2 Groovebox crt-q2.c
 * (GPL-2.0-or-later), derived from Rockbox.
 */
#include <sys/stat.h>
/* Q2 MIPS o32 glibc 2.28 uses stat ABI version 3. */
#define Q2_STAT_VER 3
/* Static codec libraries contain C++ constructors. Run them before main. */
extern void (*__init_array_start[])(void), (*__init_array_end[])(void);
__attribute__((used)) static void q2_init(void) {
    for (void (**p)(void)=__init_array_start;p<__init_array_end;++p) (*p)();
}
__asm__(".set noreorder\n.globl __start\n__start:\n"
        "lui $28, %hi(_gp)\naddiu $28, $28, %lo(_gp)\n"
        "move $31, $0\nlw $5, 0($29)\naddiu $6, $29, 4\n"
        "li $8, -8\nand $29, $29, $8\naddiu $29, $29, -32\n"
        "lui $4, %hi(main)\naddiu $4, $4, %lo(main)\nlui $7, %hi(q2_init)\naddiu $7, $7, %lo(q2_init)\n"
        "sw $0, 16($29)\nsw $2, 20($29)\nsw $29, 24($29)\n"
        "lw $25, %call16(__libc_start_main)($28)\njalr $25\nnop\n"
        "1: b 1b\nnop\n.set reorder\n");
const int _IO_stdin_used = 0x20001;
void *__dso_handle = &__dso_handle;
int __cxa_atexit(void (*)(void *), void *, void *);
int atexit(void (*fn)(void)) {
    return __cxa_atexit((void (*)(void *))fn, 0, __dso_handle);
}
int __xstat(int, const char *, struct stat *);
int __fxstat(int, int, struct stat *);
int __lxstat(int, const char *, struct stat *);
int __fxstatat(int, int, const char *, struct stat *, int);
int stat(const char *p, struct stat *s) { return __xstat(Q2_STAT_VER, p, s); }
int fstat(int fd, struct stat *s) { return __fxstat(Q2_STAT_VER, fd, s); }
int lstat(const char *p, struct stat *s) { return __lxstat(Q2_STAT_VER, p, s); }
int fstatat(int fd, const char *p, struct stat *s, int flags) {
    return __fxstatat(Q2_STAT_VER, fd, p, s, flags);
}
struct stat64;
extern int __xstat64(int,const char*,struct stat64*);
extern int __lxstat64(int,const char*,struct stat64*);
extern int __fxstat64(int,int,struct stat64*);
extern int __fxstatat64(int,int,const char*,struct stat64*,int);
int stat64(const char *p,struct stat64 *s){return __xstat64(3,p,s);}
int lstat64(const char *p,struct stat64 *s){return __lxstat64(3,p,s);}
int fstat64(int fd,struct stat64 *s){return __fxstat64(3,fd,s);}
int fstatat64(int fd,const char *p,struct stat64 *s,int f){return __fxstatat64(3,fd,p,s,f);}
extern int __register_atfork(void(*)(void),void(*)(void),void(*)(void),void*);
int pthread_atfork(void(*a)(void),void(*b)(void),void(*c)(void)){return __register_atfork(a,b,c,__dso_handle);}
