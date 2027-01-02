#include "loader.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

// Hitz bat helbide birtual baten idazten du, prozesuaren orri- taularen bidez.
// Orria oraindik mapatu gabe badago, marko fisiko berri bat esleitzen eta mapatzen du.
static int write_virtual_word(PhysicalMemory *mem, uint32_t pt_base, uint32_t vaddr, uint32_t value)
{
    uint32_t vpn;           // Virtual Page Number
    uint32_t word_offset;   // Dagoen desplazamendua oinarrizko direkziotik nahi den datura iritsi arte
    uint32_t pte;           // Page table entry
    uint32_t pfn;           // Physical page number
    int result;

    // Emandako helbide birtuala definitutakoa baino handiago bada
    if (mem == NULL || vaddr >= (1u << VMEM_ADDR_BITS) || (vaddr % WORD_BYTES) != 0) return EINVAL;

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

int load_program(PhysicalMemory *mem, const char *path, int pid, int arrival_time, PCB **pcb_out)
{
	FILE *file;
	char line[128];
	unsigned int text_start;
	unsigned int data_start;
	uint32_t *words = NULL;
	size_t count = 0;
	size_t capacity = 0;
	size_t text_count;
	uint32_t pt_base;
	PCB *pcb;
	int result;

	if (mem == NULL || path == NULL || pcb_out == NULL)
	{
		return EINVAL;
	}

	file = fopen(path, "r");
	if (file == NULL)
	{
		return errno;
	}

	// 1. Goiburua: ".text <helbidea>" eta ".data <helbidea>"
	if (fgets(line, sizeof(line), file) == NULL || sscanf(line, " .text %x", &text_start) != 1 ||
	    fgets(line, sizeof(line), file) == NULL || sscanf(line, " .data %x", &data_start) != 1 ||
	    data_start < text_start || (data_start - text_start) % WORD_BYTES != 0)
	{
		fclose(file);
		return EINVAL;
	}

	// 2. Gainerako lerro guztiak hitz hamaseitarrak dira (aginduak eta, jarraian, datuak)
	while (fgets(line, sizeof(line), file) != NULL)
	{
		char *end;
		unsigned long value = strtoul(line, &end, 16);

		if (end == line)
		{
			continue; // lerro hutsa
		}

		if (count == capacity)
		{
			size_t new_capacity = capacity == 0 ? 64 : capacity * 2;
			uint32_t *grown = realloc(words, new_capacity * sizeof(*words));
			if (grown == NULL)
			{
				free(words);
				fclose(file);
				return ENOMEM;
			}
			words = grown;
			capacity = new_capacity;
		}
		words[count++] = (uint32_t)value;
	}
	fclose(file);

	// Kode-segmentuak (data_start - text_start) / 4 agindu ditu; gainerakoa datuak dira
	text_count = (data_start - text_start) / WORD_BYTES;
	if (text_count == 0 || text_count > count)
	{
		free(words);
		return EINVAL;
	}

	// 3. PCB-a sortu eta hasieratu, mm eremua barne
	pcb = malloc(sizeof(*pcb));
	if (pcb == NULL)
	{
		free(words);
		return ENOMEM;
	}
	// Bizi-iraupena = agindu kopurua (aldi baterako: 2. fasean Clock-ak aginduak exekutatuko ditu)
	init_pcb(pcb, pid, (int)text_count, arrival_time);

	// 4. Orri-taula sortu kernel zonan; bere helbide fisikoa pgb-n gordetzen da
	result = mem_alloc_page_table(mem, &pt_base);
	if (result != 0)
	{
		free(pcb);
		free(words);
		return result;
	}
	pcb->mm.code = text_start;
	pcb->mm.data = data_start;
	pcb->mm.pgb = pt_base;
	pcb->pc = text_start; 	// Lehen aldian kodearen hasieratik exekutatuko da
	pcb->data_words = (uint32_t)(count - text_count);
	
	// 5. Segmentuak kargatu (orriak mapatuz doaz) : .text aurrena, .data jarraian
	for (size_t i = 0; i < count && result == 0; i++)
	{
		uint32_t vaddr = (i < text_count) ? text_start + (uint32_t)(i * WORD_BYTES)
		                                  : data_start + (uint32_t)((i - text_count) * WORD_BYTES);
		result = write_virtual_word(mem, pt_base, vaddr, words[i]);
	}
	free(words);

	if (result != 0)
	{
		free(pcb);
		return result;
	}

	*pcb_out = pcb;
	return 0;
}
