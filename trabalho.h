#pragma once
#include <sys/types.h>

/*
===============================================================================
MAPA NUMERADO DO FLUXO GERAL DO T2
===============================================================================

ETAPA 01 - Simulador prepara sinais, canais e le a politica de substituicao.
ETAPA 02 - Simulador cria A1...A5; cada filho nasce parado com SIGSTOP.
ETAPA 03 - Simulador cria KernelSim e entrega pipes, PIDs e a politica.
ETAPA 04 - KernelSim monta os PCBs, inicia a memoria virtual e libera a
           primeira Application por Round Robin.
ETAPA 05 - Simulador cria InterController.
ETAPA 06 - Application incrementa PC e envia seu CONTEXTO (PC e mem).
ETAPA 07 - Application pode trocar de pagina (ACESSO) e/ou pedir E/S em
           D1 ou D2 (SYSCALL).
ETAPA 08 - KernelSim traduz o ACESSO: hit, page fault com quadro livre ou
           page fault com substituicao (requisicao entra na Sw_Queue).
ETAPA 09 - KernelSim bloqueia a SYSCALL na fila do dispositivo (D1/D2).
ETAPA 10 - InterController gera IRQ0, IRQ1, IRQ2 e IRQ3.
ETAPA 11 - IRQ0: Round Robin (e zera periodicamente os bits R).
ETAPA 12 - IRQ1/IRQ2 concluem E/S em D1/D2. IRQ3 conclui (ou adia, se o
           quadro vitima estava sujo) a paginacao.
ETAPA 13 - Application recebe a resposta e continua.
ETAPA 14 - Ctrl+Z pausa, mostra processos, memoria e filas; outro Ctrl+Z retoma.
ETAPA 15 - Ao atingir o limite, Application envia FIM; KernelSim marca
           TERMINADO, libera seus quadros e confirma.
ETAPA 16 - Simulador recolhe Applications encerradas usando waitpid.
ETAPA 17 - Ctrl+C encerra KernelSim, InterController e filhos restantes.

Testes.c nao e uma etapa do fluxo normal: apenas inicia o mesmo sistema com
configuracoes controladas.
===============================================================================
*/

/*
===============================================================================
trabalho.h
===============================================================================

Definicoes compartilhadas pelos programas do simulador.

Modulos:
- Simulador.c: cria todos os processos, controla Ctrl+Z/Ctrl+C e mostra estados.
- KernelSim.c: Round Robin, bloqueios, filas D1/D2 e tratamento das IRQs.
- Memoria.c/.h: gerente de memoria virtual usado pelo KernelSim (RAM, tabelas
  de paginas, Sw_Queue e algoritmos de substituicao).
- InterController.c: gera as interrupcoes IRQ0, IRQ1, IRQ2 e IRQ3.
- Application.c: codigo executado por A1...A5.
- Testes.c / TesteMemoria.c: testes de integracao e teste das rotinas de
  substituicao.

Comunicacao: pipes REAIS do Unix entre os programas acima.
===============================================================================
*/

/* Quantidade de aplicacoes e numero normal de iteracoes de cada uma. */
enum { TOTAL = 5, MAX = 5000 };

/* Memoria virtual: 32 quadros na RAM e 16 paginas virtuais por processo. */
enum { NUM_QUADROS = 32, NUM_PAGINAS = 16 };

/*
Tipos de mensagem enviados pela pipe principal de controle.
IRQ       -> interrupcao enviada pelo InterController (campo irq).
ACESSO    -> access(mem, op): a Application passou a usar outra pagina.
SYSCALL   -> pedido de E/S em D1 ou D2.
CONTEXTO  -> atualizacao de PC e mem de uma Application.
FIM       -> aviso de que a Application terminou.
PAUSAR/MOSTRAR/RETOMAR -> controle do Ctrl+Z.
*/
enum { IRQ = 1, ACESSO, SYSCALL, CONTEXTO, FIM, PAUSAR, MOSTRAR, RETOMAR };

/* IRQ0 = time slice, IRQ1 = fim de E/S em D1, IRQ2 = D2, IRQ3 = swap. */
enum { IRQ0, IRQ1, IRQ2, IRQ3 };

/* Dispositivos. SWAP so aparece como motivo de bloqueio (page fault). */
enum { SEM_DISP, D1, D2, SWAP };

/* Operacoes: leitura, escrita e execucao (esta ultima so em syscalls). */
enum { NENHUMA, OP_R, OP_W, OP_X };

/* Estados usados no PCB simulado de cada Application. */
enum { PRONTO, EXECUTANDO, BLOQUEADO, TERMINADO };

/* Mensagem enviada pela pipe principal (nem todos os campos sao usados). */
typedef struct {
    int tipo;
    int id;
    int irq;    /* IRQ0..IRQ3 (tipo IRQ) */
    int op;     /* OP_R/OP_W/OP_X */
    int disp;   /* D1 ou D2 (tipo SYSCALL) */
    int pc;
    int mem;    /* pagina virtual atual/acessada */
} Mensagem;

/*
Resposta do KernelSim para uma Application.
"tipo" e o tipo da mensagem respondida (ACESSO, SYSCALL ou FIM).
*/
typedef struct {
    int tipo;
    int pc;
    int mem;
} Resposta;

/* PCB simplificado de uma Application. */
typedef struct {
    pid_t pid;          /* PID real do processo Unix. */
    int pc;             /* Program Counter simulado. */
    int mem;            /* Ultima pagina virtual acessada. */
    int estado;         /* PRONTO, EXECUTANDO, BLOQUEADO ou TERMINADO. */
    int disp;           /* D1, D2 ou SWAP enquanto bloqueado. */
    int op;             /* Operacao pendente (syscall ou access). */
    int acessos_d1;     /* E/S em D1 ja concluidas. */
    int acessos_d2;     /* E/S em D2 ja concluidas. */
    int page_faults;    /* Page faults causados pelo processo. */
    int faltas_duplas;  /* Page faults que precisaram de 2 IRQ3. */
} Processo;

/* Fotografia enviada ao Simulador no Ctrl+Z. "atual" e o indice (0..4) da CPU. */
typedef struct {
    int fase;
    int atual;
    Processo processos[TOTAL];
} Fotografia;
