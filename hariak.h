#ifndef HARIAK_H
#define HARIAK_H

#include "simulazioa.h"

typedef struct {
    int clock_freq;
    int timer_freq;
    int duration;
    ProcessQueue *queue; // prest-ilara
    ProcessQueue *finished; // amaituen ilara
    Machine *machine;
    SchedPolicy policy;
    int quantum;        // 0 = kanporaketarik gabe (FCFS, SJF)
} ThreadArgs;

ThreadArgs sortuThreadArgs(int clock_freq, int timer_freq, int duration, 
    ProcessQueue *queue, ProcessQueue *finished, Machine *machine, SchedPolicy policy, int quantum);
void *clockErrutina(void *arg);
void *timerErrutina(void *arg);
void *loaderErrutina(void *arg);
void *schedulerErrutina(void *arg);

#endif