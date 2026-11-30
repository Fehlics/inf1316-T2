#include "trabalho.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/*
===============================================================================
Testes.c
===============================================================================

Os testes sao de integracao: eles executam o proprio ./Simulador.

Nao tentam testar cada funcao isoladamente (as rotinas de substituicao de
paginas sao testadas em TesteMemoria.c). A ideia e verificar se o sistema
completo consegue executar e terminar normalmente em alguns cenarios simples.

Variaveis de ambiente usadas:
- TESTE_MAX: troca temporariamente o numero de iteracoes.
- TESTE_OP: 1 = sem syscalls de dispositivo; 2 = sem troca de pagina;
  3 = nenhuma das duas; 0 = comportamento completo.
- TESTE_RAPIDO: remove a maior parte das esperas de 1 segundo.
- TESTE_TICK_MS: encurta o periodo do InterController (normal: 500 ms).
- TESTE_AUTO: faz o InterController gerar IRQ1, IRQ2 e IRQ3 em todo ciclo e
  permite que o Simulador encerre sozinho quando todas as Applications
  terminarem.

Com "./Testes comparar" as duas politicas de substituicao sao executadas com
a mesma carga e o proprio KernelSim imprime o resumo de page faults de cada
uma, para comparacao.
===============================================================================
*/

/*
Executa um cenario de teste.

maximo     -> numero de iteracoes de cada Application.
modo       -> o que as Applications fazem (ver TESTE_OP acima).
com_pausa  -> se vale 1, o teste tambem envia dois Ctrl+Z simulados.
politica   -> "local" ou "global".
*/
/*
APOIO A TODAS AS ETAPAS - TESTES DE INTEGRACAO
Testes.c nao altera a ordem do fluxo numerado. Ele cria uma execucao real do
Simulador e usa variaveis de ambiente para tornar o sistema rapido e previsivel.
Assim, os testes percorrem as mesmas ETAPAS 01 a 17 do sistema normal.
*/
int executar_teste(int maximo, int modo, int com_pausa, char *politica) {
    pid_t pid = fork();
    if (pid < 0)
        return 0;

    if (pid == 0) {
        /*
        O filho configura o cenario e depois e substituido por ./Simulador.
        */
        char limite[16], operacao[8];
        snprintf(limite, sizeof limite, "%d", maximo);
        snprintf(operacao, sizeof operacao, "%d", modo);
        setenv("TESTE_MAX", limite, 1);
        setenv("TESTE_OP", operacao, 1);
        setenv("TESTE_RAPIDO", "1", 1);
        setenv("TESTE_TICK_MS", "20", 1);
        setenv("TESTE_AUTO", "1", 1);
        execl("./Simulador", "Simulador", politica, (char *)NULL);
        exit(1);
    }

    /*
    Quando solicitado, o processo pai envia SIGTSTP ao Simulador.
    O primeiro pausa e o segundo retoma.
    */
    if (com_pausa) {
        sleep(1);
        kill(pid, SIGTSTP);
        sleep(2);
        kill(pid, SIGTSTP);
    }

    /*
    Espera o Simulador terminar.
    O teste passa quando o processo encerra normalmente com codigo 0.
    */
    int status;
    if (waitpid(pid, &status, 0) != pid)
        return 0;
    if (!WIFEXITED(status))
        return 0;
    return WEXITSTATUS(status) == 0;
}

/* Executa a bateria curta, "comparar" ou, com argumento 5000, o teste prolongado. */
int main(int argc, char *argv[]) {
    setbuf(stdout, NULL);

    /*
    ./Testes 5000:
    cinco Applications x 5000 iteracoes, com acessos, E/S e pausa/retomada.
    */
    if (argc == 2 && strcmp(argv[1], "5000") == 0) {
        puts("TESTE: 5000 iteracoes, memoria virtual, E/S e Ctrl+Z");
        if (executar_teste(MAX, 0, 1, "local")) {
            puts("PASSOU: cinco aplicacoes encerraram normalmente.");
            return 0;
        }
        puts("FALHOU");
        return 1;
    }

    /*
    ./Testes comparar:
    mesma carga (500 iteracoes por Application) com as duas politicas.
    */
    if (argc == 2 && strcmp(argv[1], "comparar") == 0) {
        int aprovados = 0;
        puts("COMPARACAO: politica LOCAL");
        aprovados += executar_teste(500, 0, 0, "local");
        puts("COMPARACAO: politica GLOBAL");
        aprovados += executar_teste(500, 0, 0, "global");
        return aprovados == 2 ? 0 : 1;
    }

    /* ./Testes sem argumentos: cinco cenarios rapidos. */
    int aprovados = 0;
    puts("TESTE 1: sem acessos de memoria e sem E/S");
    aprovados += executar_teste(20, 3, 0, "local");
    puts("TESTE 2: apenas E/S em D1 e D2");
    aprovados += executar_teste(50, 2, 0, "local");
    puts("TESTE 3: acessos de memoria com substituicao LOCAL");
    aprovados += executar_teste(100, 1, 0, "local");
    puts("TESTE 4: acessos de memoria com substituicao GLOBAL");
    aprovados += executar_teste(100, 1, 0, "global");
    puts("TESTE 5: pausa e retomada");
    aprovados += executar_teste(100, 0, 1, "local");
    printf("Resultado: %d de 5 testes passaram.\n", aprovados);
    return aprovados == 5 ? 0 : 1;
}
