#include "Memoria.h"
#include <stdio.h>

/*
===============================================================================
TesteMemoria.c
===============================================================================
Testa o gerente de memoria isoladamente (sem processos e sem sinais), em
especial as duas rotinas de substituicao local_substitute e global_substitute.

Compilacao: gcc -Wall -Wextra TesteMemoria.c Memoria.c -o TesteMemoria
===============================================================================
*/

int falhas = 0;

void confere(int condicao, const char *descricao) {
    printf("%s: %s\n", condicao ? "OK    " : "FALHOU", descricao);
    if (!condicao)
        falhas++;
}

/* Processo proc acessa as paginas de..ate; o "when" de cada uma e base + pagina. */
void preencher(int proc, int de, int ate, int op, int base) {
    for (int pg = de; pg <= ate; pg++)
        mem_acesso(proc, pg, op, base + pg);
}

/* Zera todos os bits R. */
void zerar_r(void) {
    for (int i = 0; i < PERIODO_R; i++)
        mem_tick();
}

/* RAM cheia: A1 com 15 paginas (op1), A2 com 16 (leitura) e A3 com 1 (when=50). */
void encher_ram(int op_a1) {
    preencher(0, 0, 14, op_a1, 100);
    preencher(1, 0, 15, OP_R, 200);
    mem_acesso(2, 0, OP_R, 50);
    zerar_r();
}

int main(void) {
    mem_log = 0;

    puts("TESTE 1: quadro livre, hit e bit M");
    mem_init(SUBST_LOCAL);
    confere(mem_acesso(0, 3, OP_W, 1) == ACESSO_FALTA_LIVRE, "primeiro acesso: page fault com quadro livre");
    confere(mem_acesso(0, 3, OP_R, 2) == ACESSO_HIT, "segundo acesso: hit");
    confere(TP[0][3].modify == 1, "escrita deixou M=1");
    confere(mem_page_faults(0) == 1, "um unico page fault contado");

    puts("TESTE 2: local, vitima limpa");
    mem_init(SUBST_LOCAL);
    encher_ram(OP_R);
    confere(local_substitute(0) == TP[0][0].frame, "R=0 e M=0: vence a pagina de menor when (pagina 0)");
    mem_acesso(0, 0, OP_R, 301);
    confere(local_substitute(0) == TP[0][1].frame, "pagina 0 foi referenciada (R=1): agora a vitima e a pagina 1");
    int vitima = local_substitute(0);
    confere(mem_acesso(0, 15, OP_R, 302) == ACESSO_FALTA_SWAP, "pagina 15 causa page fault com substituicao");
    confere(TP[0][1].valid == 0 && TP[0][15].frame == vitima, "vitima perdeu o quadro e a pagina 15 o recebeu");
    confere(mem_irq3() == 0, "vitima limpa: uma IRQ3 conclui a paginacao");
    confere(TP[0][15].valid == 1, "pagina 15 ficou valida");

    puts("TESTE 3: local, vitima suja (duas IRQ3)");
    mem_init(SUBST_LOCAL);
    encher_ram(OP_W);
    confere(mem_acesso(0, 15, OP_R, 300) == ACESSO_FALTA_SWAP, "page fault com substituicao");
    confere(mem_faltas_duplas(0) == 1, "falta contada como dupla");
    confere(mem_irq3() == -1, "primeira IRQ3: so decrementa o contador e volta ao fim da fila");
    confere(TP[0][15].valid == 0, "pagina 15 ainda invalida");
    confere(mem_irq3() == 0, "segunda IRQ3: conclui a paginacao");
    confere(TP[0][15].valid == 1, "pagina 15 valida");

    puts("TESTE 4: global rouba quadro mais barato de outro processo");
    mem_init(SUBST_GLOBAL);
    encher_ram(OP_W);
    confere(global_substitute(0) == TP[2][0].frame, "vence a pagina limpa de menor when (A3, pagina 0)");
    confere(local_substitute(0) != global_substitute(0), "local e global escolhem quadros diferentes");
    mem_acesso(0, 15, OP_R, 300);
    confere(TP[2][0].valid == 0, "A3 perdeu a pagina");
    confere(mem_faltas_duplas(0) == 0, "vitima limpa: falta simples");
    confere(mem_irq3() == 0, "uma IRQ3 basta");

    puts("TESTE 5: IRQ3 com fila vazia e liberacao de quadros");
    mem_init(SUBST_LOCAL);
    confere(mem_irq3() == -1, "IRQ3 sem pedidos e ignorada");
    preencher(0, 0, 4, OP_R, 1);
    mem_liberar(0);
    int livres = 0;
    for (int f = 0; f < NUM_QUADROS; f++)
        livres += RAM_free[f];
    confere(livres == NUM_QUADROS, "mem_liberar devolveu todos os quadros do processo");

    printf("\nResultado: %s\n", falhas == 0 ? "todos os testes passaram" : "HOUVE FALHAS");
    return falhas == 0 ? 0 : 1;
}
