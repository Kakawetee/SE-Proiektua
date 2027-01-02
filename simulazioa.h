#ifndef SIMULAZIOA_H
#define SIMULAZIOA_H

#include <pthread.h> // Necesario para el mutex
#include <stdint.h>
#include "memoria.h"

typedef enum { PROC_READY, PROC_RUNNING, PROC_FINISHED } ProcessState;

// PGB: Page Table Base (Prozesuaren orri taularen helbide fisikoa)
typedef struct { uint32_t code; uint32_t data; uint32_t pgb; } MemoryInfo; // el "mm" del enunciado

typedef struct HWThread HWThread;
typedef struct PCB PCB;
typedef struct Node Node;

struct PCB
{
	int pid;
    ProcessState egoera;
	int life_time;
	int arrival_time;
    int prio; // Oraindik ez dugu inplementatuko
    int quantum; // Oraindik ez dugu inplementatuko
	HWThread *hwthread; // NULL ez badago exekuzioan

	MemoryInfo mm;
	uint32_t data_words;
	
	// Testuingurua: prozesua HW-haritik kanpo dagoenean hemen gordetzen da
	uint32_t pc;
	uint32_t regs[16];
};

struct HWThread
{
	// PC: Program counter
	// IR: Instruction Register
	// PTBR: Page Table Base Register
	uint32_t pc, ir, ptbr;
	uint32_t regs[16];
	MMU mmu;

	int cpu_id, core_id, thread_id;
    int busy;
    PCB *process;
};

typedef struct
{
	int cpu_numb;
	int cores_per_cpu;
	int hwthreads_per_core;
	int total_hwthreads;
	int free_hwthreads;
    HWThread *hwthreads; // Mal definido, queria hacer una lista
	pthread_mutex_t mutex;
} Machine;

struct Node
{
	PCB *pcb;
	Node *next;
};

typedef struct
{
	Node *head;
	Node *tail;
	int size;
	pthread_mutex_t mutex;
} ProcessQueue;

typedef PCB *(*SchedPolicy)(ProcessQueue *ready);

PCB *policy_fcfs(ProcessQueue *ready);
PCB *policy_sjf(ProcessQueue *ready);
PCB *policy_rr(ProcessQueue *ready);

int machine_free_count(Machine *machine);
// Helbide bikoitza HWThread-a atera ahal izateko
int dispatch_process(Machine *machine, PCB *pcb, HWThread **hw_out);
// prozesuaren tick-a kontsumitu
int machine_consume_tick(Machine *machine, ProcessQueue *ready, ProcessQueue *finished, int quantum);
void datu_segmentua_irauli(PhysicalMemory *mem, PCB *pcb); //Datuak bolkatzeko funtzioa
int enqueue_pcb(ProcessQueue *queue, PCB *pcb);


int init_machine(Machine *machine, int cpu_numb, int cores_per_cpu, 
				int hwthreads_per_core, PhysicalMemory *mem);
void destroy_machine(Machine *machine);
void init_pcb(PCB *pcb, int pid, int life_time, int arrival_time);
void init_node(Node *node, PCB *pcb);
int init_process_queue(ProcessQueue *queue);
void destroy_process_queue(ProcessQueue *queue);
int dequeue_process(ProcessQueue *queue, PCB **pcb);
// Sistemaren uneko egoera inprimatzen du
void egoera_inprimatu(Machine *m, ProcessQueue *ready, ProcessQueue *finished, int tick);

#endif
