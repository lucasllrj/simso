# gantt.py
# Desenha o gráfico de Gantt com o matplotlib e salva em PNG.
# Cores pedidas no enunciado:
#   verde = execução, vermelho = sobrecarga de troca de contexto,
#   cinza = execução depois do deadline (estouro), linha vertical = deadline.

CORES = {"E": "#2e9e44", "S": "#d62828", "A": "#8d8d8d", "O": "#f2f2f2"}


def salvar_gantt(processos, resultado, titulo, caminho):
    try:
        import matplotlib
        matplotlib.use("Agg")            # desenha direto no arquivo, sem abrir janela
        import matplotlib.pyplot as plt
        from matplotlib.patches import Patch
    except ImportError:
        print("\n[aviso] matplotlib não está instalado, então o PNG do Gantt não foi gerado.")
        print("        Instale com:  py -m pip install matplotlib")
        return False

    ids = [p.id for p in processos]
    linha_de = {pid: i for i, pid in enumerate(ids)}       # processo -> linha do gráfico
    linha_ociosa = len(ids)                                # última linha = CPU ociosa
    total = resultado.tempo_total

    fig, ax = plt.subplots(figsize=(max(8, total * 0.45), 1.0 + 0.6 * (len(ids) + 1)))

    for ini, fim, tipo, pid in resultado.blocos:
        y = linha_ociosa if tipo == "O" else linha_de[pid]
        ax.barh(y, fim - ini, left=ini, height=0.6, color=CORES[tipo],
                edgecolor="black", linewidth=0.6, hatch="//" if tipo == "O" else None)

    # linha vertical do deadline, na linha de cada processo
    for p in processos:
        if p.deadline <= total + 5:
            y = linha_de[p.id]
            ax.plot([p.deadline, p.deadline], [y - 0.45, y + 0.45], color="black",
                    linestyle="--", linewidth=1.5)

    ax.set_yticks(range(len(ids) + 1))
    ax.set_yticklabels(ids + ["ociosa"])
    ax.set_ylim(len(ids) + 0.6, -0.6)   # P1 em cima, "ociosa" embaixo
    ax.set_xlim(0, total)
    ax.set_xticks(range(0, total + 1))
    ax.set_xlabel("tempo (u.t.)")
    ax.grid(axis="x", linestyle=":", alpha=0.5)
    ax.set_title(titulo)
    ax.legend(handles=[
        Patch(color=CORES["E"], label="execução"),
        Patch(color=CORES["S"], label="sobrecarga (troca de contexto)"),
        Patch(color=CORES["A"], label="execução após deadline (estouro)"),
        Patch(facecolor=CORES["O"], edgecolor="black", hatch="//", label="CPU ociosa"),
        plt.Line2D([], [], color="black", linestyle="--", label="deadline"),
    ], loc="upper center", bbox_to_anchor=(0.5, -0.25), ncol=5, fontsize=8, frameon=False)
    fig.tight_layout()
    fig.savefig(caminho, dpi=130)
    plt.close(fig)
    return True
