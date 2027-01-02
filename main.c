#include "simulazioa.h"
#include "hariak.h"
#include "memoria.h"

#include <pthread.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

// Aldagai globalak simulaziorako
int ticks_erloju = 0;
int tick_sched = 0;
int tick_pg = 0;
int sim = 1;
int done = 0;
int tenp_kop = 2; // 2 tenporizadore

// Timer-aren mutexa eta kondizio-aldagaiak (sasikodeko mutex, cond eta cond2)
pthread_mutex_t mutex_timer = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond_timer = PTHREAD_COND_INITIALIZER;
pthread_cond_t cond_timer2 = PTHREAD_COND_INITIALIZER;
pthread_cond_t cond_pg = PTHREAD_COND_INITIALIZER;

// Mutex eta kondizio-aldagaia prozesuen ilara kudeatzeko
pthread_mutex_t mutex_ilara = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond_ilara = PTHREAD_COND_INITIALIZER;

int cpus = 2;
int cores = 4;
int hwthreads = 2;
int clock_freq = 1;
int timer_freq = 5;
int duration = 100;
int quantum = 4;

static int irakurriZenbakia(const char *parametroa, const char *balioa)
{
	char *amaiera;
	long zenbakia;

	errno = 0;
	zenbakia = strtol(balioa, &amaiera, 10); //strtol amaiera aldagaia irakurri ezin izan duen lehenengo karakterea gordetzen du.
	if (balioa == amaiera || *amaiera != '\0' || errno == ERANGE ||
		zenbakia < 1 || zenbakia > INT_MAX)
	{
		fprintf(stderr, "Balio numeriko baliogabea %s parametroarentzat: %s\n",
			parametroa, balioa);
		return -1;
	}

	return (int)zenbakia;
}

int main(int argc, char *argv[])
{
	SchedPolicy policy = policy_fcfs; // lehenetsia

	for (int i = 1; i < argc; i += 2)
	{
		if (i + 1 >= argc)
		{
			fprintf(stderr, "Parametroak izen eta balio bikoteetan eman behar dira.\n");
			return 1;
		}

		int balioa;
		if (strcmp(argv[i], "-cpus") == 0)
		{
			balioa = irakurriZenbakia(argv[i], argv[i + 1]);
			cpus = balioa;
		}
		else if (strcmp(argv[i], "-cores") == 0)
		{
			balioa = irakurriZenbakia(argv[i], argv[i + 1]);
			cores = balioa;
		}
		else if (strcmp(argv[i], "-hwthreads") == 0)
		{
			balioa = irakurriZenbakia(argv[i], argv[i + 1]);
			hwthreads = balioa;
		}
		else if (strcmp(argv[i], "-clock-freq") == 0)
		{
			balioa = irakurriZenbakia(argv[i], argv[i + 1]);
			clock_freq = balioa;
		}
		else if (strcmp(argv[i], "-timer-freq") == 0)
		{
			balioa = irakurriZenbakia(argv[i], argv[i + 1]);
			timer_freq = balioa;
		}
		else if (strcmp(argv[i], "-duration") == 0)
		{
			balioa = irakurriZenbakia(argv[i], argv[i + 1]);
			duration = balioa;
		}
		else if (strcmp(argv[i], "-quantum") == 0)
		{
			balioa = irakurriZenbakia(argv[i], argv[i + 1]);
			quantum = balioa;
		}
		else if (strcmp(argv[i], "-timers") == 0)
		{
			balioa = irakurriZenbakia(argv[i], argv[i + 1]);
			tenp_kop = balioa;
		}
		else if (strcmp(argv[i], "-policy") == 0)
		{
			if (strcasecmp(argv[i + 1], "FCFS") == 0)
				policy = policy_fcfs;
			else if (strcasecmp(argv[i + 1], "SJF") == 0)
				policy = policy_sjf;
			else if (strcasecmp(argv[i + 1], "RR") == 0)
				policy = policy_rr;
			else
			{
				fprintf(stderr, "Planifikazio politika ezezaguna: %s\n", argv[i + 1]);
			return 1;
			}
			balioa = 0; // ez da zenbakizko parametroa
		}
		else
		{
			fprintf(stderr, "Parametro ezezaguna: %s\n", argv[i]);
			return 1;
		}

		if (balioa < 0)
			return 1;
	}
	
// 1. Datu egiturak hasieratu
    PhysicalMemory mem;
    if (mem_init(&mem) != 0)
    {
        fprintf(stderr, "Errorea memoria fisikoa hasieratzean.\n");
		return 1;
    }

    Machine machine;
	if (init_machine(&machine, cpus, cores, hwthreads, &mem) != 0)
	{
		fprintf(stderr, "Errorea makina hasieratzean.\n");
        mem_destroy(&mem);
		return 1;
	}

	ProcessQueue queue;
	if (init_process_queue(&queue) != 0)
	{
		
		fprintf(stderr, "Errorea ilara hasieratzean.\n");
		destroy_machine(&machine);
        mem_destroy(&mem);
		return 1;
	}

	ProcessQueue finished;
	if (init_process_queue(&finished) != 0)
	{
		
		fprintf(stderr, "Errorea amaituen ilara hasieratzean.\n");
		destroy_process_queue(&queue);
		destroy_machine(&machine);
        mem_destroy(&mem);
		return 1;
	}
	
	ThreadArgs args = sortuThreadArgs(clock_freq, timer_freq, duration, &queue, 
		&finished, &machine, policy, (policy == policy_rr) ? quantum : 0);

	// 2. Sistemako hariak pthread_create bidez abiarazi
	pthread_t clock_thread;
	pthread_t timer_threads[tenp_kop];
	pthread_t pg_thread;
	pthread_t scheduler_thread;

	pthread_create(&clock_thread, NULL, clockErrutina, &args);

	for (int i = 0; i < tenp_kop; i++)
	{
		if (pthread_create(&timer_threads[i], NULL, timerErrutina, &args) != 0)
		{
			fprintf(stderr, "Errorea %d. timerra sortzean.\n", i + 1);
			return 1;
		}
	}
	
	pthread_create(&pg_thread, NULL, loaderErrutina, &args);
	pthread_create(&scheduler_thread, NULL, schedulerErrutina, &args);

	// 3. pthread_join bidez simulazioa amaitzen den arte itxaron
	pthread_join(clock_thread, NULL);
	
	for (int i = 0; i < tenp_kop; i++)
	{
		pthread_join(timer_threads[i], NULL);
	}
	
	pthread_join(pg_thread, NULL);
	pthread_join(scheduler_thread, NULL);

	// 4. Baliabide guztiak askatu
	pthread_mutex_destroy(&mutex_timer);
	pthread_mutex_destroy(&mutex_ilara);
	pthread_cond_destroy(&cond_timer);
	pthread_cond_destroy(&cond_timer2);
	pthread_cond_destroy(&cond_pg);
	pthread_cond_destroy(&cond_ilara);
	destroy_process_queue(&queue);
	destroy_process_queue(&finished);
	destroy_machine(&machine);
    mem_destroy(&mem);
	return 0;
}
