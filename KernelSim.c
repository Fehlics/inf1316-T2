#include "trabalho.h"
#include "Memoria.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

Processo p[TOTAL];
int respostas[TOTAL];
int estado_fd;
int atual = -1;
int ultimo = -1;
int pausado = 0;
int terminados = 0;
int algoritmo = SUBST_LOCAL;
int fila[2][TOTAL];
int inicio[2];
int quantidade[2];
int confirmar_depois[TOTAL];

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

void foto(int fase) {
    Fotografia f = { .fase = fase, .atual = atual };
    for (int i = 0; i < TOTAL; i++) {
        f.processos[i] = p[i];
        f.processos[i].page_faults = mem_page_faults(i);
        f.processos[i].faltas_duplas = mem_faltas_duplas(i);
    }

    write(estado_fd, &f, sizeof f);
}

void mostrar_fila(const char *nome, int tipo) {
    printf("%s:", nome);
    for (int k = 0; k < quantidade[tipo]; k++)
        printf(" [A%d]", fila[tipo][(inicio[tipo] + k) % TOTAL] + 1);
    printf("%s\n", quantidade[tipo] ? "" : " vazia");
}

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

    int fim = (inicio[tipo] + quantidade[tipo]) % TOTAL;
    fila[tipo][fim] = i;
    quantidade[tipo]++;
    p[i].pc = m.pc;
    p[i].mem = m.mem;
    p[i].disp = m.disp;
    p[i].op = m.op;
    p[i].estado = BLOQUEADO;
    kill(p[i].pid, SIGSTOP);

    if (atual == i) {
        atual = -1;
        escalonar();
    }
}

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

    Resposta r = { .tipo = SYSCALL, .pc = p[i].pc, .mem = p[i].mem };
    write(respostas[i], &r, sizeof r);
    p[i].disp = SEM_DISP;
    p[i].op = NENHUMA;
    p[i].estado = PRONTO;

    if (atual < 0)
        escalonar();
}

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

    escalonar();
    Mensagem m;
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
        } else if (m.tipo == PAUSAR && !pausado) {
            pausado = 1;
            if (atual >= 0)
                kill(p[atual].pid, SIGSTOP);
            foto(1);
        } else if (m.tipo == MOSTRAR && pausado) {
            mostrar_estado();
            foto(2);
        } else if (m.tipo == RETOMAR && pausado) {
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