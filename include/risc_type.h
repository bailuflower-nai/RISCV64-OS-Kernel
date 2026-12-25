#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>

typedef long ssize_t;
typedef uint64_t paddr_t;
typedef uint64_t vaddr_t;

#define PAGE_SIZE 4096UL

#define align_up(v,a) (((uint64_t)(v)+(uint64_t)(a)-1)&~((uint64_t)(a)-1))
#define align_down(v,a) ((uint64_t)(v)&~((uint64_t)(a)-1))
#define ifaligned(v,a) (((uint64_t)(v)&((uint64_t)(a)-1))==0)
#ifndef offsetof
#define offsetof(t,m) __builtin_offsetof(t,m)//结构体有padding
#endif