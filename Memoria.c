#include "Memoria.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    int proc;
    int pagina;
    int frame;
    int espera;
} PedidoSwap;

Quadro RAM[NUM_QUADROS];
int RAM_free[NUM_QUADROS];
EntradaTP TP[TOTAL][NUM_PAGINAS];
int mem_log = 1;

static PedidoSwap sw[TOTAL];
static int sw_ini, sw_qtd;
static int algoritmo_atual;
static int ticks;
static int faltas[TOTAL];
static int faltas_duplas_cnt[TOTAL];

void mem_init(int algoritmo) {
    memset(RAM, 0, sizeof RAM);
    memset(TP, 0, sizeof TP);
    memset(faltas, 0, sizeof faltas);
    memset(faltas_duplas_cnt, 0, sizeof faltas_duplas_cnt);
    for (int f = 0; f < NUM_QUADROS; f++)
        RAM_free[f] = 1;
    sw_ini = sw_qtd = ticks = 0;
    algoritmo_atual = algoritmo;
}

int global_substitute(void) {
    int melhor = -1;
    for (int f = 0; f < NUM_QUADROS; f++) {
        if (RAM_free[f] || RAM[f].reservado)
            continue;
        if (melhor < 0) {
            melhor = f;
            continue;
        }
        EntradaTP *a = &TP[RAM[f].dono][RAM[f].pagina];
        EntradaTP *b = &TP[RAM[melhor].dono][RAM[melhor].pagina];
        int ca = 2 * a->ref + a->modify;
        int cb = 2 * b->ref + b->modify;
        if (ca < cb || (ca == cb && a->when < b->when))
            melhor = f;
    }
    return melhor;
}

int local_substitute(int proc) {
    int melhor = -1;
    for (int f = 0; f < NUM_QUADROS; f++) {
        if (RAM_free[f] || RAM[f].reservado || RAM[f].dono != proc)
            continue;
        if (melhor < 0 || TP[proc][RAM[f].pagina].when < TP[proc][RAM[melhor].pagina].when)
            melhor = f;
    }
    if (melhor < 0)
        melhor = global_substitute();
    return melhor;
}

int mem_acesso(int proc, int pagina, int op, int pc) {
    EntradaTP *e = &TP[proc][pagina];

    if (e->valid) {
        e->ref = 1;
        e->when = pc;
        if (op == OP_W)
            e->modify = 1;
        return ACESSO_HIT;
    }

    faltas[proc]++;

    int f = -1;
    for (int i = 0; i < NUM_QUADROS; i++) {
        if (RAM_free[i]) {
            f = i;
            break;
        }
    }

    if (f >= 0) {
        RAM_free[f] = 0;
        RAM[f] = (Quadro){proc, pagina, 0};
        *e = (EntradaTP){1, f, 1, op == OP_W, pc};
        if (mem_log)
            printf("PAGE-FAULT A%d pagina %d: quadro livre %d\n", proc + 1, pagina, f);
        return ACESSO_FALTA_LIVRE;
    }

    f = algoritmo_atual == SUBST_LOCAL ? local_substitute(proc) : global_substitute();

    Quadro *q = &RAM[f];
    EntradaTP *vitima = &TP[q->dono][q->pagina];
    int suja = vitima->modify;
    if (mem_log)
        printf("PAGE-FAULT A%d pagina %d: substitui quadro %d (A%d pagina %d, %s)\n",
               proc + 1, pagina, f, q->dono + 1, q->pagina, suja ? "suja, 2 IRQ3" : "limpa, 1 IRQ3");

    vitima->valid = 0;
    if (suja)
        faltas_duplas_cnt[proc]++;

    *q = (Quadro){proc, pagina, 1};
    *e = (EntradaTP){0, f, 1, op == OP_W, pc};
    sw[(sw_ini + sw_qtd) % TOTAL] = (PedidoSwap){proc, pagina, f, suja};
    sw_qtd++;
    return ACESSO_FALTA_SWAP;
}

int mem_irq3(void) {
    if (sw_qtd == 0)
        return -1;

    PedidoSwap r = sw[sw_ini];
    sw_ini = (sw_ini + 1) % TOTAL;
    sw_qtd--;

    if (r.espera > 0) {
        r.espera--;
        sw[(sw_ini + sw_qtd) % TOTAL] = r;
        sw_qtd++;
        return -1;
    }

    TP[r.proc][r.pagina].valid = 1;
    RAM[r.frame].reservado = 0;
    if (mem_log)
        printf("SWAP concluido A%d pagina %d -> quadro %d\n", r.proc + 1, r.pagina, r.frame);
    return r.proc;
}

void mem_tick(void) {
    if (++ticks % PERIODO_R != 0)
        return;
    for (int p = 0; p < TOTAL; p++)
        for (int pg = 0; pg < NUM_PAGINAS; pg++)
            TP[p][pg].ref = 0;
}

void mem_liberar(int proc) {
    for (int f = 0; f < NUM_QUADROS; f++) {
        if (!RAM_free[f] && RAM[f].dono == proc && !RAM[f].reservado) {
            RAM_free[f] = 1;
            TP[proc][RAM[f].pagina].valid = 0;
        }
    }
}

int mem_page_faults(int proc) {
    return faltas[proc];
}

int mem_faltas_duplas(int proc) {
    return faltas_duplas_cnt[proc];
}

void mem_mostrar(void) {
    printf("--- RAM (%s) ---\n", algoritmo_atual == SUBST_LOCAL ? "politica LOCAL" : "politica GLOBAL");
    for (int f = 0; f < NUM_QUADROS; f++) {
        if (RAM_free[f]) {
            printf("Q%02d: livre            ", f);
        } else {
            EntradaTP *e = &TP[RAM[f].dono][RAM[f].pagina];
            printf("Q%02d: A%d p%-2d R%d M%d %s ", f, RAM[f].dono + 1, RAM[f].pagina,
                   e->ref, e->modify, RAM[f].reservado ? "(swap)" : "      ");
        }
        if (f % 3 == 2)
            printf("\n");
    }
    printf("\n--- Tabelas de paginas (pagina->quadro) ---\n");
    for (int p = 0; p < TOTAL; p++) {
        printf("TP A%d:", p + 1);
        for (int pg = 0; pg < NUM_PAGINAS; pg++)
            if (TP[p][pg].valid)
                printf(" p%d->Q%d", pg, TP[p][pg].frame);
        printf("\n");
    }
    printf("--- Sw_Queue:");
    for (int i = 0; i < sw_qtd; i++) {
        PedidoSwap *r = &sw[(sw_ini + i) % TOTAL];
        printf(" [A%d p%d Q%d espera=%d]", r->proc + 1, r->pagina, r->frame, r->espera);
    }
    printf("%s\n", sw_qtd ? "" : " vazia");
}