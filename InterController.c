#include "trabalho.h"
#include <stdlib.h>
#include <unistd.h>

static int enviar(int controle, int irq) {
    Mensagem m = {0};
    m.tipo = IRQ;
    m.irq = irq;
    return write(controle, &m, sizeof m) == sizeof m;
}

int main(int argc, char *argv[]) {
    if (argc != 2)
        return 1;

    int controle = atoi(argv[1]);

    useconds_t espera = 500000;
    if (getenv("TESTE_TICK_MS") != NULL)
        espera = (useconds_t)atoi(getenv("TESTE_TICK_MS")) * 1000;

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