#include "trabalho.h"
#include <stdlib.h>
#include <unistd.h>

/*
===============================================================================
InterController.c
===============================================================================

Representa o controlador de interrupcoes do trabalho.

A cada ciclo (500 ms):
- sempre envia IRQ0, indicando fim do quantum do Round Robin;
- com 10% de chance envia IRQ1, indicando fim de E/S em D1;
- com 5% de chance envia IRQ2, indicando fim de E/S em D2;
- com 50% de chance envia IRQ3, indicando fim de uma operacao do disco de swap.

O numero da interrupcao viaja no campo m.irq.
O processo roda em loop ate a pipe ser fechada pelo restante do sistema.
===============================================================================
*/

/* Envia uma interrupcao ao KernelSim. Devolve 0 se a pipe foi fechada. */
static int enviar(int controle, int irq) {
    Mensagem m = {0};
    m.tipo = IRQ;
    m.irq = irq;
    return write(controle, &m, sizeof m) == sizeof m;
}

int main(int argc, char *argv[]) {
    /*
    Recebe apenas um argumento: o descritor da pipe principal de controle.
    E por essa pipe que as interrupcoes chegam ao KernelSim.
    */
    if (argc != 2)
        return 1;

    int controle = atoi(argv[1]);

    /* Periodo entre rodadas: 500 ms (TESTE_TICK_MS permite encurtar nos testes). */
    useconds_t espera = 500000;
    if (getenv("TESTE_TICK_MS") != NULL)
        espera = (useconds_t)atoi(getenv("TESTE_TICK_MS")) * 1000;

    /*
    [ETAPA 10] GERACAO DAS INTERRUPCOES
    Este loop e o ponto exato em que surgem IRQ0, IRQ1, IRQ2 e IRQ3.
    Nos testes, TESTE_AUTO faz IRQ1, IRQ2 e IRQ3 acontecerem em todo ciclo
    para o teste nao depender de sorte.
    */
    int automatico = getenv("TESTE_AUTO") != NULL;
    while (1) {
        usleep(espera);

        if (!enviar(controle, IRQ0))
            break;
        if ((automatico || rand() % 100 < 10) && !enviar(controle, IRQ1))
            break;
        if ((automatico || rand() % 100 < 5) && !enviar(controle, IRQ2))
            break;
        if ((automatico || rand() % 100 < 50) && !enviar(controle, IRQ3))
            break;
    }

    close(controle);
    return 0;
}
