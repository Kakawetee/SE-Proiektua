#include "memoria.h"

#include <errno.h>
#include <stdlib.h>

// Memoria fisikoak dituen marko kopurua
#define TOTAL_FRAMES (MEM_WORDS / PAGE_WORDS)

int mem_init(PhysicalMemory *mem)
{
    int result;
    
    if (mem == NULL) return EINVAL;

    mem->words = calloc(MEM_WORDS, sizeof(uint32_t));
    if(mem->words == NULL) return ENOMEM;

    mem->next_pt = 0;
    mem->next_frame = USER_BASE / PAGE_WORDS;   // lehen marko librea: erabiltzaile zonaren hasiera

    result = pthread_mutex_init(&mem->mutex, NULL);
    if(result != 0)
    {
        free(mem->words);
        mem->words = NULL;
    }

    return result;
}

// Physical memory-aren mutex-a eta memoria erreserbak askatu
void mem_destroy(PhysicalMemory *mem)
{
    if (mem == NULL) return;

    free(mem->words);
    mem->words = NULL;
    pthread_mutex_destroy(&mem->mutex);
}

int mem_read(PhysicalMemory *mem, uint32_t paddr, uint32_t *value)
{
    if(mem == NULL || mem->words == NULL || value == NULL || paddr >= MEM_WORDS ) return EINVAL;

    *value = mem->words[paddr];
    return 0;
}

int mem_write(PhysicalMemory *mem, uint32_t paddr, uint32_t value)
{
    if(mem == NULL || mem->words == NULL || paddr >= MEM_WORDS ) return EINVAL;

    mem->words[paddr] = value;
    return 0;
}


// Prozesu bakoitzaren Page Tablea kargatzen du, behin prozesuko.
// 4096 hitz jarraian, Kernel Zonan
int mem_alloc_page_table(PhysicalMemory *mem, uint32_t *pt_base)
{
    if (mem == NULL || pt_base == NULL) return EINVAL;

    pthread_mutex_lock(&mem->mutex);
    
    // Egiaztatu ea Page Tablea Kernel Zonan kabitzen den
    if(mem->next_pt + PT_WORDS > KERNEL_WORDS)
    {
        pthread_mutex_unlock(&mem->mutex);
        return ENOSPC;  // kernel zona beteta
    }
    // Kabitzen bada, page_tablearen oinarria
    // Eguneratu hurrengo page tablearen helbidearekin
    *pt_base = mem->next_pt;
    mem->next_pt += PT_WORDS;
    pthread_mutex_unlock(&mem->mutex);

    return 0;
}

// Memorian gorde markoa
int mem_alloc_frame(PhysicalMemory *mem, uint32_t *pfn)
{
    if (mem == NULL || pfn == NULL) return EINVAL;

    pthread_mutex_lock(&mem->mutex);

    // Markoen tamaina finkoa denez, ikusi ea hurrengoa overflow den
    // Erabiltzaile zonaren barruan
    if(mem->next_frame >= TOTAL_FRAMES)
    {
        pthread_mutex_unlock(&mem->mutex);
        return ENOSPC;  // erabiltzaile zona beteta
    }

    // Hurrengorako eguneratu
    *pfn = mem->next_frame++;
    pthread_mutex_unlock(&mem->mutex);

    return 0;
}

void tlb_flush(TLB *tlb)
{
    if (tlb == NULL) return;

    for (int i = 0; i < TLB_ENTRIES; i++)
    {
        tlb->entries[i].valid = 0;
        tlb->entries[i].vpn = 0;
        tlb->entries[i].pfn = 0;
    }
    tlb->next=0;

}
