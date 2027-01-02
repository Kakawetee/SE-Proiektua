CC = gcc
CFLAGS = -Wall -pthread
 
OBJS = main.o simulazioa.o hariak.o memoria.o loader.o mmu.o cpu.o
 
all: simulatzailea
 
simulatzailea: $(OBJS)
	$(CC) $(CFLAGS) -o simulatzailea $(OBJS)
 
main.o: main.c simulazioa.h hariak.h memoria.h
simulazioa.o: simulazioa.c simulazioa.h memoria.h cpu.h mmu.h
hariak.o: hariak.c hariak.h simulazioa.h memoria.h loader.h
memoria.o: memoria.c memoria.h
loader.o: loader.c loader.h simulazioa.h memoria.h
cpu.o: cpu.c cpu.h simulazioa.h memoria.h mmu.h
mmu.o: mmu.c mmu.h memoria.h
 
%.o: %.c
	$(CC) $(CFLAGS) -c $<
 
clean:
	rm -f *.o simulatzailea
 