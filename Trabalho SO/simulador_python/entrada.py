# entrada.py
# Lê o arquivo JSON e devolve os parâmetros + a lista de processos.

import json
from processo import Processo


def ler_entrada(caminho):
    with open(caminho, encoding="utf-8") as arquivo:
        dados = json.load(arquivo)   # vira um dicionário do Python

    processos = []
    for p in dados["processos"]:
        processos.append(Processo(
            id=p["id"],
            chegada=p["chegada"],
            execucao=p["execucao"],
            deadline=p["deadline"],
            prioridade=p["prioridade"],
        ))

    # .get(chave, padrao): se a chave não existir no JSON, usa o padrão
    config = {
        "quantum": dados.get("quantum", 2),
        "sobrecarga": dados.get("sobrecarga_contexto", 1),
        "seed": dados.get("seed", 42),
    }
    return config, processos
