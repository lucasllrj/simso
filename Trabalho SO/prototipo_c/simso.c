/*
 * ============================================================================
 *  PROTÓTIPO EM C — Simulador de Escalonamento de Processos (Trabalho de SO)
 * ============================================================================
 *
 *  Compilar (Ubuntu/WSL):   gcc -Wall -O2 -o simso simso.c -lm
 *  Rodar:
 *     ./simso --alg TODOS --input casos/caso_base.txt --gantt saida/base.svg
 *     ./simso --alg CFS --input casos/caso_base.txt --gantt saida/cfs.svg --log saida/cfs.log
 *     ./simso --alg RR --input casos/caso_base.txt --delay 300     (passo-a-passo)
 *
 *  ORGANIZAÇÃO (procure pelos títulos):
 *     1. Definições e variáveis globais
 *     2. Leitura do arquivo de entrada (texto simples)
 *     3. Fila de prontos
 *     4. Os 7 algoritmos (cada um só decide QUEM entra e QUANDO preemptar)
 *     5. O motor da simulação (igual para todos os algoritmos)
 *     6. Métricas, tabela e Gantt em texto
 *     7. Gantt em SVG (abre no navegador)
 *     8. main (linha de comando)
 *
 *  IDEIA GERAL: o relógio anda de 1 em 1 u.t. A cada instante t:
 *     1) quem chegou entra na fila de prontos;
 *     2) o algoritmo diz se o processo da CPU deve sair (preempção);
 *     3) CPU livre? o algoritmo escolhe quem entra (paga a sobrecarga se for
 *        um processo diferente do último); ninguém pronto? CPU ociosa;
 *     4) o processo da CPU executa 1 u.t.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>     /* toupper */
#include <math.h>
#ifdef _WIN32
#include <windows.h>
#define dormir_ms(ms) Sleep(ms)
#else
#include <unistd.h>
#define dormir_ms(ms) usleep((ms) * 1000)
#endif

/* ============================================================================
 * 1. DEFINIÇÕES E VARIÁVEIS GLOBAIS
 * ==========================================================================*/
#define MAX_PROC     64
#define MAX_TEMPO    5000
#define MAX_INICIOS  200
#define NENHUM       -1

enum { FCFS, SJF, RR, PRIO, EDF, CFS, AUTORAL, NUM_ALG };
const char *SIGLA[NUM_ALG] = { "FCFS", "SJF", "RR", "PRIO", "EDF", "CFS", "AUTORAL" };
const char *NOME[NUM_ALG] = {
    "FIFO / FCFS (nao preemptivo)",
    "SJF - Shortest Job First (nao preemptivo)",
    "Round-Robin (preemptivo, quantum fixo)",
    "Prioridades (preemptivo)",
    "EDF - Earliest Deadline First (preemptivo)",
    "CFS-Sim - Completely Fair Scheduler simplificado",
    "Autoral - EAU (Escalonador Adaptativo por Urgencia)"
};

typedef struct {
    /* lidos do arquivo de entrada */
    char id[16];
    int chegada, execucao, deadline, prioridade;
    /* preenchidos pela simulação */
    int restante, termino;
    int inicios[MAX_INICIOS], num_inicios;
    double vruntime;      /* só o CFS usa */
    int pronto_desde;     /* só o AUTORAL usa */
} Processo;

/* parâmetros globais (do arquivo; a linha de comando pode sobrescrever) */
int quantum = 2, sobrecarga = 1, seed = 42, fatia_cfs = 1;

Processo proc[MAX_PROC];
int n = 0;

/* linha do tempo: o que a CPU fez em cada instante t
 *   'E' execução, 'A' execução depois do deadline, 'S' sobrecarga, 'O' ociosa */
char tl_tipo[MAX_TEMPO];
int  tl_pid[MAX_TEMPO];
int  tempo_total, trocas, preempcoes;

int delay_ms = 0;
FILE *arq_log = NULL;

typedef struct {
    double turnaround, espera, throughput, pct_ociosa;
    int trocas, preempcoes, estouros, tempo_total;
} Resumo;


/* ============================================================================
 * 2. LEITURA DO ARQUIVO DE ENTRADA (texto simples)
 * ----------------------------------------------------------------------------
 * O enunciado diz que o JSON é opcional. Em C, ler JSON exigiria uma
 * biblioteca ou um leitor feito à mão, então usamos um texto simples, que o
 * fscanf lê direto. Linhas começando com # são comentários.
 *
 *     quantum 2
 *     sobrecarga 1
 *     seed 42
 *     #         id  chegada  execucao  deadline  prioridade
 *     processo  P1  0        5         8         2
 * ==========================================================================*/
int ler_entrada(const char *caminho)
{
    FILE *f = fopen(caminho, "r");
    if (!f) { printf("Erro: nao consegui abrir %s\n", caminho); return 0; }

    char palavra[64];
    int ok = 1;
    n = 0;
    while (fscanf(f, "%63s", palavra) == 1) {
        if (palavra[0] == '#') {                       /* comentário: pula a linha */
            int c;
            while ((c = fgetc(f)) != '\n' && c != EOF) ;
        }
        else if (!strcmp(palavra, "quantum"))    ok = fscanf(f, "%d", &quantum) == 1;
        else if (!strcmp(palavra, "sobrecarga")) ok = fscanf(f, "%d", &sobrecarga) == 1;
        else if (!strcmp(palavra, "seed"))       ok = fscanf(f, "%d", &seed) == 1;
        else if (!strcmp(palavra, "fatia_cfs"))  ok = fscanf(f, "%d", &fatia_cfs) == 1;
        else if (!strcmp(palavra, "processo") && n < MAX_PROC) {
            Processo *p = &proc[n];
            memset(p, 0, sizeof *p);
            if (fscanf(f, "%15s %d %d %d %d", p->id, &p->chegada, &p->execucao,
                       &p->deadline, &p->prioridade) == 5)
                n++;
            else { printf("Erro: linha de processo incompleta\n"); fclose(f); return 0; }
        }
        else { printf("Erro: palavra desconhecida na entrada: %s\n", palavra); fclose(f); return 0; }
    }
    fclose(f);
    if (!ok) { printf("Erro: faltou um numero depois de quantum/sobrecarga/seed\n"); return 0; }
    if (n == 0) { printf("Erro: nenhum processo no arquivo\n"); return 0; }
    return 1;
}


/* ============================================================================
 * 3. FILA DE PRONTOS (vetor com os ÍNDICES dos processos prontos)
 * ==========================================================================*/
int fila[MAX_PROC], tam_fila = 0;

void fila_inserir(int i) { fila[tam_fila++] = i; }

void fila_remover(int pos)
{
    for (int k = pos; k < tam_fila - 1; k++) fila[k] = fila[k + 1];
    tam_fila--;
}

/* Registra um evento no log e, no modo passo-a-passo, na tela. */
void evento(int t, const char *msg)
{
    if (arq_log) fprintf(arq_log, "t=%4d  %s\n", t, msg);
    if (delay_ms > 0) {
        printf("  [t=%3d] %s\n", t, msg);
        fflush(stdout);
        dormir_ms(delay_ms);
    }
}


/* ============================================================================
 * 4. OS ALGORITMOS
 * ----------------------------------------------------------------------------
 * Cada um responde a duas perguntas:
 *   chave(alg, i, t)          -> "nota" do processo i; o MENOR valor entra na CPU
 *   deve_preemptar(...)       -> 1 se o processo da CPU deve sair agora
 * Desempate: quem chegou antes; depois, quem aparece antes no arquivo.
 * ==========================================================================*/

int vem_antes(int a, int b)
{
    if (proc[a].chegada != proc[b].chegada) return proc[a].chegada < proc[b].chegada;
    return a < b;
}

/* CFS-Sim: w(prioridade) = 1.25^(prioridade-1). Peso maior = vruntime cresce
 * mais rápido = o processo recebe menos CPU. */
double peso_cfs(int prioridade) { return pow(1.25, prioridade - 1); }

/* AUTORAL (EAU): nota = 1.0*folga + 0.5*restante + 2.0*(prio-1) - 0.5*espera
 * folga = deadline - t - restante; se folga < 0 o deadline já está perdido: +50.
 * Os pesos poderiam ser ajustados por uma busca automática (a parte de "IA"). */
double nota_eau(int i, int t, int esta_na_cpu)
{
    Processo *p = &proc[i];
    double folga  = p->deadline - t - p->restante;
    double espera = esta_na_cpu ? 0 : t - p->pronto_desde;
    double nota = 1.0 * folga + 0.5 * p->restante + 2.0 * (p->prioridade - 1) - 0.5 * espera;
    if (folga < 0) nota += 50.0;
    return nota;
}

/* "Nota" de cada algoritmo: o processo com a MENOR nota é o escolhido. */
double chave(int alg, int i, int t)
{
    switch (alg) {
        case FCFS:    return proc[i].chegada;     /* quem chegou primeiro        */
        case SJF:     return proc[i].execucao;    /* menor tempo de execução     */
        case RR:      return 0;                   /* (RR pega o 1º da fila)      */
        case PRIO:    return proc[i].prioridade;  /* 1 = maior prioridade        */
        case EDF:     return proc[i].deadline;    /* deadline mais próximo       */
        case CFS:     return proc[i].vruntime;    /* menor tempo virtual         */
        case AUTORAL: return nota_eau(i, t, 0);   /* menor nota de urgência      */
    }
    return 0;
}

/* Devolve a POSIÇÃO na fila do processo escolhido. */
int escolher(int alg, int t)
{
    if (alg == RR) return 0;                       /* Round-Robin: o primeiro da fila */
    int melhor = 0;
    for (int k = 1; k < tam_fila; k++) {
        double a = chave(alg, fila[k], t), m = chave(alg, fila[melhor], t);
        if (a < m || (a == m && vem_antes(fila[k], fila[melhor])))
            melhor = k;
    }
    return melhor;
}

/* "fatia" = u.t. seguidas que o processo atual já executou desde que entrou. */
int deve_preemptar(int alg, int atual, int t, int fatia)
{
    if (tam_fila == 0) return 0;                   /* ninguém esperando */
    switch (alg) {
        case FCFS: case SJF:
            return 0;                              /* não preemptivos */
        case RR:
            return fatia > 0 && fatia % quantum == 0;   /* acabou o quantum */
        case PRIO: case EDF:
            /* alguém na fila tem nota menor (prioridade maior / deadline mais cedo)? */
            for (int k = 0; k < tam_fila; k++)
                if (chave(alg, fila[k], t) < chave(alg, atual, t)) return 1;
            return 0;
        case CFS:
            if (fatia < fatia_cfs) return 0;       /* ainda não completou Δt */
            for (int k = 0; k < tam_fila; k++)
                if (proc[fila[k]].vruntime < proc[atual].vruntime) return 1;
            return 0;
        case AUTORAL:
            if (fatia == 0 || fatia % quantum != 0) return 0;   /* só no fim do quantum */
            for (int k = 0; k < tam_fila; k++)
                if (nota_eau(fila[k], t, 0) < nota_eau(atual, t, 1)) return 1;
            return 0;
    }
    return 0;
}


/* ============================================================================
 * 5. O MOTOR DA SIMULAÇÃO
 * ==========================================================================*/
void simular(int alg)
{
    char msg[160];
    int t = 0, atual = NENHUM, ultimo = NENHUM, fatia = 0, concluidos = 0;
    int ja_chegou[MAX_PROC] = {0};

    for (int i = 0; i < n; i++) {          /* zera o estado de cada processo */
        proc[i].restante = proc[i].execucao;
        proc[i].termino = -1;
        proc[i].num_inicios = 0;
        proc[i].vruntime = 0;
        proc[i].pronto_desde = 0;
    }
    tam_fila = trocas = preempcoes = 0;
    srand(seed);   /* determinismo (útil se algum sorteio for adicionado, ex.: memória virtual) */

    if (arq_log) fprintf(arq_log, "===== %s =====\n", NOME[alg]);

    while (concluidos < n) {
        if (t + sobrecarga + 1 >= MAX_TEMPO) { printf("Erro: passou de %d u.t.\n", MAX_TEMPO); exit(1); }

        /* 1) chegadas, na ordem (chegada, posição no arquivo) */
        for (;;) {
            int prim = NENHUM;
            for (int i = 0; i < n; i++)
                if (!ja_chegou[i] && proc[i].chegada <= t && (prim == NENHUM || vem_antes(i, prim)))
                    prim = i;
            if (prim == NENHUM) break;
            ja_chegou[prim] = 1;
            proc[prim].pronto_desde = t;
            if (alg == CFS) proc[prim].vruntime = t;      /* regra 1 do CFS-Sim */
            fila_inserir(prim);
            snprintf(msg, sizeof msg, "%s chegou", proc[prim].id);
            evento(t, msg);
        }

        /* 2) preempção */
        if (atual != NENHUM && deve_preemptar(alg, atual, t, fatia)) {
            snprintf(msg, sizeof msg, "%s preemptado (faltam %d)", proc[atual].id, proc[atual].restante);
            evento(t, msg);
            proc[atual].pronto_desde = t;
            fila_inserir(atual);                 /* volta para o FIM da fila */
            preempcoes++;
            ultimo = atual;
            atual = NENHUM;
        }

        /* 3) CPU livre: escolher o próximo */
        if (atual == NENHUM) {
            if (tam_fila == 0) {                 /* ninguém pronto: CPU ociosa */
                if (t == 0 || tl_tipo[t - 1] != 'O') evento(t, "CPU ociosa (ninguem pronto)");
                tl_tipo[t] = 'O';
                tl_pid[t] = NENHUM;
                t++;
                continue;
            }
            int pos = escolher(alg, t);
            int prox = fila[pos];
            fila_remover(pos);

            if (ultimo != NENHUM && ultimo != prox) {   /* troca de contexto */
                trocas++;
                snprintf(msg, sizeof msg, "troca de contexto %s -> %s (%d u.t.)",
                         proc[ultimo].id, proc[prox].id, sobrecarga);
                evento(t, msg);
                for (int k = 0; k < sobrecarga; k++) {
                    tl_tipo[t] = 'S';
                    tl_pid[t] = prox;            /* desenhada na linha de quem entra */
                    t++;
                }
            }
            atual = prox;
            fatia = 0;
            if (proc[atual].num_inicios < MAX_INICIOS)
                proc[atual].inicios[proc[atual].num_inicios++] = t;
            snprintf(msg, sizeof msg, "%s entra na CPU (faltam %d)", proc[atual].id, proc[atual].restante);
            evento(t, msg);
            continue;   /* volta ao topo: alguém pode ter chegado durante a troca */
        }

        /* 4) executa 1 u.t. */
        tl_tipo[t] = (t >= proc[atual].deadline) ? 'A' : 'E';
        tl_pid[t] = atual;
        proc[atual].restante--;
        t++;
        fatia++;
        if (alg == CFS) proc[atual].vruntime += 1 * peso_cfs(proc[atual].prioridade);  /* regra 2 */

        if (proc[atual].restante == 0) {
            proc[atual].termino = t;
            concluidos++;
            if (proc[atual].termino <= proc[atual].deadline)
                snprintf(msg, sizeof msg, "%s terminou (deadline OK)", proc[atual].id);
            else
                snprintf(msg, sizeof msg, "%s terminou (ESTOUROU o deadline %d)", proc[atual].id, proc[atual].deadline);
            evento(t, msg);
            ultimo = atual;
            atual = NENHUM;
        }
    }
    tempo_total = t;
}


/* ============================================================================
 * 6. MÉTRICAS, TABELA E GANTT EM TEXTO
 * ==========================================================================*/
Resumo calcular_resumo(void)
{
    Resumo r = {0};
    int soma_tat = 0, soma_esp = 0, parada = 0;
    for (int i = 0; i < n; i++) {
        int tat = proc[i].termino - proc[i].chegada;     /* turnaround = termino - chegada */
        soma_tat += tat;
        soma_esp += tat - proc[i].execucao;              /* espera = turnaround - execucao */
        if (proc[i].termino > proc[i].deadline) r.estouros++;
    }
    for (int t = 0; t < tempo_total; t++)
        if (tl_tipo[t] == 'O' || tl_tipo[t] == 'S') parada++;   /* sobrecarga conta como ociosa */
    r.turnaround = (double)soma_tat / n;
    r.espera = (double)soma_esp / n;
    r.throughput = (double)n / tempo_total;
    r.pct_ociosa = 100.0 * parada / tempo_total;
    r.trocas = trocas;
    r.preempcoes = preempcoes;
    r.tempo_total = tempo_total;
    return r;
}

void imprimir_tabela(FILE *f)
{
    fprintf(f, "%-6s%5s%5s%5s%5s  %-16s%5s%5s%5s  deadline_ok?\n",
            "id", "cheg", "exec", "dead", "prio", "inicio(s)", "term", "esp", "turn");
    for (int i = 0; i < n; i++) {
        char ini[256] = "";
        for (int k = 0; k < proc[i].num_inicios; k++) {
            char num[16];
            snprintf(num, sizeof num, k ? ",%d" : "%d", proc[i].inicios[k]);
            strncat(ini, num, sizeof ini - strlen(ini) - 1);
        }
        int tat = proc[i].termino - proc[i].chegada;
        fprintf(f, "%-6s%5d%5d%5d%5d  %-16s%5d%5d%5d  %s\n", proc[i].id, proc[i].chegada,
                proc[i].execucao, proc[i].deadline, proc[i].prioridade, ini, proc[i].termino,
                tat - proc[i].execucao, tat,
                proc[i].termino <= proc[i].deadline ? "sim" : "NAO (estourou)");
    }
}

void imprimir_resumo(FILE *f, Resumo r)
{
    fprintf(f, "turnaround medio   : %.2f\n", r.turnaround);
    fprintf(f, "espera media       : %.2f\n", r.espera);
    fprintf(f, "throughput         : %.3f processos/u.t.\n", r.throughput);
    fprintf(f, "CPU ociosa         : %.1f%% (inclui sobrecarga)\n", r.pct_ociosa);
    fprintf(f, "trocas de contexto : %d\n", r.trocas);
    fprintf(f, "preempcoes         : %d\n", r.preempcoes);
    fprintf(f, "deadlines estourados: %d\n", r.estouros);
    fprintf(f, "tempo total        : %d u.t.\n", r.tempo_total);
}

/* Gantt no terminal: # execução, x depois do deadline, S sobrecarga, | deadline */
void imprimir_gantt_texto(void)
{
    for (int i = 0; i < n; i++) {
        printf("%-6s", proc[i].id);
        for (int t = 0; t < tempo_total; t++) {
            if (tl_pid[t] == i && tl_tipo[t] != 'O')
                putchar(tl_tipo[t] == 'E' ? '#' : tl_tipo[t] == 'A' ? 'x' : 'S');
            else
                putchar(t == proc[i].deadline ? '|' : '.');
        }
        putchar('\n');
    }
    printf("%-6s", "ocioso");
    for (int t = 0; t < tempo_total; t++) putchar(tl_tipo[t] == 'O' ? 'o' : ' ');
    printf("\n%-6s", "t");
    for (int t = 0; t < tempo_total; t++) putchar('0' + t % 10);
    printf("\nlegenda: # execucao  x execucao apos deadline  S sobrecarga  o CPU ociosa  | deadline\n");
}


/* ============================================================================
 * 7. GANTT EM SVG
 * ----------------------------------------------------------------------------
 * SVG é um formato de imagem em TEXTO: cada retângulo é uma linha como
 *   <rect x="10" y="20" width="30" height="18" fill="#2e9e44"/>
 * Então dá para "desenhar" só com fprintf, sem nenhuma biblioteca.
 * O arquivo .svg abre em qualquer navegador (dá para tirar print ou converter).
 * ==========================================================================*/
#define ESC   28    /* pixels por u.t. */
#define ALT   30    /* altura de cada linha */
#define MARG  70    /* margem esquerda (nomes dos processos) */
#define TOPO  40

const char *cor_svg(char tipo)
{
    switch (tipo) {
        case 'E': return "#2e9e44";   /* verde: execução */
        case 'S': return "#d62828";   /* vermelho: sobrecarga */
        case 'A': return "#8d8d8d";   /* cinza: execução após deadline */
        default:  return "#f2f2f2";   /* ociosa */
    }
}

void salvar_svg(const char *caminho, int alg, const char *nome_caso)
{
    FILE *f = fopen(caminho, "w");
    if (!f) { printf("Erro: nao consegui criar %s (a pasta existe?)\n", caminho); return; }

    int linhas = n + 1;   /* um processo por linha + linha da CPU ociosa */
    int largura = MARG + tempo_total * ESC + 30;
    if (largura < 720) largura = 720;   /* espaço mínimo para a legenda */
    int altura = TOPO + linhas * ALT + 80;

    fprintf(f, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
    fprintf(f, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%d\" height=\"%d\" "
               "font-family=\"Arial, sans-serif\" font-size=\"12\">\n", largura, altura);
    fprintf(f, "<defs><pattern id=\"hach\" width=\"6\" height=\"6\" patternUnits=\"userSpaceOnUse\">"
               "<path d=\"M0,6 L6,0\" stroke=\"#555\" stroke-width=\"1\"/></pattern></defs>\n");
    fprintf(f, "<rect width=\"100%%\" height=\"100%%\" fill=\"white\"/>\n");
    fprintf(f, "<text x=\"%d\" y=\"22\" font-size=\"15\" text-anchor=\"middle\">%s - %s</text>\n",
            largura / 2, NOME[alg], nome_caso);

    /* grade vertical e régua de tempo */
    int base = TOPO + linhas * ALT;
    for (int t = 0; t <= tempo_total; t++) {
        int x = MARG + t * ESC;
        fprintf(f, "<line x1=\"%d\" y1=\"%d\" x2=\"%d\" y2=\"%d\" stroke=\"#ddd\" stroke-dasharray=\"2,2\"/>\n",
                x, TOPO, x, base);
        fprintf(f, "<text x=\"%d\" y=\"%d\" text-anchor=\"middle\">%d</text>\n", x, base + 15, t);
    }
    fprintf(f, "<text x=\"%d\" y=\"%d\" text-anchor=\"middle\">tempo (u.t.)</text>\n",
            MARG + tempo_total * ESC / 2, base + 32);

    /* nomes das linhas */
    for (int i = 0; i <= n; i++)
        fprintf(f, "<text x=\"%d\" y=\"%d\" text-anchor=\"end\">%s</text>\n",
                MARG - 8, TOPO + i * ALT + ALT / 2 + 4, i < n ? proc[i].id : "ociosa");

    /* blocos: junta instantes seguidos iguais num retângulo só */
    for (int t = 0; t < tempo_total; ) {
        int fim = t;
        while (fim < tempo_total && tl_tipo[fim] == tl_tipo[t] && tl_pid[fim] == tl_pid[t]) fim++;
        int linha = (tl_tipo[t] == 'O') ? n : tl_pid[t];
        const char *preench = (tl_tipo[t] == 'O') ? "url(#hach)" : cor_svg(tl_tipo[t]);
        fprintf(f, "<rect x=\"%d\" y=\"%d\" width=\"%d\" height=\"%d\" fill=\"%s\" stroke=\"black\" stroke-width=\"0.6\"/>\n",
                MARG + t * ESC, TOPO + linha * ALT + 5, (fim - t) * ESC, ALT - 10, preench);
        t = fim;
    }

    /* linha vertical do deadline, na linha de cada processo */
    for (int i = 0; i < n; i++)
        if (proc[i].deadline <= tempo_total + 5) {
            int x = MARG + proc[i].deadline * ESC;
            fprintf(f, "<line x1=\"%d\" y1=\"%d\" x2=\"%d\" y2=\"%d\" stroke=\"black\" stroke-width=\"2\" stroke-dasharray=\"5,3\"/>\n",
                    x, TOPO + i * ALT + 1, x, TOPO + (i + 1) * ALT - 1);
        }

    /* legenda */
    const char *leg_txt[] = { "execução", "sobrecarga (troca)", "após deadline", "CPU ociosa" };
    const char *leg_cor[] = { "#2e9e44", "#d62828", "#8d8d8d", "url(#hach)" };
    int lx = MARG, ly = base + 48;
    for (int k = 0; k < 4; k++) {
        fprintf(f, "<rect x=\"%d\" y=\"%d\" width=\"14\" height=\"12\" fill=\"%s\" stroke=\"black\" stroke-width=\"0.6\"/>"
                   "<text x=\"%d\" y=\"%d\">%s</text>\n", lx, ly, leg_cor[k], lx + 18, ly + 10, leg_txt[k]);
        lx += 135;
    }
    fprintf(f, "<line x1=\"%d\" y1=\"%d\" x2=\"%d\" y2=\"%d\" stroke=\"black\" stroke-width=\"2\" stroke-dasharray=\"5,3\"/>"
               "<text x=\"%d\" y=\"%d\">deadline</text>\n", lx + 7, ly - 2, lx + 7, ly + 14, lx + 16, ly + 10);
    fprintf(f, "</svg>\n");
    fclose(f);
    printf("\nGantt salvo em: %s (abra no navegador)\n", caminho);
}


/* ============================================================================
 * 8. MAIN — linha de comando
 * ==========================================================================*/
void uso(void)
{
    printf("Uso: ./simso --input ARQ.txt [--alg FCFS|SJF|RR|PRIO|EDF|CFS|AUTORAL|TODOS]\n"
           "             [--gantt saida/x.svg] [--log saida/x.log] [--seed N] [--delay MS]\n"
           "             [--quantum N] [--sobrecarga N]\n");
}

int main(int argc, char *argv[])
{
    const char *alg_txt = "TODOS", *entrada = NULL, *gantt = NULL, *log = NULL;
    int seed_cli = -1, quantum_cli = -1, sobre_cli = -1;

    for (int i = 1; i < argc; i++) {
        int tem_valor = (i + 1 < argc);
        if      (!strcmp(argv[i], "--alg") && tem_valor)        alg_txt = argv[++i];
        else if (!strcmp(argv[i], "--input") && tem_valor)      entrada = argv[++i];
        else if (!strcmp(argv[i], "--gantt") && tem_valor)      gantt = argv[++i];
        else if (!strcmp(argv[i], "--log") && tem_valor)        log = argv[++i];
        else if (!strcmp(argv[i], "--seed") && tem_valor)       seed_cli = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--delay") && tem_valor)      delay_ms = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--quantum") && tem_valor)    quantum_cli = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--sobrecarga") && tem_valor) sobre_cli = atoi(argv[++i]);
        else { uso(); return 1; }
    }
    if (!entrada) { uso(); return 1; }
    if (!ler_entrada(entrada)) return 1;
    if (seed_cli >= 0) seed = seed_cli;
    if (quantum_cli > 0) quantum = quantum_cli;
    if (sobre_cli >= 0) sobrecarga = sobre_cli;

    /* quais algoritmos rodar */
    int rodar[NUM_ALG] = {0}, quantos = 0;
    char alg_maiusc[32];
    snprintf(alg_maiusc, sizeof alg_maiusc, "%s", alg_txt);
    for (char *c = alg_maiusc; *c; c++) *c = toupper((unsigned char)*c);
    if (!strcmp(alg_maiusc, "FIFO")) strcpy(alg_maiusc, "FCFS");
    for (int a = 0; a < NUM_ALG; a++)
        if (!strcmp(alg_maiusc, "TODOS") || !strcmp(alg_maiusc, SIGLA[a])) { rodar[a] = 1; quantos++; }
    if (quantos == 0) { printf("Algoritmo desconhecido: %s\n", alg_txt); uso(); return 1; }

    if (log && !(arq_log = fopen(log, "w"))) { printf("Erro: nao consegui criar %s\n", log); return 1; }

    const char *nome_caso = strrchr(entrada, '/');
    nome_caso = nome_caso ? nome_caso + 1 : entrada;

    Resumo res[NUM_ALG];
    for (int a = 0; a < NUM_ALG; a++) {
        if (!rodar[a]) continue;
        printf("==============================================================================\n");
        printf("%s\nquantum=%d  sobrecarga=%d  seed=%d\n", NOME[a], quantum, sobrecarga, seed);
        printf("==============================================================================\n");
        if (delay_ms) printf("Modo passo-a-passo:\n");

        simular(a);
        res[a] = calcular_resumo();

        printf("\nGantt (texto):\n");
        imprimir_gantt_texto();
        printf("\nTabela final:\n");
        imprimir_tabela(stdout);
        printf("\nResumo:\n");
        imprimir_resumo(stdout, res[a]);
        if (arq_log) {
            fprintf(arq_log, "\n");
            imprimir_tabela(arq_log);
            fprintf(arq_log, "\n");
            imprimir_resumo(arq_log, res[a]);
            fprintf(arq_log, "\n");
        }

        if (gantt) {
            /* com TODOS, saida/base.svg vira saida/base_FCFS.svg, saida/base_SJF.svg... */
            char arq[512];
            const char *ponto = strrchr(gantt, '.');
            if (quantos > 1 && ponto)
                snprintf(arq, sizeof arq, "%.*s_%s%s", (int)(ponto - gantt), gantt, SIGLA[a], ponto);
            else
                snprintf(arq, sizeof arq, "%s", gantt);
            salvar_svg(arq, a, nome_caso);
        }
        printf("\n");
    }

    if (quantos > 1) {
        printf("==============================================================================\n");
        printf("COMPARATIVO\n%-9s%11s%8s%11s%9s%8s%8s%9s\n",
               "alg", "turnaround", "espera", "throughput", "ociosa%", "trocas", "preemp", "estouros");
        for (int a = 0; a < NUM_ALG; a++)
            printf("%-9s%11.2f%8.2f%11.3f%9.1f%8d%8d%9d\n", SIGLA[a], res[a].turnaround,
                   res[a].espera, res[a].throughput, res[a].pct_ociosa, res[a].trocas,
                   res[a].preempcoes, res[a].estouros);
    }
    if (arq_log) { fclose(arq_log); printf("Log salvo em: %s\n", log); }
    return 0;
}
