#ifndef MEMORIA_H
#define MEMORIA_H

#include <stdint.h>
#include <pthread.h>

// MEMORIA FISIKOA //
// 24 biteko helbide-busa: 2^24 posizio, bakoitza hitz bat (4 byte / 32 bit)
#define MEM_ADDR_BITS   24
#define MEM_WORDS       (1u << MEM_ADDR_BITS)
#define WORD_BYTES      4u

// Kernel zona: 0x00000 .. 0x3FFFFF orri taulentzat
// Erabiltzaile zona: 0x400000
#define KERNEL_WORDS    0x400000u
#define USER_BASE       KERNEL_WORDS

// Memoria birtuala
// Helbide birtuala = 24 biteko BYTE-helbidea (.elf fitxategietan bezala, 4ko jauziak):
// [ VPN (12 bit) | offset (12 bit) ] -> orria = 4096 = 1024 hitz = marko bat
#define PAGE_OFFSET_BITS 12
#define PAGE_BYTES       (1u << PAGE_OFFSET_BITS)
#define PAGE_WORDS       (PAGE_BYTES / WORD_BYTES)
#define PAGE_COUNT       (1u << (MEM_ADDR_BITS - PAGE_OFFSET_BITS)) // 4096 orri/prozesu
#define PT_WORDS         PAGE_COUNT
// orri-taula: hitz 1 sarrera bakoitzeko