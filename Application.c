#include "trabalho.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/*
===============================================================================
Application.c
===============================================================================

Este programa e executado cinco vezes: uma vez para A1, A2, ..., A5.

Cada Application:
1. Mantem duas variaveis principais: PC e mem (pagina virtual atual, 0..15).
2. Informa periodicamente PC/mem ao KernelSim.
3. Com 30% de chance por iteracao troca de pagina: informa access(mem, op)
   (op = R se mem for impar, W se for par).
4. Com 15% de chance pede uma syscall de E/S em D1 ou D2 (R, W ou X).
5. Quando faz access ou syscall, espera a resposta do KernelSim.
6. Ao chegar ao limite de iteracoes, avisa que terminou e espera confirmacao.

Importante para explicar:
- A Application NAO escolhe quando entra ou sai da CPU.
- Quem controla isso e o KernelSim, usando SIGSTOP e SIGCONT.
- A semente de rand() e o proprio id, para que as cinco Applications gerem
  sequencias diferentes e as execucoes possam ser repetidas (e comparadas).
===============================================================================
*/

/* Envia o pedido ao KernelSim e espera a resposta correspondente. */
static int pedir(int controle, int resposta, Mensagem m) {
    Resposta r;

    if (write(controle, &m, sizeof m) != sizeof m)
        return 1;
    if (read(resposta, &r, sizeof r) != sizeof r)
        return 1;
    /* Confere se a resposta pertence ao pedido feito. */
    if (r.tipo != m.tipo || r.pc != m.pc || r.mem != m.mem)
        return 1;
    return 0;
}

int main(int argc, char *argv[]) {
    /*
    O Simulador inicia cada Application passando:
    argv[1] = id da aplicacao (1..5)
    argv[2] = descritor da pipe de controle
    argv[3] = descritor da pipe de resposta exclusiva daquela aplicacao
    */
    if (argc != 4)
        return 1;

    int id = atoi(argv[1]);
    int controle = atoi(argv[2]);
    int resposta = atoi(argv[3]);

    /* Contexto principal da aplicacao. */
    int pc = 0;
    int mem;

    /* Na execucao normal o limite e MAX = 5000. */
    int limite = MAX;

    /*
    "modo" existe apenas para os testes (bits somados):
    1 -> sem syscalls de dispositivo
    2 -> sem troca de pagina depois do primeiro acesso
    */
    int modo = 0;

    if (getenv("TESTE_MAX") != NULL)
        limite = atoi(getenv("TESTE_MAX"));

    if (getenv("TESTE_OP") != NULL)
        modo = atoi(getenv("TESTE_OP"));

    srand(id);

    /*
    Pagina inicial: tratada como o primeiro access, para que a pagina atual
    sempre tenha passado pela tabela de paginas.
    */
    mem = rand() % NUM_PAGINAS;
    Mensagem m = {0};
    m.tipo = ACESSO;
    m.id = id;
    m.op = (mem % 2) ? OP_R : OP_W;
    m.pc = pc;
    m.mem = mem;
    if (pedir(controle, resposta, m))
        return 1;

    /*
    Loop principal da aplicacao.
    O PC cresce ate atingir o numero de iteracoes desejado.
    */
    while (pc < limite) {
        /*
        [ETAPA 06] EXECUCAO NORMAL DA APPLICATION
        Cada volta representa uma nova iteracao. O PC e incrementado e logo
        abaixo o novo PC/mem e enviado ao KernelSim como mensagem CONTEXTO.
        */
        pc++;

        m = (Mensagem){0};
        m.tipo = CONTEXTO;
        m.id = id;
        m.pc = pc;
        m.mem = mem;

        if (write(controle, &m, sizeof m) != sizeof m)
            return 1;

        /*
        Execucao normal: uma espera de 1 segundo por iteracao.
        TESTE_RAPIDO remove a maioria dessas esperas para os testes acabarem
        em poucos segundos.
        */
        if (getenv("TESTE_RAPIDO") == NULL)
            sleep(1);
        else if (id == 1 && (pc == 1 || pc == limite / 2))
            sleep(1);

        /*
        [ETAPA 07] ACESSO A UMA NOVA PAGINA
        Com 30% de chance, mem passa a ser outra pagina virtual (0..15) e o
        KernelSim e avisado por um access(mem, op).
        */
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

        /*
        [ETAPA 07] SYSCALL DE E/S
        Com 15% de chance, pede uma operacao (R, W ou X) em D1 ou D2.
        */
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

    /*
    [ETAPA 15] FIM DA APPLICATION
    Ao sair do while, PC atingiu o limite (5000 na execucao normal).
    A Application envia FIM e espera a confirmacao do KernelSim antes de sair.
    */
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
