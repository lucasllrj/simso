# Simulador de Escalonamento de Processos — Trabalho de SO

Simulador em C de 7 algoritmos de escalonamento (FCFS, SJF, Round-Robin,
Prioridades, EDF, CFS-Sim e um algoritmo autoral), com gráfico de Gantt,
tabela final e métricas.

Todo o código está em **um arquivo só: `simulador.c`**, dividido em 8 seções
comentadas (veja o topo do arquivo).

## Como compilar e rodar (no Ubuntu / WSL)

Abra o Ubuntu e entre na pasta do trabalho:

```bash
cd "/mnt/c/Users/lucas/OneDrive/Área de Trabalho/Trabalho SO"
gcc -Wall -o simulador simulador.c -lm
```

Exemplos:

```bash
# todos os algoritmos + relatório HTML (abra o .html no navegador)
./simulador --entrada casos/caso_base.txt --html saida/caso_base.html

# só um algoritmo
./simulador --alg RR --entrada casos/caso_base.txt

# modo passo-a-passo (bom para o vídeo): pausa de 300 ms entre eventos
./simulador --alg CFS --entrada casos/caso_base.txt --delay 300

# salvar o log de eventos
./simulador --alg EDF --entrada casos/caso_base.txt --log saida/edf.log
```

Opções: `--alg` (FCFS, SJF, RR, PRIO, EDF, CFS, AUTORAL ou TODOS), `--entrada`,
`--html`, `--log`, `--delay`, `--quantum`, `--sobrecarga`, `--seed`, `--sem-cor`.

## Formato da entrada

Arquivo de texto (o enunciado diz que o JSON é opcional). Linhas com `#` são comentários.

```
quantum 2
sobrecarga 1
seed 42
#         id  chegada  execucao  deadline  prioridade
processo  P1  0        5         8         2
processo  P2  1        4         12        1
processo  P3  3        2         20        3
```

Casos prontos em `casos/`:
- `caso_base.txt`: caso base do enunciado;
- `caso_ociosidade.txt`: processos chegam espaçados (testa a CPU ociosa);
- `caso_enunciado.txt`: o exemplo do JSON do enunciado.

## Como o simulador funciona

O tempo anda de 1 em 1 unidade. A cada instante `t`:

1. quem chegou entra na **fila de prontos**;
2. o algoritmo diz se o processo da CPU deve sair (**preempção**);
3. se a CPU está livre, o algoritmo **escolhe** quem entra; se for um processo
   diferente do último, paga-se a **sobrecarga** de troca de contexto;
   se não há ninguém pronto, a CPU fica **ociosa**;
4. o processo na CPU executa 1 u.t.

O que acontece em cada instante é guardado nos vetores `tl_tipo[]` e `tl_pid[]`
(a "linha do tempo"), e é deles que sai o Gantt.

Cada algoritmo só precisa responder duas perguntas, nas funções
`escolher_...()` e `deve_preemptar()`:

| Algoritmo | Quem escolhe | Quando preempta |
|---|---|---|
| FCFS | quem chegou primeiro | nunca |
| SJF | menor tempo de execução | nunca |
| RR | o primeiro da fila | ao fim de cada quantum, se alguém espera |
| PRIO | menor número de prioridade (1 = maior) | chegou alguém com prioridade maior |
| EDF | deadline mais próximo | chegou alguém com deadline mais cedo |
| CFS | menor `vruntime` | após a fatia, se alguém tem `vruntime` menor |
| AUTORAL | menor "nota de urgência" | ao fim do quantum, se alguém está mais urgente |

**CFS-Sim**: ao chegar, `vruntime = t`. A cada u.t. executada,
`vruntime += 1 × 1.25^(prioridade-1)`. Prioridade 1 tem peso 1 (o vruntime
cresce devagar, então o processo recebe mais CPU). Prioridade 3 tem peso 1,56
(o vruntime cresce rápido, então o processo cede a CPU antes).

**Autoral (EAU, Escalonador Adaptativo por Urgência)**:
`nota = 1.0·folga + 0.5·restante + 2.0·(prioridade−1) − 0.5·espera`,
onde `folga = deadline − t − restante`. Ele junta as ideias do EDF (folga),
do SJF (restante) e das Prioridades, e usa envelhecimento (espera) contra
inanição. Se a folga já é negativa (o deadline vai estourar de qualquer
jeito), o processo ganha +50 na nota e cede a vez para quem ainda pode
cumprir o seu. Os pesos poderiam ser ajustados automaticamente (por exemplo
com um algoritmo genético), e essa seria a parte de "IA".

## Decisões de implementação (para o relatório)

- Existe troca de contexto sempre que a CPU passa a executar um processo
  **diferente** do último que executou (inclusive depois de um período ocioso).
  O primeiro processo da simulação não paga sobrecarga.
- A sobrecarga conta como CPU ociosa no cálculo da % de ociosidade (regra 3).
- Se alguém chega no mesmo instante em que outro é preemptado, quem chegou
  entra na fila **antes** do preemptado.
- Desempate: menor chegada; depois, a ordem no arquivo.
- No Gantt, a sobrecarga (vermelho) aparece na linha do processo que está
  **entrando** na CPU, e as u.t. executadas depois do deadline ficam cinza.

## Exemplo conferido à mão: Round-Robin no caso base (quantum 2, sobrecarga 1)

```
t=0-2   P1 executa (fica faltando 3)        fila: P2
t=2     fim do quantum, P1 vai para o fim    fila: P2, P1
t=2-3   troca de contexto
t=3-5   P2 executa (P3 chegou em t=3)        fila: P1, P3, P2
t=5-6   troca;  t=6-8   P1 executa            fila: P3, P2, P1
t=8-9   troca;  t=9-11  P3 executa e termina
t=11-12 troca;  t=12-14 P2 executa e termina
t=14-15 troca;  t=15-16 P1 executa e termina
```

Turnaround médio 12,33 · espera média 8,67 · 5 trocas · 3 preempções ·
2 deadlines estourados. É exatamente o que o simulador mostra.
