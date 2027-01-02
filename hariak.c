#include "simulazioa.h"
#include "hariak.h"
#include "loader.h"

#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

extern int ticks_erloju;
extern int sim;
extern int done;
extern int tenp_kop;
extern int tick_sched;
extern int tick_pg;

extern pthread_mutex_t mutex_timer;
extern pthread_cond_t cond_timer;
extern pthread_cond_t cond_timer2;
extern pthread_cond_t cond_pg;

extern pthread_mutex_t mutex_ilara;
extern pthread_cond_t cond_ilara;

ThreadArgs sortuThreadArgs(int clock_freq, int timer_freq, int duration, 
    ProcessQueue *queue, ProcessQueue *finished, Machine *machine, SchedPolicy policy, int quantum) {
    // Hari guztiek behar duten konfigurazioa egitura bakarrean biltzen du.
    ThreadArgs args = {
        .clock_freq = clock_freq,
        .timer_freq = timer_freq,
        .duration = duration,
        .queue = queue,
        .finished = finished,
        .machine = machine,
        .policy = policy,
        .quantum = quantum
    };

    if (queue == NULL || finished == NULL || machine == NULL || policy == NULL || quantum < 0) {
        // Ilara nulua bada, konfigurazioa ez da balioduna.
        fprintf(stderr, "Error: Invalid arguments to sortuThreadArgs\n");
        return (ThreadArgs){0};
    }

    return args;
}

void *clockErrutina(void *arg) {
    ThreadArgs *args = (ThreadArgs *)arg;
    if (args == NULL || args->clock_freq <= 0 || args->duration < 0) {
        // Argumentuak baliozkoak ez badira, haria ezin da exekutatu.
        fprintf(stderr, "Error: Invalid arguments to clockErrutina\n");
        return NULL;
    }
    // usleep() erabiliko dugunez mikrosegunduekin egingo dugu lan
    // beraz, 1000000 mikrosegundu / frekuentzia = periodoa
    int itxoin = 1000000 / args->clock_freq;

    // Erlojuak tick bat sortzen du konfiguratutako maiztasunarekin.
    while (ticks_erloju < args->duration) {
        // Hurrengo tick-a iritsi arte itxaroten du.
        usleep(itxoin);

        pthread_mutex_lock(&mutex_timer);
        // Tenporizadore guztiak prest egon arte itxaroten du.
        while (done < tenp_kop) {
            pthread_cond_wait(&cond_timer, &mutex_timer);
        }
        // Hurrengo ziklorako prest dauden tenporizadoreen kontagailua berrezartzen du.
        done = 0;
        ticks_erloju++;
        // HW-hari aktibo bakoitzean agindu bat exekutatu
        if (machine_consume_tick(args->machine, args->queue, args->finished, args->quantum) > 0) {
            // Schedulerra esnatu libre geratu diren hariak beste prozesu batzuekin betetzeko
            pthread_mutex_lock(&mutex_ilara);
            tick_sched = 1;
            pthread_cond_broadcast(&cond_ilara);
            pthread_mutex_unlock(&mutex_ilara);
        }
        
        // Tenporizadore guztiak batera esnatzen ditu tick berria prozesatzeko.
        pthread_cond_broadcast(&cond_timer2);
        pthread_mutex_unlock(&mutex_timer);
    }

    // Azken tick-a amaitu arte itxaron aurretik simulazioa ez du amaitzen.
    pthread_mutex_lock(&mutex_timer);
    while (done < tenp_kop) {
        // mutex_timer askatu timerrak sartzeko, haria lo utzi, 
        // eta pthread_cond_signal() egiten da done++ ostean, tenp
        pthread_cond_wait(&cond_timer, &mutex_timer);
    }
    // Simulazioaren amaiera adierazten du eta tenporizadoreak esnatzen ditu.
    pthread_mutex_lock(&mutex_ilara);
    // Ilaran itxaroten dauden hariak ere esnatzen ditu.
    sim = 0;
    pthread_cond_broadcast(&cond_ilara);
    pthread_mutex_unlock(&mutex_ilara);

    // Timerrari tick berria baimentzen dio
    pthread_cond_broadcast(&cond_timer2);
    pthread_cond_signal(&cond_pg);
    pthread_mutex_unlock(&mutex_timer);

    return NULL;
}

void *timerErrutina(void *arg) {
    ThreadArgs *args = (ThreadArgs *)arg;
    if (args == NULL || args->timer_freq < 1) {
        // Maiztasun baliodunik gabe ezin da timer-aren lana egin.
        fprintf(stderr, "Error: Invalid arguments to timerErrutina\n");
        return NULL;
    }

    int nire_ticks = 0;

    // Mutex-a begiztaren aurretik hartzen du.
    pthread_mutex_lock(&mutex_timer);
    
    while (sim) {
        // Timer hau prest dagoela jakinarazten dio erlojuari.
        done++;
        pthread_cond_signal(&cond_timer);
        // Erlojuak tick berria baimendu arte itxaroten du.
        int ziklo = ticks_erloju;
        while (sim && ticks_erloju == ziklo) {
            pthread_cond_wait(&cond_timer2, &mutex_timer);
        }

        if (!sim) {
            break;
        }

        // Timer honek prozesatutako tick kopurua handitzen du.
        nire_ticks++;
        pthread_mutex_unlock(&mutex_timer);

        // Ezarritako maiztasunera iristean, PG eta scheduler-a esnatzen ditu.
        if (nire_ticks % args->timer_freq == 0) {
            pthread_mutex_lock(&mutex_ilara);
            tick_sched = 1;
            pthread_cond_broadcast(&cond_ilara);
            pthread_mutex_unlock(&mutex_ilara);
        }

        pthread_mutex_lock(&mutex_timer);

        // Loader-ari Timer-aren tick-a jakinarazi (mutex_timer hartuta)
        if (nire_ticks % args->timer_freq == 0) {
            tick_pg = ticks_erloju;
            pthread_cond_signal(&cond_pg);
        }
    }

    pthread_mutex_unlock(&mutex_timer);
    return NULL;
}

// Loader-ak ProcessGenerator ordezkatzen du: progXXX.elf fitxategiak ordenan kargatzen ditu
void *loaderErrutina(void *arg) {
    ThreadArgs *args = (ThreadArgs *)arg;
    int pid = 1;
    int azken_tick = 0;
    int hurrengo_sorrera = 1;
    int tick_kop = 0;
    int amaituta = 0;   // 1 = ez dago programa gehiago

    if (args == NULL || args->queue == NULL || args->machine == NULL || args->timer_freq < 1) {
        fprintf(stderr, "Error: Invalid arguments to loaderErrutina\n");
        return NULL;
    }
    // Memoria fisikoa HW-harien MMUtik lortzen da
    PhysicalMemory *mem = args->machine->hwthreads[0].mmu.mem;

    while (1) {
        pthread_mutex_lock(&mutex_timer);
        while (sim && tick_pg == azken_tick) {
            pthread_cond_wait(&cond_pg, &mutex_timer);
        }
        if (!sim) {
            pthread_mutex_unlock(&mutex_timer);
            break;
        }
        azken_tick = tick_pg;
        pthread_mutex_unlock(&mutex_timer);

        tick_kop++;
        if (amaituta || tick_kop < hurrengo_sorrera) {
            continue;
        }

        char path[32];
        snprintf(path, sizeof(path), "prog%03d.elf", pid - 1);  // PID 1 -> prog000.elf

        PCB *pcb = NULL;
        int result = load_program(mem, path, pid, azken_tick, &pcb);
        if (result == 0) {
            datu_segmentua_irauli(mem, pcb);
            result = enqueue_pcb(args->queue, pcb);
            if (result != 0) free(pcb);
        }

        if (result == 0) {
            printf("[Loader] %s kargatuta, PIDa: %d\n", path, pid);
            pid++;
        } else {
            printf("[Loader] Ezin da %s kargatu, ez da gehiago kargatuko\n", path);
            amaituta = 1;
        }

        tick_kop = 0;
        hurrengo_sorrera = (rand() % args->timer_freq) + 1;
    }

    return NULL;
}

// Scheduling / Dispatching
void *schedulerErrutina(void *arg) {
    ThreadArgs *args = (ThreadArgs *)arg;

    if (args == NULL || args->queue == NULL || args->machine == NULL || args->policy == NULL) {
        // Ilara gabe scheduler-ak ezin du prozesurik kudeatu.
        fprintf(stderr, "Error: Invalid arguments schedulerErrutina\n");
        return NULL;
    }

    while (1) {
        pthread_mutex_lock(&mutex_ilara);
        // Ilara batean prozesu bat dagoela jakinarazi arte itxaroten du.
        while (sim && !tick_sched) {
        pthread_cond_wait(&cond_ilara, &mutex_ilara);
        }

        if (!sim) {
            pthread_mutex_unlock(&mutex_ilara);
            break;
        }
        tick_sched = 0;
        pthread_mutex_unlock(&mutex_ilara);

        // Amaitutakoak eta quantum-a Clock-ak kudeatzen ditu (machine_consume_tick)
        while (machine_free_count(args->machine) > 0) {
            PCB *process = args->policy(args->queue);
            if (process == NULL) {
                break; 
            }
            int pid = process->pid;
            int life_time = process->life_time;

            process->quantum = args->quantum; // txanda berria (RR) beste politiketan 0
            HWThread *hw = NULL;
            if (dispatch_process(args->machine, process, &hw) != 0) {
                fprintf(stderr, "Error: dispatch_process failed\n");
                free(process);
                break;
            }
            printf("[Scheduler] PID %d -> CPU %d, life_time %d, core %d, hwthread %d\n",
                   pid, hw->cpu_id, life_time, hw->core_id, hw->thread_id);
        }
        // Erregistroa: sistemaren uneko egoera inprimatu
        pthread_mutex_lock(&mutex_timer);
        int zikloa = ticks_erloju;
        pthread_mutex_unlock(&mutex_timer);
        egoera_inprimatu(args->machine, args->queue, args->finished, zikloa);
    }

    return NULL;
}
