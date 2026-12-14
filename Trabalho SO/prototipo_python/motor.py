# motor.py
# O simulador de eventos discretos. É IGUAL para todos os algoritmos;
# só muda o objeto "alg" (escalonadores.py).
#
# Em vez de andar de 1 em 1 u.t., este motor anda de EVENTO em EVENTO:
# o processo escolhido executa um BLOCO inteiro de tempo (Δt), que acaba quando
#   - o processo termina, ou
#   - acaba a fatia do algoritmo (quantum do RR, Δt do CFS...), ou
#   - chega um processo novo (ele pode mudar a decisão).
# Com a CPU ociosa, o relógio pula direto para a próxima chegada (regra 4).
#
# O resultado é uma lista de blocos (inicio, fim, tipo, id), que já é o Gantt:
#   "E" execução   "A" execução depois do deadline (atrasada)
#   "S" sobrecarga de troca (id = quem está entrando)   "O" CPU ociosa

import time


class Resultado:
    def __init__(self):
        self.blocos = []           # (inicio, fim, tipo, id)
        self.eventos = []          # (t, texto) — vai para o log
        self.trocas = 0
        self.preempcoes = 0
        self.tempo_total = 0

    def registrar(self, inicio, fim, tipo, pid):
        # se o bloco novo continua o anterior (mesmo tipo e processo), só estica o anterior
        if self.blocos and self.blocos[-1][1] == inicio and self.blocos[-1][2:] == (tipo, pid):
            self.blocos[-1] = (self.blocos[-1][0], fim, tipo, pid)
        elif fim > inicio:
            self.blocos.append((inicio, fim, tipo, pid))


def simular(processos, alg, config, delay_ms=0):
    for p in processos:
        p.reiniciar()

    r = Resultado()
    a_chegar = sorted(processos, key=lambda p: p.chave_desempate())
    prontos = []          # fila de prontos
    atual = None          # quem está na CPU (None = livre)
    ultimo = None         # quem usou a CPU por último
    fatia = 0             # tempo seguido que o atual já executou
    concluidos = 0
    t = 0

    def evento(texto):
        r.eventos.append((t, texto))
        if delay_ms > 0:                      # modo passo-a-passo
            print(f"  [t={t:>3}] {texto}")
            time.sleep(delay_ms / 1000)

    while concluidos < len(processos):

        # 1) chegadas: quem já chegou entra na fila de prontos
        while a_chegar and a_chegar[0].chegada <= t:
            p = a_chegar.pop(0)
            p.pronto_desde = t
            alg.ao_chegar(p, t)
            prontos.append(p)
            evento(f"{p.id} chegou")

        # 2) preempção (só faz sentido se alguém está esperando)
        if atual and prontos and alg.deve_preemptar(atual, prontos, t, fatia):
            evento(f"{atual.id} preemptado (faltam {atual.restante})")
            atual.pronto_desde = t
            prontos.append(atual)             # volta para o FIM da fila
            r.preempcoes += 1
            ultimo, atual = atual, None

        # 3) CPU livre
        if atual is None:
            if not prontos:                   # ninguém pronto: pula até a próxima chegada
                proxima = a_chegar[0].chegada
                evento(f"CPU ociosa até t={proxima}")
                r.registrar(t, proxima, "O", None)
                t = proxima
                continue

            prox = alg.escolher(prontos, t)
            prontos.remove(prox)
            if ultimo is not None and ultimo is not prox:   # troca de contexto (regra 3)
                r.trocas += 1
                evento(f"troca de contexto {ultimo.id} -> {prox.id}")
                r.registrar(t, t + config["sobrecarga"], "S", prox.id)
                t += config["sobrecarga"]
            atual, fatia = prox, 0
            atual.inicios.append(t)
            evento(f"{atual.id} entra na CPU (faltam {atual.restante})")
            continue                          # alguém pode ter chegado durante a troca

        # 4) executa um bloco de Δt
        dt = atual.restante
        limite = alg.fatia_maxima(fatia)
        if limite is not None:
            dt = min(dt, limite)
        if a_chegar:
            dt = min(dt, a_chegar[0].chegada - t)

        # a parte que passa do deadline fica cinza ("A")
        virada = min(max(atual.deadline, t), t + dt)
        r.registrar(t, virada, "E", atual.id)
        r.registrar(virada, t + dt, "A", atual.id)

        atual.restante -= dt
        alg.ao_executar(atual, dt)
        t += dt
        fatia += dt

        if atual.restante == 0:
            atual.termino = t
            concluidos += 1
            situacao = "deadline OK" if atual.deadline_ok() else f"ESTOUROU o deadline {atual.deadline}"
            evento(f"{atual.id} terminou ({situacao})")
            ultimo, atual = atual, None

    r.tempo_total = t
    return r
