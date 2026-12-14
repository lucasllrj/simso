# processo.py
# A "ficha" de cada processo: dados lidos do JSON + dados que a simulação preenche.


class Processo:
    def __init__(self, ordem, id, chegada, execucao, deadline, prioridade):
        # --- dados de entrada (não mudam) ---
        self.ordem = ordem            # posição no arquivo (usada no desempate)
        self.id = id                  # nome, ex.: "P1"
        self.chegada = chegada        # instante de chegada
        self.execucao = execucao      # tempo total de CPU
        self.deadline = deadline      # instante máximo desejado (absoluto)
        self.prioridade = prioridade  # 1 = maior prioridade
        self.reiniciar()

    def reiniciar(self):
        """Zera o estado da simulação (cada algoritmo começa do zero)."""
        self.restante = self.execucao  # quanto ainda falta executar
        self.inicios = []              # instantes em que entrou na CPU
        self.termino = None            # instante em que terminou
        self.vruntime = 0.0            # tempo virtual (só o CFS usa)
        self.pronto_desde = 0          # desde quando espera na fila (só o AUTORAL usa)

    # ---- métricas individuais (regra 6 do enunciado) ----
    def turnaround(self):
        return self.termino - self.chegada

    def espera(self):
        return self.turnaround() - self.execucao

    def deadline_ok(self):
        # regra 5: se termino > deadline, estourou
        return self.termino <= self.deadline

    def chave_desempate(self):
        # Empate entre dois processos: quem chegou antes; depois, a ordem no arquivo.
        return (self.chegada, self.ordem)

    def __repr__(self):
        return f"{self.id}(restante={self.restante})"
