# Protótipo em C × protótipo em Python

Dois simuladores completos do mesmo trabalho, feitos de propósito com **organizações
diferentes** (não é um traduzido do outro), mas com as **mesmas regras**. Por isso eles
dão exatamente os mesmos números: testei os dois com 500 conjuntos de processos sorteados
(7 algoritmos cada) e não houve nenhuma diferença. O Round-Robin do caso base também bate
com a conta feita à mão (turnaround médio 12,33, espera média 8,67).

| | `prototipo_c/` | `prototipo_python/` |
|---|---|---|
| Arquivos de código | 1 (`simso.c`, ~630 linhas) | 7 (~600 linhas no total) |
| Estilo | funções + vetores globais | classes (um algoritmo = uma classe) |
| Como o tempo anda | de 1 em 1 u.t. ("tique a tique") | em blocos (Δt) de evento em evento |
| Entrada | texto simples (`.txt`) | JSON do enunciado (`.json`) |
| Gantt | SVG (abre no navegador), sem instalar nada | PNG com matplotlib (precisa instalar) |
| Para rodar | compilar com `gcc` no WSL, depois `./simso` | `py simso.py` direto no Windows |

---

## 1. O que os dois têm em comum

- Os 7 algoritmos: FCFS, SJF, Round-Robin, Prioridades preemptivo, EDF, CFS-Sim e o
  autoral (EAU, Escalonador Adaptativo por Urgência).
- As regras do enunciado: CPU de um núcleo; fila de prontos; sobrecarga de troca de
  contexto contada como CPU ociosa; CPU ociosa quando ninguém está pronto; deadline
  estourado se `termino > deadline`.
- As mesmas decisões de projeto (vale a pena colocar no relatório):
  - há troca de contexto sempre que a CPU passa a rodar um processo **diferente** do
    último; o primeiro processo da simulação não paga troca;
  - quem chega no mesmo instante em que outro é preemptado entra na fila **antes** dele;
  - desempate: menor chegada, depois a ordem no arquivo;
  - CFS-Sim: `vruntime = t` ao chegar e `vruntime += Δt × 1,25^(prioridade−1)`;
  - AUTORAL: `nota = folga + 0,5·restante + 2·(prioridade−1) − 0,5·espera`, +50 se o
    deadline já está perdido; troca só no fim do quantum.
- As mesmas saídas: Gantt em texto no terminal, Gantt em imagem (verde = execução,
  vermelho = sobrecarga, cinza = execução depois do deadline, tracejado = deadline),
  tabela final, resumo (médias, throughput, % ociosa, trocas, preempções, estouros),
  comparativo dos 7 algoritmos, `--log` e modo passo-a-passo `--delay`.
- A mesma linha de comando, no estilo do `simso` do enunciado:
  `--alg`, `--input`, `--gantt`, `--log`, `--seed`, `--delay`, `--quantum`, `--sobrecarga`.

Nenhum dos dois faz o bônus de memória virtual (`num_paginas`, `custo_disco`). Os campos
são aceitos no JSON, mas ignorados. A `seed` é lida, mas nada é sorteado ainda: ela só
passa a importar se vocês fizerem o bônus.

## 2. As diferenças, uma por uma

### 2.1 Estrutura do código

**C: um arquivo só, em 8 seções numeradas** (definições, leitura, fila, algoritmos,
motor, métricas, SVG, main). Os processos ficam num vetor global `proc[]` e a fila de
prontos é um vetor de números (`fila[]`) com a posição de cada processo em `proc[]`.
Tudo está à vista num só lugar; dá para ler de cima a baixo.

**Python: 7 arquivos pequenos, cada um com uma responsabilidade.** `processo.py` tem a
classe `Processo` (a mesma "estrutura sugerida" do enunciado), `escalonadores.py` tem
uma classe por algoritmo, `motor.py` só sabe andar no tempo, e assim por diante. Cada
arquivo cabe numa tela, mas é preciso saber em qual arquivo está cada coisa.

### 2.2 Como os algoritmos foram escritos

Em C, cada algoritmo é uma **"nota"** numa função só; quem tem a menor nota entra na CPU:

```c
double chave(int alg, int i, int t)
{
    switch (alg) {
        case FCFS:    return proc[i].chegada;     /* quem chegou primeiro    */
        case SJF:     return proc[i].execucao;    /* menor tempo de execução */
        case PRIO:    return proc[i].prioridade;  /* 1 = maior prioridade    */
        case EDF:     return proc[i].deadline;    /* deadline mais próximo   */
        case CFS:     return proc[i].vruntime;    /* menor tempo virtual     */
        ...
```

Isso deixa muito claro que FCFS, SJF, PRIO e EDF são **o mesmo algoritmo com critérios
diferentes**. Bom argumento na arguição.

Em Python, cada algoritmo é uma **classe** com três perguntas: `escolher` (quem entra),
`deve_preemptar` (o atual sai?) e `fatia_maxima` (por quanto tempo roda antes de decidir
de novo):

```python
class Prioridade(Escalonador):
    def escolher(self, prontos, t):
        return min(prontos, key=lambda p: (p.prioridade, p.chave_desempate()))

    def deve_preemptar(self, atual, prontos, t, fatia):
        return any(p.prioridade < atual.prioridade for p in prontos)
```

Cada algoritmo fica isolado e é fácil acrescentar um novo, mas é preciso explicar
`class`, `min(..., key=lambda ...)` e `any(...)`.

### 2.3 Como o tempo anda (a maior diferença)

**C, tique a tique:** o relógio anda de 1 em 1 u.t. Em cada instante: chegadas →
preempção? → escolher (com troca) → executar 1 u.t. O Gantt é um vetor
`tl_tipo[t]` com uma letra por instante (`E`, `A`, `S`, `O`). É o jeito mais fácil de
acompanhar com lápis e papel, porque você "fotografa" a CPU a cada instante. Quando a
CPU fica ociosa, ele também anda de 1 em 1 até alguém chegar.

**Python, em blocos:** o processo escolhido roda um bloco Δt inteiro, que acaba quando
ele termina, quando acaba a fatia do algoritmo (o quantum no RR, a fatia granular no
CFS) ou quando chega alguém novo. Com a CPU ociosa, o relógio **pula** direto para a
próxima chegada, que é literalmente a regra 4 do enunciado ("o tempo avança até a próxima
chegada"). O Gantt é uma lista de blocos `(inicio, fim, tipo, id)`, que é exatamente o
que o matplotlib desenha.

Os dois dão o mesmo resultado porque, entre dois eventos, nada que mude a decisão
acontece. Saber explicar isso é um ponto forte na arguição.

### 2.4 Entrada

| C (`casos/caso_base.txt`) | Python (`casos/caso_base.json`) |
|---|---|
| `quantum 2`<br>`sobrecarga 1`<br>`processo P1 0 5 8 2` | `"quantum": 2,`<br>`"sobrecarga_contexto": 1,`<br>`{"id":"P1","chegada":0,...}` |
| lido com `fscanf`, palavra por palavra | lido com `json.load` em 1 linha |

C não tem leitor de JSON pronto; escrever um à mão deixaria o código mais difícil de
defender. Como o enunciado diz que o JSON é **opcional**, o C usa texto simples. O
Python usa o JSON do enunciado sem esforço. Os mesmos 4 casos existem nos dois formatos
(base, ociosidade, o exemplo do enunciado e um com 5 processos).

### 2.5 Gantt

**C gera SVG.** SVG é uma imagem feita de texto: cada retângulo é uma linha como
`<rect x="70" y="45" width="56" height="20" fill="#2e9e44"/>`. Então o programa
"desenha" só com `fprintf`, sem biblioteca nenhuma. Abre no navegador; para o relatório,
é só tirar print. Ponto fraco: todas as contas de posição (pixels) estão no código.

**Python gera PNG com o matplotlib.** O código do desenho é curto (`ax.barh(...)` para
cada bloco) e a imagem sai pronta para o relatório. Ponto fraco: precisa instalar o
matplotlib (`py -m pip install matplotlib`). Se não estiver instalado, o programa avisa e
continua rodando, só sem o PNG.

Os dois desenham igual: uma linha por processo, uma linha "ociosa" embaixo, a sobrecarga
na linha de quem está entrando, a parte depois do deadline em cinza e o deadline
tracejado. Exemplos prontos estão em `prototipo_c/saida/` e `prototipo_python/saida/`.

### 2.6 Dificuldade de entender e de defender na arguição

| | C | Python |
|---|---|---|
| Ler o código | médio: `switch`, vetores de índices, `printf` com formatos | fácil, se você entende classes |
| Achar onde está cada coisa | fácil: um arquivo, seções numeradas | médio: 7 arquivos |
| Explicar o motor | fácil: "a cada u.t. faço 4 passos" | médio: precisa explicar por que pular em blocos dá o mesmo resultado |
| Perguntas prováveis | "por que variáveis globais?", "por que não JSON?", "o que acontece se passar de `MAX_TEMPO`?" | "o que faz esse `lambda`?", "o matplotlib fez o trabalho por vocês?", "por que classes?" |
| Rodar na hora da apresentação | precisa do WSL e do `gcc` | precisa do Python (e do matplotlib para a imagem) |

### 2.7 Fidelidade ao pseudocódigo e ao enunciado

- **Estrutura sugerida** (`class Processo: id, chegada, execucao, restante, prioridade, vruntime`):
  o Python tem essa classe quase igual; o C tem o equivalente como `struct`.
- **Pseudocódigo do CFS** ("executar P por Δt (mínimo entre resto e fatia_granular)";
  `P.vruntime += Δt * w(P.prioridade)`): o Python faz literalmente isso
  (`fatia_maxima` devolve o Δt). O C faz Δt = 1 a cada tique, o que dá no mesmo, mas a
  correspondência com o texto é menos direta.
- **Formato de entrada:** só o Python usa o JSON do enunciado.
- **Linha de comando sugerida** (`simso --alg CFS --input casos/caso1.json --gantt out/caso1.png --log ... --seed 42 --delay 150`):
  o Python aceita exatamente essa linha. O C aceita as mesmas opções, mas com `.txt` e `.svg`.
- **Regra 4** ("o tempo avança até a próxima chegada"): o Python pula; o C anda 1 a 1
  (o resultado é o mesmo).

## 3. Resultado no caso base (iguais nos dois)

quantum = 2, sobrecarga = 1. P1 (0, 5, dl 8, prio 2), P2 (1, 4, dl 12, prio 1),
P3 (3, 2, dl 20, prio 3).

| alg | turnaround médio | espera média | throughput | CPU ociosa | trocas | preempções | estouros |
|---|---|---|---|---|---|---|---|
| FCFS | 8,00 | 4,33 | 0,231 | 15,4 % | 2 | 0 | 0 |
| SJF | 7,33 | 3,67 | 0,231 | 15,4 % | 2 | 0 | 1 |
| RR | 12,33 | 8,67 | 0,188 | 31,2 % | 5 | 3 | 2 |
| PRIO | 9,00 | 5,33 | 0,214 | 21,4 % | 3 | 1 | 1 |
| EDF | 8,00 | 4,33 | 0,231 | 15,4 % | 2 | 0 | 0 |
| CFS | 17,67 | 14,00 | 0,143 | 47,6 % | 10 | 8 | 2 |
| AUTORAL | 10,67 | 7,00 | 0,200 | 26,7 % | 4 | 2 | 1 |

O CFS-Sim fica bem pior aqui porque troca de processo a cada 1 u.t. e cada troca custa 1
u.t. de sobrecarga. Isso é esperado (o enunciado diz que ele "intercala execuções curtas
e frequentes") e é um bom ponto para a análise comparativa. Com `"fatia_cfs": 2` no JSON
(ou `fatia_cfs 2` no .txt) as trocas diminuem.

## 4. Como rodar, passo a passo no Windows

### 4.1 Python

1. Abra o **PowerShell** (menu Iniciar, digite "PowerShell").
2. Veja se o Python está instalado: `py --version`. Se der erro, instale pelo
   python.org (na instalação, marque **"Add python.exe to PATH"**) e abra um PowerShell novo.
3. Instale o matplotlib (só na primeira vez):
   ```powershell
   py -m pip install matplotlib
   ```
   Se der erro de permissão, tente `py -m pip install --user matplotlib`. Se o pip estiver
   bloqueado na sua rede, pule este passo: o simulador roda igual, só não gera o PNG.
4. Entre na pasta:
   ```powershell
   cd "C:\Users\lucas\OneDrive\Área de Trabalho\Trabalho SO\prototipo_python"
   ```
5. Rode os 7 algoritmos com Gantt e log:
   ```powershell
   py simso.py --input casos\caso_base.json --gantt saida\base.png --log saida\base.log
   ```
6. Abra uma imagem: `start saida\base_RR.png`
7. Outros exemplos:
   ```powershell
   py simso.py --alg CFS --input casos\caso_cinco.json --gantt saida\cfs.png
   py simso.py --alg RR --input casos\caso_base.json --delay 300     # passo-a-passo
   py simso.py --alg EDF --input casos\caso_ociosidade.json
   ```

### 4.2 C (pelo Ubuntu/WSL)

1. Abra o **Ubuntu** (menu Iniciar, digite "Ubuntu").
2. Se for a primeira vez, confira se o gcc existe: `gcc --version`. Se não existir:
   `sudo apt update && sudo apt install build-essential`.
3. Entre na pasta (no WSL, o disco `C:` fica em `/mnt/c`):
   ```bash
   cd "/mnt/c/Users/lucas/OneDrive/Área de Trabalho/Trabalho SO/prototipo_c"
   ```
4. Compile (isso cria o programa `simso`; refaça sempre que mudar o `.c`):
   ```bash
   gcc -Wall -O2 -o simso simso.c -lm
   ```
5. Rode os 7 algoritmos com Gantt e log:
   ```bash
   ./simso --input casos/caso_base.txt --gantt saida/base.svg --log saida/base.log
   ```
6. Veja as imagens: `explorer.exe saida` abre a pasta no Windows; clique duas vezes num
   `.svg` (abre no navegador).
7. Outros exemplos:
   ```bash
   ./simso --alg CFS --input casos/caso_cinco.txt --gantt saida/cfs.svg
   ./simso --alg RR --input casos/caso_base.txt --delay 300      # passo-a-passo
   ./simso --alg EDF --input casos/caso_ociosidade.txt
   ```

## 5. Qual escolher?

As duas versões estão completas e dão os mesmos números, então a escolha é sobre o que
você consegue **explicar com segurança**.

- **Escolha o Python** se você vai estudar o código por conta própria e quer o que está
  mais perto do enunciado (JSON, linha de comando, `class Processo`, Δt do CFS, PNG
  pronto para o relatório). É a minha recomendação para quem não domina C.
- **Escolha o C** se o professor espera C, ou se você prefere um motor que dá para
  acompanhar tique a tique no papel, sem instalar nada além do `gcc`.
