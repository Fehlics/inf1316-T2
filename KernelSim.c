#include "trabalho.h"
#include "Memoria.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/*
===============================================================================
KernelSim.c
===============================================================================

Este e o "nucleo" do trabalho. Ele:
- guarda o PCB das cinco Applications;
- aplica Round Robin;
- bloqueia processos que pedem E/S em D1 ou D2 e mantem uma fila FIFO por
  dispositivo;
- traduz cada ACESSO (troca de pagina) usando o gerente de memoria virtual
  (Memoria.c): hit, page fault com quadro livre ou page fault com substituicao;
- atende IRQ0, IRQ1, IRQ2 e IRQ3;
- controla a pausa e a retomada;
- reconhece o termino das Applications.

Mapa mental para a apresentacao:
IRQ0 -> escalonar() (+ mem_tick)
SYSCALL -> syscall_disp()          IRQ1/IRQ2 -> concluir_disp()
ACESSO -> acesso()                  IRQ3      -> concluir_swap()
FIM -> terminar()
Ctrl+Z -> foto() + mostrar_estado()
===============================================================================
*/

/* PCB das cinco Applications. O indice 0 representa A1, ..., 4 representa A5. */
Processo p[TOTAL];
/* Uma pipe de resposta exclusiva para cada Application. */
int respostas[TOTAL];
/* Pipe usada para enviar fotografias do estado ao Simulador. */
int estado_fd;
/* Indice da Application atualmente na CPU; -1 significa nenhuma. */
int atual = -1;
/* Guarda quem foi o ultimo escalonado para continuar o Round Robin. */
int ultimo = -1;
int pausado = 0;
int terminados = 0;
int algoritmo = SUBST_LOCAL;
/*
Duas filas FIFO de dispositivo:
fila[0] = D1_Queue
fila[1] = D2_Queue
(a Sw_Queue fica dentro do gerente de memoria)
*/
int fila[2][TOTAL];
/* Posicao do primeiro elemento valido de cada fila circular. */
int inicio[2];
/* Quantos elementos existem em cada fila. */
int quantidade[2];
/*
Marca Applications que terminaram durante uma pausa e precisam receber
SIGCONT depois da retomada para conseguir ler a confirmacao de termino.
*/
int confirmar_depois[TOTAL];

/*
[ETAPA 11] ROUND ROBIN / TRATAMENTO LOGICO DA IRQ0
Para a Application atual com SIGSTOP, volta seu estado para PRONTO e procura
circularmente a proxima PRONTO. A escolhida recebe SIGCONT e passa a
EXECUTANDO. Tambem e reutilizada quando a CPU fica livre por bloqueio/fim.
*/
void escalonar(void) {
    if (pausado)
        return;

    if (atual >= 0 && p[atual].estado == EXECUTANDO) {
        kill(p[atual].pid, SIGSTOP);
        p[atual].estado = PRONTO;
    }

    atual = -1;
    for (int passo = 1; passo <= TOTAL; passo++) {
        int i = (ultimo + passo) % TOTAL;
        if (p[i].estado == PRONTO) {
            atual = ultimo = i;
            p[i].estado = EXECUTANDO;
            kill(p[i].pid, SIGCONT);
            printf("CPU A%d\n", i + 1);
            return;
        }
    }
}

/* Copia os PCBs (com os contadores de page fault) e envia ao Simulador. */
void foto(int fase) {
    Fotografia f = { .fase = fase, .atual = atual };
    for (int i = 0; i < TOTAL; i++) {
        f.processos[i] = p[i];
        f.processos[i].page_faults = mem_page_faults(i);
        f.processos[i].faltas_duplas = mem_faltas_duplas(i);
    }

    write(estado_fd, &f, sizeof f);
}

/* Imprime D1_Queue e D2_Queue. */
void mostrar_fila(const char *nome, int tipo) {
    printf("%s:", nome);
    for (int k = 0; k < quantidade[tipo]; k++)
        printf(" [A%d]", fila[tipo][(inicio[tipo] + k) % TOTAL] + 1);
    printf("%s\n", quantidade[tipo] ? "" : " vazia");
}

/* Estado do KernelSim mostrado no Ctrl+Z: CPU, filas e memoria virtual. */
void mostrar_estado(void) {
    puts("\n===== ESTADO DO KERNELSIM =====");
    if (atual >= 0)
        printf("CPU: A%d\n", atual + 1);
    else
        puts("CPU: nenhuma");
    mostrar_fila("D1_Queue", 0);
    mostrar_fila("D2_Queue", 1);
    mem_mostrar();
}

/*
[ETAPA 09] SYSCALL DE DISPOSITIVO
Chamada quando chega um pedido de E/S em D1 ou D2. Valida o pedido, coloca a
Application no fim da fila do dispositivo, salva seu contexto, muda o estado
para BLOQUEADO, envia SIGSTOP e escalona outra se necessario.
*/
void syscall_disp(Mensagem m) {
    int i = m.id - 1;
    if (i < 0 || i >= TOTAL)
        return;
    if (m.disp != D1 && m.disp != D2)
        return;
    if (m.op != OP_R && m.op != OP_W && m.op != OP_X)
        return;
    if (p[i].estado != PRONTO && p[i].estado != EXECUTANDO)
        return;

    int tipo = m.disp - D1;
    if (quantidade[tipo] == TOTAL)
        return;

    /* Calcula o fim da fila circular e acrescenta o novo pedido. */
    int fim = (inicio[tipo] + quantidade[tipo]) % TOTAL;
    fila[tipo][fim] = i;
    quantidade[tipo]++;
    p[i].pc = m.pc;
    p[i].mem = m.mem;
    p[i].disp = m.disp;
    p[i].op = m.op;
    p[i].estado = BLOQUEADO;
    /* A syscall bloqueia de verdade o processo Unix. */
    kill(p[i].pid, SIGSTOP);

    if (atual == i) {
        atual = -1;
        escalonar();
    }
}

/*
[ETAPA 12] IRQ1 / IRQ2: fim de E/S em D1 / D2
Conclui o primeiro pedido da fila do dispositivo (FCFS). Se a fila estiver
vazia, a interrupcao e ignorada.
*/
void concluir_disp(int disp) {
    int tipo = disp - D1;
    if (!quantidade[tipo])
        return;

    int i = fila[tipo][inicio[tipo]];
    inicio[tipo] = (inicio[tipo] + 1) % TOTAL;
    quantidade[tipo]--;

    if (disp == D1)
        p[i].acessos_d1++;
    else
        p[i].acessos_d2++;
    printf("E/S concluida A%d em D%d op=%c\n", i + 1, disp, p[i].op == OP_R ? 'R' : p[i].op == OP_W ? 'W' : 'X');

    /* A resposta libera a Application que estava esperando na sua pipe. */
    Resposta r = { .tipo = SYSCALL, .pc = p[i].pc, .mem = p[i].mem };
    write(respostas[i], &r, sizeof r);
    p[i].disp = SEM_DISP;
    p[i].op = NENHUMA;
    p[i].estado = PRONTO;

    if (atual < 0)
        escalonar();
}

/*
[ETAPA 08] ACESSO A PAGINA (access(mem, op))
1. SIGSTOP na Application.
2. O gerente de memoria consulta a tabela de paginas.
3. Hit ou page fault com quadro livre: responde e libera (SIGCONT) na hora.
4. Page fault com substituicao: a Application fica BLOQUEADA no swap ate a
   IRQ3 concluir a paginacao.
*/
void acesso(Mensagem m) {
    int i = m.id - 1;
    if (i < 0 || i >= TOTAL)
        return;
    if (m.mem < 0 || m.mem >= NUM_PAGINAS)
        return;
    if (m.op != OP_R && m.op != OP_W)
        return;
    if (p[i].estado != PRONTO && p[i].estado != EXECUTANDO)
        return;

    int rodando = p[i].estado == EXECUTANDO;
    p[i].pc = m.pc;
    p[i].mem = m.mem;
    kill(p[i].pid, SIGSTOP);

    if (mem_acesso(i, m.mem, m.op, m.pc) != ACESSO_FALTA_SWAP) {
        Resposta r = { .tipo = ACESSO, .pc = m.pc, .mem = m.mem };
        write(respostas[i], &r, sizeof r);
        /* Quem estava na CPU continua; quem ja estava PRONTO segue parado. */
        if (rodando && !pausado)
            kill(p[i].pid, SIGCONT);
        return;
    }

    p[i].disp = SWAP;
    p[i].op = m.op;
    p[i].estado = BLOQUEADO;
    if (atual == i) {
        atual = -1;
        escalonar();
    }
}

/*
[ETAPA 12] IRQ3: fim de uma operacao do disco de swap
O gerente de memoria atende o inicio da Sw_Queue. Se a paginacao terminou,
o processo fica PRONTO; se ainda faltava uma IRQ3 (vitima suja), nada muda.
*/
void concluir_swap(void) {
    int i = mem_irq3();
    if (i < 0)
        return;

    Resposta r = { .tipo = ACESSO, .pc = p[i].pc, .mem = p[i].mem };
    write(respostas[i], &r, sizeof r);
    p[i].disp = SEM_DISP;
    p[i].op = NENHUMA;
    p[i].estado = PRONTO;

    if (atual < 0)
        escalonar();
}

/*
[ETAPA 15] REGISTRO DO TERMINO
Ao receber FIM, o KernelSim salva PC/mem finais, muda o PCB para TERMINADO,
libera os quadros do processo e envia a confirmacao final a Application.
*/
void terminar(Mensagem m) {
    int i = m.id - 1;
    if (i < 0 || i >= TOTAL || p[i].estado == TERMINADO || p[i].estado == BLOQUEADO)
        return;

    int era_atual = atual == i;
    int era_pronto = p[i].estado == PRONTO;
    p[i].pc = m.pc;
    p[i].mem = m.mem;
    p[i].estado = TERMINADO;
    p[i].disp = SEM_DISP;
    p[i].op = NENHUMA;
    mem_liberar(i);
    terminados++;
    printf("TERMINOU A%d PC=%d MEM=%d D1=%d D2=%d PF=%d (%d com 2 IRQ3)\n", i + 1, m.pc, m.mem,
           p[i].acessos_d1, p[i].acessos_d2, mem_page_faults(i), mem_faltas_duplas(i));

    Resposta r = { .tipo = FIM, .pc = m.pc, .mem = m.mem };
    write(respostas[i], &r, sizeof r);
    if (pausado)
        confirmar_depois[i] = 1;
    else if (era_pronto)
        kill(p[i].pid, SIGCONT);

    if (era_atual) {
        atual = -1;
        escalonar();
    }

    if (terminados == TOTAL) {
        puts("TODOS TERMINARAM");
        int total = 0, duplas = 0;
        printf("RESUMO DE PAGE FAULTS (politica %s)\n", algoritmo == SUBST_LOCAL ? "LOCAL" : "GLOBAL");
        for (int k = 0; k < TOTAL; k++) {
            printf("A%d: %d page faults, %d com 2 IRQ3\n", k + 1, mem_page_faults(k), mem_faltas_duplas(k));
            total += mem_page_faults(k);
            duplas += mem_faltas_duplas(k);
        }
        printf("TOTAL: %d page faults, %d com 2 IRQ3\n", total, duplas);
    }
}

/*
Argumentos recebidos do Simulador:
argv[1]       = pipe principal de controle
argv[2..6]    = cinco pipes de resposta
argv[7..11]   = PIDs das cinco Applications
argv[12]      = pipe usada para enviar fotografias de estado
argv[13]      = politica de substituicao ("local" ou "global")
*/
int main(int argc, char **argv) {
    if (argc != 4 + 2 * TOTAL)
        return 1;

    setbuf(stdout, NULL);
    signal(SIGPIPE, SIG_IGN);
    int controle = atoi(argv[1]);
    for (int i = 0; i < TOTAL; i++) {
        respostas[i] = atoi(argv[2 + i]);
        p[i].pid = (pid_t)atol(argv[2 + TOTAL + i]);
        p[i].estado = PRONTO;
    }

    estado_fd = atoi(argv[2 + 2 * TOTAL]);
    algoritmo = strcmp(argv[3 + 2 * TOTAL], "global") == 0 ? SUBST_GLOBAL : SUBST_LOCAL;
    mem_init(algoritmo);

    /*
    [ETAPA 04] PRIMEIRO ESCALONAMENTO
    Depois de montar os cinco PCBs como PRONTO, o KernelSim chama escalonar().
    A primeira Application escolhida recebe SIGCONT e passa a EXECUTANDO.
    */
    escalonar();
    Mensagem m;
    /*
    Loop central do KernelSim.
    Toda decisao nasce de uma Mensagem recebida pela pipe de controle.
    */
    while (read(controle, &m, sizeof m) == sizeof m) {
        if (m.tipo == IRQ && !pausado) {
            if (m.irq == IRQ0) {
                mem_tick();
                escalonar();
            } else if (m.irq == IRQ1) {
                concluir_disp(D1);
            } else if (m.irq == IRQ2) {
                concluir_disp(D2);
            } else if (m.irq == IRQ3) {
                concluir_swap();
            }
        } else if (m.tipo == ACESSO) {
            acesso(m);
        } else if (m.tipo == SYSCALL) {
            syscall_disp(m);
        } else if (m.tipo == CONTEXTO && m.id >= 1 && m.id <= TOTAL) {
            int i = m.id - 1;
            if (p[i].estado == TERMINADO)
                continue;

            p[i].pc = m.pc;
            p[i].mem = m.mem;
        } else if (m.tipo == FIM) {
            terminar(m);
        /*
        [ETAPA 14] PARTE DO KERNEL NA PAUSA/RETOMADA
        PAUSAR congela o escalonamento e para quem estava na CPU.
        MOSTRAR mostra filas e memoria e envia a fotografia definitiva.
        RETOMAR reativa a execucao.
        */
        } else if (m.tipo == PAUSAR && !pausado) {
            /* Congela o escalonamento e para quem estava executando. */
            pausado = 1;
            if (atual >= 0)
                kill(p[atual].pid, SIGSTOP);
            foto(1);
        } else if (m.tipo == MOSTRAR && pausado) {
            mostrar_estado();
            foto(2);
        } else if (m.tipo == RETOMAR && pausado) {
            /* Reativa o estado anterior e volta a permitir escalonamento. */
            pausado = 0;
            for (int i = 0; i < TOTAL; i++) {
                if (confirmar_depois[i]) {
                    kill(p[i].pid, SIGCONT);
                    confirmar_depois[i] = 0;
                }
            }
            if (atual >= 0 && p[atual].estado == EXECUTANDO)
                kill(p[atual].pid, SIGCONT);
            else
                escalonar();
            foto(3);
        }
    }

    close(controle);
    close(estado_fd);
    for (int i = 0; i < TOTAL; i++)
        close(respostas[i]);
    return 0;
}
