# entrada.py
# Lê o arquivo JSON (no formato do enunciado) e devolve a configuração e os processos.

import json
from processo import Processo


def ler_entrada(caminho):
    with open(caminho, encoding="utf-8") as arquivo:
        dados = json.load(arquivo)          # o JSON vira um dicionário do Python

    processos = []
    for ordem, p in enumerate(dados["processos"]):
        processos.append(Processo(
            ordem=ordem,
            id=str(p["id"]),
            chegada=int(p["chegada"]),
            execucao=int(p["execucao"]),
            deadline=int(p.get("deadline", 10**6)),   # sem deadline -> "infinito"
            prioridade=int(p.get("prioridade", 1)),
        ))

    # .get(chave, padrão): se a chave não existir no JSON, usa o padrão
    config = {
        "quantum": int(dados.get("quantum", 2)),
        "sobrecarga": int(dados.get("sobrecarga_contexto", 1)),
        "seed": int(dados.get("seed", 42)),
        "fatia_cfs": int(dados.get("fatia_cfs", 1)),   # Δt mínimo do CFS-Sim
    }
    return config, processos
