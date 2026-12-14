# processo.py
# Aqui fica a "ficha" de cada processo: os dados que vêm do JSON
# e os dados que o simulador vai preenchendo enquanto roda.


class Processo:
    def __init__(self, id, chegada, execucao, deadline, prioridade):
        # --- dados de entrada (vêm do JSON, não mudam) ---
        self.id = id                  # nome, ex.: "P1"
        self.chegada = chegada        # instante em que o processo chega
        self.execucao = execucao      # quanto tempo de CPU ele precisa no total
        self.deadline = deadline      # instante máximo desejado para terminar
        self.prioridade = prioridade  # 1 = maior prioridade

        # --- dados da simulação (mudam enquanto roda) ---
        self.restante = execucao      # quanto ainda falta executar
        self.inicios = []             # instantes em que ele começou a usar a CPU
        self.termino = None           # instante em que terminou (None = ainda não)

    # Métricas individuais (regra 6 do enunciado)
    def turnaround(self):
        return self.termino - self.chegada

    def espera(self):
        return self.turnaround() - self.execucao

    def estourou(self):
        # regra 5: se terminou depois do deadline, estourou
        return self.termino > self.deadline

    def __repr__(self):
        # só para o print() mostrar algo legível
        return f"{self.id}(chegada={self.chegada}, restante={self.restante})"
