import matplotlib
matplotlib.use("TkAgg")  # janela interativa no PyCharm

import time
import serial
import matplotlib.pyplot as plt

PORTA = "COM13"
BAUD = 115200

WAVES = [415, 445, 480, 515, 555, 590, 630, 680]  # nm

def parse_line(line: str):
    """
    Espera 10 valores CSV:
    415,445,480,515,555,590,630,680,CLEAR,NIR
    Retorna (bands[8], clear, nir) ou None.
    """
    parts = line.strip().split(",")
    if len(parts) != 10:
        return None
    try:
        vals = [int(p) for p in parts]
    except ValueError:
        return None
    bands = vals[0:8]
    clear = vals[8]
    nir = vals[9]
    return bands, clear, nir

def main():
    with serial.Serial(PORTA, BAUD, timeout=1) as ser:
        time.sleep(2)  # reset do Uno ao abrir a serial

        plt.ion()
        fig, ax = plt.subplots()

        # Configura eixos
        ax.set_title("AS7341 - Espectro discreto (picos) em tempo real")
        ax.set_xlabel("Comprimento de onda (nm)")
        ax.set_ylabel("Intensidade (unidades ADC)")
        ax.set_xlim(min(WAVES) - 20, max(WAVES) + 20)

        y_min = 0
        y_max = 2000
        ax.set_ylim(y_min, y_max)

        # Picos iniciais (vlines): uma linha vertical por comprimento de onda
        # Atualização será feita mudando o "segments" do LineCollection.
        vlines = ax.vlines(WAVES, [0]*len(WAVES), [0]*len(WAVES), linewidth=1.5)

        # Marcadores no topo dos picos (opcional, ajuda a ver o "ponto")
        points, = ax.plot(WAVES, [0]*len(WAVES), marker="o", linestyle="None")

        # Texto de status
        info = ax.text(0.02, 0.95, "", transform=ax.transAxes, va="top")

        fig.canvas.draw()
        fig.canvas.flush_events()

        print("Janela aberta. Feche a janela do gráfico para encerrar.")

        while plt.fignum_exists(fig.number):
            raw = ser.readline().decode(errors="ignore").strip()
            if not raw:
                continue

            if raw.startswith("OK") or raw.startswith("CSV") or raw.startswith("ERRO"):
                continue

            parsed = parse_line(raw)
            if parsed is None:
                continue

            bands, clear, nir = parsed

            # Atualiza picos: define novo topo para cada vline
            # Mantém a base em 0 e o topo em bands
            segments = [((x, 0), (x, y)) for x, y in zip(WAVES, bands)]
            vlines.set_segments(segments)

            # Atualiza marcadores de topo
            points.set_ydata(bands)

            # Pico dominante
            max_val = max(bands)
            max_idx = bands.index(max_val)
            pico_nm = WAVES[max_idx]

            # Autoescala Y
            if max_val > y_max * 0.90 or max_val < y_max * 0.35:
                y_max = max(50, int(max_val * 1.30))
                ax.set_ylim(y_min, y_max)

            info.set_text(f"PICO: {pico_nm} nm = {max_val} | CLEAR: {clear} | NIR: {nir}")

            fig.canvas.draw()
            fig.canvas.flush_events()

        print("Encerrado.")

if __name__ == "__main__":
    main()
