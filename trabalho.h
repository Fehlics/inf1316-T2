#pragma once
#include <sys/types.h>

/*
Tipos usados por todos os programas do trabalho.

Simulador: modulo principal. Cria e encerra os processos e controla Ctrl+Z e Ctrl+C.
KernelSim: escalona, atende as chamadas de E/S em D1 e D2 e as interrupcoes, e usa Memoria.c para tratar os acessos a paginas.
Memoria.c: gerente de memoria virtual (RAM, tabelas de paginas, Sw_Queue e a substituicao de paginas: LRU na politica local e NRU na global).
InterController: envia IRQ0, IRQ1, IRQ2 e IRQ3.
Application: executa PC ate 5000, troca de pagina (access) e pede E/S em D1 e D2.
Testes e TesteMemoria: testes de integracao e das rotinas de substituicao.

As pipes reais levam mensagens entre esses programas:
uma pipe de controle (aplicacoes e InterController para o KernelSim);
uma de resposta para cada aplicacao;
uma para as fotografias de estado (KernelSim para o Simulador).

TOTAL: numero de aplicacoes (5). MAX: iteracoes de cada aplicacao (5000).
NUM_QUADROS e NUM_PAGINAS: 32 quadros na RAM e 16 paginas virtuais por aplicacao.
IRQ0: fim do time slice. IRQ1 e IRQ2: fim de E/S em D1 e D2. IRQ3: fim de uma operacao do swap.
OP_R, OP_W e OP_X: leitura, escrita e execucao. SWAP: motivo de bloqueio por page fault.
Mensagem: tipo (IRQ, ACESSO, SYSCALL, CONTEXTO, FIM, PAUSAR, MOSTRAR ou RETOMAR), id da aplicacao, irq, op, disp (D1 ou D2), pc e mem (pagina virtual atual).
Resposta: tipo da mensagem respondida, pc e mem.
Processo: PCB simplificado de cada aplicacao.
Fotografia: copia dos PCBs enviada ao Simulador no Ctrl+Z.

atoi: transforma um argumento de texto recebido por exec em numero.
snprintf: transforma um numero em texto para passa-lo por exec.
rand e srand: sorteiam a troca de pagina, a E/S e as interrupcoes (a semente de cada aplicacao e o seu id).
getenv e setenv: ativam opcoes usadas apenas nos testes (TESTE_*).
usleep: espera entre as rodadas de interrupcoes (500 ms).
sig_atomic_t: tipo seguro para as variaveis alteradas por sinais.
*/

// Quantidade de aplicacoes e numero normal de iteracoes de cada uma.
enum { TOTAL = 5, MAX = 5000 };

// Memoria virtual: 32 quadros na RAM e 16 paginas virtuais por processo.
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

// IRQ0 = time slice, IRQ1 = fim de E/S em D1, IRQ2 = D2, IRQ3 = swap.
enum { IRQ0, IRQ1, IRQ2, IRQ3 };

// Dispositivos. SWAP so aparece como motivo de bloqueio (page fault).
enum { SEM_DISP, D1, D2, SWAP };

// Operacoes: leitura, escrita e execucao (esta ultima so em syscalls).
enum { NENHUMA, OP_R, OP_W, OP_X };

// Estados usados no PCB simulado de cada Application.
enum { PRONTO, EXECUTANDO, BLOQUEADO, TERMINADO };

// Mensagem enviada pela pipe principal (nem todos os campos sao usados).
typedef struct {
    int tipo;
    int id;
    int irq;    // IRQ0..IRQ3 (tipo IRQ)
    int op;     // OP_R/OP_W/OP_X
    int disp;   // D1 ou D2 (tipo SYSCALL)
    int pc;
    int mem;    // pagina virtual atual/acessada
} Mensagem;

// Resposta do KernelSim para uma Application. "tipo" é o tipo da mensagem respondida (ACESSO, SYSCALL ou FIM).
typedef struct {
    int tipo;
    int pc;
    int mem;
} Resposta;

// PCB simplificado de uma Application.
typedef struct {
    pid_t pid;          // PID real do processo Unix.
    int pc;             // Program Counter simulado.
    int mem;            // Ultima pagina virtual acessada.
    int estado;         // PRONTO, EXECUTANDO, BLOQUEADO ou TERMINADO.
    int disp;           // D1, D2 ou SWAP enquanto bloqueado.
    int op;             // Operacao pendente (syscall ou access).
    int acessos_d1;     // E/S em D1 ja concluidas.
    int acessos_d2;     // E/S em D2 ja concluidas.
    int page_faults;    // Page faults causados pelo processo.
    int faltas_duplas;  // Page faults que precisaram de 2 IRQ3.
} Processo;

// Fotografia enviada ao Simulador no Ctrl+Z. "atual" é o indice (0..4) da CPU.
typedef struct {
    int fase;
    int atual;
    Processo processos[TOTAL];
} Fotografia;