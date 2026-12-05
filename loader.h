#ifndef LOADER_H
#define LOADER_H

#include "simulazioa.h"
#include "memoria.h"

// progXXX.elf bat memoria fisikoan kargatzen du eta bere PCB-a sortzen du
// (prest-ilaran sartu gabe) 0 = ondo, ENOENT = fitxategia ez dago.
int load_program(PhysicalMemory *mem, const char *path, int pid, int arrival_time, PCB **pcb_out);

#endif