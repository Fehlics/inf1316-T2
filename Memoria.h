#pragma once
#include "trabalho.h"

/*
Gerente de memoria virtual usado pelo KernelSim.

RAM: os 32 quadros da memoria fisica (processo dono, pagina guardada e se esta reservado para uma pagina que ainda chega do swap). RAM_free: marca os quadros livres.
TP: tabela de paginas de cada processo, com valid (pagina na RAM), frame (quadro), ref (bit R, usado pelo NRU), modify (bit M, usado pelo NRU e para saber se a vitima esta suja) e when (PC no acesso mais recente, usado pelo LRU e no desempate do NRU).
Sw_Queue: fila FIFO dos pedidos que esperam a IRQ3 do swap (fica em Memoria.c).

Algoritmos de substituicao de paginas (um para cada politica):
- local (SUBST_LOCAL): LRU. Escolhe, entre os quadros do proprio processo, a pagina de menor when (acessada ha mais tempo). Nao usa R nem M.
- global (SUBST_GLOBAL): NRU. Escolhe, entre os quadros de qualquer processo, a pagina da menor classe 2*R + M (0: R=0 e M=0 ... 3: R=1 e M=1) e, no empate, a de menor when.

ACESSO_HIT, ACESSO_FALTA_LIVRE e ACESSO_FALTA_SWAP: resultados de mem_acesso.
PERIODO_R: o bit R e zerado a cada 5 interrupcoes IRQ0.
mem_log: se for 1, imprime os page faults e as conclusoes de swap.

mem_init: inicia a memoria com a politica escolhida.
mem_acesso: trata um access (hit, page fault com quadro livre ou com substituicao).
mem_irq3: trata uma IRQ3 e devolve o processo cuja paginacao terminou (ou -1).
mem_tick: chamada a cada IRQ0, zera o bit R periodicamente.
mem_liberar: libera os quadros de um processo que terminou.
local_substitute: escolhe o quadro vitima pelo LRU (usa a global se o processo nao tem quadros).
global_substitute: escolhe o quadro vitima pelo NRU.
mem_page_faults e mem_faltas_duplas: contadores de page faults e de faltas com 2 IRQ3.
mem_mostrar: imprime a RAM, as tabelas de paginas e a Sw_Queue.
*/

// Politicas de substituicao.
enum { SUBST_LOCAL, SUBST_GLOBAL };

// Resultado de mem_acesso().
enum { ACESSO_HIT, ACESSO_FALTA_LIVRE, ACESSO_FALTA_SWAP };

// O bit R de todas as paginas e zerado a cada PERIODO_R interrupcoes IRQ0.
#define PERIODO_R 5

typedef struct {
    int valid;    // 1 se a pagina esta na RAM
    int frame;    // indice do quadro na RAM
    int ref;      // bit R: referenciada recentemente
    int modify;   // bit M: pagina modificada (escrita)
    int when;     // PC do processo no acesso mais recente
} EntradaTP;

typedef struct {
    int dono;       // processo (0..4) que ocupa o quadro
    int pagina;     // pagina virtual guardada no quadro
    int reservado;  // 1 enquanto a pagina ainda esta sendo trazida do swap
} Quadro;

extern Quadro RAM[NUM_QUADROS];
extern int RAM_free[NUM_QUADROS];
extern EntradaTP TP[TOTAL][NUM_PAGINAS];
extern int mem_log;   // 1 = imprime page faults e conclusoes de swap

void mem_init(int algoritmo);
int mem_acesso(int proc, int pagina, int op, int pc);
int mem_irq3(void);
void mem_tick(void);
void mem_liberar(int proc);
int local_substitute(int proc);
int global_substitute(void);
int mem_page_faults(int proc);
int mem_faltas_duplas(int proc);
void mem_mostrar(void);