#pragma once
#include "trabalho.h"

/*
===============================================================================
Memoria.h - gerente de memoria virtual do KernelSim
===============================================================================
Estruturas (descritas no enunciado do T2):
- RAM[32] e RAM_free[32]: quadros da memoria fisica e quais estao livres.
- TP[proc][16]: tabela de paginas de cada processo.
- Sw_Queue (interna): requisicoes esperando a IRQ3 do disco de swap.
===============================================================================
*/

/* Politicas de substituicao. */
enum { SUBST_LOCAL, SUBST_GLOBAL };

/* Resultado de mem_acesso(). */
enum { ACESSO_HIT, ACESSO_FALTA_LIVRE, ACESSO_FALTA_SWAP };

/* O bit R de todas as paginas e zerado a cada PERIODO_R interrupcoes IRQ0. */
#define PERIODO_R 5

typedef struct {
    int valid;    /* 1 se a pagina esta na RAM */
    int frame;    /* indice do quadro na RAM */
    int ref;      /* bit R: referenciada recentemente */
    int modify;   /* bit M: pagina modificada (escrita) */
    int when;     /* PC do processo no acesso mais recente */
} EntradaTP;

typedef struct {
    int dono;       /* processo (0..4) que ocupa o quadro */
    int pagina;     /* pagina virtual guardada no quadro */
    int reservado;  /* 1 enquanto a pagina ainda esta sendo trazida do swap */
} Quadro;

extern Quadro RAM[NUM_QUADROS];
extern int RAM_free[NUM_QUADROS];
extern EntradaTP TP[TOTAL][NUM_PAGINAS];
extern int mem_log;   /* 1 = imprime page faults e conclusoes de swap */

void mem_init(int algoritmo);
int mem_acesso(int proc, int pagina, int op, int pc);
int mem_irq3(void);
void mem_tick(void);
void mem_liberar(int proc);
int local_substitute(int proc);
int global_substitute(int proc);
int mem_page_faults(int proc);
int mem_faltas_duplas(int proc);
void mem_mostrar(void);
