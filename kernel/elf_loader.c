#include "kernel.h"

extern process *cur_running_process;

static int load_segment(uint64_t pagetable,const Elf64_Phdr *ph,const uint8_t *elf_base,size_t elf_size,uint64_t load_bias,uint64_t *brk_start){
    if (ph->p_filesz > ph->p_memsz)return -1;
    if (ph->p_offset > elf_size || ph->p_filesz > elf_size - ph->p_offset)return -1;

    uint64_t seg_vaddr = ph->p_vaddr + load_bias;
    if((seg_vaddr & 0xfffUL) != (ph->p_offset & 0xfffUL))return -1;

    uint64_t va_start = align_down(seg_vaddr, 4096UL);
    uint64_t va_end = align_up(seg_vaddr + ph->p_memsz, 4096UL);
    if (va_end > *brk_start)*brk_start = va_end;

    uint64_t permission = PTE_U;
    if (ph->p_flags & PF_X) permission |= PTE_X;
    if (ph->p_flags & PF_W) permission |= PTE_W;
    if (ph->p_flags & PF_R) permission |= PTE_R;

    const uint8_t *cur_data = elf_base + ph->p_offset;
    uint64_t copied = 0;
    uint64_t curva = va_start;

    while (curva < va_end) {
        uint64_t page_vaddr = 0;
        uint64_t existing_pte = VMM_walk(pagetable, curva, 0);
        if (existing_pte != 0) {

            uint64_t *pte = (uint64_t *)existing_pte;
            page_vaddr = leafpte2pa(*pte) + KERNEL_OFFSET;
            *pte |= permission;
            __asm__ volatile("sfence.vma %0, zero"::"r"(curva):"memory");
        } else {
            page_vaddr = PMM_alloc();
            if (!page_vaddr) {
                return -1;
            }
            uint64_t page_paddr = page_vaddr - KERNEL_OFFSET;
            mappage(pagetable, curva, page_paddr, 4096UL, permission);
        }

        uint64_t page_off = (curva == va_start) ? (seg_vaddr & 0xfffUL) : 0;
        uint64_t limit = 4096UL - page_off;
        uint8_t *dst = (uint8_t *)(page_vaddr + page_off);
        for (uint64_t i = 0; copied < ph->p_filesz && i < limit; copied++, i++) {
            dst[i] = cur_data[copied];
        }
        curva += 4096UL;
    }

    return 0;
}

int elf_load(uint64_t user_pagetable,uint64_t *e_entry,size_t size,uint64_t user_start,uint64_t user_end,uint64_t *brk_start,elf_info *info,uint64_t pie_bias){
    (void)user_end;
    if (size < sizeof(Elf64_Ehdr))return -1;

    const uint8_t *elf_base = (const uint8_t *)user_start;
    const Elf64_Ehdr *ehdr = (const Elf64_Ehdr *)elf_base;

    if (ehdr->e_ident[EI_MAG0] != ELFMAG0 || ehdr->e_ident[EI_MAG1] != ELFMAG1 || ehdr->e_ident[EI_MAG2] != ELFMAG2 || ehdr->e_ident[EI_MAG3] != ELFMAG3)return -1;
    if (ehdr->e_ident[EI_CLASS] != ELFCLASS64 || ehdr->e_ident[EI_DATA] != ELFDATA2LSB)return -1;
    if (ehdr->e_machine != EM_RISCV)return -1;
    if (ehdr->e_type != ET_EXEC && ehdr->e_type != ET_DYN)return -1;
    if (ehdr->e_phoff > size || (uint64_t)ehdr->e_phnum * sizeof(Elf64_Phdr) > size - ehdr->e_phoff)return -1;

    const Elf64_Phdr *phdr = (const Elf64_Phdr *)(elf_base + ehdr->e_phoff);
    int entry_in_ph = 0;
    uint64_t phdr_vaddr = 0;
    *brk_start = 0;

    uint64_t load_bias = (ehdr->e_type == ET_DYN) ? pie_bias : 0UL;

    for (int i = 0; i < ehdr->e_phnum; i++) {
        if (phdr[i].p_type == PT_PHDR) {
            phdr_vaddr = phdr[i].p_vaddr + load_bias;
            continue;
        }
        if(phdr[i].p_type==PT_INTERP){
            if(phdr[i].p_offset<=size && phdr[i].p_filesz<=size-phdr[i].p_offset &&
               phdr[i].p_filesz>0 && phdr[i].p_filesz<sizeof(info->interp)){
                if(info){
                    memcpy(info->interp,elf_base+phdr[i].p_offset,phdr[i].p_filesz);
                    info->interp[phdr[i].p_filesz]='\0';
                }
            }
            else return -1;
            continue;
        }
        if (phdr[i].p_type != PT_LOAD) {
            continue;
        }
        if (phdr_vaddr == 0 &&
            ehdr->e_phoff >= phdr[i].p_offset &&
            ehdr->e_phoff < phdr[i].p_offset + phdr[i].p_filesz) {
            phdr_vaddr = (phdr[i].p_vaddr + load_bias) + (ehdr->e_phoff - phdr[i].p_offset);
        }
        if (ehdr->e_entry >= phdr[i].p_vaddr &&
            ehdr->e_entry < phdr[i].p_vaddr + phdr[i].p_memsz) {
            entry_in_ph = 1;
        }
        if (load_segment(user_pagetable, &phdr[i], elf_base, size, load_bias, brk_start) < 0) {
            return -1;
        }
    }

    if (!entry_in_ph)return -1;

    *e_entry = ehdr->e_entry + load_bias;
    if (info) {
        info->entry = *e_entry;
        info->brk_start = *brk_start;
        info->phdr_vaddr = phdr_vaddr;
        info->phent = ehdr->e_phentsize;
        info->phnum = ehdr->e_phnum;
    }
    return 0;
}
