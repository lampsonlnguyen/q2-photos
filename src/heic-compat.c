/* SPDX-License-Identifier: GPL-3.0-or-later
 * Compatibility with Q2's older glibc. Never substitute predictable randomness. */
#define _GNU_SOURCE
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
char __libc_single_threaded=0;
void arc4random_buf(void *buffer,size_t n){
 unsigned char *p=buffer;int fd=open("/dev/urandom",O_RDONLY);
 if(fd<0)_exit(127);
 while(n){ssize_t r=read(fd,p,n);if(r<0&&errno==EINTR)continue;if(r<=0)_exit(127);p+=r;n-=r;}
 close(fd);
}

/* Newer libstdc++ headers call this helper for allocation-size overflow.
 * Q2's older libstdc++ provides the same exception via its C++ ABI entry. */
extern void __cxa_throw_bad_array_new_length(void) __attribute__((noreturn));
void _ZSt28__throw_bad_array_new_lengthv(void) __attribute__((noreturn));
void _ZSt28__throw_bad_array_new_lengthv(void){__cxa_throw_bad_array_new_length();}
