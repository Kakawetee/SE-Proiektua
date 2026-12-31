#ifndef MEMORIA_H
#define MEMORIA_H

#include <stdint.h>
#include <pthread.h>

// MEMORIA FISIKOA //
// 24 biteko helbide-busa: 2^24 posizio, bakoitza hitz bat (4 byte / 32 bit)
#define PMEM_ADDR_BITS   24                      // Memoria fisikoak dituen bit-ak
#define MEM_WORDS       (1u << PMEM_ADDR_BITS)   // Memoria fisikoak dituen hitz kopurua (Guztira 32 bit)
#define WORD_BYTES      4u                      // 4 byteko hitza-> Offset-a 2 bit

// Kernel zona: 0x00000 .. 0x3FFFFF orri taulentzat
// Erabiltzaile zona: 0x400000
#define KERNEL_WORDS    0x400000u               // Helbide horretaraino erreserbatua kernelarentzat
#define USER_BASE       KERNEL_WORDS            // Helbide horretik aurrera erabiltzailearentzat dira

// Memoria birtuala
// Helbide birtuala = 24 biteko BYTE-helbidea (.elf fitxategietan bezala, 4ko jauziak):
// [ VPN (12 bit) | offset (12 bit) ] -> orria = 4096 = 1024 hitz = marko bat
#define VMEM_ADDR_BITS   24                                             // Memoria birtualak dituen bitak 
#define PAGE_OFFSET_BITS 12                                             // 12 bit-eko offset-a
#define PAGE_BYTES       (1u << PAGE_OFFSET_BITS)                       // Orri baten barruan dauden helbideak -> 2¹²
#define PAGE_WORDS       (PAGE_BYTES / WORD_BYTES)                      // Hitz bakoitza 4 byte -> 4096 offset / 4 byte = 1024 hitz
#define PAGE_COUNT       (1u << (VMEM_ADDR_BITS - PAGE_OFFSET_BITS))    // Memoria tamainari offset-a kendu jakiteko zenbat horri geratzen diren
#define PT_WORDS         PAGE_COUNT                                     // Page-tableak dituen sarrerak, kasu honetan, orri kopuruarekin bat dator
// orri-taula: hitz 1 sarrera bakoitzeko

// Orri-taularen sarrera: [valid (bit 31) | PFN]
#define PTE_VALID       0x80000000u         // Page Table Entry baliodunaren maskara, ikusteko ea marko batekin mapeatuta dagoen (31. bita 1 gainuntzekoa 0)
#define PTE_PFN_MASK    0x00FFFFFFu         // Physical Frame Number sarreratik eskuratzeko balio du (8 bit altuak 0-ra, 24 bit-ak 1era)


#define TLB_ENTRIES     16


typedef struct
{
    uint32_t *words;        // MEM_WORDS hitz
    uint32_t next_pt;       // hurrengo orri-taula librearen hitz-helbidea (kernel zona)
    uint32_t next_frame;    // hurrengo marko librearen zenbakia (erabiltzaile zona)
    pthread_mutex_t mutex;  // esleipenak babesten ditu (ez hitzen irakurketa/idazketa)
} PhysicalMemory;

// Hardware harien itzulpen-osagaiak

// Transaction Lookaside Buffer Entry
typedef struct
{
    int valid;
    uint32_t vpn;   // Virtual Page Number
    uint32_t pfn;   // Physical Frame Number
}   TLBEntry;

typedef struct{
    TLBEntry entries[TLB_ENTRIES];
    int next; //Hurrengo sarrera
} TLB;

typedef struct
{
    TLB tlb;
    PhysicalMemory *mem;    // Itzulpenaren ondoren sartzen den memoria
} MMU;

int     mem_init(PhysicalMemory *mem);
void    mem_destroy(PhysicalMemory *mem);
int     mem_read(PhysicalMemory *mem, uint32_t paddr, uint32_t *value);
int     mem_write(PhysicalMemory *mem, uint32_t paddr, uint32_t value);
int     mem_alloc_page_table(PhysicalMemory *mem, uint32_t *pt_base);
int     mem_alloc_frame(PhysicalMemory *mem, uint32_t *pfn);

void tlb_flush(TLB *tlb);

#endif