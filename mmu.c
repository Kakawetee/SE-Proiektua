#include "mmu.h"

#include <errno.h>
#include <stddef.h>

// Orri-taula kontsultatu (TLBrik gabe)
int mmu_orri_taula_kontsultatu(PhysicalMemory *mem, uint32_t ptbr, uint32_t vaddr, uint32_t *pfn){
    uint32_t pte;
    int result;

    if (mem == NULL || pfn == NULL || vaddr >= (1u << VMEM_ADDR_BITS) || vaddr % WORD_BYTES != 0)
        return EINVAL;

    result = mem_read(mem, ptbr + (vaddr >> PAGE_OFFSET_BITS), &pte);
    if (result != 0) return result;
    if (!(pte & PTE_VALID)) return EFAULT;

    *pfn = pte & PTE_PFN_MASK;
    return 0;
}

// Helbidea itzultzen du lehenik TLB kontsultatzen zaiatzen da eta gero orri-taulara jotzen du
int mmu_helbidea_itzuli(MMU *mmu, uint32_t ptbr, uint32_t vaddr, uint32_t *paddr){
    uint32_t vpn, word_offset, pfn = 0;
    int hit = 0;

    if (mmu == NULL || paddr == NULL || vaddr >= (1u << VMEM_ADDR_BITS) || vaddr % WORD_BYTES != 0)
        return EINVAL;

    vpn = vaddr >> PAGE_OFFSET_BITS;
    word_offset = (vaddr & (PAGE_BYTES - 1)) / WORD_BYTES;

    // 1. TLBa kontsultatu
    for (int i = 0; i < TLB_ENTRIES && !hit; i++)
    {
        TLBEntry *entry = &mmu->tlb.entries[i];
        if (entry->valid && entry->vpn == vpn)
        {
            pfn = entry->pfn;
            hit = 1;
        }
    }

    // 2. TLB miss: orri-taulara jo eta TLBa eguneratu
    if (!hit)
    {
        int result = mmu_orri_taula_kontsultatu(mmu->mem, ptbr, vaddr, &pfn);        
        if (result != 0) return result;

        // Helbidea TLB-an gorde
        TLBEntry *entry = &mmu->tlb.entries[mmu->tlb.next];
        entry->valid = 1;
        entry->vpn = vpn;
        entry->pfn = pfn;
        mmu->tlb.next = (mmu->tlb.next + 1) % TLB_ENTRIES;
    }

    *paddr = pfn * PAGE_WORDS + word_offset; //Helbide fisikoa eraike
    return 0;
}