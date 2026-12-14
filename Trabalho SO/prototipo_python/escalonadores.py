# escalonadores.py
# Os 7 algoritmos, cada um uma classe. Cada um responde TRÊS perguntas:
#   escolher(prontos, t)                     -> qual processo pronto entra na CPU?
#   deve_preemptar(atual, prontos, t, fatia) -> o processo da CPU deve sair agora?
#   fatia_maxima(fatia)                      -> por quanto tempo, no máximo, ele roda
#                                               antes de eu precisar decidir de novo?
#                                               (None = até terminar ou chegar alguém)
# Todo o resto (relógio, chegadas, troca de contexto, CPU ociosa) fica no motor.py.
#
# "fatia" = quantas u.t. seguidas o processo atual já executou desde que entrou.
# Desempate sempre por (chegada, ordem no arquivo), para o resultado ser determinístico.


class Escalonador:
    sigla = "?"
    nome = "?"

    def __init__(self, config):
        self.quantum = config["quantum"]
        self.fatia_cfs = config["fatia_cfs"]

    def escolher(self, prontos, t):
        raise NotImplementedError

    def deve_preemptar(self, atual, prontos, t, fatia):
        return False                     # padrão: não preemptivo

    def fatia_maxima(self, fatia):
        return None                      # padrão: sem limite de tempo

    # ganchos usados só pelo CFS
    def ao_chegar(self, p, t):
        pass

    def ao_executar(self, p, dt):
        pass


# ------------------------------------------------------------- 1. FCFS / FIFO
class FCFS(Escalonador):
    sigla, nome = "FCFS", "FIFO / FCFS (não preemptivo)"

    def escolher(self, prontos, t):
        return min(prontos, key=lambda p: p.chave_desempate())


# --------------------------------------------------------------------- 2. SJF
class SJF(Escalonador):
    sigla, nome = "SJF", "SJF - Shortest Job First (não preemptivo)"

    def escolher(self, prontos, t):
        return min(prontos, key=lambda p: (p.execucao, p.chave_desempate()))


# ------------------------------------------------------------- 3. Round-Robin
class RoundRobin(Escalonador):
    sigla, nome = "RR", "Round-Robin (preemptivo, quantum fixo)"

    def escolher(self, prontos, t):
        return prontos[0]                # o primeiro da fila

    def deve_preemptar(self, atual, prontos, t, fatia):
        # acabou o quantum e tem alguém esperando -> vai para o fim da fila
        return fatia > 0 and fatia % self.quantum == 0

    def fatia_maxima(self, fatia):
        return self.quantum - fatia % self.quantum   # o que falta do quantum


# ------------------------------------------------------------ 4. Prioridades
class Prioridade(Escalonador):
    sigla, nome = "PRIO", "Prioridades (preemptivo)"

    def escolher(self, prontos, t):
        return min(prontos, key=lambda p: (p.prioridade, p.chave_desempate()))

    def deve_preemptar(self, atual, prontos, t, fatia):
        # alguém na fila tem prioridade MAIOR (número menor)?
        return any(p.prioridade < atual.prioridade for p in prontos)


# --------------------------------------------------------------------- 5. EDF
class EDF(Escalonador):
    sigla, nome = "EDF", "EDF - Earliest Deadline First (preemptivo)"

    def escolher(self, prontos, t):
        return min(prontos, key=lambda p: (p.deadline, p.chave_desempate()))

    def deve_preemptar(self, atual, prontos, t, fatia):
        return any(p.deadline < atual.deadline for p in prontos)


# ----------------------------------------------------------------- 6. CFS-Sim
def peso_cfs(prioridade):
    # w(prioridade): prioridade 1 -> 1.00, 2 -> 1.25, 3 -> 1.56 ...
    # peso maior = vruntime cresce mais rápido = processo recebe menos CPU.
    return 1.25 ** (prioridade - 1)


class CFS(Escalonador):
    sigla, nome = "CFS", "CFS-Sim - Completely Fair Scheduler simplificado"

    def ao_chegar(self, p, t):
        p.vruntime = t                   # regra 1: vruntime = tempo_atual

    def ao_executar(self, p, dt):
        p.vruntime += dt * peso_cfs(p.prioridade)   # regra 2

    def escolher(self, prontos, t):
        return min(prontos, key=lambda p: (p.vruntime, p.chave_desempate()))  # regra 3

    def deve_preemptar(self, atual, prontos, t, fatia):
        if fatia < self.fatia_cfs:       # ainda não completou a fatia granular Δt
            return False
        return any(p.vruntime < atual.vruntime for p in prontos)   # regra 5

    def fatia_maxima(self, fatia):
        # pseudocódigo: "executar P por Δt (mínimo entre resto e fatia_granular)"
        # depois de cada Δt o vruntime muda, então é preciso decidir de novo.
        return self.fatia_cfs - fatia if fatia < self.fatia_cfs else 1


# ----------------------------------------------------------------- 7. Autoral
# EAU - Escalonador Adaptativo por Urgência.
#   nota = 1.0*folga + 0.5*restante + 2.0*(prioridade-1) - 0.5*espera
#   folga = deadline - t - restante  (se < 0, o deadline já está perdido: +50)
# Menor nota = mais urgente. Preempção só no fim do quantum.
# Parte de "IA": os pesos podem ser ajustados por busca automática (ex.: algoritmo genético).
PESO_FOLGA, PESO_RESTANTE, PESO_PRIORIDADE, PESO_ESPERA = 1.0, 0.5, 2.0, 0.5
PENALIDADE_PERDIDO = 50.0


def nota_eau(p, t, esta_na_cpu):
    folga = p.deadline - t - p.restante
    espera = 0 if esta_na_cpu else t - p.pronto_desde
    nota = (PESO_FOLGA * folga + PESO_RESTANTE * p.restante
            + PESO_PRIORIDADE * (p.prioridade - 1) - PESO_ESPERA * espera)
    if folga < 0:
        nota += PENALIDADE_PERDIDO
    return nota


class Autoral(Escalonador):
    sigla, nome = "AUTORAL", "Autoral - EAU (Escalonador Adaptativo por Urgência)"

    def escolher(self, prontos, t):
        return min(prontos, key=lambda p: (nota_eau(p, t, False), p.chave_desempate()))

    def deve_preemptar(self, atual, prontos, t, fatia):
        if fatia == 0 or fatia % self.quantum != 0:
            return False
        minha = nota_eau(atual, t, True)
        return any(nota_eau(p, t, False) < minha for p in prontos)

    def fatia_maxima(self, fatia):
        return self.quantum - fatia % self.quantum


# Tabela "sigla -> classe", usada pela linha de comando
ALGORITMOS = {c.sigla: c for c in (FCFS, SJF, RoundRobin, Prioridade, EDF, CFS, Autoral)}
ALGORITMOS["FIFO"] = FCFS
ALGORITMOS["PRIORIDADE"] = Prioridade
ALGORITMOS["CFS-SIM"] = CFS
