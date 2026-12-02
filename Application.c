#include "trabalho.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int pedir(int controle, int resposta, Mensagem m) {
    Resposta r;

    if (write(controle, &m, sizeof m) != sizeof m)
        return 1;
    if (read(resposta, &r, sizeof r) != sizeof r)
        return 1;
    if (r.tipo != m.tipo || r.pc != m.pc || r.mem != m.mem)
        return 1;
    return 0;
}

int main(int argc, char *argv[]) {
    if (argc != 4)
        return 1;

    int id = atoi(argv[1]);
    int controle = atoi(argv[2]);
    int resposta = atoi(argv[3]);

    int pc = 0;
    int mem;

    int limite = MAX;

    int modo = 0;

    if (getenv("TESTE_MAX") != NULL)
        limite = atoi(getenv("TESTE_MAX"));

    if (getenv("TESTE_OP") != NULL)
        modo = atoi(getenv("TESTE_OP"));

    srand(id);

    mem = rand() % NUM_PAGINAS;
    Mensagem m = {0};
    m.tipo = ACESSO;
    m.id = id;
    m.op = (mem % 2) ? OP_R : OP_W;
    m.pc = pc;
    m.mem = mem;
    if (pedir(controle, resposta, m))
        return 1;

    while (pc < limite) {
        pc++;

        m = (Mensagem){0};
        m.tipo = CONTEXTO;
        m.id = id;
        m.pc = pc;
        m.mem = mem;

        if (write(controle, &m, sizeof m) != sizeof m)
            return 1;

        if (getenv("TESTE_RAPIDO") == NULL)
            sleep(1);
        else if (id == 1 && (pc == 1 || pc == limite / 2))
            sleep(1);

        if ((modo & 2) == 0 && rand() % 100 < 30) {
            mem = rand() % NUM_PAGINAS;

            m = (Mensagem){0};
            m.tipo = ACESSO;
            m.id = id;
            m.op = (mem % 2) ? OP_R : OP_W;
            m.pc = pc;
            m.mem = mem;
            if (pedir(controle, resposta, m))
                return 1;
        }

        if ((modo & 1) == 0 && rand() % 100 < 15) {
            m = (Mensagem){0};
            m.tipo = SYSCALL;
            m.id = id;
            m.disp = (rand() % 2) ? D1 : D2;
            m.op = OP_R + rand() % 3;
            m.pc = pc;
            m.mem = mem;
            if (pedir(controle, resposta, m))
                return 1;
        }
    }

    m = (Mensagem){0};
    m.tipo = FIM;
    m.id = id;
    m.pc = pc;
    m.mem = mem;
    if (pedir(controle, resposta, m))
        return 1;

    printf("FINAL A%d PC=%d MEM=%d\n", id, pc, mem);

    close(controle);
    close(resposta);
    return 0;
}