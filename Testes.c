#include "trabalho.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

int executar_teste(int maximo, int modo, int com_pausa, char *politica) {
    pid_t pid = fork();
    if (pid < 0)
        return 0;

    if (pid == 0) {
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

    if (com_pausa) {
        sleep(1);
        kill(pid, SIGTSTP);
        sleep(2);
        kill(pid, SIGTSTP);
    }

    int status;
    if (waitpid(pid, &status, 0) != pid)
        return 0;
    if (!WIFEXITED(status))
        return 0;
    return WEXITSTATUS(status) == 0;
}

int main(int argc, char *argv[]) {
    setbuf(stdout, NULL);

    if (argc == 2 && strcmp(argv[1], "5000") == 0) {
        puts("TESTE: 5000 iteracoes, memoria virtual, E/S e Ctrl+Z");
        if (executar_teste(MAX, 0, 1, "local")) {
            puts("PASSOU: cinco aplicacoes encerraram normalmente.");
            return 0;
        }
        puts("FALHOU");
        return 1;
    }

    if (argc == 2 && strcmp(argv[1], "comparar") == 0) {
        int aprovados = 0;
        puts("COMPARACAO: politica LOCAL");
        aprovados += executar_teste(500, 0, 0, "local");
        puts("COMPARACAO: politica GLOBAL");
        aprovados += executar_teste(500, 0, 0, "global");
        return aprovados == 2 ? 0 : 1;
    }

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