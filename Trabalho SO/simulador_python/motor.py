# motor.py
# O "coração" do simulador: um relógio que anda e decide o que a CPU faz
# a cada instante. Ele é igual para todos os algoritmos; só muda a função
# "escolher", que diz quem entra na CPU.


def registrar(linha_do_tempo, inicio, fim, tipo, pid):
    # Guarda um pedaço da linha do tempo: (inicio, fim, tipo, processo).
    # tipo pode ser "execucao", "troca" ou "ociosa".
    # Se o pedaço novo continua o anterior (mesmo tipo e processo), só estica o anterior.
    if linha_do_tempo:
        ini_ant, fim_ant, tipo_ant, pid_ant = linha_do_tempo[-1]
        if fim_ant == inicio and tipo_ant == tipo and pid_ant == pid:
            linha_do_tempo[-1] = (ini_ant, fim, tipo, pid)
            return
    linha_do_tempo.append((inicio, fim, tipo, pid))


def simular(processos, escolher, sobrecarga):
    # Processos que ainda não chegaram, ordenados por chegada.
    # (sorted é "estável": se dois chegam juntos, fica a ordem do arquivo)
    nao_chegaram = sorted(processos, key=lambda p: p.chegada)

    prontos = []          # fila de prontos
    atual = None          # processo que está na CPU agora (None = CPU livre)
    ultimo = None         # último processo que usou a CPU (para saber se há troca)
    t = 0                 # o relógio
    terminados = 0
    trocas = 0
    linha_do_tempo = []

    while terminados < len(processos):

        # 1) Quem chegou até agora entra na fila de prontos (regra 2).
        while nao_chegaram and nao_chegaram[0].chegada <= t:
            prontos.append(nao_chegaram.pop(0))

        # 2) CPU livre? Então alguém precisa entrar.
        if atual is None:

            # 2a) Ninguém pronto: CPU ociosa, pula até a próxima chegada (regra 4).
            if not prontos:
                proxima = nao_chegaram[0].chegada
                registrar(linha_do_tempo, t, proxima, "ociosa", None)
                t = proxima
                continue   # volta ao início do while para tratar a chegada

            # 2b) O algoritmo escolhe quem entra.
            atual = escolher(prontos, t)
            prontos.remove(atual)

            # 2c) Troca de contexto: se é um processo diferente do último que rodou,
            #     a CPU gasta "sobrecarga" u.t. parada (regra 3).
            #     O primeiro processo da simulação não paga troca.
            if ultimo is not None and atual is not ultimo:
                trocas += 1
                if sobrecarga > 0:
                    registrar(linha_do_tempo, t, t + sobrecarga, "troca", atual.id)
                    t += sobrecarga

            atual.inicios.append(t)
            ultimo = atual

        # 3) O processo na CPU executa 1 unidade de tempo.
        registrar(linha_do_tempo, t, t + 1, "execucao", atual.id)
        atual.restante -= 1
        t += 1

        # 4) Terminou? Anota o término e libera a CPU.
        if atual.restante == 0:
            atual.termino = t
            terminados += 1
            atual = None

    return {
        "linha_do_tempo": linha_do_tempo,
        "tempo_total": t,
        "trocas": trocas,
        "preempcoes": 0,   # FCFS nunca interrompe ninguém; isso muda nos preemptivos
    }
