# Protótipo em C: simulador de escalonamento

Os 7 algoritmos (FCFS, SJF, RR, PRIO, EDF, CFS-Sim, AUTORAL), sobrecarga de troca de
contexto, CPU ociosa, deadlines, Gantt em SVG (abre no navegador), tabela, métricas e log.
Tudo em um arquivo só, `simso.c`, dividido em 8 seções numeradas.

## Como rodar (Ubuntu/WSL no Windows)

```bash
cd "/mnt/c/Users/lucas/OneDrive/Área de Trabalho/Trabalho SO/prototipo_c"
gcc -Wall -O2 -o simso simso.c -lm     # compila (refaça sempre que mudar o .c)
./simso --input casos/caso_base.txt --gantt saida/base.svg --log saida/base.log
explorer.exe saida                     # abre a pasta no Windows; clique no .svg
```

Opções: `--alg FCFS|SJF|RR|PRIO|EDF|CFS|AUTORAL|TODOS` (padrão TODOS), `--input`,
`--gantt`, `--log`, `--seed`, `--delay MS` (passo-a-passo), `--quantum`, `--sobrecarga`.

## Formato da entrada (texto simples, `#` é comentário)

```
quantum 2
sobrecarga 1
seed 42
#         id  chegada  execucao  deadline  prioridade
processo  P1  0        5         8         2
processo  P2  1        4         12        1
processo  P3  3        2         20        3
```

Opcional: `fatia_cfs 1` (o Δt mínimo do CFS-Sim).
