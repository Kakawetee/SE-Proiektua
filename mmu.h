#ifndef MMU_H
#define MMU_H

#include "memoria.h"

int mmu_orri_taula_kontsultatu(PhysicalMemory *mem, uint32_t ptbr, uint32_t vaddr, uint32_t *pfn);
int mmu_helbidea_itzuli(MMU *mmu, uint32_t ptbr, uint32_t vaddr, uint32_t *paddr);

#endif