#include "trabalho.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/*
===============================================================================
Simulador.c
===============================================================================

Este e o programa principal executado pelo usuario.

Responsabilidades:
1. Criar as pipes reais usadas pelos processos.
2. Criar A1...A5, KernelSim e InterController com fork/exec.
3. Tratar Ctrl+Z para pausar/retomar.
4. Tratar Ctrl+C para encerrar.
5. Recolher os processos filhos com waitpid.

Fluxo geral:
criar_canais -> criar_aplicacoes -> criar_kernel -> criar_controlador
             -> loop principal -> finalizar

As Applications comecam paradas. Quem libera a primeira e o KernelSim.
===============================================================================
*/

/*
Essas variaveis sao alteradas pelos tratadores de sinais.
sig_atomic_t e usado porque a alteracao precisa ser segura durante um sinal.
volatile informa ao compilador que o valor pode mudar fora do fluxo normal.
*/
volatile sig_atomic_t encerrar = 0;
volatile sig_atomic_t pausar = 0;

/*
Pipes reais:
controle  -> Applications/InterController escrevem; KernelSim le.
estados   -> KernelSim envia fotografias; Simulador le.
respostas -> uma pipe individual por Application.
*/
int controle[2], estados[2], respostas[TOTAL][2];
/* PIDs reais das cinco Applications. */
pid_t filhos[TOTAL] = {0};
pid_t kernel = 0;
pid_t controlador = 0;
char texto_controle[20];
char texto_resp[TOTAL][20];
char texto_pid[TOTAL][24];
int restantes = TOTAL;
/* Politica de substituicao de paginas passada ao KernelSim: "local" ou "global". */
char texto_alg[8] = "local";

/* Ctrl+C: apenas marca que o loop principal deve terminar. */
void ctrl_c(int sinal) {
    (void)sinal;
    encerrar = 1;
}

/* Ctrl+Z: apenas marca que a pausa/retomada deve ser tratada. */
void ctrl_z(int sinal) {
    (void)sinal;
    pausar = 1;
}

/* Envia ao KernelSim uma mensagem simples de controle da pausa. */
int enviar_evento(int tipo) {
    Mensagem m = {0};
    m.tipo = tipo;
    return write(controle[1], &m, sizeof m) == sizeof m;
}

/*
Mostra a fotografia recebida do KernelSim.
A exibicao corresponde aos dados pedidos no enunciado para Ctrl+Z.
*/
void mostrar(Fotografia f) {
    char *nomes[] = {"PRONTO", "EXECUTANDO", "BLOQUEADO", "TERMINADO"};
    puts("===== PROCESSOS PAUSADOS =====");
    for (int i = 0; i < TOTAL; i++) {
        Processo p = f.processos[i];
        char *cpu = "NAO";
        if (f.atual == i)
            cpu = "SIM";
        printf("A%d PC=%d MEM=%d ESTADO=%s CPU=%s ", i + 1, p.pc, p.mem, nomes[p.estado], cpu);

        if (p.estado == BLOQUEADO) {
            char operacao = 'X';
            if (p.op == OP_R)
                operacao = 'R';
            if (p.op == OP_W)
                operacao = 'W';
            if (p.disp == SWAP)
                printf("DISPOSITIVO=SWAP OPERACAO=%c PAGINA=%d ", operacao, p.mem);
            else
                printf("DISPOSITIVO=D%d OPERACAO=%c ", p.disp, operacao);
        }
        char *terminado = "NAO";
        if (p.estado == TERMINADO)
            terminado = "SIM";
        printf("TERMINADO=%s\n", terminado);
        printf("    ACESSOS_D1=%d ACESSOS_D2=%d PAGE_FAULTS=%d FALTAS_COM_2_IRQ3=%d\n",
               p.acessos_d1, p.acessos_d2, p.page_faults, p.faltas_duplas);
    }
}

/*
Implementa Ctrl+Z.

Se ainda nao estava parado:
1. Para o InterController, evitando novas IRQs.
2. Pede PAUSAR ao KernelSim.
3. Confirma que a Application que usava a CPU parou.
4. Pede MOSTRAR (o KernelSim mostra filas e memoria) e imprime os PCBs.

Se ja estava parado:
1. Envia RETOMAR.
2. Libera novamente o InterController.
*/
/*
[ETAPA 14] PAUSA E RETOMADA COM CTRL+Z
Aqui o Simulador para o InterController, pede PAUSAR/MOSTRAR ao KernelSim e
recebe uma Fotografia. Na segunda chamada, envia RETOMAR e libera o controlador.
*/
int mudar_pausa(int parado) {
    Fotografia f;
    int status;

    if (!parado) {
        kill(controlador, SIGSTOP);
        if (waitpid(controlador, &status, WUNTRACED) != controlador)
            return 0;

        if (!enviar_evento(PAUSAR))
            return 0;
        if (read(estados[0], &f, sizeof f) != sizeof f)
            return 0;

        if (f.atual >= 0 && filhos[f.atual] > 0) {
            int i = f.atual;
            if (waitpid(filhos[i], &status, WUNTRACED) != filhos[i])
                return 0;
            if (WIFEXITED(status)) {
                filhos[i] = 0;
                restantes--;
            }
        }

        if (!enviar_evento(MOSTRAR))
            return 0;
        if (read(estados[0], &f, sizeof f) != sizeof f)
            return 0;
        mostrar(f);
    } else {
        if (!enviar_evento(RETOMAR))
            return 0;
        if (read(estados[0], &f, sizeof f) != sizeof f)
            return 0;
        kill(controlador, SIGCONT);
        puts("SIMULACAO RETOMADA");
    }
    return 1;
}

/*
Cria todos os pipes ANTES dos forks.
Assim, os processos filhos herdam os descritores de que precisam.
*/
int criar_canais(void) {
    if (pipe(controle) != 0 || pipe(estados) != 0)
        return 0;

    for (int i = 0; i < TOTAL; i++) {
        if (pipe(respostas[i]) != 0)
            return 0;
    }
    snprintf(texto_controle, sizeof texto_controle, "%d", controle[1]);
    for (int i = 0; i < TOTAL; i++)
        snprintf(texto_resp[i], sizeof texto_resp[i], "%d", respostas[i][1]);
    return 1;
}

/*
Cria A1...A5.

Cada filho:
- fecha os descritores que nao usa;
- executa raise(SIGSTOP), portanto nasce parado;
- depois do SIGCONT dado pelo KernelSim, executa ./Application via execl.

O pai guarda o PID de cada filho e espera confirmar o SIGSTOP inicial.
*/
/*
[ETAPA 02] CRIACAO DAS CINCO APPLICATIONS
Este e o principal trecho da etapa 02. Cada fork cria A1...A5.
O filho executa raise(SIGSTOP) antes do execl, portanto so prossegue quando o
KernelSim enviar SIGCONT.
*/
int criar_aplicacoes(void) {
    for (int i = 0; i < TOTAL; i++) {
        pid_t pid = fork();
        if (pid < 0)
            return 0;
        if (pid == 0) {
            signal(SIGTSTP, SIG_IGN);
            close(controle[0]);
            close(estados[0]);
            close(estados[1]);
            for (int j = 0; j < TOTAL; j++) {
                close(respostas[j][1]);
                if (i != j)
                    close(respostas[j][0]);
            }

            char id[8], fd[20];
            snprintf(id, sizeof id, "%d", i + 1);
            snprintf(fd, sizeof fd, "%d", respostas[i][0]);
            /* Garante que nenhuma Application execute antes do KernelSim. */
            raise(SIGSTOP);
            /*
            exec substitui o codigo deste filho pelo programa Application.
            id e os descritores sao passados como argumentos de texto.
            */
            execl("./Application", "Application", id, texto_controle, fd, (char *)NULL);
            exit(1);
        }

        filhos[i] = pid;
        int status;
        if (waitpid(pid, &status, WUNTRACED) != pid)
            return 0;
        snprintf(texto_pid[i], sizeof texto_pid[i], "%ld", (long)pid);
    }
    return 1;
}

/*
Cria o KernelSim e passa:
- a leitura da pipe de controle;
- as cinco escritas das pipes de resposta;
- os cinco PIDs das Applications;
- a escrita da pipe de fotografias;
- a politica de substituicao de paginas (local ou global).
*/
/*
[ETAPA 03] CRIACAO DO KERNELSIM
O fork cria o processo KernelSim. No execl sao passados a pipe de controle,
as cinco pipes de resposta, os cinco PIDs, a pipe de fotografias e a politica de substituicao.
*/
int criar_kernel(void) {
    kernel = fork();
    if (kernel < 0) {
        kernel = 0;
        return 0;
    }
    if (kernel == 0) {
        signal(SIGTSTP, SIG_IGN);
        close(controle[1]);
        close(estados[0]);
        for (int i = 0; i < TOTAL; i++)
            close(respostas[i][0]);

        char fd_controle[20], fd_estado[20];
        snprintf(fd_controle, sizeof fd_controle, "%d", controle[0]);
        snprintf(fd_estado, sizeof fd_estado, "%d", estados[1]);
        char *args[5 + 2 * TOTAL];
        int n = 0;
        args[n++] = "KernelSim";
        args[n++] = fd_controle;
        for (int i = 0; i < TOTAL; i++)
            args[n++] = texto_resp[i];
        for (int i = 0; i < TOTAL; i++)
            args[n++] = texto_pid[i];
        args[n++] = fd_estado;
        args[n++] = texto_alg;
        args[n] = NULL;
        execv("./KernelSim", args);
        exit(1);
    }
    return 1;
}

/*
Cria o InterController.
Ele precisa apenas da escrita da pipe principal, por onde envia IRQs.
*/
/*
[ETAPA 05] CRIACAO DO INTERCONTROLLER
Depois que Applications e KernelSim ja existem, este fork cria o processo que
vai gerar as interrupcoes do sistema.
*/
int criar_controlador(void) {
    controlador = fork();
    if (controlador < 0) {
        controlador = 0;
        return 0;
    }
    if (controlador == 0) {
        signal(SIGTSTP, SIG_IGN);
        close(controle[0]);
        close(estados[0]);
        close(estados[1]);
        for (int i = 0; i < TOTAL; i++) {
            close(respostas[i][0]);
            close(respostas[i][1]);
        }
        execl("./InterController", "InterController", texto_controle, (char *)NULL);
        exit(1);
    }
    return 1;
}

/*
Encerra os processos restantes e depois usa waitpid para recolhe-los.
SIGCONT e enviado junto de SIGTERM quando um processo pode estar parado.
*/
/*
[ETAPA 17] ENCERRAMENTO GERAL
Chamado ao sair do loop principal, normalmente apos Ctrl+C. Envia SIGTERM aos
processos ainda vivos e usa waitpid para recolher todos.
*/
void finalizar(void) {
    if (controlador > 0) {
        kill(controlador, SIGTERM);
        kill(controlador, SIGCONT);
    }
    if (kernel > 0)
        kill(kernel, SIGTERM);

    for (int i = 0; i < TOTAL; i++) {
        if (filhos[i] > 0) {
            kill(filhos[i], SIGTERM);
            kill(filhos[i], SIGCONT);
        }
    }

    if (controlador > 0)
        waitpid(controlador, NULL, 0);
    if (kernel > 0)
        waitpid(kernel, NULL, 0);
    for (int i = 0; i < TOTAL; i++) {
        if (filhos[i] > 0)
            waitpid(filhos[i], NULL, 0);
    }
}

/* Ponto de entrada do simulador. Uso: ./Simulador [local|global] */
int main(int argc, char *argv[]) {
    /*
    [ETAPA 01] INICIALIZACAO DO SIMULADOR
    A execucao do sistema comeca aqui. O Simulador instala os tratadores de
    sinais e, logo abaixo, chama criar_canais() para montar as pipes reais.
    */
    int erro = 0;
    int parado = 0;
    if (argc > 1) {
        if (strcmp(argv[1], "local") != 0 && strcmp(argv[1], "global") != 0) {
            fprintf(stderr, "uso: %s [local|global]\n", argv[0]);
            return 1;
        }
        snprintf(texto_alg, sizeof texto_alg, "%s", argv[1]);
    }
    setbuf(stdout, NULL);
    /* Ctrl+C -> ctrl_c; Ctrl+Z -> ctrl_z. */
    signal(SIGINT, ctrl_c);
    signal(SIGTSTP, ctrl_z);
    signal(SIGPIPE, SIG_IGN);

    /*
    [ETAPA 01] CRIACAO DOS CANAIS REAIS
    controle: Applications/InterController -> KernelSim
    estados: KernelSim -> Simulador
    respostas: uma pipe de resposta para cada Application
    */
    if (!criar_canais())
        return 1;
    if (!criar_aplicacoes() || !criar_kernel() || !criar_controlador()) {
        erro = 1;
    } else {
        close(controle[0]);
        close(estados[1]);
        for (int i = 0; i < TOTAL; i++) {
            close(respostas[i][0]);
            close(respostas[i][1]);
        }
        printf("PRONTO (substituicao %s) - Ctrl+Z pausa/retoma, Ctrl+C encerra\n", texto_alg);

        /*
        Loop de supervisao:
        - atende pedidos de pausa;
        - verifica filhos que ja terminaram;
        - encerra automaticamente apenas durante os testes.
        */
        while (!encerrar) {
            if (pausar) {
                pausar = 0;
                if (!mudar_pausa(parado)) {
                    erro = 1;
                    break;
                }
                parado = !parado;
            }

            int status;
            /*
            WNOHANG faz a verificacao sem bloquear o Simulador.
            Se nenhum filho terminou agora, waitpid retorna 0.
            */
            /*
            [ETAPA 16] RECOLHIMENTO DOS PROCESSOS
            waitpid com WNOHANG verifica se alguma Application terminou sem
            travar o loop principal. Quando encontra uma, reduz "restantes".
            */
            pid_t pid = waitpid(-1, &status, WNOHANG);
            if (pid == kernel || pid == controlador) {
                erro = 1;
                break;
            }
            if (pid > 0) {
                for (int i = 0; i < TOTAL; i++) {
                    if (filhos[i] == pid) {
                        filhos[i] = 0;
                        restantes--;
                        if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
                            printf("RECOLHEU A%d\n", i + 1);
                        else
                            erro = 1;
                    }
                }
            }
            if (restantes == 0 && getenv("TESTE_AUTO") != NULL)
                break;
            sleep(1);
        }
        close(controle[1]);
        close(estados[0]);
    }

    finalizar();
    puts("SIMULADOR ENCERRADO");
    if (erro)
        return 1;
    if (encerrar)
        return 130;
    return 0;
}