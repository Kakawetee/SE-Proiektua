#include "loader.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

// Hitz bat helbide birtual baten idazten du, prozesuaren orri- taularen bidez.
// Orria oraindik mapatu gabe badago, marko fisiko berri bat esleitzen eta mapatzen du.
static int write_virtual_word(PhysicalMemory *mem, uint32_t pt_base, uint32_t, vaddr, uint32_t value)
{
    uint32_t vpn;           // Virtual Page Number
    uint32_t word_offset;   // Dagoen desplazamendua oinarrizko direkziotik nahi den datura iritsi arte
    uint32_t pte;           // Page table entry
    uint32_t pfn;           // Physical page number
    int result;

    // Emandako helbide birtuala definitutakoa baino handiago bada
    if (vaddr >= (1u << MEM_ADDR_BITS)) return EINVAL;

    vpn = vaddr >> PAGE_OFFSET_BITS;    // vaddr = vpn CONCATENATE PAGE_OFFSET_BITS, >> egitean, vpn soilik eskuratzen da
    // Orri barruan zenbagarren hitzean dagoen esaten du
    // PAGE_BYTES - 1 -> Maskarari buelta eman, bitez bit AND egiteko
    // vaddr-ri hori egitean soilik offset-a eskuratzen da, eta / WORD_BYTES egitean zenbagarren hitza den eskuratzen da
    word_offset = (vaddr & (PAGE_BYTES -1)) / WORD_BYTES;

    // Balioa pte-ko lehen balioan kargatzen du
    // Balioa: 
    result = mem_read(mem, pt_base + vpn, &pte);
    if (result != 0) return result;

    // PTE_VALID maskararekin pte-ko lehen bit-ean baliozkotasuna begiratzen du
    // Jakiteko ea dagoeneko frame bat esleitu zaion
    if (pte & PTE_VALID) pfn = pte & PTE_PFN_MASK;
    else{
        // Ez badago mapeatuta
        result = mem_alloc_frame(mem, &pfn);
        if (result != 0) return result;

        // Idatzi physical frame-an dagoen balioa (PTE_VALID maskararekin)
        // Memoria birtualean pt_base eta vpn baliatuz
        result = mem_write(mem, pt_base + vpn, PTE_VALID | pfn);
        if (result != 0) return result;
    }

    // Balioaren helbide zehatza kalkulatzeko, frame zenbakia, frame luzera eta offseta
    // erabiltzen da: pfn * PAGE_WORDS + word_offset
    return mem_write(mem, pfn * PAGE_WORDS + word_offset, value);
}