# escalonadores.py
# Cada algoritmo responde UMA pergunta: "dos processos prontos, qual entra na CPU?"
# O resto (relógio, chegadas, troca de contexto, CPU ociosa) fica no motor.py.


def fcfs(prontos, t):
    # FCFS / FIFO: quem chegou primeiro, sai primeiro.
    # A fila de prontos já está na ordem de chegada, então é só pegar o primeiro.
    return prontos[0]


# Os próximos (SJF, RR, Prioridades, EDF, CFS, Autoral) entram aqui depois.
ALGORITMOS = {
    "FCFS": fcfs,
    "FIFO": fcfs,
}
