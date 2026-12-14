/*
 * ============================================================================
 *  Trabalho de Sistemas Operacionais — Simulador de Escalonamento de Processos
 * ============================================================================
 *
 *  Compilar (no Linux / WSL):
 *      gcc -Wall -o simulador simulador.c -lm
 *
 *  Rodar:
 *      ./simulador --alg RR --entrada casos/caso_base.txt
 *      ./simulador --alg TODOS --entrada casos/caso_base.txt --html saida/caso_base.html
 *      ./simulador --alg CFS --entrada casos/caso_base.txt --delay 300   (passo-a-passo)
 *
 *  Algoritmos: FCFS, SJF, RR, PRIO, EDF, CFS, AUTORAL (ou TODOS)
 *
 *  ORGANIZAÇÃO DO CÓDIGO
 *    1. Definições e variáveis globais
 *    2. Leitura do arquivo de entrada
 *    3. Fila de prontos
 *    4. Os 7 algoritmos (cada um só decide QUEM executa e QUANDO preemptar)
 *    5. O simulador (laço principal, igual para todos os algoritmos)
 *    6. Métricas, tabela e Gantt no terminal
 *    7. Relatório HTML (Gantt colorido para os prints do relatório)
 *    8. main
 *
 *  IDEIA GERAL
 *    O simulador anda no tempo de 1 em 1 unidade (u.t.). A cada instante:
 *      1) quem chegou entra na fila de prontos;
 *      2) o algoritmo diz se o processo atual deve sair da CPU (preempção);
 *      3) se a CPU está livre, o algoritmo escolhe quem entra
 *         (e pagamos a sobrecarga da troca de contexto);
 *      4) o processo que está na CPU executa 1 u.t.
 *    Tudo o que acontece em cada instante é guardado na "linha do tempo",
 *    que depois vira o gráfico de Gantt.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>     // pow(), usada no CFS
#include <unistd.h>   // usleep(), usada no modo passo-a-passo

/* ============================================================================
 * 1. DEFINIÇÕES E VARIÁVEIS GLOBAIS
 * ==========================================================================*/

#define MAX_PROC     50     // máximo de processos na entrada
#define MAX_TEMPO    2000   // máximo de unidades de tempo simuladas
#define MAX_INICIOS  100    // máximo de "inícios" guardados por processo
#define NENHUM       -1     // usado quando não há processo (CPU livre)
#define SEM_DEADLINE 999999 // deadline usado quando a entrada não informa

// Números que identificam cada algoritmo
#define FCFS    0
#define SJF     1
#define RR      2
#define PRIO    3
#define EDF     4
#define CFS     5
#define AUTORAL 6
#define NUM_ALG 7

const char *SIGLA[NUM_ALG] = { "FCFS", "SJF", "RR", "PRIO", "EDF", "CFS", "AUTORAL" };
const char *NOME[NUM_ALG] = {
    "FIFO / FCFS (nao preemptivo)",
    "SJF - Shortest Job First (nao preemptivo)",
    "Round-Robin (preemptivo)",
    "Prioridades (preemptivo)",
    "EDF - Earliest Deadline First (preemptivo)",
    "CFS-Sim - Completely Fair Scheduler simplificado",
    "Autoral - EAU (Escalonador Adaptativo por Urgencia)"
};

// Um processo: atributos da entrada + estado durante a simulação
typedef struct {
    // --- lidos da entrada ---
    char id[10];
    int chegada;      // instante de chegada
    int execucao;     // tempo total de CPU
    int deadline;     // instante máximo desejado (absoluto)
    int prioridade;   // 1 = maior prioridade

    // --- calculados durante a simulação ---
    int restante;                // quanto de CPU ainda falta
    int termino;                 // instante em que terminou
    int inicios[MAX_INICIOS];    // instantes em que começou cada "rajada" na CPU
    int num_inicios;
    double vruntime;             // tempo virtual (só o CFS usa)
    int pronto_desde;            // desde quando está esperando na fila (só o AUTORAL usa)
} Processo;

// Parâmetros globais (lidos da entrada)
int quantum = 2;      // fatia de tempo do Round-Robin (e do AUTORAL)
int sobrecarga = 1;   // u.t. gastas em cada troca de contexto
int seed = 42;        // semente (para sorteios; deixa a simulação determinística)
int fatia_cfs = 1;    // fatia mínima (delta t) do CFS antes de poder preemptar

// Processos
Processo entrada[MAX_PROC];  // como foram lidos do arquivo (nunca mudam)
Processo proc[MAX_PROC];     // cópia de trabalho, zerada a cada simulação
int n = 0;                   // quantidade de processos

// Fila de prontos: guarda os ÍNDICES (posição em proc[]) dos processos prontos
int fila[MAX_PROC];
int tam_fila = 0;

// Linha do tempo: o que aconteceu em cada instante t
//   tl_tipo[t] = 'E' execução, 'A' execução depois do deadline (atrasado),
//                'S' sobrecarga de troca de contexto, 'O' CPU ociosa
//   tl_pid[t]  = índice do processo envolvido (NENHUM se ociosa)
char tl_tipo[MAX_TEMPO];
int  tl_pid[MAX_TEMPO];
int  tempo_total = 0;

// Contadores
int trocas_contexto = 0;
int preempcoes = 0;

// Opções de saída
int delay_ms = 0;          // > 0 liga o modo passo-a-passo
FILE *arq_log = NULL;      // arquivo de log (opcional)

// Resumo de cada algoritmo, para o comparativo no final
typedef struct {
    int executou;
    double turnaround_medio, espera_media, throughput, pct_ociosa;
    int trocas, preempcoes, estouros, tempo_total;
} Resumo;
Resumo resumo[NUM_ALG];


/* ============================================================================
 * 2. LEITURA DO ARQUIVO DE ENTRADA
 * ----------------------------------------------------------------------------
 * Formato (texto simples; linhas começando com # são comentários):
 *
 *     quantum 2
 *     sobrecarga 1
 *     seed 42
 *     #         id  chegada execucao deadline prioridade
 *     processo  P1  0       5        8        2
 *     processo  P2  1       4        12       1
 * ==========================================================================*/

void ler_entrada(const char *nome_arquivo)
{
    FILE *f = fopen(nome_arquivo, "r");
    if (f == NULL) {
        printf("Erro: nao consegui abrir o arquivo '%s'\n", nome_arquivo);
        exit(1);
    }

    char linha[256], palavra[32];
    while (fgets(linha, sizeof(linha), f) != NULL) {
        // pega a primeira palavra da linha; ignora linhas vazias e comentários
        if (sscanf(linha, "%31s", palavra) != 1 || palavra[0] == '#')
            continue;

        if (strcmp(palavra, "quantum") == 0)         sscanf(linha, "%*s %d", &quantum);
        else if (strcmp(palavra, "sobrecarga") == 0) sscanf(linha, "%*s %d", &sobrecarga);
        else if (strcmp(palavra, "seed") == 0)       sscanf(linha, "%*s %d", &seed);
        else if (strcmp(palavra, "fatia_cfs") == 0)  sscanf(linha, "%*s %d", &fatia_cfs);
        else if (strcmp(palavra, "processo") == 0) {
            if (n == MAX_PROC) {
                printf("Erro: no maximo %d processos\n", MAX_PROC);
                exit(1);
            }
            Processo *p = &entrada[n];
            p->deadline = SEM_DEADLINE;
            p->prioridade = 1;
            // o "%*s" pula a palavra "processo"; deadline e prioridade são opcionais
            int lidos = sscanf(linha, "%*s %9s %d %d %d %d",
                               p->id, &p->chegada, &p->execucao, &p->deadline, &p->prioridade);
            if (lidos < 3 || p->execucao <= 0 || p->chegada < 0) {
                printf("Erro na linha: %s", linha);
                exit(1);
            }
            n++;
        }
        else {
            printf("Aviso: linha ignorada: %s", linha);
        }
    }
    fclose(f);

    if (n == 0) {
        printf("Erro: nenhum processo no arquivo '%s'\n", nome_arquivo);
        exit(1);
    }
    if (quantum < 1) quantum = 1;
    if (fatia_cfs < 1) fatia_cfs = 1;
    if (sobrecarga < 0) sobrecarga = 0;
}


/* ============================================================================
 * 3. FILA DE PRONTOS
 * ----------------------------------------------------------------------------
 * Vetor simples: insere no fim e remove de qualquer posição (deslocando os
 * seguintes uma casa para a esquerda). A ordem do vetor é a ordem de chegada
 * na fila — o Round-Robin usa isso; os outros algoritmos procuram o "melhor".
 * ==========================================================================*/

void fila_inserir(int i)
{
    fila[tam_fila] = i;
    tam_fila++;
}

void fila_remover(int pos)
{
    for (int k = pos; k < tam_fila - 1; k++)
        fila[k] = fila[k + 1];
    tam_fila--;
}

// Registra um evento: no log (se houver) e na tela (no modo passo-a-passo)
void evento(int t, const char *msg)
{
    if (arq_log != NULL)
        fprintf(arq_log, "[t=%4d] %s\n", t, msg);
    if (delay_ms > 0) {
        printf("[t=%4d] %s\n", t, msg);
        fflush(stdout);
        usleep(delay_ms * 1000);
    }
}


/* ============================================================================
 * 4. OS ALGORITMOS
 * ----------------------------------------------------------------------------
 * Cada algoritmo tem duas decisões:
 *   escolher_...()  -> devolve a POSIÇÃO na fila do próximo a executar
 *   deve_preemptar() -> 1 se o processo atual deve sair da CPU agora
 *
 * Desempate (quando dois processos "empatam"): quem chegou primeiro; se
 * chegaram juntos, quem aparece primeiro no arquivo. Assim o resultado é
 * sempre o mesmo (determinístico).
 * ==========================================================================*/

// 1 se o processo a deve vir antes do b no desempate
int vem_antes(int a, int b)
{
    if (proc[a].chegada != proc[b].chegada)
        return proc[a].chegada < proc[b].chegada;
    return a < b;
}

/* ---------------------------------------------------------- 1. FCFS / FIFO
 * Não preemptivo. Executa quem chegou primeiro, até terminar. */
int escolher_fcfs(void)
{
    int melhor = 0;
    for (int k = 1; k < tam_fila; k++)
        if (vem_antes(fila[k], fila[melhor]))
            melhor = k;
    return melhor;
}

/* ------------------------------------------------------------------ 2. SJF
 * Não preemptivo. Executa o processo com MENOR tempo de execução. */
int escolher_sjf(void)
{
    int melhor = 0;
    for (int k = 1; k < tam_fila; k++) {
        Processo *p = &proc[fila[k]], *m = &proc[fila[melhor]];
        if (p->execucao < m->execucao ||
            (p->execucao == m->execucao && vem_antes(fila[k], fila[melhor])))
            melhor = k;
    }
    return melhor;
}

/* ---------------------------------------------------------- 3. Round-Robin
 * Preemptivo. Executa o primeiro da fila por no máximo "quantum" u.t.
 * Se ainda faltar trabalho e houver alguém esperando, volta para o FIM da fila.
 * (Se não há ninguém esperando, ele continua e ganha um novo quantum.) */
int escolher_rr(void)
{
    return 0;  // sempre o primeiro da fila
}

/* ------------------------------------------------------------ 4. Prioridades
 * Preemptivo. Executa o de MAIOR prioridade (menor número; 1 = maior).
 * Se chegar alguém com prioridade maior que a do atual, o atual sai da CPU. */
int escolher_prioridade(void)
{
    int melhor = 0;
    for (int k = 1; k < tam_fila; k++) {
        Processo *p = &proc[fila[k]], *m = &proc[fila[melhor]];
        if (p->prioridade < m->prioridade ||
            (p->prioridade == m->prioridade && vem_antes(fila[k], fila[melhor])))
            melhor = k;
    }
    return melhor;
}

/* ------------------------------------------------------------------- 5. EDF
 * Preemptivo. Executa o processo com o deadline MAIS PRÓXIMO.
 * Se chegar alguém com deadline mais cedo que o do atual, o atual sai. */
int escolher_edf(void)
{
    int melhor = 0;
    for (int k = 1; k < tam_fila; k++) {
        Processo *p = &proc[fila[k]], *m = &proc[fila[melhor]];
        if (p->deadline < m->deadline ||
            (p->deadline == m->deadline && vem_antes(fila[k], fila[melhor])))
            melhor = k;
    }
    return melhor;
}

/* --------------------------------------------------------------- 6. CFS-Sim
 * Preemptivo e "justo". Cada processo tem um tempo virtual (vruntime):
 *   - quando chega:          vruntime = tempo atual
 *   - a cada u.t. executada: vruntime += 1 * peso(prioridade)
 *       peso(prioridade) = 1.25 ^ (prioridade - 1)
 *     prioridade 1 -> peso 1.00 (vruntime cresce devagar -> recebe mais CPU)
 *     prioridade 3 -> peso 1.56 (vruntime cresce rápido  -> cede a CPU antes)
 *   - sempre executa quem tem o MENOR vruntime;
 *   - depois de cada fatia (fatia_cfs), se alguém na fila tem vruntime menor
 *     que o atual, há preempção. Não existe quantum fixo. */
double peso_cfs(int prioridade)
{
    return pow(1.25, prioridade - 1);
}

int escolher_cfs(void)
{
    int melhor = 0;
    for (int k = 1; k < tam_fila; k++) {
        Processo *p = &proc[fila[k]], *m = &proc[fila[melhor]];
        if (p->vruntime < m->vruntime ||
            (p->vruntime == m->vruntime && vem_antes(fila[k], fila[melhor])))
            melhor = k;
    }
    return melhor;
}

/* --------------------------------------------------------------- 7. AUTORAL
 * EAU — Escalonador Adaptativo por Urgência (algoritmo proposto pelo grupo).
 *
 * Os outros algoritmos olham UM critério cada. O EAU junta vários numa nota
 * (quanto MENOR a nota, mais urgente):
 *
 *   folga   = deadline - t - restante   (quanto tempo "sobra"; ideia do EDF)
 *   restante                            (termina logo os curtos; ideia do SJF)
 *   prioridade                          (ideia do algoritmo de Prioridades)
 *   espera  = t - pronto_desde          (envelhecimento: quem espera muito
 *                                         ganha pontos, evita inanição)
 *
 *   nota = 1.0*folga + 0.5*restante + 2.0*(prioridade-1) - 0.5*espera
 *
 * "Causa perdida": se a folga já é negativa, o deadline não será cumprido de
 * jeito nenhum; então ele ganha +50 na nota e cede a vez para quem ainda pode
 * cumprir o seu (o envelhecimento garante que ele termine depois).
 * Preempção só no fim de cada quantum, para não trocar de contexto demais.
 *
 * Ideia para a parte de "IA": os pesos (1.0, 0.5, 2.0, 0.5) podem ser
 * ajustados automaticamente (ex.: algoritmo genético) para minimizar os
 * estouros de deadline e a espera média em muitos casos de teste.
 */
#define PESO_FOLGA      1.0
#define PESO_RESTANTE   0.5
#define PESO_PRIORIDADE 2.0
#define PESO_ESPERA     0.5
#define PENALIDADE_PERDIDO 50.0

double nota_eau(int i, int t, int esta_na_cpu)
{
    Processo *p = &proc[i];
    double folga = p->deadline - t - p->restante;
    double espera = esta_na_cpu ? 0 : t - p->pronto_desde;
    double nota = PESO_FOLGA * folga
                + PESO_RESTANTE * p->restante
                + PESO_PRIORIDADE * (p->prioridade - 1)
                - PESO_ESPERA * espera;
    if (folga < 0)
        nota += PENALIDADE_PERDIDO;
    return nota;
}

int escolher_autoral(int t)
{
    int melhor = 0;
    for (int k = 1; k < tam_fila; k++) {
        double a = nota_eau(fila[k], t, 0), m = nota_eau(fila[melhor], t, 0);
        if (a < m || (a == m && vem_antes(fila[k], fila[melhor])))
            melhor = k;
    }
    return melhor;
}

/* ------------------------------------------------ escolha e preempção geral */

// Devolve a posição, na fila, do processo que o algoritmo escolheu
int escolher(int alg, int t)
{
    switch (alg) {
        case FCFS:    return escolher_fcfs();
        case SJF:     return escolher_sjf();
        case RR:      return escolher_rr();
        case PRIO:    return escolher_prioridade();
        case EDF:     return escolher_edf();
        case CFS:     return escolher_cfs();
        case AUTORAL: return escolher_autoral(t);
    }
    return 0;
}

// Devolve 1 se o processo "atual" deve sair da CPU no instante t.
// "fatia" = quantas u.t. seguidas ele já executou desde que entrou na CPU.
int deve_preemptar(int alg, int atual, int t, int fatia)
{
    if (tam_fila == 0)
        return 0;  // ninguém esperando: não faz sentido tirar o atual

    switch (alg) {
        case FCFS:
        case SJF:
            return 0;  // não preemptivos: só saem da CPU quando terminam

        case RR:
            // terminou um quantum (fatia = quantum, 2*quantum, ...)
            return fatia > 0 && fatia % quantum == 0;

        case PRIO:
            // alguém na fila tem prioridade MAIOR (número menor)?
            for (int k = 0; k < tam_fila; k++)
                if (proc[fila[k]].prioridade < proc[atual].prioridade)
                    return 1;
            return 0;

        case EDF:
            // alguém na fila tem deadline mais cedo?
            for (int k = 0; k < tam_fila; k++)
                if (proc[fila[k]].deadline < proc[atual].deadline)
                    return 1;
            return 0;

        case CFS:
            // depois da fatia mínima, alguém tem vruntime menor?
            if (fatia < fatia_cfs)
                return 0;
            for (int k = 0; k < tam_fila; k++)
                if (proc[fila[k]].vruntime < proc[atual].vruntime)
                    return 1;
            return 0;

        case AUTORAL:
            // só no fim do quantum, e só se alguém estiver mais urgente
            if (fatia == 0 || fatia % quantum != 0)
                return 0;
            for (int k = 0; k < tam_fila; k++)
                if (nota_eau(fila[k], t, 0) < nota_eau(atual, t, 1))
                    return 1;
            return 0;
    }
    return 0;
}


/* ============================================================================
 * 5. O SIMULADOR
 * ----------------------------------------------------------------------------
 * Regras do enunciado aplicadas aqui:
 *  - CPU single-core (só um processo executa por vez);
 *  - processos entram na fila de prontos à medida que chegam;
 *  - cada troca de contexto gasta "sobrecarga" u.t. (contada como CPU ociosa);
 *  - sem processo pronto, a CPU fica ociosa até a próxima chegada;
 *  - se termino > deadline, o processo "estourou" o deadline.
 *
 * Decisões nossas (explicar no relatório):
 *  - Existe troca de contexto sempre que a CPU passa a executar um processo
 *    DIFERENTE do último que executou. O primeiro processo da simulação
 *    não paga sobrecarga.
 *  - Se um processo chega no mesmo instante em que outro é preemptado, quem
 *    chegou entra na fila ANTES do preemptado.
 *  - As u.t. que um processo executa depois do seu deadline ficam cinzas no Gantt.
 * ==========================================================================*/

void simular(int alg)
{
    char msg[200];
    int t = 0;                 // relógio da simulação
    int atual = NENHUM;        // quem está na CPU
    int ultimo = NENHUM;       // quem esteve na CPU por último
    int fatia = 0;             // u.t. seguidas do processo atual
    int concluidos = 0;
    int ja_chegou[MAX_PROC];

    // Zera o estado: cada algoritmo começa com os processos "novos"
    for (int i = 0; i < n; i++) {
        proc[i] = entrada[i];
        proc[i].restante = proc[i].execucao;
        proc[i].termino = -1;
        proc[i].num_inicios = 0;
        proc[i].vruntime = 0;
        ja_chegou[i] = 0;
    }
    tam_fila = 0;
    trocas_contexto = 0;
    preempcoes = 0;
    srand(seed);

    if (arq_log != NULL)
        fprintf(arq_log, "\n===== %s =====\n", NOME[alg]);

    while (concluidos < n) {
        if (t + sobrecarga + 1 >= MAX_TEMPO) {
            printf("Erro: a simulacao passou de %d u.t. (aumente MAX_TEMPO)\n", MAX_TEMPO);
            exit(1);
        }

        // ---- 1) Chegadas: quem chegou até agora entra na fila de prontos.
        //         (percorre por ordem de chegada; empate -> ordem do arquivo)
        int achou = 1;
        while (achou) {
            achou = 0;
            int primeiro = NENHUM;
            for (int i = 0; i < n; i++)
                if (!ja_chegou[i] && proc[i].chegada <= t &&
                    (primeiro == NENHUM || vem_antes(i, primeiro)))
                    primeiro = i;
            if (primeiro != NENHUM) {
                ja_chegou[primeiro] = 1;
                proc[primeiro].pronto_desde = t;
                if (alg == CFS)
                    proc[primeiro].vruntime = t;  // regra 1 do CFS-Sim
                fila_inserir(primeiro);
                sprintf(msg, "%s chegou", proc[primeiro].id);
                evento(t, msg);
                achou = 1;
            }
        }

        // ---- 2) Preempção: o algoritmo quer tirar o atual da CPU?
        if (atual != NENHUM && deve_preemptar(alg, atual, t, fatia)) {
            sprintf(msg, "%s preemptado (faltam %d)", proc[atual].id, proc[atual].restante);
            evento(t, msg);
            proc[atual].pronto_desde = t;
            fila_inserir(atual);       // volta para o fim da fila
            preempcoes++;
            ultimo = atual;
            atual = NENHUM;
        }

        // ---- 3) CPU livre: escolher o próximo (ou ficar ociosa)
        if (atual == NENHUM) {
            if (tam_fila == 0) {
                // ninguém pronto: CPU ociosa por 1 u.t.
                if (t == 0 || tl_tipo[t - 1] != 'O') {
                    sprintf(msg, "CPU ociosa (ninguem pronto)");
                    evento(t, msg);
                }
                tl_tipo[t] = 'O';
                tl_pid[t] = NENHUM;
                t++;
                continue;
            }

            int pos = escolher(alg, t);
            int prox = fila[pos];
            fila_remover(pos);

            // troca de contexto: a CPU vai executar alguém diferente do último
            if (ultimo != NENHUM && ultimo != prox) {
                trocas_contexto++;
                sprintf(msg, "troca de contexto %s -> %s (%d u.t.)",
                        proc[ultimo].id, proc[prox].id, sobrecarga);
                evento(t, msg);
                for (int k = 0; k < sobrecarga; k++) {
                    tl_tipo[t] = 'S';      // vermelho no Gantt
                    tl_pid[t] = prox;      // desenhado na linha de quem está entrando
                    t++;
                }
            }

            atual = prox;
            fatia = 0;
            if (proc[atual].num_inicios < MAX_INICIOS) {
                proc[atual].inicios[proc[atual].num_inicios] = t;
                proc[atual].num_inicios++;
            }
            sprintf(msg, "%s entra na CPU (faltam %d)", proc[atual].id, proc[atual].restante);
            evento(t, msg);
            continue;  // volta ao início: pode ter chegado alguém durante a troca
        }

        // ---- 4) Executa o processo atual por 1 u.t.
        if (t >= proc[atual].deadline)
            tl_tipo[t] = 'A';   // já passou do deadline: cinza no Gantt
        else
            tl_tipo[t] = 'E';   // execução normal: verde no Gantt
        tl_pid[t] = atual;

        proc[atual].restante--;
        t++;
        fatia++;
        if (alg == CFS)
            proc[atual].vruntime += 1 * peso_cfs(proc[atual].prioridade);

        if (proc[atual].restante == 0) {
            proc[atual].termino = t;
            concluidos++;
            if (proc[atual].termino <= proc[atual].deadline)
                sprintf(msg, "%s terminou (deadline OK)", proc[atual].id);
            else
                sprintf(msg, "%s terminou (ESTOUROU o deadline %d)", proc[atual].id, proc[atual].deadline);
            evento(t, msg);
            ultimo = atual;
            atual = NENHUM;
        }
    }
    tempo_total = t;
}


/* ============================================================================
 * 6. MÉTRICAS, TABELA E GANTT NO TERMINAL
 * ==========================================================================*/

// Cores do terminal (códigos ANSI)
#define COR_FIM      "\033[0m"
#define FUNDO_VERDE  "\033[42m"
#define FUNDO_VERM   "\033[41m"
#define FUNDO_CINZA  "\033[100m"
#define TEXTO_AMAR   "\033[1;33m"

int usar_cor = 1;

void calcular_resumo(int alg)
{
    Resumo *r = &resumo[alg];
    int soma_tat = 0, soma_espera = 0, ociosa = 0;

    r->estouros = 0;
    for (int i = 0; i < n; i++) {
        int turnaround = proc[i].termino - proc[i].chegada;   // termino - chegada
        int espera = turnaround - proc[i].execucao;            // turnaround - execucao
        soma_tat += turnaround;
        soma_espera += espera;
        if (proc[i].termino > proc[i].deadline)
            r->estouros++;
    }
    // CPU ociosa = instantes sem ninguém + instantes de sobrecarga (regra 3)
    for (int t = 0; t < tempo_total; t++)
        if (tl_tipo[t] == 'O' || tl_tipo[t] == 'S')
            ociosa++;

    r->executou = 1;
    r->turnaround_medio = (double)soma_tat / n;
    r->espera_media = (double)soma_espera / n;
    r->throughput = (double)n / tempo_total;          // processos por u.t.
    r->pct_ociosa = 100.0 * ociosa / tempo_total;
    r->trocas = trocas_contexto;
    r->preempcoes = preempcoes;
    r->tempo_total = tempo_total;
}

void imprimir_tabela(FILE *f)
{
    fprintf(f, "\n%-5s %7s %8s %8s %10s  %-20s %7s %6s %10s %11s\n",
           "id", "chegada", "execucao", "deadline", "prioridade",
           "inicio(s)", "termino", "espera", "turnaround", "deadline_ok");
    for (int i = 0; i < n; i++) {
        Processo *p = &proc[i];

        // monta a lista de inícios, ex.: "0,6,15"
        char inicios[21] = "";
        for (int k = 0; k < p->num_inicios; k++) {
            char num[12];
            sprintf(num, k == 0 ? "%d" : ",%d", p->inicios[k]);
            if (strlen(inicios) + strlen(num) > 16) { strcat(inicios, ",..."); break; }
            strcat(inicios, num);
        }

        char deadline[12];
        if (p->deadline == SEM_DEADLINE) strcpy(deadline, "-");
        else sprintf(deadline, "%d", p->deadline);

        int turnaround = p->termino - p->chegada;
        fprintf(f, "%-5s %7d %8d %8s %10d  %-20s %7d %6d %10d %11s\n",
               p->id, p->chegada, p->execucao, deadline, p->prioridade, inicios,
               p->termino, turnaround - p->execucao, turnaround,
               p->termino <= p->deadline ? "sim" : "NAO");
    }
}

void imprimir_resumo(FILE *f, int alg)
{
    Resumo *r = &resumo[alg];
    fprintf(f, "\nTurnaround medio: %.2f | Espera media: %.2f | Throughput: %.4f proc/u.t.\n",
           r->turnaround_medio, r->espera_media, r->throughput);
    fprintf(f, "CPU ociosa: %.2f%% | Trocas de contexto: %d | Preempcoes: %d | Deadlines estourados: %d de %d\n",
           r->pct_ociosa, r->trocas, r->preempcoes, r->estouros, n);
}

// Gantt no terminal: uma linha por processo, uma coluna por u.t.
void imprimir_gantt_terminal(void)
{
    printf("\n      ");
    for (int t = 0; t <= tempo_total; t++)       // régua: marca de 5 em 5
        printf("%c", t % 5 == 0 ? '|' : ' ');
    printf("\n      ");
    for (int t = 0; t <= tempo_total; t += 5)
        printf("%-5d", t);
    printf("\n");

    for (int i = 0; i <= n; i++) {               // a última linha é a CPU ociosa
        printf("%-5s ", i < n ? proc[i].id : "ocio");
        for (int t = 0; t < tempo_total; t++) {
            char c = ' ';
            if (i < n && tl_pid[t] == i) c = tl_tipo[t];
            if (i == n && tl_tipo[t] == 'O') c = '.';
            int marca_deadline = (i < n && proc[i].deadline == t);

            if (!usar_cor) {
                char simbolo = c == 'E' ? '#' : c == 'S' ? '~' : c == 'A' ? 'x' : c;
                printf("%c", marca_deadline && simbolo == ' ' ? '|' : simbolo);
            } else {
                const char *fundo = c == 'E' ? FUNDO_VERDE : c == 'S' ? FUNDO_VERM :
                                    c == 'A' ? FUNDO_CINZA : "";
                printf("%s%s%s", fundo, marca_deadline ? TEXTO_AMAR "|" : (c == '.' ? "." : " "), COR_FIM);
            }
        }
        if (i < n && proc[i].deadline == tempo_total)
            printf(usar_cor ? TEXTO_AMAR "|" COR_FIM : "|");
        printf("\n");
    }
    if (usar_cor)
        printf("Legenda: " FUNDO_VERDE " " COR_FIM " execucao  " FUNDO_VERM " " COR_FIM " sobrecarga  "
               FUNDO_CINZA " " COR_FIM " apos o deadline  " TEXTO_AMAR "|" COR_FIM " deadline  . CPU ociosa\n");
    else
        printf("Legenda: # execucao  ~ sobrecarga  x apos o deadline  | deadline  . CPU ociosa\n");
}

void imprimir_comparativo(FILE *f)
{
    fprintf(f, "\n================ COMPARATIVO ================\n");
    fprintf(f, "%-8s %10s %8s %10s %8s %7s %10s %8s\n",
           "alg", "turnaround", "espera", "throughput", "ociosa", "trocas", "preempcoes", "estouros");
    for (int a = 0; a < NUM_ALG; a++) {
        if (!resumo[a].executou) continue;
        Resumo *r = &resumo[a];
        fprintf(f, "%-8s %10.2f %8.2f %10.4f %7.2f%% %7d %10d %6d/%d\n",
               SIGLA[a], r->turnaround_medio, r->espera_media, r->throughput,
               r->pct_ociosa, r->trocas, r->preempcoes, r->estouros, n);
    }
}


/* ============================================================================
 * 7. RELATÓRIO HTML
 * ----------------------------------------------------------------------------
 * Gera uma página com o Gantt de cada algoritmo desenhado em SVG (retângulos
 * coloridos), a tabela final e o resumo. Abra o .html no navegador e tire os
 * prints para o relatório. Cores pedidas no enunciado:
 *   verde = execução, vermelho = sobrecarga, cinza = estouro de deadline,
 *   linha vertical preta = deadline absoluto.
 * ==========================================================================*/

FILE *arq_html = NULL;

void html_inicio(const char *nome_entrada)
{
    fprintf(arq_html,
        "<!doctype html><html lang='pt-BR'><head><meta charset='utf-8'>\n"
        "<title>Simulador de Escalonamento</title>\n<style>\n"
        "body{font-family:Arial,sans-serif;max-width:1100px;margin:20px auto;padding:0 16px;color:#222}\n"
        "h2{margin-top:40px;border-bottom:2px solid #2e9e44}\n"
        "table{border-collapse:collapse;margin:10px 0;font-size:14px}\n"
        "th,td{border:1px solid #bbb;padding:4px 10px;text-align:center}th{background:#eee}\n"
        ".ok{color:#1d7a33;font-weight:bold}.estouro{color:#c62828;font-weight:bold}\n"
        ".gantt{overflow-x:auto}\n</style></head><body>\n"
        "<h1>Simulador de Escalonamento</h1>\n"
        "<p>Entrada: <b>%s</b> &middot; quantum = %d &middot; sobrecarga = %d &middot; "
        "fatia CFS = %d &middot; seed = %d</p>\n",
        nome_entrada, quantum, sobrecarga, fatia_cfs, seed);
}

void html_secao(int alg)
{
    int u = 900 / tempo_total;         // largura (px) de cada u.t.
    if (u > 40) u = 40;
    if (u < 6) u = 6;
    int esq = 60, topo = 10, alt_linha = 32;
    int largura = esq + tempo_total * u + 20;
    int altura = topo + (n + 1) * alt_linha + 60;

    fprintf(arq_html, "<h2>%s</h2>\n<div class='gantt'><svg width='%d' height='%d' "
                      "font-family='Arial' font-size='12'>\n", NOME[alg], largura, altura);

    // nomes das linhas
    for (int i = 0; i <= n; i++)
        fprintf(arq_html, "<text x='%d' y='%d' text-anchor='end' font-weight='bold'>%s</text>\n",
                esq - 8, topo + i * alt_linha + 21, i < n ? proc[i].id : "ociosa");

    // grade e números do eixo do tempo
    for (int t = 0; t <= tempo_total; t++) {
        int x = esq + t * u;
        fprintf(arq_html, "<line x1='%d' y1='%d' x2='%d' y2='%d' stroke='#e2e2e2'/>\n",
                x, topo, x, topo + (n + 1) * alt_linha);
        if (u >= 18 || t % 5 == 0)
            fprintf(arq_html, "<text x='%d' y='%d' text-anchor='middle'>%d</text>\n",
                    x, topo + (n + 1) * alt_linha + 15, t);
    }

    // um retângulo por u.t. da linha do tempo
    for (int t = 0; t < tempo_total; t++) {
        int linha = (tl_tipo[t] == 'O') ? n : tl_pid[t];
        const char *cor = tl_tipo[t] == 'E' ? "#2e9e44" :   // verde
                          tl_tipo[t] == 'S' ? "#d63a3a" :   // vermelho
                          tl_tipo[t] == 'A' ? "#8c8c8c" :   // cinza
                                              "#dddddd";    // ociosa
        fprintf(arq_html, "<rect x='%d' y='%d' width='%d' height='22' fill='%s' stroke='white'/>\n",
                esq + t * u, topo + linha * alt_linha + 5, u, cor);
    }

    // deadline de cada processo: linha vertical preta na linha do processo
    for (int i = 0; i < n; i++) {
        if (proc[i].deadline > tempo_total) continue;  // fora do gráfico
        int x = esq + proc[i].deadline * u;
        fprintf(arq_html, "<line x1='%d' y1='%d' x2='%d' y2='%d' stroke='black' stroke-width='3'/>\n",
                x, topo + i * alt_linha + 1, x, topo + i * alt_linha + 31);
    }

    // legenda
    int y = topo + (n + 1) * alt_linha + 32;
    fprintf(arq_html,
        "<rect x='%d' y='%d' width='14' height='14' fill='#2e9e44'/><text x='%d' y='%d'>execucao</text>\n"
        "<rect x='%d' y='%d' width='14' height='14' fill='#d63a3a'/><text x='%d' y='%d'>sobrecarga</text>\n"
        "<rect x='%d' y='%d' width='14' height='14' fill='#8c8c8c'/><text x='%d' y='%d'>estouro de deadline</text>\n"
        "<rect x='%d' y='%d' width='14' height='14' fill='#dddddd'/><text x='%d' y='%d'>CPU ociosa</text>\n"
        "<line x1='%d' y1='%d' x2='%d' y2='%d' stroke='black' stroke-width='3'/><text x='%d' y='%d'>deadline</text>\n"
        "</svg></div>\n",
        esq, y, esq + 18, y + 12,
        esq + 100, y, esq + 118, y + 12,
        esq + 210, y, esq + 228, y + 12,
        esq + 370, y, esq + 388, y + 12,
        esq + 480, y - 1, esq + 480, y + 15, esq + 488, y + 12);

    // tabela final
    fprintf(arq_html, "<table><tr><th>id</th><th>chegada</th><th>execucao</th><th>deadline</th>"
                      "<th>prioridade</th><th>inicio(s)</th><th>termino</th><th>espera</th>"
                      "<th>turnaround</th><th>deadline ok?</th></tr>\n");
    for (int i = 0; i < n; i++) {
        Processo *p = &proc[i];
        int turnaround = p->termino - p->chegada;
        fprintf(arq_html, "<tr><td>%s</td><td>%d</td><td>%d</td><td>", p->id, p->chegada, p->execucao);
        if (p->deadline == SEM_DEADLINE) fprintf(arq_html, "-");
        else fprintf(arq_html, "%d", p->deadline);
        fprintf(arq_html, "</td><td>%d</td><td>", p->prioridade);
        for (int k = 0; k < p->num_inicios; k++)
            fprintf(arq_html, k == 0 ? "%d" : ", %d", p->inicios[k]);
        int ok = p->termino <= p->deadline;
        fprintf(arq_html, "</td><td>%d</td><td>%d</td><td>%d</td><td class='%s'>%s</td></tr>\n",
                p->termino, turnaround - p->execucao, turnaround,
                ok ? "ok" : "estouro", ok ? "sim" : "NAO");
    }
    fprintf(arq_html, "</table>\n");

    Resumo *r = &resumo[alg];
    fprintf(arq_html, "<p>Turnaround medio: <b>%.2f</b> &middot; Espera media: <b>%.2f</b> &middot; "
                      "Throughput: <b>%.4f</b> proc/u.t. &middot; CPU ociosa: <b>%.2f%%</b> &middot; "
                      "Trocas de contexto: <b>%d</b> &middot; Preempcoes: <b>%d</b> &middot; "
                      "Deadlines estourados: <b>%d de %d</b></p>\n",
            r->turnaround_medio, r->espera_media, r->throughput, r->pct_ociosa,
            r->trocas, r->preempcoes, r->estouros, n);
}

void html_fim(void)
{
    fprintf(arq_html, "<h2>Comparativo</h2>\n<table><tr><th>algoritmo</th><th>turnaround medio</th>"
                      "<th>espera media</th><th>throughput</th><th>CPU ociosa</th><th>trocas</th>"
                      "<th>preempcoes</th><th>deadlines estourados</th></tr>\n");
    for (int a = 0; a < NUM_ALG; a++) {
        if (!resumo[a].executou) continue;
        Resumo *r = &resumo[a];
        fprintf(arq_html, "<tr><td>%s</td><td>%.2f</td><td>%.2f</td><td>%.4f</td><td>%.2f%%</td>"
                          "<td>%d</td><td>%d</td><td>%d de %d</td></tr>\n",
                NOME[a], r->turnaround_medio, r->espera_media, r->throughput, r->pct_ociosa,
                r->trocas, r->preempcoes, r->estouros, n);
    }
    fprintf(arq_html, "</table>\n</body></html>\n");
}


/* ============================================================================
 * 8. MAIN — lê as opções da linha de comando e roda os algoritmos
 * ==========================================================================*/

void mostrar_uso(void)
{
    printf("Uso: ./simulador --entrada ARQUIVO [opcoes]\n");
    printf("  --alg ALG        FCFS, SJF, RR, PRIO, EDF, CFS, AUTORAL ou TODOS (padrao: TODOS)\n");
    printf("  --entrada ARQ    arquivo com os processos (veja a pasta casos/)\n");
    printf("  --html ARQ       gera relatorio HTML com Gantt colorido, tabelas e comparativo\n");
    printf("  --log ARQ        salva todos os eventos da simulacao num arquivo\n");
    printf("  --delay MS       modo passo-a-passo: mostra cada evento com MS milissegundos de pausa\n");
    printf("  --quantum N      troca o quantum do arquivo\n");
    printf("  --sobrecarga N   troca a sobrecarga de contexto do arquivo\n");
    printf("  --seed N         troca a semente do arquivo\n");
    printf("  --sem-cor        Gantt do terminal sem cores\n");
}

int main(int argc, char *argv[])
{
    char *alg_escolhido = "TODOS";
    char *nome_entrada = NULL, *nome_html = NULL, *nome_log = NULL;
    int novo_quantum = -1, nova_sobrecarga = -1, nova_seed = -1;

    // percorre os argumentos: "--opcao valor"
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--sem-cor") == 0) { usar_cor = 0; continue; }
        if (strcmp(argv[i], "--ajuda") == 0 || strcmp(argv[i], "-h") == 0) { mostrar_uso(); return 0; }
        if (i + 1 >= argc) { printf("Faltou o valor de %s\n", argv[i]); return 1; }

        if      (strcmp(argv[i], "--alg") == 0)        alg_escolhido = argv[i + 1];
        else if (strcmp(argv[i], "--entrada") == 0)    nome_entrada = argv[i + 1];
        else if (strcmp(argv[i], "--input") == 0)      nome_entrada = argv[i + 1];
        else if (strcmp(argv[i], "--html") == 0)       nome_html = argv[i + 1];
        else if (strcmp(argv[i], "--log") == 0)        nome_log = argv[i + 1];
        else if (strcmp(argv[i], "--delay") == 0)      delay_ms = atoi(argv[i + 1]);
        else if (strcmp(argv[i], "--quantum") == 0)    novo_quantum = atoi(argv[i + 1]);
        else if (strcmp(argv[i], "--sobrecarga") == 0) nova_sobrecarga = atoi(argv[i + 1]);
        else if (strcmp(argv[i], "--seed") == 0)       nova_seed = atoi(argv[i + 1]);
        else { printf("Opcao desconhecida: %s\n", argv[i]); mostrar_uso(); return 1; }
        i++;  // pula o valor que acabamos de ler
    }
    if (nome_entrada == NULL) { mostrar_uso(); return 1; }

    ler_entrada(nome_entrada);
    if (novo_quantum > 0)     quantum = novo_quantum;
    if (nova_sobrecarga >= 0) sobrecarga = nova_sobrecarga;
    if (nova_seed >= 0)       seed = nova_seed;

    // descobre qual algoritmo rodar (ou todos)
    int rodar_todos = (strcmp(alg_escolhido, "TODOS") == 0);
    int alg_unico = -1;
    if (!rodar_todos) {
        for (int a = 0; a < NUM_ALG; a++)
            if (strcmp(alg_escolhido, SIGLA[a]) == 0) alg_unico = a;
        if (strcmp(alg_escolhido, "FIFO") == 0) alg_unico = FCFS;
        if (alg_unico == -1) { printf("Algoritmo desconhecido: %s\n", alg_escolhido); return 1; }
    }

    if (nome_log != NULL && (arq_log = fopen(nome_log, "w")) == NULL) {
        printf("Erro ao criar %s\n", nome_log); return 1;
    }
    if (nome_html != NULL) {
        if ((arq_html = fopen(nome_html, "w")) == NULL) { printf("Erro ao criar %s\n", nome_html); return 1; }
        html_inicio(nome_entrada);
    }

    printf("Entrada: %s | %d processos | quantum=%d | sobrecarga=%d | seed=%d\n",
           nome_entrada, n, quantum, sobrecarga, seed);

    for (int a = 0; a < NUM_ALG; a++) {
        if (!rodar_todos && a != alg_unico) continue;

        printf("\n============ %s ============\n", NOME[a]);
        simular(a);
        calcular_resumo(a);

        imprimir_gantt_terminal();
        imprimir_tabela(stdout);
        imprimir_resumo(stdout, a);

        if (arq_log != NULL) { imprimir_tabela(arq_log); imprimir_resumo(arq_log, a); }
        if (arq_html != NULL) html_secao(a);
    }

    if (rodar_todos) {
        imprimir_comparativo(stdout);
        if (arq_log != NULL) imprimir_comparativo(arq_log);
    }
    if (arq_html != NULL) {
        html_fim();
        fclose(arq_html);
        printf("\nRelatorio HTML salvo em %s\n", nome_html);
    }
    if (arq_log != NULL) {
        fclose(arq_log);
        printf("Log salvo em %s\n", nome_log);
    }
    return 0;
}
