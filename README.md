# inf1316-T2

Simulador de processos com memória virtual (T2 de INF1316), estendendo o T1.

## Compilação

```
gcc -Wall -Wextra Simulador.c -o Simulador
gcc -Wall -Wextra KernelSim.c Memoria.c -o KernelSim
gcc -Wall -Wextra InterController.c -o InterController
gcc -Wall -Wextra Application.c -o Application
gcc -Wall -Wextra Testes.c -o Testes
gcc -Wall -Wextra TesteMemoria.c Memoria.c -o TesteMemoria
```

## Execução

```
./Simulador local      # substituição de páginas local (padrão)
./Simulador global     # substituição de páginas global
./Testes               # cinco testes rápidos de integração
./Testes comparar      # mesma carga com as duas políticas (page faults)
./Testes 5000          # teste longo (5 aplicações x 5000 iterações)
./TesteMemoria         # testa as rotinas de substituição isoladamente
```

Ctrl+Z pausa/retoma e mostra o estado; Ctrl+C encerra.
