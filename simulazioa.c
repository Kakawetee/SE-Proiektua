#include "simulazioa.h"
#include "cpu.h"
#include "mmu.h"

#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

// *** SORTUTAKO STRUCT-AK HASIERATZEKO FUNTZIOAK *** //
////////////////////////////////////////////////////////
int init_machine(Machine *m, int cpus, int cores, int hwthreads, PhysicalMemory *mem)
{
	if (m == NULL || mem == NULL || cpus <= 0 || cores <= 0 || hwthreads <= 0)
	{
		return EINVAL;
	}

	m->cpu_numb = cpus;
	m->cores_per_cpu = cores;
	m->hwthreads_per_core = hwthreads;
	m->total_hwthreads = cpus * cores * hwthreads;
	m->free_hwthreads = m->total_hwthreads;

	m->hwthreads = calloc(m->total_hwthreads, sizeof(HWThread));
	if(m->hwthreads == NULL) return ENOMEM;

	for (int i = 0; i < m->total_hwthreads; i++) {
        m->hwthreads[i].cpu_id    = i / (cores * hwthreads);
        m->hwthreads[i].core_id   = (i / hwthreads) % cores;
        m->hwthreads[i].thread_id = i % hwthreads;
        m->hwthreads[i].busy = 0;
        m->hwthreads[i].process = NULL;

		m->hwthreads[i].mmu.mem = mem;
		tlb_flush(&m->hwthreads[i].mmu.tlb);
    }
    return pthread_mutex_init(&m->mutex, NULL);
}

void destroy_machine(Machine *m)
{
	if(m == NULL) return;

	for(int i = 0; i<m->total_hwthreads; i++)
	{
		free(m->hwthreads[i].process);
	}
	free(m->hwthreads);
	m->hwthreads = NULL;
	pthread_mutex_destroy(&m->mutex);
}

void init_pcb(PCB *pcb, int pid, int life_time, int arrival_time)
{
	if (pcb == NULL) return;

	pcb->pid = pid;
	pcb->egoera = PROC_READY;
	pcb->life_time = life_time;
	pcb->arrival_time = arrival_time;
	pcb->prio = 0;
	pcb->quantum = 0;
	pcb->hwthread = NULL;
	pcb->mm.code = 0; pcb->mm.data = 0; pcb->mm.pgb = 0;
	pcb->pc = 0;
	pcb->data_words = 0;
	memset(pcb->regs, 0, sizeof(pcb->regs));
}

void init_node(Node *node, PCB *pcb)
{
	if (node == NULL || pcb == NULL)
	{
		return;
	}

	node->pcb = pcb; // Nodoak PCB-ari egiten dio erreferentzia zuzenean, kopia egitea aurrezteko
	node->next = NULL;
}

int init_process_queue(ProcessQueue *queue)
{
	if (queue == NULL)
	{
		return EINVAL;
	}

	queue->head = NULL;
	queue->tail = NULL;
	queue->size = 0;

	return pthread_mutex_init(&queue->mutex, NULL);
}
////////////////////////////////////////////////////////
////////////////////////////////////////////////////////

// Ilara deusestatzeko erabiltzen den funtzioa, Pointerrak = NULL
void destroy_process_queue(ProcessQueue *queue)
{
	Node *node;
	Node *next;

	if (queue == NULL)
	{
		return;
	}

	node = queue->head;
	while (node != NULL)
	{
		next = node->next;
		free(node->pcb); // Ilaran dauden PCB-ak hemen askatzen dira zuzenean
		free(node);
		node = next;
	}

	queue->head = NULL;
	queue->tail = NULL;
	queue->size = 0;
	pthread_mutex_destroy(&queue->mutex);
}

int enqueue_pcb(ProcessQueue *queue, PCB *pcb)
{
	Node *node;

	if(queue == NULL || pcb == NULL) return EINVAL;

	node = malloc(sizeof(*node));
	if(node == NULL) return ENOMEM;
	init_node(node,pcb);

	if(pthread_mutex_lock(&queue->mutex) != 0)
	{
		free(node);
		return EAGAIN;
	}

	if(queue->tail == NULL) queue->head = node;
	else					queue->tail->next = node;
	queue->tail = node;
	queue->size++;

	pthread_mutex_unlock(&queue->mutex);
	return 0;
}

// Ilaratik prozesua ateratzeko
int dequeue_process(ProcessQueue *queue, PCB **pcb)
{
	Node *node;
	int result;

	if (queue == NULL || pcb == NULL)
	{
		return EINVAL;
	}

	result = pthread_mutex_lock(&queue->mutex);
	if (result != 0)
	{
		return result;
	}

	// Ilara hutsa badago, mutex askatu eta itzuli errore kodea
	node = queue->head;
	if (node == NULL)
	{
		pthread_mutex_unlock(&queue->mutex);
		return ENOENT;
	}

	// Ilarako elementu bakarra borratu behar den prozesua bada
	queue->head = node->next;
	if (queue->head == NULL)
	{
		queue->tail = NULL;
	}
	queue->size--;
	*pcb = node->pcb;

	result = pthread_mutex_unlock(&queue->mutex);
	free(node);

	return result;
}

// FCFS: el PG añade al final de la cola, así que el primero en llegar está en head.
PCB *policy_fcfs(ProcessQueue *ready)
{
	PCB *pcb = NULL;

	if (dequeue_process(ready, &pcb) != 0) return NULL;
	
	return pcb;
}

PCB *policy_rr(ProcessQueue *ready)
{
	return policy_fcfs(ready);
}

PCB *policy_sjf(ProcessQueue *ready)
{
	Node *prev = NULL;
	Node *cur;
	Node *best = NULL;
	Node *best_prev = NULL;
	PCB *pcb;

	if(ready == NULL) return NULL;

	if(pthread_mutex_lock(&ready->mutex) != 0) return NULL;

	for (cur = ready->head; cur != NULL; prev = cur, cur = cur->next)
	{
		if(best == NULL || cur->pcb->life_time < best->pcb->life_time)
		{
			best = cur;
			best_prev = prev;
		}
	}

	if (best == NULL)
	{
		pthread_mutex_unlock(&ready->mutex);
		return NULL;
	}

	// best_prev head zan, beraz, head hurrengoa izango da
	if (best_prev == NULL) ready->head = best->next;
	// Bestela, jauzi egiten da
	else best_prev->next = best->next;

	if(best == ready->tail) ready->tail = best_prev;
	ready->size--;
	pcb = best->pcb;

	pthread_mutex_unlock(&ready->mutex);
	free(best);

	return pcb;


}

int machine_free_count(Machine *m) 
{
	
	int libre;
	pthread_mutex_lock(&m->mutex);
	libre = m->free_hwthreads;
	pthread_mutex_unlock(&m->mutex);

	return libre;
}

int dispatch_process(Machine *m, PCB *pcb, HWThread **hw_out)
{
	if (m == NULL || pcb == NULL) return EINVAL;

	pthread_mutex_lock(&m->mutex);
	for (int i = 0; i < m->total_hwthreads; i++)
	{
		if(!m->hwthreads[i].busy)
		{
			m->hwthreads[i].busy = 1;
			m->hwthreads[i].process = pcb;
			pcb->hwthread = &m->hwthreads[i];
			pcb->egoera = PROC_RUNNING;

			m->hwthreads[i].ptbr = pcb->mm.pgb;

			// BERRESKURATU: PCB -> HW-haria
			m->hwthreads[i].pc = pcb->pc;
			memcpy(m->hwthreads[i].regs, pcb->regs, sizeof(pcb->regs));
			
			tlb_flush(&m->hwthreads[i].mmu.tlb);

			m->free_hwthreads--;
			// NULL baliozkoa da, use-after-free arazoa solbatzeko erabiltzen da,
			// schedulerrak prozesua zein harietan geratu den jakin behar du
			// pcb-a berriro irakurri behar gabe
			if (hw_out != NULL) *hw_out = &m->hwthreads[i];
			pthread_mutex_unlock(&m->mutex);
			return 0;
		}
	}
	pthread_mutex_unlock(&m->mutex);

	return ENOSPC;
}

void datu_segmentua_irauli(PhysicalMemory *mem, PCB *pcb)
{
	flockfile(stdout);	// beste hariek ez dezaten erdian idatzi
	printf("[.data] PID %d:\n", pcb->pid);
	for (uint32_t i = 0; i < pcb->data_words; i++)
	{
		uint32_t vaddr = pcb->mm.data + i * WORD_BYTES;
		uint32_t pfn, balioa;

		if (mmu_orri_taula_kontsultatu(mem, pcb->mm.pgb, vaddr, &pfn) != 0 ||
		    mem_read(mem, pfn * PAGE_WORDS + (vaddr & (PAGE_BYTES - 1)) / WORD_BYTES, &balioa) != 0)
			break;

		printf("    0x%06X: %08X (%d)\n", vaddr, balioa, (int32_t)balioa);
	}
	funlockfile(stdout);
}

int machine_consume_tick(Machine *m, ProcessQueue *ready, ProcessQueue *finished, int quantum)
{
	int amaituak = 0;	// tick honetan amaitutako prozesuak

	pthread_mutex_lock(&m->mutex);
	for (int i = 0; i < m->total_hwthreads; i++) {
		HWThread *hw = &m->hwthreads[i];
		PCB *pcb = hw->process;

		// Aske badago ez da zertan tratatu behar
		if(!hw->busy || pcb == NULL) continue;

		int emaitza = hwharia_agindua_exekutatu(hw);

		pcb->life_time--;
		if(quantum > 0) pcb->quantum--;

		if(emaitza != 0)	// exit edo errorea
		{
			printf("[Clock] Prozesua %d %s (CPU %d, core %d, thread %d)\n",
			       pcb->pid, emaitza == 1 ? "amaituta" : "errorearekin gelditu da",
			       hw->cpu_id, hw->core_id, hw->thread_id);
			datu_segmentua_irauli(hw->mmu.mem, pcb);
			pcb->egoera = PROC_FINISHED;
			pcb->hwthread = NULL;
			hw->process = NULL;
			hw->busy = 0;
			m->free_hwthreads++;
			amaituak++;

			if (enqueue_pcb(finished, pcb) != 0) free(pcb);
		}
		else if (quantum > 0 && pcb->quantum <= 0)
		{
			printf("[Clock] Prozesua %d kanporatuta, quantum-a agortu da (falta zaion bizitza: %d)\n",
			       pcb->pid, pcb->life_time);
			pcb->egoera = PROC_READY;
			pcb->hwthread = NULL;

			// GORDE: HW-haria -> PCB (bestela hasieratik hasiko litzateke)
			pcb->pc = hw->pc;
			memcpy(pcb->regs, hw->regs, sizeof(pcb->regs));

			hw->process = NULL;
			hw->busy = 0;
			m->free_hwthreads++;

			if(enqueue_pcb(ready, pcb) != 0) free(pcb);
		}
	}
	pthread_mutex_unlock(&m->mutex);

	return amaituak;
}

void egoera_inprimatu(Machine *m, ProcessQueue *ready, ProcessQueue *finished, int tick)
{
	// Mutex-en ordena Clock-arena bera da (makina -> ilara), blokeorik ez egoteko
	pthread_mutex_lock(&m->mutex);
	pthread_mutex_lock(&ready->mutex);
	pthread_mutex_lock(&finished->mutex);
	flockfile(stdout);

	printf("----- Egoera (zikloa %d) -----\n", tick);
	printf("HW-hari libreak: %d/%d\n", m->free_hwthreads, m->total_hwthreads);
	for (int i = 0; i < m->total_hwthreads; i++)
	{
		HWThread *hw = &m->hwthreads[i];
		if (!hw->busy) continue;
		printf("  CPU %d, core %d, thread %d: PID %d (PC 0x%06X, falta: %d)\n",
		       hw->cpu_id, hw->core_id, hw->thread_id,
		       hw->process->pid, hw->pc, hw->process->life_time);
	}

	printf("Prest-ilara (%d):", ready->size);
	for (Node *n = ready->head; n != NULL; n = n->next)
		printf(" PID %d(%d)", n->pcb->pid, n->pcb->life_time);
	printf("\nAmaitutakoak: %d\n", finished->size);

	funlockfile(stdout);
	pthread_mutex_unlock(&finished->mutex);
	pthread_mutex_unlock(&ready->mutex);
	pthread_mutex_unlock(&m->mutex);
}