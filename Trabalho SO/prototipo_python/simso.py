# simso.py
# Programa principal (linha de comando no estilo sugerido pelo enunciado).
#
# Exemplos:
#   py simso.py --alg CFS --input casos/caso_base.json --gantt saida/cfs.png --log saida/cfs.log
#   py simso.py --alg TODOS --input casos/caso_base.json --gantt saida/base.png
#   py simso.py --alg RR --input casos/caso_base.json --delay 300     (passo-a-passo)

import argparse
import os
import sys

from entrada import ler_entrada
from escalonadores import ALGORITMOS
from motor import simular
from metricas import resumo, texto_tabela, texto_resumo, texto_gantt_ascii
from gantt import salvar_gantt

ORDEM = ["FCFS", "SJF", "RR", "PRIO", "EDF", "CFS", "AUTORAL"]


def nome_arquivo(base, sigla, varios):
    """Com --alg TODOS, saida/base.png vira saida/base_FCFS.png, saida/base_SJF.png..."""
    if not base or not varios:
        return base
    raiz, ext = os.path.splitext(base)
    return f"{raiz}_{sigla}{ext}"


def garantir_pasta(caminho):
    pasta = os.path.dirname(caminho)
    if pasta:
        os.makedirs(pasta, exist_ok=True)


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")   # acentos no terminal do Windows

    ap = argparse.ArgumentParser(description="Simulador de escalonamento de processos")
    ap.add_argument("--alg", default="TODOS", help="FCFS, SJF, RR, PRIO, EDF, CFS, AUTORAL ou TODOS")
    ap.add_argument("--input", required=True, help="arquivo JSON de entrada")
    ap.add_argument("--gantt", help="arquivo PNG do gráfico de Gantt")
    ap.add_argument("--log", help="arquivo de log dos eventos")
    ap.add_argument("--seed", type=int, help="semente (sobrescreve a do JSON)")
    ap.add_argument("--delay", type=int, default=0, help="ms entre eventos (modo passo-a-passo)")
    ap.add_argument("--quantum", type=int, help="sobrescreve o quantum do JSON")
    ap.add_argument("--sobrecarga", type=int, help="sobrescreve a sobrecarga do JSON")
    args = ap.parse_args()

    config, processos = ler_entrada(args.input)
    if args.seed is not None:
        config["seed"] = args.seed
    if args.quantum is not None:
        config["quantum"] = args.quantum
    if args.sobrecarga is not None:
        config["sobrecarga"] = args.sobrecarga

    pedido = args.alg.upper()
    if pedido == "TODOS":
        siglas = ORDEM
    elif pedido in ALGORITMOS:
        siglas = [ALGORITMOS[pedido].sigla]
    else:
        sys.exit(f"Algoritmo desconhecido: {args.alg}. Use: {', '.join(ORDEM)} ou TODOS")
    varios = len(siglas) > 1

    log = None
    if args.log:
        garantir_pasta(args.log)
        log = open(args.log, "w", encoding="utf-8")

    comparativo = []
    for sigla in siglas:
        alg = ALGORITMOS[sigla](config)
        print("=" * 78)
        print(f"{alg.nome}")
        print(f"quantum={config['quantum']}  sobrecarga={config['sobrecarga']}  seed={config['seed']}")
        print("=" * 78)
        if args.delay:
            print("Modo passo-a-passo:")

        r = simular(processos, alg, config, args.delay)
        m = resumo(processos, r)
        comparativo.append((sigla, m))

        print("\nGantt (texto):")
        print(texto_gantt_ascii(processos, r))
        print("\nTabela final:")
        print(texto_tabela(processos))
        print("\nResumo:")
        print(texto_resumo(m))

        if log:
            log.write(f"===== {alg.nome} =====\n")
            for t, texto in r.eventos:
                log.write(f"t={t:>4}  {texto}\n")
            log.write("\n" + texto_tabela(processos) + "\n\n" + texto_resumo(m) + "\n\n")

        arq = nome_arquivo(args.gantt, sigla, varios)
        if arq:
            garantir_pasta(arq)
            if salvar_gantt(processos, r, f"{alg.nome} — {os.path.basename(args.input)}", arq):
                print(f"\nGantt salvo em: {arq}")
        print()

    if varios:
        print("=" * 78)
        print("COMPARATIVO")
        print(f"{'alg':<9}{'turnaround':>11}{'espera':>8}{'throughput':>11}{'ociosa%':>9}"
              f"{'trocas':>8}{'preemp':>8}{'estouros':>9}")
        for sigla, m in comparativo:
            print(f"{sigla:<9}{m['turnaround_medio']:>11.2f}{m['espera_media']:>8.2f}"
                  f"{m['throughput']:>11.3f}{m['pct_ociosa']:>9.1f}{m['trocas']:>8}"
                  f"{m['preempcoes']:>8}{m['estouros']:>9}")

    if log:
        log.close()
        print(f"Log salvo em: {args.log}")


if __name__ == "__main__":
    main()
