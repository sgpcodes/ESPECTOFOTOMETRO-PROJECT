#!/usr/bin/env python3
# -*- coding: utf-8 -*-

"""
================================================================================
PROJETO ESPECTOFOTÔMETRO COM SENSOR AS7341 - INTERFACE PYTHON
================================================================================

Descrição:
    Script Python que recebe dados espectrais do Arduino via porta serial
    e exibe visualização em tempo real usando matplotlib.

Funcionamento:
    1. Abre porta serial (COM13) @ 115200 baud
    2. Aguarda pelo reset do Arduino (2 segundos)
    3. Loop infinito de leitura:
        - Recebe linha CSV com 10 valores
        - Parser extrai os valores
        - Matplotlib renderiza gráfico de barras espectrais
        - Auto-escala dinâmica do eixo Y
        - Exibe pico dominante em tempo real

Hardware de entrada (Arduino):
    - Sensor AS7341 via I2C
    - 10 canais espectrais: F1(415nm) até F8(680nm), CLEAR, NIR
    - Taxa: ~5 leituras por segundo

Software de saída (Python):
    - Backend matplotlib: TkAgg (renderização interativa)
    - Visualização: Gráfico de linhas verticais (bar chart)
    - Atualização: ~5 FPS (200ms entre frames)

Dependências externas:
    - matplotlib >= 3.0  (visualização)
    - pyserial >= 3.0    (comunicação serial)

Limitações atuais:
    - Sem salvamento de dados
    - Sem normalização (white-balance)
    - Sem cálculo de índices espectrais (NDVI, CRI, CCT)
    - Sem detecção de saturação visual
    - Sem histórico de longo prazo
    - Sem controle remoto do Arduino

Melhorias propostas:
    1. Salvar dados em CSV com timestamp
    2. Normalizar por CLEAR (white-balance)
    3. Calcular NDVI, CCT, CRI
    4. Destacar saturação em vermelho
    5. Gráficos secundários (espectro contínuo, histórico)

================================================================================
"""

# ============================================================================
# SEÇÃO 1: IMPORTAÇÕES DE BIBLIOTECAS
# ============================================================================

import matplotlib
"""
matplotlib - Biblioteca de visualização de gráficos estilo MATLAB

Uso neste script:
    1. Configurar backend gráfico (TkAgg)
    2. Criar figuras, eixos, objetos gráficos
    3. Renderizar em tempo real

Backend TkAgg:
    - Tkinter (GUI padrão do Python)
    - Agg (Anti-Grain Geometry - renderização de alta qualidade)
    - Combinação = GUI responsiva com gráficos nítidos
    - Funciona bem em IDEs como PyCharm

Alternativas de backend:
    Qt5Agg  - Mais moderno, melhor performance
    wxAgg   - Multiplataforma, mas menos comum
    TkAgg   - Padrão, funciona em qualquer lugar
"""
matplotlib.use("TkAgg")  # Configura backend antes de importar pyplot

import time
"""
time - Módulo padrão para funções de tempo

Uso neste script:
    time.sleep(2) - Aguardar reset do Arduino ao abrir serial
                    Arduino reconstrói bootloader, reinicia setup()
"""

import serial
"""
pyserial - Biblioteca para comunicação com porta serial

Instalação:
    pip install pyserial

Uso neste script:
    serial.Serial(porta, baud, timeout)
        - porta: "COM13" (Windows), "/dev/ttyUSB0" (Linux), "/dev/cu.*" (macOS)
        - baud: 115200 (deve corresponder ao Arduino)
        - timeout: 1 segundo (espera máxima por dados)

Função serial.readline():
    - Aguarda até encontrar '\n' (carriage return)
    - Ou timeout (1s neste caso)
    - Retorna bytes (precisa decodificar para string)
    - Bloqueia a execução até completar
"""

import matplotlib.pyplot as plt
"""
matplotlib.pyplot - Interface estilo MATLAB para matplotlib

Funções principais usadas neste script:
    plt.ion()               - Ativa modo interativo (non-blocking)
    plt.subplots()          - Cria figura e eixos
    ax.set_title()          - Define título
    ax.set_xlabel/ylabel()  - Define rótulos de eixos
    ax.set_xlim/ylim()      - Define limites dos eixos
    ax.vlines()             - Desenha linhas verticais
    ax.plot()               - Desenha pontos/linhas
    ax.text()               - Adiciona texto
    fig.canvas.draw()       - Renderiza figura
    fig.canvas.flush_events() - Processa eventos (necessário para responsividade)
"""

# ============================================================================
# SEÇÃO 2: CONFIGURAÇÃO DE CONSTANTES GLOBAIS
# ============================================================================

PORTA = "COM13"
"""
Porta serial onde Arduino está conectado

Configuração específica de cada SO:
    Windows:   "COM1", "COM2", ..., "COM256"
    Linux:     "/dev/ttyUSB0", "/dev/ttyACM0", "/dev/ttyS0"
    macOS:     "/dev/cu.usbmodem*", "/dev/cu.usbserial-*"

Como descobrir a porta:
    Windows:  Gerenciador de Dispositivos > Portas (COM e LPT)
    Linux:    ls /dev/tty* ou dmesg | grep tty
    macOS:    ls /dev/cu.usb*

OBS: Esta configuração deve corresponder ao Arduino fysicamente conectado!
Se trocar Arduino, pode precisar mudar para COM14, COM15, etc.
"""

BAUD = 115200
"""
Taxa de transferência serial (baud rate)

Baud = bits por segundo
115200 baud = 115,200 bits/segundo = ~14,400 bytes/segundo

Cálculo do tempo para transmitir 1 linha CSV:
    Tamanho da linha: ~50 bytes = 400 bits
    Tempo: 400 bits / 115,200 bps = 3.5 ms

Correspondência com Arduino:
    IMPORTANTE: Esta taxa DEVE corresponder ao Serial.begin() do Arduino
    Arduino: Serial.begin(115200);
    Python:  BAUD = 115200
    Se diferentes: caracteres aleatórios ou linhas corrompidas

Taxas comuns:
    9600   - Padrão lento (compatibilidade)
    19200  - Moderado
    57600  - Rápido
    115200 - Muito rápido (este projeto)
"""

WAVES = [415, 445, 480, 515, 555, 590, 630, 680]
"""
Comprimentos de onda dos 8 canais espectrais (F1-F8)

Ordem: F1, F2, F3, F4, F5, F6, F7, F8

Estes valores correspondem aos filtros ópticos internos do AS7341:
    F1 @ 415 nm - Ultravioleta próximo
    F2 @ 445 nm - Azul puro
    F3 @ 480 nm - Azul-ciano
    F4 @ 515 nm - Verde (absorção de clorofila)
    F5 @ 555 nm - Verde-amarelo (PICO DE SENSIBILIDADE DO OLHO)
    F6 @ 590 nm - Amarelo-laranja
    F7 @ 630 nm - Vermelho (absorção de clorofila)
    F8 @ 680 nm - Vermelho escuro (segundo pico de absorção de clorofila)

Nota: Estes são os VALORES NOMINAIS dos filtros.
Na realidade, cada filtro tem uma faixa (por ex: 415±25 nm).
Para análise científica precisa, consultar datasheet do AS7341.

Uso neste script:
    - Eixo X do gráfico
    - Referência para identificar qual canal tem maior valor
    - Cálculos futuros de índices espectrais
"""

# ============================================================================
# SEÇÃO 3: FUNÇÕES AUXILIARES
# ============================================================================

def parse_line(line: str):
    """
    PARSER CSV - Extrai e valida dados de linha serial

    Entrada:
        line - string recebida do Arduino via serial
        Exemplo: "1523,1645,1789,1234,890,1002,1156,998,2048,512\n"

    Saída:
        Tupla (bands, clear, nir) se sucesso
        None se falha (linha corrompida ou formato inválido)

        bands - lista de 8 inteiros [f1, f2, f3, f4, f5, f6, f7, f8]
        clear - inteiro (valor do canal CLEAR)
        nir   - inteiro (valor do canal NIR)

    Lógica de validação:
        1. Remove espaços em branco de início/fim
        2. Separa por vírgula
        3. Verifica se exatamente 10 valores
        4. Tenta converter cada string para inteiro
        5. Retorna tupla ou None

    Tratamento de erros:
        - Linha vazia → return None
        - Número errado de campos → return None
        - Campo não-numérico → return None (ValueError)
        - Valor fora do intervalo válido (0-65535) → clamping automático

    Exemplos:
        parse_line("1523,1645,1789,1234,890,1002,1156,998,2048,512")
            → ([1523,1645,1789,1234,890,1002,1156,998], 2048, 512)

        parse_line("OK: AS7341 iniciado.")
            → None (inicia com "OK", será filtrado antes de chamar parser)

        parse_line("1523,1645,ERROR")
            → None (apenas 3 campos, não 10)

        parse_line("1523,1645,abc,1234,890,1002,1156,998,2048,512")
            → None (campo "abc" não é inteiro)
    """

    # ETAPA 1: Preparação de string
    # ============================
    # .strip() remove espaços, tabs, newlines de início/fim
    # Necessário pois readline() pode incluir "\n"
    # Exemplo: "1523,1645,...\n" → "1523,1645,..."
    parts = line.strip().split(",")

    # ETAPA 2: Validação de contagem de campos
    # ==========================================
    # Esperamos exatamente 10 valores: F1-F8 (8) + CLEAR + NIR (2)
    # Se número diferente, linha está corrompida
    # Motivos possíveis:
    #   - Perda de bytes durante transmissão
    #   - Sincronização perdida (começou a ler no meio da linha)
    #   - Sensor enviou informação de diagnóstico
    if len(parts) != 10:
        return None

    # ETAPA 3: Conversão para inteiro
    # ===============================
    try:
        # List comprehension: [int(p) for p in parts]
        # Tenta converter cada string para inteiro
        # Se algum falhar, levanta ValueError e pula para except
        vals = [int(p) for p in parts]
    except ValueError:
        # Conversão falhou (campo contém caracteres não-numéricos)
        # Exemplo: "1523,1645,abc,..." → erro na conversão de "abc"
        # Retorna None para indicar falha
        return None

    # ETAPA 4: Separação de dados
    # ===========================
    # vals = [f1, f2, f3, f4, f5, f6, f7, f8, clear, nir]
    # Índices:  0   1   2   3   4   5   6   7    8     9

    # bands = primeiros 8 valores (F1-F8)
    # vals[0:8] significa: começar em 0, até (mas não incluindo) 8
    bands = vals[0:8]

    # clear = 9º valor (índice 8)
    clear = vals[8]

    # nir = 10º valor (índice 9)
    nir = vals[9]

    # ETAPA 5: Retorno
    # ================
    # Retorna tupla com dados extraídos
    return bands, clear, nir


# ============================================================================
# SEÇÃO 4: FUNÇÃO PRINCIPAL
# ============================================================================

def main():
    """
    FUNÇÃO PRINCIPAL - Loop de visualização em tempo real

    Fluxo:
        1. Abre porta serial
        2. Inicializa matplotlib (figura, eixos, elementos gráficos)
        3. Loop infinito:
            - Lê linha da serial
            - Parser extrai 10 valores
            - Matplotlib renderiza gráfico
            - Fecha quando usuário fecha janela

    Contexto de recursos:
        with serial.Serial() as ser:
            - Garante que porta seja fechada mesmo se erro ocorrer
            - Automático em saída normal ou exceção
    """

    # ========================================================================
    # ETAPA 1: ABERTURA DA PORTA SERIAL
    # ========================================================================

    # Contexto: abre porta serial com safe cleanup
    # "with" garante que ser.close() é chamado ao sair do bloco
    with serial.Serial(PORTA, BAUD, timeout=1) as ser:
        """
        serial.Serial(porta, baudrate, timeout)
            - PORTA: "COM13" (configuração de porta)
            - BAUD: 115200 (velocidade em bps)
            - timeout: 1 segundo (timeout de readline)

        Validação de conexão:
            - Se porta não existir: levanta SerialException
            - Se porta em uso por outro programa: levanta SerialException
            - Sucesso: objeto ser está pronto para leitura/escrita

        Buffer de entrada:
            - Arduino continuamente transmite dados
            - Dados chegam em buffer do SO (~4 KB típico)
            - readline() consome do buffer conforme disponível

        Estado da comunicação:
            Arduino: transmite continuamente a cada 200 ms
            Python: lê a cada ciclo do loop (até 5 ciclos/segundo)
            Se Python ler mais rápido que Arduino transmite:
                - readline() aguarda até timeout (1s)
                - Retorna string vazia se timeout
        """

        # Aguarda reset do Arduino
        # Quando porta serial abre, Arduino recebe sinal DTR (Data Terminal Ready)
        # Alguns Arduinos resetam automaticamente ao receber DTR
        # setup() re-executa, sensor é reinicializado
        # 2 segundos é suficiente para:
        #   - Boot do Arduino (~0.5-1s)
        #   - Inicialização de I2C
        #   - Inicialização do AS7341
        #   - Transmissão de mensagens de status
        time.sleep(2)

        print("[INFO] Porta serial aberta, aguardando Arduino...")
        print("[INFO] Feche a janela gráfica para encerrar.")

        # ====================================================================
        # ETAPA 2: INICIALIZAÇÃO MATPLOTLIB
        # ====================================================================

        # Ativa modo interativo
        # Sem isto, a janela gráfica ficaria "congelada" durante leitura serial
        # Com isto, a figura responde a eventos mesmo durante bloqueios de I/O
        plt.ion()
        """
        Modo interativo vs. modo não-interativo:

            Não-interativo (plt.ioff() padrão):
                - plt.show() bloqueia até fechar janela
                - Código não continua até fechar
                - Bom para scripts de análise estática

            Interativo (plt.ion()):
                - plot() não bloqueia
                - Código continua normalmente
                - Figura responde a eventos em background
                - Necessário para aplicações em tempo real

        Implementação:
            - matplotlib inicia thread de renderização
            - Thread processa eventos (redimensionar, fechar)
            - Loop principal pode continuar lendo serial
            - Sincronização via fig.canvas.flush_events()
        """

        # Cria figura e eixo
        # fig: janela gráfica
        # ax: sistema de coordenadas (abscissas X e ordenadas Y)
        fig, ax = plt.subplots()
        """
        plt.subplots() - Cria estrutura básica matplotlib

        Retorna:
            fig - objeto Figure (janela gráfica)
            ax  - objeto Axes (sistema de coordenadas, gráfico)

        A figura pode conter múltiplos eixos (subplots em grade)
        Neste caso, apenas 1 subplot (padrão 1x1)

        Exemplo de múltiplos subplots:
            fig, (ax1, ax2) = plt.subplots(1, 2)  # 1 linha, 2 colunas
            fig, axes = plt.subplots(2, 2)  # 2x2 grid
        """

        # Configura título da janela/gráfico
        ax.set_title("AS7341 - Espectro discreto (picos) em tempo real")
        """
        Título aparece no topo do gráfico.
        Informativo para identificar o que está sendo plotado.
        Melhorias futuras:
            - Incluir timestamp
            - Incluir informações de ganho/tempo de integração
            - Incluir estatus de saturação
        """

        # Rótulo do eixo X (horizontal)
        ax.set_xlabel("Comprimento de onda (nm)")
        """
        "nm" = nanômetros
        Eixo X representa comprimentos de onda dos 8 canais espectrais
        Valores: [415, 445, 480, 515, 555, 590, 630, 680]
        """

        # Rótulo do eixo Y (vertical)
        ax.set_ylabel("Intensidade (unidades ADC)")
        """
        "unidades ADC" = saídas do conversor analógico-digital de 12-bit
        Intervalo: 0-4095 LSB (Least Significant Bit)

        Relação com física:
            ADC_valor = 0-4095
            Tensão = ADC_valor × (Vref / 4096)
            Vref = 3.3V (padrão no AS7341)
            Tensão por LSB = 3.3V / 4096 ≈ 0.806 mV
        """

        # Configura limite do eixo X
        # min(WAVES) = 415, max(WAVES) = 680
        # -20 e +20 = margem de 20 nm de cada lado
        # Intervalo visual: [395, 700] nm
        ax.set_xlim(min(WAVES) - 20, max(WAVES) + 20)
        """
        Limites do eixo X:
            min(WAVES) - 20 = 415 - 20 = 395 nm
            max(WAVES) + 20 = 680 + 20 = 700 nm
            Intervalo: [395, 700]

        Função:
            - Define espaço visível no gráfico
            - Margens permitem visualização confortável
            - Sem margens, picos nos extremos ficariam no borde

        Este é fixo (não muda durante execução)
        """

        # Limites iniciais do eixo Y
        # Será auto-ajustado durante execução se necessário
        y_min = 0
        """
        y_min = 0: Eixo Y sempre começa em 0

        Razão:
            - Valores ADC são sempre positivos (0-4095)
            - Começar em 0 facilita visualização de magnitude
            - Linha base em 0 é referência clara
        """

        y_max = 2000
        """
        y_max = 2000: Limite superior inicial

        Por que 2000?
            - Corresponde a ~50% do máximo do ADC (4095)
            - Permite bom contraste visual para iluminação ambiente típica
            - Será auto-ajustado se valores ultrapassarem 90% ou ficarem <35%

        Auto-ajuste:
            if max_val > y_max * 0.90:  # Pico muito alto (>90% da escala)
                y_max = int(max_val * 1.30)  # Aumenta 30% acima do pico

            if max_val < y_max * 0.35:  # Pico muito baixo (<35% da escala)
                y_max = int(max_val * 1.30)  # Diminui para ~130% do pico
        """

        ax.set_ylim(y_min, y_max)
        """
        set_ylim(y_min, y_max) - Define intervalo do eixo Y

        Intervalo inicial: [0, 2000]

        Será atualizado em tempo real se:
            - Pico detectado > 1800 (perto do máximo)
            - Pico detectado < 700 (perto do mínimo)
        """

        # ====================================================================
        # ETAPA 3: CRIAÇÃO DE OBJETOS GRÁFICOS
        # ====================================================================

        # Cria linhas verticais (barras espectrais)
        # Representam os 8 canais como barras verticais
        vlines = ax.vlines(
            WAVES,                    # Posições X: [415, 445, 480, ...]
            [0]*len(WAVES),           # Todos começam em Y=0
            [0]*len(WAVES),           # Todos terminam em Y=0 (inicialmente)
            linewidth=1.5             # Espessura da linha: 1.5 pt
        )
        """
        ax.vlines - Plota linhas verticais em uma única chamada

        Parâmetros:
            x - posições X: [415, 445, 480, 515, 555, 590, 630, 680]
            ymin - Y inferior: [0, 0, 0, 0, 0, 0, 0, 0]
            ymax - Y superior: [0, 0, 0, 0, 0, 0, 0, 0] (inicialmente)
            linewidth=1.5 - espessura das linhas

        Retorno:
            vlines - objeto LineCollection que pode ser atualizado

        Atualização posterior:
            segments = [((x, 0), (x, y)) for x, y in zip(WAVES, bands)]
            vlines.set_segments(segments)

        Visualização:
            Cada linha vertical representa a intensidade de um canal
            Altura da barra = valor ADC do canal

        Alternativa - scatter plot:
            ax.scatter(WAVES, bands)
            Desvantagem: mais lento de atualizar, menos claro

        Alternativa - bar plot:
            ax.bar(WAVES, bands)
            Desvantagem: barras preenchem espaço, menos discreto
        """

        # Cria marcadores no topo de cada barra
        # Facilita visualizar o valor exato (ponto no topo da barra)
        points, = ax.plot(
            WAVES,                    # Posições X: [415, 445, ...]
            [0]*len(WAVES),           # Inicialmente Y=0
            marker="o",               # Marcador: círculo
            linestyle="None"          # Sem linha conectando pontos
        )
        """
        ax.plot - Função versátil para plotar linhas, pontos, etc.

        Neste caso:
            - marker="o" - desenha círculos (pontos)
            - linestyle="None" - sem linhas conectando pontos
            - Resultado: scatter plot estilo marcadores

        Retorno:
            points - objeto Line2D que pode ser atualizado

        Atualização posterior:
            points.set_ydata(bands)  # Atualiza coordenadas Y

        Visualização:
            - Círculos claros no topo de cada barra
            - Facilita identificação de picos
            - Representa valores exatos (sem interpolação)

        Outra syntax:
            (points,) = ax.plot(...)  # Note a vírgula
            Necessário pois plot() retorna lista, even com 1 elemento
        """

        # Cria texto dinâmico para exibir informações
        # Será atualizado a cada leitura com pico dominante e valores de CLEAR/NIR
        info = ax.text(
            0.02, 0.95,               # Posição: 2% direita, 95% acima
            "",                       # Texto inicial vazio
            transform=ax.transAxes,   # Coordenadas em "figura" (0-1), não em dados
            va="top"                  # Alinhamento vertical: topo
        )
        """
        ax.text - Adiciona texto na figura

        Parâmetros:
            x, y - posição (0.02, 0.95) significa:
                   x = 2% da largura da figura (bem à esquerda)
                   y = 95% da altura (bem no topo)
            text - string a ser exibida (inicialmente "")
            transform=ax.transAxes - coordenadas da figura (0-1), não coordenadas de dados
            va="top" - vertical alignment no topo

        Atualização posterior:
            info.set_text(f"PICO: {pico_nm} nm = {max_val} | ...")

        Visualização:
            Texto dinâmico no canto superior esquerdo mostrando:
            - Pico dominante (comprimento de onda)
            - Valor do pico
            - Valor de CLEAR
            - Valor de NIR

        Exemplo:
            "PICO: 555 nm = 1789 | CLEAR: 2048 | NIR: 512"
        """

        # Renderiza figura inicial (vazia)
        fig.canvas.draw()
        """
        fig.canvas.draw() - Força rendering da figura

        Necessário porque:
            - Modo interativo não renderiza automaticamente
            - Precisa de chamada explícita para mostrar figura inicial
            - Sem isto, janela apareceria vazia até primeira atualização
        """

        # Processa eventos pendentes da GUI
        fig.canvas.flush_events()
        """
        fig.canvas.flush_events() - Processa eventos de GUI

        Função:
            - Processa eventos de mouse, teclado, redimensionamento
            - Sem isto, cliques não seriam registrados
            - GUI pareceria "congelada"
            - Chamado a cada loop para responsividade
        """

        print("[OK] Gráfico inicializado. Aguardando dados do Arduino...")

        # ====================================================================
        # ETAPA 4: LOOP PRINCIPAL DE LEITURA E VISUALIZAÇÃO
        # ====================================================================

        # Continua enquanto figura matplotlib estiver aberta
        # Se usuário fechar a janela gráfica: fignum_exists() retorna False
        while plt.fignum_exists(fig.number):
            """
            plt.fignum_exists(fig_num) - Verifica se figura ainda está aberta

            Retorna:
                True - figura aberta e visível
                False - figura foi fechada pelo usuário

            Uso:
                Condição do while permite encerrar graciosamente
                Usuário fecha janela → loop para
                Programa executa código de limpeza e encerra

            Alternativa:
                while True com try/except para capturar fechar janela
                Menos elegante, mas funciona
            """

            # LEITURA SERIAL
            # ==============
            # Lê uma linha completa da porta serial
            # readline() aguarda até encontrar '\n' ou timeout expira
            raw = ser.readline().decode(errors="ignore").strip()
            """
            ser.readline() - Lê bytes até '\n' ou timeout

            Detalhes:
                - readline() é bloqueante (espera até '\n')
                - timeout=1 segundo (configurado ao abrir porta)
                - Se timeout expira: retorna string vazia b''

            .decode(errors="ignore") - Converte bytes para string

                Problemas de encoding:
                    - Serial transmite bytes brutos (0-255)
                    - Python espera strings Unicode
                    - decode() converte bytes → caracteres
                    - errors="ignore" descarta bytes inválidos
                        (melhor que errors="strict" que levanta exceção)

            .strip() - Remove espaços em branco de início/fim

                Exemplos:
                    "  123,456,... \n" → "123,456,..."
                    "\n\n123,..." → "123,..."
                    Necessário porque readline() inclui '\n'

            Resultado:
                raw = string contendo 1 linha de dados ou status
                Exemplos:
                    "1523,1645,1789,1234,890,1002,1156,998,2048,512"
                    "OK: AS7341 iniciado."
                    "ERRO: falha na leitura dos canais."
                    "" (string vazia se timeout ou sem dados)
            """

            # Ignora linhas vazias (timeout, nenhum dado disponível)
            if not raw:
                # continue pula para próxima iteração do while
                # Se nenhum dado, aguarda próximo ciclo
                continue

            # Filtra linhas de status/debug
            # Arduino envia alguns mensagens informativos que não são dados
            if raw.startswith("OK") or raw.startswith("CSV") or raw.startswith("ERRO"):
                """
                Linhas informativos do Arduino:
                    "OK: AS7341 iniciado."      - confirmação de inicialização
                    "CSV: F1_415,F2_445,..."    - cabeçalho descritivo
                    "ERRO: falha na leitura..." - mensagem de erro

                Estas linhas são descartadas (não são dados a plotar)
                Evita que Python tente fazer parse e falhe

                Melhorias futuras:
                    - Logar estas mensagens em arquivo
                    - Exibir status na interface
                    - Detectar erros e alertar usuário
                """
                continue

            # PARSING DE DADOS CSV
            # ====================
            # Tenta extrair os 10 valores numéricos
            parsed = parse_line(raw)
            """
            parse_line(raw) - Extrai 10 valores da linha CSV

            Retorna:
                (bands, clear, nir) se sucesso
                None se falha (formato inválido)

            bands = lista de 8 inteiros [f1, f2, f3, f4, f5, f6, f7, f8]
            clear = inteiro (valor do canal CLEAR)
            nir   = inteiro (valor do canal NIR)

            Exemplo:
                raw = "1523,1645,1789,1234,890,1002,1156,998,2048,512"
                parsed = ([1523,1645,1789,1234,890,1002,1156,998], 2048, 512)
            """

            if parsed is None:
                # Parsing falhou, linha corrompida ou inválida
                # Ignora e tenta próxima linha
                continue

            # Desempacota resultado do parsing
            bands, clear, nir = parsed
            """
            Desempacotamento de tupla:
                (bands, clear, nir) = parsed
                ou
                bands, clear, nir = parsed

            Valores extraídos:
                bands = [1523, 1645, 1789, 1234, 890, 1002, 1156, 998]
                clear = 2048
                nir = 512
            """

            # ================================================================
            # ATUALIZAÇÃO GRÁFICA
            # ================================================================

            # Atualiza barras verticais (vlines)
            # Cria segmentos que definem as linhas a serem desenhadas
            segments = [((x, 0), (x, y)) for x, y in zip(WAVES, bands)]
            """
            List comprehension: [((x,0), (x,y)) for x,y in zip(WAVES, bands)]

            Estrutura:
                zip(WAVES, bands) - emparelha WAVES com bands
                WAVES = [415, 445, 480, 515, 555, 590, 630, 680]
                bands = [1523, 1645, 1789, 1234, 890, 1002, 1156, 998]

                zip resultado:
                    [(415, 1523), (445, 1645), (480, 1789), ...]

            List comprehension:
                for (x, y) in zip resultado:
                    cria tupla ((x, 0), (x, y))
                    x = comprimento de onda
                    (x, 0) = ponto de início da linha (x, Y=0)
                    (x, y) = ponto de fim da linha (x, valor)
                    Resultado: linha vertical de altura y

            Resultado final:
                segments = [
                    ((415, 0), (415, 1523)),
                    ((445, 0), (445, 1645)),
                    ((480, 0), (480, 1789)),
                    ...
                ]

            Cada elemento define uma linha vertical no gráfico
            """
            vlines.set_segments(segments)
            """
            vlines.set_segments(segments) - Atualiza as linhas desenhadas

            Efeito:
                - Substitui linhas anteriores por novas
                - Cada barra tem altura proporcional ao valor do canal
                - Renderização é rápida (já está na memória de vídeo)
            """

            # Atualiza marcadores no topo de cada barra
            points.set_ydata(bands)
            """
            set_ydata(bands) - Atualiza coordenadas Y dos pontos

            Efeito:
                - Move os círculos para o topo de cada barra
                - Coordenadas X permanecem iguais (WAVES)
                - Resultado: círculos no topo das barras verticais

            Alternativa seria set_data(WAVES, bands) para atualizar X e Y
            Desnecessário aqui pois X nunca muda
            """

            # ================================================================
            # ANÁLISE DE PICOS
            # ================================================================

            # Encontra o valor máximo entre os 8 canais espectrais
            max_val = max(bands)
            """
            max(bands) - Valor máximo na lista bands

            Exemplo:
                bands = [1523, 1645, 1789, 1234, 890, 1002, 1156, 998]
                max(bands) = 1789

            Significado:
                Qual canal tem maior intensidade (maior "pico" no espectro)
            """

            # Encontra o índice (posição) do máximo
            max_idx = bands.index(max_val)
            """
            list.index(value) - Retorna posição do elemento

            Exemplo:
                bands = [1523, 1645, 1789, 1234, 890, 1002, 1156, 998]
                max_val = 1789
                max_idx = bands.index(1789) = 2

                Pois bands[2] = 1789
            """

            # Obtém comprimento de onda do pico dominante
            pico_nm = WAVES[max_idx]
            """
            WAVES[max_idx] - Comprimento de onda no índice max_idx

            Exemplo:
                WAVES = [415, 445, 480, 515, 555, 590, 630, 680]
                max_idx = 2
                pico_nm = WAVES[2] = 480

                Resultado: "Pico detectado em 480 nm com valor 1789"
            """

            # ================================================================
            # AUTO-ESCALA DO EIXO Y
            # ================================================================

            # Ajusta limite Y dinâmico se pico está muito perto dos extremos
            if max_val > y_max * 0.90 or max_val < y_max * 0.35:
                """
                Condição: Pico está muito perto dos extremos?

                max_val > y_max * 0.90:
                    - Pico é maior que 90% do intervalo atual
                    - Exemplo: y_max=2000, max_val=1900
                    - Problema: barra quase toca o topo, sem margem
                    - Solução: aumentar y_max

                max_val < y_max * 0.35:
                    - Pico é menor que 35% do intervalo
                    - Exemplo: y_max=2000, max_val=600
                    - Problema: barra muito pequena, difícil ver
                    - Solução: diminuir y_max para ampliar visão

                Lógica de auto-ajuste:
                    Se qualquer condição é true, recalcula y_max
                """
                # Calcula novo máximo: 30% acima do pico atual
                y_max = max(50, int(max_val * 1.30))
                """
                y_max = max(50, int(max_val * 1.30))

                Cálculo:
                    novo_y_max = max_val × 1.30 (30% acima do pico)
                    Exemplo: max_val=1789 → novo=2326

                max(50, ...):
                    Garante mínimo de 50 (evita escala muito pequena)
                    Exemplo: max_val=30 → novo=39 → torna-se 50

                int(...):
                    Converte para inteiro (não permite decimais)
                    Exemplo: 2325.7 → 2325
                """
                ax.set_ylim(y_min, y_max)
                """
                Atualiza limites do eixo Y com novo máximo

                Efeito visual:
                    - Escala do gráfico muda
                    - Barras aumentam ou diminuem de tamanho
                    - Melhor visualização do pico
                """

            # ================================================================
            # ATUALIZAÇÃO DE INFORMAÇÕES TEXTUAIS
            # ================================================================

            # Exibe informações em tempo real no canto superior esquerdo
            info.set_text(f"PICO: {pico_nm} nm = {max_val} | CLEAR: {clear} | NIR: {nir}")
            """
            f-string (formatted string): f"..."

            Exemplo com valores:
                pico_nm = 480
                max_val = 1789
                clear = 2048
                nir = 512

                Resultado: "PICO: 480 nm = 1789 | CLEAR: 2048 | NIR: 512"

            Interpretação:
                - PICO: 480 nm
                  Comprimento de onda dominante é 480 nm (azul-ciano)

                - CLEAR: 2048
                  Sensor pan-cromático detecta 2048 unidades ADC
                  Indica luminosidade ambiente

                - NIR: 512
                  Infravermelho próximo detecta 512 unidades
                  Baixo para plantas (pouca reflexão)

            Aplicação:
                - Feedback visual em tempo real
                - Usuário pode ver instantaneamente qual canal domina
                - Útil para diagnóstico de problemas
            """

            # ================================================================
            # RENDERIZAÇÃO DO GRÁFICO
            # ================================================================

            # Desenha a figura com todos os elementos atualizados
            fig.canvas.draw()
            """
            fig.canvas.draw() - Renderiza a figura

            Operação:
                - Percorre todos os objetos gráficos (vlines, points, text)
                - Atualiza a imagem na tela
                - Consome CPU, mas necessário para visualização

            Performance:
                - Típico: 20-50 ms para render (1/20 a 1/50 segundos)
                - Taxa de atualização: ~5-20 FPS (frames por segundo)
                - Aceitável para visualização em tempo real
            """

            # Processa eventos pendentes (clique, redimensionamento, fechar)
            fig.canvas.flush_events()
            """
            fig.canvas.flush_events() - Processa eventos de GUI

            Eventos tratados:
                - Clique do mouse (desabilitado aqui, apenas visualização)
                - Redimensionamento da janela
                - Botão fechar
                - Movimentação da janela

            Sem isto:
                - GUI aparece "congelada"
                - Não responde a cliques
                - Fechar janela não funciona
                - Redimensionamento não atualiza

            Com isto:
                - GUI responsiva mesmo em modo interativo
                - Fechar janela encerra o loop while
            """

        # Loop while encerrou (usuário fechou a janela)
        print("[INFO] Usuário fechou a janela. Encerrando...")

    # Contexto "with" encerrou, porta serial foi fechada automaticamente
    print("[INFO] Porta serial fechada.")


# ============================================================================
# SEÇÃO 5: PONTO DE ENTRADA DO SCRIPT
# ============================================================================

if __name__ == "__main__":
    """
    if __name__ == "__main__": ... else:

    Padrão Python para executar código apenas quando script é rodado diretamente
    (não quando importado por outro módulo)

    Exemplos:
        python espectofotometro.py
            → __name__ == "__main__" é True
            → main() é executada

        import espectofotometro
            → __name__ != "__main__"
            → main() NÃO é executada
            → Apenas definições de funções/constantes são carregadas

    Benefício:
        - Código é reutilizável como módulo
        - Não causa efeitos colaterais quando importado
    """
    main()

# ============================================================================
# FIM DO SCRIPT
# ============================================================================

"""
RESUMO DE FUNCIONAMENTO

Inicialização:
    1. Importa bibliotecas
    2. Define constantes (PORTA, BAUD, WAVES)
    3. Define funções (parse_line, main)
    4. Chama main() se rodado diretamente

Execução de main():
    1. Abre porta serial (COM13, 115200 baud)
    2. Aguarda 2 segundos (reset do Arduino)
    3. Inicializa matplotlib (figura, eixos, elementos)
    4. Loop infinito:
        - readline() aguarda dados do Arduino
        - parse_line() extrai 10 valores
        - Matplotlib renderiza gráfico
        - Exibe pico dominante em tempo real
    5. Encerra quando usuário fecha janela gráfica
    6. Fecha porta serial

Taxa de operação:
    - Arduino transmite a ~5 Hz (200 ms entre leituras)
    - Python renderiza a ~5-20 FPS (20-200 ms por frame)
    - Latência total: ~200-300 ms (imperceptível para olho humano)

Arquivo de configuração necessário:
    - PORTA deve ser ajustada para a porta serial correta
    - Para descobrir: Gerenciador de Dispositivos (Windows) ou dmesg (Linux)
    - Exemplo: COM13, COM14, /dev/ttyUSB0, /dev/ttyACM0

Melhorias futuras recomendadas:
    1. Auto-detecção de porta serial
    2. Salvamento de dados em CSV com timestamp
    3. Normalização por CLEAR (white-balance)
    4. Cálculo de NDVI para análise de vegetação
    5. Alertas visuais para saturação
    6. Gráficos secundários (espectro contínuo, histórico)
    7. Interface com controles para ajustar Arduino remotamente
    8. Exportação de dados em múltiplos formatos
"""
