# Protótipo em Python: simulador de escalonamento

Os 7 algoritmos (FCFS, SJF, RR, PRIO, EDF, CFS-Sim, AUTORAL), sobrecarga de troca de
contexto, CPU ociosa, deadlines, Gantt em PNG (matplotlib), tabela, métricas e log.

## Como rodar (PowerShell no Windows)

```powershell
cd "C:\Users\lucas\OneDrive\Área de Trabalho\Trabalho SO\prototipo_python"
py -m pip install matplotlib          # só na primeira vez (para gerar o PNG)
py simso.py --input casos\caso_base.json --gantt saida\base.png --log saida\base.log
start saida\base_RR.png
```

Sem o matplotlib o programa roda do mesmo jeito: só não gera o PNG (o Gantt em texto
aparece no terminal).

Opções: `--alg FCFS|SJF|RR|PRIO|EDF|CFS|AUTORAL|TODOS` (padrão TODOS), `--input`,
`--gantt`, `--log`, `--seed`, `--delay MS` (passo-a-passo), `--quantum`, `--sobrecarga`.

## Arquivos (leia nesta ordem)

| arquivo | o que faz |
|---|---|
| `processo.py` | a classe `Processo` (a "ficha" de cada processo e suas métricas) |
| `entrada.py` | lê o JSON do enunciado |
| `escalonadores.py` | os 7 algoritmos, um por classe |
| `motor.py` | o laço da simulação, que anda em blocos de tempo (Δt) |
| `metricas.py` | médias, throughput, % ociosa, tabela e Gantt em texto |
| `gantt.py` | desenha o Gantt com o matplotlib |
| `simso.py` | linha de comando (é o arquivo que você executa) |

`casos/` tem as entradas e `saida/` tem exemplos já gerados do caso base.
