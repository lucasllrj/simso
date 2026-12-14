# simso.py
# Programa principal: lê os argumentos da linha de comando, roda a simulação
# e mostra os resultados.
#
# Exemplo:
#   python simso.py --alg FCFS --input casos/caso_base.json

import argparse
from entrada import ler_entrada
from escalonadores import ALGORITMOS
from motor import simular


def mostrar_linha_do_tempo(linha_do_tempo):
    print("\nLinha do tempo:")
    for inicio, fim, tipo, pid in linha_do_tempo:
        if tipo == "execucao":
            texto = f"{pid} executa"
        elif tipo == "troca":
            texto = f"troca de contexto (entrando {pid})"
        else:
            texto = "CPU ociosa"
        print(f"  t={inicio:>3} a {fim:>3}  {texto}")


def mostrar_tabela(processos):
    print("\nTabela final:")
    print(f"  {'id':<4}{'cheg':>5}{'exec':>5}{'dead':>5}{'prio':>5}  {'inicio(s)':<12}"
          f"{'term':>5}{'esp':>5}{'turn':>5}  deadline_ok?")
    for p in processos:
        inicios = ",".join(str(i) for i in p.inicios)
        ok = "NAO (estourou)" if p.estourou() else "sim"
        print(f"  {p.id:<4}{p.chegada:>5}{p.execucao:>5}{p.deadline:>5}{p.prioridade:>5}  "
              f"{inicios:<12}{p.termino:>5}{p.espera():>5}{p.turnaround():>5}  {ok}")


def mostrar_resumo(processos, resultado):
    n = len(processos)
    total = resultado["tempo_total"]
    # Regra 3: o tempo de troca de contexto conta como CPU ociosa.
    parada = sum(fim - ini for ini, fim, tipo, _ in resultado["linha_do_tempo"]
                 if tipo in ("ociosa", "troca"))
    print("\nResumo:")
    print(f"  turnaround medio : {sum(p.turnaround() for p in processos) / n:.2f}")
    print(f"  espera media     : {sum(p.espera() for p in processos) / n:.2f}")
    print(f"  throughput       : {n / total:.3f} processos por u.t.")
    print(f"  CPU ociosa       : {100 * parada / total:.1f}%")
    print(f"  trocas de contexto: {resultado['trocas']}")
    print(f"  preempcoes       : {resultado['preempcoes']}")
    print(f"  deadlines estourados: {sum(p.estourou() for p in processos)}")


def main():
    parser = argparse.ArgumentParser(description="Simulador de escalonamento")
    parser.add_argument("--alg", default="FCFS", help="algoritmo: " + ", ".join(ALGORITMOS))
    parser.add_argument("--input", required=True, help="arquivo JSON de entrada")
    args = parser.parse_args()

    config, processos = ler_entrada(args.input)
    escolher = ALGORITMOS[args.alg.upper()]
    resultado = simular(processos, escolher, config["sobrecarga"])

    print(f"Algoritmo: {args.alg.upper()}  |  sobrecarga = {config['sobrecarga']}")
    mostrar_linha_do_tempo(resultado["linha_do_tempo"])
    mostrar_tabela(processos)
    mostrar_resumo(processos, resultado)


if __name__ == "__main__":
    main()
