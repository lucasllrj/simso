# metricas.py
# Tabela final e resumo quantitativo (regras 6 e 7 do enunciado).


def resumo(processos, r):
    n = len(processos)
    parada = sum(fim - ini for ini, fim, tipo, _ in r.blocos if tipo in ("O", "S"))
    return {
        "turnaround_medio": sum(p.turnaround() for p in processos) / n,
        "espera_media": sum(p.espera() for p in processos) / n,
        "throughput": n / r.tempo_total,
        "pct_ociosa": 100 * parada / r.tempo_total,   # sobrecarga conta como ociosa
        "trocas": r.trocas,
        "preempcoes": r.preempcoes,
        "estouros": sum(not p.deadline_ok() for p in processos),
        "tempo_total": r.tempo_total,
    }


def texto_tabela(processos):
    linhas = [f"{'id':<6}{'cheg':>5}{'exec':>5}{'dead':>5}{'prio':>5}  {'inicio(s)':<16}"
              f"{'term':>5}{'esp':>5}{'turn':>5}  deadline_ok?"]
    for p in processos:
        ini = ",".join(map(str, p.inicios))
        ok = "sim" if p.deadline_ok() else "NAO (estourou)"
        linhas.append(f"{p.id:<6}{p.chegada:>5}{p.execucao:>5}{p.deadline:>5}{p.prioridade:>5}  "
                      f"{ini:<16}{p.termino:>5}{p.espera():>5}{p.turnaround():>5}  {ok}")
    return "\n".join(linhas)


def texto_resumo(m):
    return "\n".join([
        f"turnaround medio   : {m['turnaround_medio']:.2f}",
        f"espera media       : {m['espera_media']:.2f}",
        f"throughput         : {m['throughput']:.3f} processos/u.t.",
        f"CPU ociosa         : {m['pct_ociosa']:.1f}% (inclui sobrecarga)",
        f"trocas de contexto : {m['trocas']}",
        f"preempcoes         : {m['preempcoes']}",
        f"deadlines estourados: {m['estouros']}",
        f"tempo total        : {m['tempo_total']} u.t.",
    ])


def texto_gantt_ascii(processos, r):
    """Gantt em texto: # execução, x execução após deadline, S sobrecarga, | deadline."""
    total = r.tempo_total
    linhas = []
    for p in processos:
        celulas = ["|" if t == p.deadline else "." for t in range(total)]
        for ini, fim, tipo, pid in r.blocos:
            if pid == p.id:
                for t in range(ini, fim):
                    celulas[t] = {"E": "#", "A": "x", "S": "S"}[tipo]
        linhas.append(f"{p.id:<6}" + "".join(celulas))
    ociosa = [" "] * total
    for ini, fim, tipo, _ in r.blocos:
        if tipo == "O":
            ociosa[ini:fim] = ["o"] * (fim - ini)
    linhas.append(f"{'ocioso':<6}" + "".join(ociosa))
    linhas.append(f"{'t':<6}" + "".join(str(t % 10) for t in range(total)))
    linhas.append("legenda: # execucao  x execucao apos deadline  S sobrecarga  o CPU ociosa  | deadline")
    return "\n".join(linhas)
