#pragma once

#include "risc_type.h"

#ifndef _ELF_H_
#define _ELF_H_

#define EI_NIDENT    16
#define EI_MAG0      0
#define EI_MAG1      1
#define EI_MAG2      2
#define EI_MAG3      3
#define EI_CLASS     4
#define EI_DATA      5

#define ELFMAG0      0x7f
#define ELFMAG1      'E'
#define ELFMAG2      'L'
#define ELFMAG3      'F'
#define ELF_MAGIC    0x464C457FU  

#define ELFCLASS64   2        
#define ELFDATA2LSB  1       

#define ET_EXEC      2    
#define ET_DYN       3    

#define EM_RISCV     243    

#define PT_NULL      0
#define PT_LOAD      1
#define PT_PHDR      6
#define PT_TLS       7
#define PT_INTERP 3

#define PF_X         (1 << 0)   
#define PF_W         (1 << 1)    
#define PF_R         (1 << 2) 

#define ELF_PIE_LOAD_BIAS 0x200000UL
#define ELF_INTERP_BASE 0x1000000000UL

typedef struct {
    uint8_t e_ident[EI_NIDENT];
    uint16_t    e_type;           
    uint16_t    e_machine;         
    uint32_t    e_version;        
    uint64_t    e_entry;          
    uint64_t     e_phoff;           
    uint64_t     e_shoff;          
    uint32_t    e_flags;        
    uint16_t    e_ehsize;         
    uint16_t    e_phentsize;     
    uint16_t    e_phnum;        
    uint16_t    e_shentsize;      
    uint16_t    e_shnum;       
    uint16_t    e_shstrndx;        
} Elf64_Ehdr;

typedef struct {
    uint32_t    p_type;         
    uint32_t    p_flags;       
    uint64_t     p_offset;        
    uint64_t    p_vaddr;         
    uint64_t    p_paddr;        
    uint64_t   p_filesz;           
    uint64_t   p_memsz;        
    uint64_t   p_align;      
} Elf64_Phdr;

_Static_assert(sizeof(Elf64_Ehdr) == 64 && sizeof(Elf64_Phdr) == 56, "ELF64 size mismatch");

typedef struct {
    uint64_t entry;
    uint64_t brk_start;
    uint64_t phdr_vaddr;
    uint64_t phent;
    uint64_t phnum;
    char interp[256];
} elf_info;

int elf_load(uint64_t user_pagetable,uint64_t *e_entry,size_t size,uint64_t user_start,uint64_t user_end,uint64_t *brk_start,elf_info *info,uint64_t pie_bias);
#endif