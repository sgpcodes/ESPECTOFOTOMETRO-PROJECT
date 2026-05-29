/**
 * ============================================================================
 * PROJETO ESPECTOFOTÔMETRO COM SENSOR AS7341
 * ============================================================================
 *
 * Descrição:
 *   Firmware para Arduino UNO que lê dados de um sensor espectral AS7341
 *   via protocolo I2C e transmite via Serial para visualização em Python.
 *
 * Hardware:
 *   - Arduino UNO (ATmega328P)
 *   - Sensor AMS AS7341 (11 canais espectrais, 415-945 nm)
 *   - I2C: SDA=A4 (pino 18), SCL=A5 (pino 19)
 *   - Serial: RX=0, TX=1 (115200 baud)
 *
 * Funcionamento:
 *   1. Inicializa sensor AS7341 via I2C
 *   2. Configura parâmetros de leitura (ATIME, ASTEP, GAIN)
 *   3. Loop contínuo: lê 10 canais → monta CSV → transmite Serial
 *   4. Taxa de atualização: ~5 Hz (200ms entre leituras)
 *
 * Saída Serial (exemplo):
 *   Inicialização:
 *     OK: AS7341 iniciado.
 *     CSV: F1_415,F2_445,F3_480,F4_515,F5_555,F6_590,F7_630,F8_680,CLEAR,NIR
 *
 *   Leitura contínua:
 *     1523,1645,1789,1234,890,1002,1156,998,2048,512
 *     1524,1646,1790,1235,891,1003,1157,999,2049,513
 *     ...
 *
 * Limitações Atuais:
 *   - Sem detecção de saturação
 *   - Sem auto-ajuste de ganho
 *   - Sem calibração ou compensação térmica
 *   - Sem suavização de dados
 *   - Sem comunicação bidirecional
 *   - Não acessa canal 11 (flicker detection)
 *
 * Melhorias Propostas:
 *   1. Detectar saturação (se valor = 4095)
 *   2. Auto-ajustar GAIN baseado em CLEAR
 *   3. Aceitar comandos via Serial (ajuste remoto de parâmetros)
 *   4. Suavizar dados (média móvel)
 *   5. Adicionar timestamps
 *
 * ============================================================================
 */

// ============================================================================
// SEÇÃO 1: BIBLIOTECAS E INCLUDES
// ============================================================================

/**
 * Wire.h - Biblioteca de comunicação I2C do Arduino
 *
 * Funções principais:
 *   Wire.begin()        - Inicializa barramento I2C como MASTER
 *   Wire.beginTransmission(addr)  - Inicia transmissão para escravo
 *   Wire.write(data)    - Escreve bytes no barramento
 *   Wire.endTransmission()        - Finaliza transmissão
 *   Wire.requestFrom(addr, qty)   - Lê bytes de escravo
 *   Wire.read()         - Lê um byte recebido
 *
 * Topologia I2C no Arduino UNO:
 *   SDA (Serial Data)   - Pino A4 (pino 18)
 *   SCL (Serial Clock)  - Pino A5 (pino 19)
 *   Velocidade padrão: 100 kHz (até 400 kHz ou 1 MHz)
 *   Protocolo: Two-Wire, open-drain outputs (requer pull-ups de 4.7 kΩ)
 */
#include <Wire.h>

/**
 * Adafruit_AS7341.h - Driver proprietário para sensor AS7341
 *
 * Implementa:
 *   - Detecção e inicialização do sensor (endereço 0x39)
 *   - Controle de registradores de configuração
 *   - Leitura de 10 canais espectrais (F1-F8, CLEAR, NIR)
 *   - Funções de configuração:
 *     * setATIME(valor) - tempo de integração
 *     * setASTEP(valor) - passo de integração adicional
 *     * setGain(ganho)  - amplificação do sinal
 *   - Funções de leitura:
 *     * readAllChannels() - lê todos os canais
 *     * getChannel(canal) - extrai valor de um canal específico
 *
 * Endereço I2C: 0x39 (padrão, podem variar com ponte de seleção)
 *
 * Sequência interna de readAllChannels():
 *   1. Envia comando I2C: "iniciar medição"
 *   2. Aguarda tempo de integração (ATIME_ms)
 *   3. Verifica status (se conversão terminou)
 *   4. Lê 20 bytes de registradores de dados (2 bytes por canal)
 *   5. Armazena valores internamente
 */
#include "Adafruit_AS7341.h"

// ============================================================================
// SEÇÃO 2: INSTANCIAÇÃO DO SENSOR
// ============================================================================

/**
 * Adafruit_AS7341 as7341
 *
 * Cria um objeto que representa o sensor físico.
 * Este objeto armazena:
 *   - Valores lidos dos canais (cache local)
 *   - Configuração atual do sensor
 *   - Parâmetros de ATIME, ASTEP, GAIN
 *
 * Escopo: Global, disponível em setup() e loop()
 */
Adafruit_AS7341 as7341;

// ============================================================================
// SEÇÃO 3: FUNÇÃO setup() - EXECUTA UMA ÚNICA VEZ NA INICIALIZAÇÃO
// ============================================================================

void setup() {
  /**
   * FASE 1: INICIALIZAÇÃO SERIAL
   * =============================
   *
   * Serial.begin(115200)
   *   - Configura comunicação Serial UART com taxa de 115200 baud
   *   - 115200 bps = 115,200 bits por segundo = ~14,400 bytes/segundo
   *   - Esta taxa oferece largura de banda suficiente para transmitir
   *     1 linha CSV (~50 bytes) a cada 200ms
   *   - Modo: 8 bits de dados, 1 bit de paridade, 1 bit de parada
   *
   * Tempo de boot esperado:
   *   - Leonardo/Micro com bootloader: ~1-2 segundos
   *   - Arduino UNO com bootloader: ~0.5-1 segundo
   *
   * Buffer de transmissão: 64 bytes (suficiente para 1 linha CSV)
   */
  Serial.begin(115200);

  /**
   * while (!Serial)
   *   - Aguarda porta serial estar pronta
   *   - Necessário em Arduino Leonardo, Micro, Due
   *   - Melhora compatibilidade com diferentes placas
   *   - delay(10) = aguarda 10ms entre verificações
   *   - Sem este loop, dados transmitidos durante boot podem ser perdidos
   */
  while (!Serial) {
    delay(10);
  }

  /**
   * FASE 2: INICIALIZAÇÃO DO BARRAMENTO I2C
   * ========================================
   *
   * Wire.begin()
   *   - Ativa barramento I2C no modo MASTER
   *   - Arduino UNO especificamente:
   *     SDA (Serial Data)   = A4 (pino 18)
   *     SCL (Serial Clock)  = A5 (pino 19)
   *   - Frequência: 100 kHz (padrão)
   *   - Ativa pull-ups internos de ~30 kΩ (fracas)
   *   - Recomendado: Pull-ups externos de 4.7 kΩ para melhor performance
   *
   * Topologia física no Arduino UNO:
   *   Arduino SDA (A4) ----[4.7k Ω]---- VCC (5V)
   *              |
   *              +--- AS7341 SDA
   *
   *   Arduino SCL (A5) ----[4.7k Ω]---- VCC (5V)
   *              |
   *              +--- AS7341 SCL
   *
   * OBS: AS7341 é um dispositivo de 3.3V, não 5V!
   *      - Usar módulo level-shifter ou tensor divisor se alimentado por 5V
   *      - Ou alimentar com 3.3V do Arduino (limitado a ~50mA)
   */
  Wire.begin();

  /**
   * FASE 3: DETECÇÃO E INICIALIZAÇÃO DO SENSOR AS7341
   * ==================================================
   *
   * as7341.begin()
   *   - Procura sensor no endereço I2C 0x39 (endereço padrão)
   *   - Sequência interna:
   *     1. Envia byte de START condition (padrão I2C)
   *     2. Transmite endereço 0x39 + bit READ
   *     3. Aguarda ACK (acknowledgment) do escravo
   *     4. Se receber ACK: sensor encontrado, retorna true
   *     5. Se timeout/NACK: sensor não encontrado, retorna false
   *   - Se true: carrega valores de ID e configuração padrão
   *   - Se false: sensor não detectado ou endereço diferente
   *
   * Possíveis motivos de falha:
   *   1. Sensor não conectado fisicamente
   *   2. Fios SDA/SCL invertidos ou desconectados
   *   3. Fio VCC (alimentação) não conectado
   *   4. Fio GND (terra) não conectado ou solto
   *   5. Endereço I2C diferente (ponte de seleção no sensor alterada)
   *   6. Tensão incompatível (5V em entrada 3.3V)
   *   7. Problema de pull-ups ausentes ou valores errados
   *   8. Arduino COM port incorrect ou bootloader corrompido
   */
  if (!as7341.begin()) {
    /**
     * TRATAMENTO DE ERRO: Sensor não encontrado
     *
     * Mensagem de diagnóstico:
     *   "ERRO: AS7341 nao encontrado (I2C 0x39). Verifique SDA/SCL/VIN/GND."
     *
     * Esta mensagem oferece dicas de verificação:
     *   - Verificar conexões I2C (SDA, SCL)
     *   - Verificar alimentação (VIN, GND)
     *
     * Ação: Loop infinito
     *   - Programa trava neste ponto
     *   - LED de status pode piscar (opcional, não implementado)
     *   - Usuário deve diagnosticar o problema de hardware
     *
     * Diagnóstico sugerido:
     *   1. Verificar voltagem em GND do Arduino vs AS7341
     *   2. Medir voltagem em VCC do AS7341 (deve ser 3.3V)
     *   3. Medir continuidade de SDA com multímetro
     *   4. Medir continuidade de SCL com multímetro
     *   5. Usar I2C scanner para detectar outros dispositivos
     */
    Serial.println("ERRO: AS7341 nao encontrado (I2C 0x39). Verifique SDA/SCL/VIN/GND.");

    /**
     * while (1) com delay(1000)
     *   - Loop infinito que nunca retorna
     *   - delay(1000) = aguarda 1 segundo entre iterações
     *   - Luz LED pode piscar a 1 Hz (opcional)
     *   - Programa fica "travado" esperando ação do usuário
     */
    while (1) {
      delay(1000);
    }
  }

  /**
   * FASE 4: CONFIGURAÇÃO DO SENSOR
   * ==============================
   *
   * Se sensor foi encontrado com sucesso, agora configuramos seus parâmetros.
   * Os parâmetros de configuração afetam sensibilidade, velocidade e qualidade
   * da medição. Valores atuais são "bom ponto de partida" para iluminação
   * ambiente típica.
   */

  /**
   * as7341.setATIME(100)
   *
   * Define o TEMPO DE INTEGRAÇÃO do ADC
   *
   * ATIME = 100 significa:
   *   Tempo de integração = (ATIME + 1) × 2.78 ms
   *   T = 101 × 2.78 ms = 280.78 ms ≈ 281 ms
   *
   * O que isto significa fisicamente:
   *   - ADC irá integrar (acumular) fotocorrente por 281 ms
   *   - Quanto maior ATIME, mais tempo para integrar, mais fotóns detectados
   *   - Aumentar ATIME = aumenta sensibilidade (~√T)
   *   - Diminuir ATIME = diminui sensibilidade, mas resposta mais rápida
   *
   * Efeitos de ATIME:
   *   Valor | Tempo (ms) | Sensibilidade | Uso
   *   -----|-----------|---------------|--------------------------------
   *    10  | ~30 ms    | Muito baixa   | Luz muito brilhante
   *    50  | ~140 ms   | Baixa         | Iluminação brilhante
   *   100  | ~280 ms   | Média         | Iluminação ambiente típica
   *   200  | ~560 ms   | Alta          | Iluminação fraca/crepúsculo
   *   255  | ~708 ms   | Máxima        | Noite/pouca luz
   *
   * Trade-offs:
   *   - ATIME alto: melhor SNR, mas leitura lenta e taxa de aquisição baixa
   *   - ATIME baixo: resposta rápida, mas ruído aumenta
   *
   * Recomendação para este projeto:
   *   - ATIME=100 é bom equilíbrio para iluminação ambiente
   *   - Para aplicações externas (agricultura), aumentar para 150-200
   *   - Para ambientes internos brilhantes, reduzir para 50-75
   */
  as7341.setATIME(100);

  /**
   * as7341.setASTEP(999)
   *
   * Define o PASSO DE INTEGRAÇÃO ADICIONAL
   *
   * ASTEP = 999 significa:
   *   Tempo adicional = (ASTEP + 1) × 2.78 μs (MICRO segundos!)
   *   T_adicional = 1000 × 2.78 μs = 2.78 ms
   *
   * Tempo total de integração:
   *   T_total = (ATIME_ms) + (ASTEP_μs) = 281 ms + 2.78 ms ≈ 284 ms
   *
   * Notar que ASTEP é em MICROSEGUNDOS, muito menor que ATIME (MILISEGUNDOS)
   *
   * ASTEP oferece ajuste fino:
   *   - ATIME oferece incrementos de ~2.78 ms
   *   - ASTEP oferece incrementos de ~2.78 μs (1000x mais fino)
   *   - Permite calibração precisa do tempo de integração
   *
   * Efeito prático:
   *   - ASTEP=0: Tempo_total ≈ ATIME_ms
   *   - ASTEP=999: Adiciona ~2.78 ms (10% de aumento se ATIME=100)
   *   - ASTEP=1999: Adiciona ~5.56 ms (20% de aumento)
   *
   * Recomendação:
   *   - Deixar ASTEP em máximo (999) para otimizar integração
   *   - Ajustar principalmente via ATIME, não ASTEP
   *   - ASTEP é mais para calibração fina após ajuste de ATIME
   */
  as7341.setASTEP(999);

  /**
   * as7341.setGain(AS7341_GAIN_64X)
   *
   * Define o GANHO DO AMPLIFICADOR TRANSIMPEDÂNCIA
   *
   * Amplificador transimpedância (TIA) converte corrente do fotodiodo em tensão:
   *   V_out = I_foto × R_feedback
   *
   * Ganho 64X significa R_feedback ≈ 12.8 MΩ (estimado)
   *
   * Ganhos disponíveis no AS7341:
   *   AS7341_GAIN_1X   (1X)  - R_f ≈ 200 kΩ   - Máxima luz
   *   AS7341_GAIN_2X   (2X)  - R_f ≈ 400 kΩ
   *   AS7341_GAIN_4X   (4X)  - R_f ≈ 800 kΩ
   *   AS7341_GAIN_8X   (8X)  - R_f ≈ 1.6 MΩ
   *   AS7341_GAIN_16X  (16X) - R_f ≈ 3.2 MΩ
   *   AS7341_GAIN_32X  (32X) - R_f ≈ 6.4 MΩ
   *   AS7341_GAIN_64X  (64X) - R_f ≈ 12.8 MΩ  - Máxima sensibilidade
   *
   * 64X = Máximo ganho = Máxima sensibilidade
   *
   * Efeitos de diferentes ganhos:
   *   Ganho | Uso Típico
   *   -----|--------------------------------------------
   *    1X  | Luz solar direta (>5000 lux)
   *    2X  | Luz solar indireta (2000-5000 lux)
   *    4X  | Luz de escritório bem iluminado (500-2000 lux)
   *    8X  | Luz de escritório padrão (300-500 lux)
   *   16X  | Crepúsculo (100-300 lux)
   *   32X  | Noite com luz artificial (50-100 lux)
   *   64X  | Noite escura/pouca luz (<50 lux)
   *
   * Trade-offs:
   *   - Ganho alto: Melhor sensibilidade em pouca luz, mas risco de saturação
   *   - Ganho baixo: Melhor faixa dinâmica em iluminação brilhante
   *
   * Recomendação para este projeto:
   *   - 64X é agressivo, bom para ambientes internos com iluminação moderada
   *   - Se valores ficarem perto de 4095 (saturação), reduzir para 32X ou 16X
   *   - Se valores ficarem abaixo de 100, aumentar para 64X
   *   - Implementação de auto-ganho é muito útil (veja melhorias propostas)
   */
  as7341.setGain(AS7341_GAIN_64X);

  /**
   * CONFIRMAÇÃO DE INICIALIZAÇÃO
   *
   * Serial.println("OK: AS7341 iniciado.");
   *   - Confirma que sensor foi inicializado com sucesso
   *   - Aparece no console para feedback ao usuário
   *   - Python ignora esta linha (começa com "OK")
   */
  Serial.println("OK: AS7341 iniciado.");

  /**
   * CABEÇALHO CSV DESCRITIVO
   *
   * Serial.println("CSV: F1_415,F2_445,...,CLEAR,NIR");
   *   - Descreve formato dos dados que serão transmitidos
   *   - Enumera os 10 canais na ordem exata
   *   - Python usa isto como referência
   *   - Valores de comprimento de onda (415, 445, etc) são informativos
   *
   * Formato:
   *   F1_415   = Fotodiodo 1 @ 415 nm
   *   F2_445   = Fotodiodo 2 @ 445 nm
   *   ... (F3-F8)
   *   CLEAR    = Sensor pan-cromático (sem filtro)
   *   NIR      = Sensor infravermelho próximo (>700 nm)
   */
  Serial.println("CSV: F1_415,F2_445,F3_480,F4_515,F5_555,F6_590,F7_630,F8_680,CLEAR,NIR");

  /**
   * FIM DE setup()
   *
   * Neste ponto:
   *   - Serial está pronto para transmitir
   *   - I2C está pronto para comunicar
   *   - AS7341 está configurado e pronto para medir
   *   - Programa sai de setup() e entra em loop() infinito
   */
}

// ============================================================================
// SEÇÃO 4: FUNÇÃO loop() - EXECUTA REPETIDAMENTE ATÉ DESLIGAMENTO
// ============================================================================

void loop() {
  /**
   * ========================================================================
   * ETAPA 1: LEITURA DE TODOS OS CANAIS ESPECTRAIS
   * ========================================================================
   *
   * as7341.readAllChannels()
   *
   * Esta é a função CRÍTICA que lê o sensor. Ela:
   *
   * Sequência interna (dentro da biblioteca Adafruit):
   *   1. Envia comando I2C: "ENABLE_MEASUREMENT"
   *   2. Aguarda conversão ADC terminar (espera ~ATIME_ms)
   *   3. Verifica registrador de STATUS para saber se pronto
   *   4. Lê 20 bytes de registradores de dados do sensor
   *   5. Converte bytes em valores 16-bit
   *   6. Armazena em array interno do objeto 'as7341'
   *
   * Tempo total de execução:
   *   T_total ≈ ATIME + ASTEP = ~284 ms (com valores atuais)
   *
   * Retorno:
   *   true = Leitura bem-sucedida
   *   false = Erro de I2C, timeout, ou falha na conversão
   *
   * Comunicação I2C durante readAllChannels:
   *
   *   Arduino (MASTER)                 AS7341 (SLAVE @ 0x39)
   *   |                                |
   *   +--START condition--------------->
   *   +--0x39 (addr) + WRITE---------->
   *   +--0xA9 (enable register)------->
   *   +--0x01 (enable measurement)---->
   *   +--STOP condition--------------->
   *   |
   *   [Aguarda 284 ms - ADC integra]
   *   |
   *   +--START condition--------------->
   *   +--0x39 (addr) + READ----------->
   *   +--[lê 20 bytes: F1, F2, ..., NIR]
   *   <--Dados de 16-bit-----------------
   *   +--NACK, STOP------------------>
   *   |
   *   [Lidos valores, armazenados internamente]
   */
  bool ok = as7341.readAllChannels();

  /**
   * TRATAMENTO DE ERRO DE LEITURA
   *
   * Se readAllChannels() retorna false, significa:
   *   1. Perda de comunicação I2C (sensor desconectou)
   *   2. Timeout esperando o sensor responder
   *   3. Erro no registrador de STATUS
   *   4. Falha na conversão ADC
   *
   * Ações tomadas:
   *   a) Serial.println("ERRO: falha na leitura dos canais.");
   *      - Informa usuário sobre o erro
   *      - Python ignora (começa com "ERRO")
   *
   *   b) delay(200);
   *      - Aguarda 200ms antes de próxima tentativa
   *      - Dá tempo para sensor se recuperar
   *
   *   c) return;
   *      - Sai da função loop() e reinicia do início
   *      - Pula transmissão de dados (não envia CSV corrompido)
   */
  if (!ok) {
    Serial.println("ERRO: falha na leitura dos canais.");
    delay(200);
    return;
  }

  /**
   * ========================================================================
   * ETAPA 2: EXTRAÇÃO DE VALORES INDIVIDUAIS DOS CANAIS
   * ========================================================================
   *
   * Agora que readAllChannels() terminou com sucesso, temos os valores
   * armazenados internamente. Extraímos cada um usando getChannel().
   *
   * A sequência exata é importante: F1, F2, ..., F8, CLEAR, NIR
   * (deve corresponder à ordem esperada pelo Python)
   *
   * Tipo de dado: uint16_t
   *   - Unsigned 16-bit integer: 0 a 65535
   *   - Física: ADC de 12-bit, então valores reais são 0-4095
   *   - Os 4 bits superiores (bits 15-12) são 0
   */

  /**
   * CANAL F1 - 415 nm (ULTRAVIOLETA PRÓXIMO / VIOLETA)
   *
   * as7341.getChannel(AS7341_CHANNEL_415nm_F1)
   *   - Lê valor já armazenado em cache pelo readAllChannels()
   *   - Não faz nova leitura I2C (dados já estão no objeto)
   *   - Retorna valor sem esperar
   *
   * Características de F1 (415 nm):
   *   - Faixa: ~395-435 nm (FWHM ~40 nm)
   *   - Tipo: Ultravioleta próximo (UVA) / Violeta visível
   *   - Aplicações: Fluorescência, detecção de UV
   *   - Valor típico em luz ambiente: 400-1200 LSB
   *
   * Interpretação:
   *   - Valor alto (>1500): Luz forte em UV, possível lâmpada germicida
   *   - Valor baixo (<200): Sem componente violeta, luz padrão
   */
  uint16_t f1  = as7341.getChannel(AS7341_CHANNEL_415nm_F1);

  /**
   * CANAL F2 - 445 nm (AZUL PURO)
   *
   * as7341.getChannel(AS7341_CHANNEL_445nm_F2)
   *
   * Características de F2 (445 nm):
   *   - Faixa: ~425-465 nm (FWHM ~40 nm)
   *   - Tipo: Azul visível puro
   *   - Sensibilidade do olho: ~2%
   *   - Aplicações: LEDs azuis, análise de luz branca
   *   - Valor típico: 600-1400 LSB
   *
   * Nota: O olho humano é muito menos sensível ao azul que ao verde
   * Por isso F2 típicamente tem valores mais baixos que F5 (verde)
   */
  uint16_t f2  = as7341.getChannel(AS7341_CHANNEL_445nm_F2);

  /**
   * CANAL F3 - 480 nm (AZUL-CIANO / TRANSIÇÃO)
   *
   * as7341.getChannel(AS7341_CHANNEL_480nm_F3)
   *
   * Características de F3 (480 nm):
   *   - Faixa: ~460-500 nm
   *   - Tipo: Azul-verde (transição espectral)
   *   - Absorção: Clorofila-b tem absorção em ~470 nm
   *   - Valor típico: 800-1600 LSB
   */
  uint16_t f3  = as7341.getChannel(AS7341_CHANNEL_480nm_F3);

  /**
   * CANAL F4 - 515 nm (VERDE PURO)
   *
   * as7341.getChannel(AS7341_CHANNEL_515nm_F4)
   *
   * Características de F4 (515 nm):
   *   - Faixa: ~495-535 nm
   *   - Tipo: Verde visível puro
   *   - Sensibilidade do olho: ~90%
   *   - Absorção: Clorofila-a (segundo pico de absorção em ~515 nm)
   *   - IMPORTÂNCIA: Crítico para análise de vegetação (NDVI)
   *   - Valor típico: 1200-2200 LSB
   *
   * Clorofila absorve fortemente em:
   *   - ~430 nm (pico azul)
   *   - ~515 nm (pico verde) ← F4
   *   - ~680 nm (pico vermelho) ← F8
   *
   * Por isso F4 e F8 são baixos em plantas verdes (absorção)
   * enquanto NIR é alto (reflexão de folhas)
   */
  uint16_t f4  = as7341.getChannel(AS7341_CHANNEL_515nm_F4);

  /**
   * CANAL F5 - 555 nm (VERDE-AMARELO) *** PICO DE SENSIBILIDADE DO OLHO ***
   *
   * as7341.getChannel(AS7341_CHANNEL_555nm_F5)
   *
   * Características de F5 (555 nm):
   *   - Faixa: ~535-575 nm
   *   - Tipo: Verde-amarelo
   *   - Sensibilidade do olho: **100% (máximo absoluto)**
   *   - Função da visão: Pico da curva fotópica V(λ)
   *   - IMPORTÂNCIA: Melhor canal para medir iluminância geral
   *   - Melhor SNR entre todos os canais
   *   - Valor típico: 1400-2500 LSB
   *
   * Por que 555 nm é especial:
   *   - Evolução: Olho humano evoluiu para máxima sensibilidade nesta cor
   *   - Eficiência luminosa: Lâmpadas LED são otimizadas para 555 nm
   *   - Fótons: Menos energia necessária para ativar fotoreceptores
   *   - Resultado: F5 geralmente tem maior valor que outros canais
   *
   * Uso prático:
   *   - Usar F5 para medir intensidade luminosa geral
   *   - Normalizar outros canais por F5 para obter valores relativos
   *   - F5 é referência de "brancura" da luz
   *
   * Regra de ouro:
   *   Se F5 é alto → muita luz ambiente
   *   Se F5 é baixo → pouca luz ambiente
   */
  uint16_t f5  = as7341.getChannel(AS7341_CHANNEL_555nm_F5);

  /**
   * CANAL F6 - 590 nm (AMARELO-LARANJA)
   *
   * as7341.getChannel(AS7341_CHANNEL_590nm_F6)
   *
   * Características de F6 (590 nm):
   *   - Faixa: ~570-610 nm
   *   - Tipo: Amarelo-laranja
   *   - Sensibilidade do olho: ~70%
   *   - Aplicações: Análise de melanina (pele)
   *   - Absorção: Hemoglobina oxigenada (no sangue) tem picos aqui
   *   - Valor típico: 1000-1800 LSB
   *
   * Interesse em pesquisa:
   *   - Fotobiologia: Luz amarela tem penetração moderada em tecidos
   *   - Oftalmologia: 590 nm é seguro para visão (fora de picos de absorção)
   *   - Dermatologia: Útil para análise de pigmentação de pele
   */
  uint16_t f6  = as7341.getChannel(AS7341_CHANNEL_590nm_F6);

  /**
   * CANAL F7 - 630 nm (VERMELHO PURO)
   *
   * as7341.getChannel(AS7341_CHANNEL_630nm_F7)
   *
   * Características de F7 (630 nm):
   *   - Faixa: ~610-650 nm
   *   - Tipo: Vermelho visível puro
   *   - Sensibilidade do olho: ~30%
   *   - Penetração em tecidos: ~5-10 mm
   *   - IMPORTÂNCIA: Primeiro pico de absorção de clorofila (~630 nm)
   *   - Fototerapia: LEDs vermelhos em 630 nm são usados em medicina
   *   - Valor típico: 800-1600 LSB
   *
   * Relevância para fotossíntese:
   *   - Clorofila absorbe fortemente em 630 nm (primeiro pico)
   *   - Plantas usam essa radiação para fotossíntese
   *   - F7 baixo em plantas verdes = absorção pelo pigmento
   *
   * Aplicação prática:
   *   - Usar na fórmula de NDVI: NDVI = (NIR - F7) / (NIR + F7)
   *   - Plantas saudáveis: reflexão alta em NIR, absorção em F7 → NDVI > 0.5
   *   - Solo: reflexão baixa em ambos → NDVI < 0
   */
  uint16_t f7  = as7341.getChannel(AS7341_CHANNEL_630nm_F7);

  /**
   * CANAL F8 - 680 nm (VERMELHO ESCURO / BORDA DO INFRAVERMELHO)
   *
   * as7341.getChannel(AS7341_CHANNEL_680nm_F8)
   *
   * Características de F8 (680 nm):
   *   - Faixa: ~660-700 nm
   *   - Tipo: Vermelho profundo / limite do visível
   *   - Sensibilidade do olho: ~5% (borda da visão)
   *   - Limite espectral: Após 700 nm entra infravermelho invisível
   *   - Penetração em tecidos: ~10-20 mm
   *   - IMPORTÂNCIA: Segundo pico de absorção de clorofila
   *   - Valor típico: 500-1200 LSB
   *
   * Propriedade CRÍTICA para vegetação:
   *   - Clorofila tem segundo pico de absorção exatamente em 680 nm
   *   - Fluorescência de clorofila: Quando excitada, emite em ~740 nm
   *   - F8 é mais sensível a mudanças em saúde de plantas que F7
   *   - Pequenas mudanças em saúde aparecem primeiro em F8
   *
   * Curiosidade:
   *   - 680 nm é exatamente onde clorofila absorve para fluorescência
   *   - Pulsar laser 680 nm em planta faz ela emitir fluorescência em 740 nm
   *   - Isto permite diagnóstico de saúde sem danificar a planta
   */
  uint16_t f8  = as7341.getChannel(AS7341_CHANNEL_680nm_F8);

  /**
   * CANAL CLEAR - PAN-CROMÁTICO (BANDA LARGA)
   *
   * as7341.getChannel(AS7341_CHANNEL_CLEAR)
   *
   * Características do CLEAR:
   *   - Faixa: ~400-1000 nm (todo espectro visível + IR próximo)
   *   - Tipo: Sem filtro seletivo, fotodiodo de silício puro
   *   - Sensibilidade: Combinação de todas as fontes de luz
   *   - Aplicação: Normalização, detecção de saturação
   *   - Valor típico: 2000-3500 LSB
   *
   * Física do CLEAR:
   *   - É um segundo fotodiodo sem nenhum filtro óptico
   *   - Detecta TODOS os fótons de 400-1000 nm com igual sensibilidade
   *   - Teoricamente: CLEAR ≈ F1 + F2 + ... + F8 + uma parte do NIR
   *   - Na prática: CLEAR < soma de canais individuais (filtros não cobrem 100%)
   *
   * Uso prático:
   *   1. NORMALIZAÇÃO:
   *      Valor_normalizado = (Valor_canal / CLEAR) × 1000
   *      Isto remove variações de iluminância geral
   *
   *   2. DETECÇÃO DE SATURAÇÃO:
   *      Se CLEAR > 4000 (próximo a 4095):
   *      Algum canal está prestes a saturar
   *
   *   3. AUTO-AJUSTE DE GANHO:
   *      if (CLEAR < 500) aumentar GAIN
   *      if (CLEAR > 3500) diminuir GAIN
   *
   *   4. VERIFICAÇÃO DE LUZ:
   *      CLEAR = 0 → Escuridão total
   *      CLEAR = 4095 → Luz muito brilhante
   */
  uint16_t clr = as7341.getChannel(AS7341_CHANNEL_CLEAR);

  /**
   * CANAL NIR - INFRAVERMELHO PRÓXIMO (INVISIBLE AO OLHO)
   *
   * as7341.getChannel(AS7341_CHANNEL_NIR)
   *
   * Características do NIR:
   *   - Faixa: >700 nm (principalmente 700-945 nm)
   *   - Tipo: Infravermelho próximo (invisível ao olho humano)
   *   - Sensibilidade: Máxima em ~850-900 nm
   *   - Penetração em materiais: ~2-3 cm em tecidos biológicos
   *   - IMPORTÂNCIA: Crítico para análise de vegetação
   *   - Valor típico: 1500-3000 LSB (plantas refletem muito IR)
   *
   * PROPRIEDADE FUNDAMENTAL para plantas:
   *   - Folhas refletem ~45% da radiação NIR incidente
   *   - Folhas absorvem verde e vermelho (clorofila)
   *   - Folhas refletem NIR (espalhamento nas células)
   *   - Resultado: NIR >> F7 em plantas verdes
   *
   * ÍNDICE DE VEGETAÇÃO (NDVI):
   *   NDVI = (NIR - F7) / (NIR + F7)
   *
   *   Interpretação:
   *     NDVI > 0.7  → Vegetação densa e muito saudável
   *     NDVI 0.5-0.7 → Vegetação saudável normal
   *     NDVI 0.2-0.5 → Vegetação moderada ou estressada
   *     NDVI 0-0.2  → Vegetação esparsa ou solo parcial
   *     NDVI < 0    → Sem vegetação (água, solo, asfalto)
   *     NDVI ≈ 0    → Água pura
   *
   * Outros índices com NIR:
   *   NDWI (Normalized Difference Water Index):
   *     NDWI = (F5 - NIR) / (F5 + NIR)
   *     > 0: Material com água
   *     < 0: Material seco
   *
   * Aplicação prática:
   *   1. DETECÇÃO DE VEGETAÇÃO:
   *      if (NIR > F7) → Provavelmente vegetação
   *      else → Provavelmente solo/água/artefato
   *
   *   2. ANÁLISE DE SAÚDE DE PLANTAS:
   *      Calcular NDVI = (NIR - F7) / (NIR + F7)
   *      Monitorar tendência ao longo do tempo
   *
   *   3. DETECÇÃO DE ÁGUA:
   *      if (NIR >> F5) → Possível vegetação seca
   *      if (F5 >> NIR) → Possível água ou solo molhado
   */
  uint16_t nir = as7341.getChannel(AS7341_CHANNEL_NIR);

  /**
   * ========================================================================
   * ETAPA 3: TRANSMISSÃO DE DADOS VIA SERIAL (CSV FORMAT)
   * ========================================================================
   *
   * Agora que temos os 10 valores, transmitimos via Serial para Python.
   * Formato: Comma-Separated Values (CSV)
   *
   * Estrutura:
   *   f1,f2,f3,f4,f5,f6,f7,f8,clr,nir
   *
   * Exemplo real:
   *   1523,1645,1789,1234,890,1002,1156,998,2048,512
   *
   * Taxa de transmissão: 115200 baud = ~14,400 bytes/segundo
   * Comprimento de linha: ~50 caracteres = ~450 bits = ~31 μs de transmissão
   *
   * O padrão Serial.print / Serial.println:
   *   - Serial.print(valor)    → Envia valor como string ASCII
   *   - Serial.println(valor)  → Envia valor + "\r\n" (CRLF)
   *
   * Exemplo de construção:
   *   1523   → "1523" (4 caracteres ASCII)
   *   ,      → "," (1 caractere)
   *   1645   → "1645" (4 caracteres)
   *   ...
   *   512    → "512" (3 caracteres)
   *   \r\n   → CR + LF (2 caracteres, added by println)
   *
   * Python reconstrói fazendo:
   *   linha = "1523,1645,...,512"
   *   partes = linha.split(",")  → ["1523", "1645", ..., "512"]
   *   valores = [int(p) for p in partes]  → [1523, 1645, ..., 512]
   */

  // Transmite F1 (415 nm)
  Serial.print(f1);
  Serial.print(",");

  // Transmite F2 (445 nm)
  Serial.print(f2);
  Serial.print(",");

  // Transmite F3 (480 nm)
  Serial.print(f3);
  Serial.print(",");

  // Transmite F4 (515 nm)
  Serial.print(f4);
  Serial.print(",");

  // Transmite F5 (555 nm)
  Serial.print(f5);
  Serial.print(",");

  // Transmite F6 (590 nm)
  Serial.print(f6);
  Serial.print(",");

  // Transmite F7 (630 nm)
  Serial.print(f7);
  Serial.print(",");

  // Transmite F8 (680 nm)
  Serial.print(f8);
  Serial.print(",");

  // Transmite CLEAR (pan-cromático)
  Serial.print(clr);
  Serial.print(",");

  // Transmite NIR (infravermelho próximo)
  // Serial.println() adiciona "\r\n" ao final (fim de linha)
  Serial.println(nir);

  /**
   * ========================================================================
   * ETAPA 4: DELAY ANTES DA PRÓXIMA LEITURA
   * ========================================================================
   *
   * delay(200);
   *
   * Aguarda 200 milisegundos antes de iniciar nova leitura.
   *
   * Cronograma aproximado com ATIME=100:
   *   0 ms    - loop() inicia
   *   0-284 ms - readAllChannels() executa (ATIME + ASTEP)
   *   284-285 ms - getChannel() extrai valores
   *   285-305 ms - Serial.print/println transmite dados
   *   305-500 ms - delay(200) aguarda
   *   500 ms  - Próxima iteração loop() inicia
   *
   * Taxa de aquisição resultante:
   *   1000 ms / 500 ms = 2 leituras/segundo (2 Hz)
   *
   * Se diminuir delay(200) para delay(0):
   *   Não faz diferença prática, pois readAllChannels() já leva 284 ms
   *   Próxima leitura não pode iniciar antes da anterior terminar
   *   Taxa máxima seria ~3.5 Hz (1000 ms / 284 ms)
   *
   * Razão de manter delay(200):
   *   - Dá respiro ao microcontrolador
   *   - Mantém taxa consistente
   *   - Reduz carga no barramento Serial/I2C
   *   - Facilita sincronização com Python
   *
   * Recomendações de delay para diferentes aplicações:
   *   Aplicação         | Delay recomendado | Taxa de aquisição
   *   ------------------|-------------------|------------------
   *   Visualização       | 200 ms            | ~2-3 Hz
   *   Agricultura        | 1000 ms           | ~1 Hz (mais lento, economiza energia)
   *   Pesquisa rápida    | 50 ms             | ~3-4 Hz
   *   Monitoramento      | 5000 ms           | ~0.2 Hz (5 segundos)
   */
  delay(200);

  /**
   * FIM DE loop()
   *
   * Neste ponto, a função loop() retorna.
   * O sistema reinicia automaticamente do início da função loop().
   * Este ciclo repete indefinidamente até desligamento.
   */
}

/**
 * ============================================================================
 * RESUMO DO FIRMWARE
 * ============================================================================
 *
 * Inicialização (setup):
 *   1. Serial @ 115200 baud
 *   2. I2C Wire.begin()
 *   3. AS7341 @ 0x39
 *   4. Config: ATIME=100, ASTEP=999, GAIN=64X
 *
 * Loop Principal:
 *   1. readAllChannels() - lê sensor via I2C (~284 ms)
 *   2. Extrai 10 canais via getChannel()
 *   3. Monta string CSV
 *   4. Transmite via Serial
 *   5. delay(200) - aguarda antes de próxima iteração
 *   6. Retorna ao passo 1
 *
 * Taxa de Operação:
 *   - Taxa de aquisição: ~2-3 Hz
 *   - Taxa de Serial: 115200 baud (~14.4 kB/s)
 *   - Latência I2C: <1 ms por transferência
 *   - Resolução de dados: 12-bit (0-4095)
 *
 * Próximos Passos para Melhorias:
 *   1. Adicionar detecção de saturação (se valor == 4095)
 *   2. Implementar auto-ganho baseado em CLEAR
 *   3. Adicionar suavização (média móvel de últimas N leituras)
 *   4. Permitir comandos do Python para ajuste remoto
 *   5. Adicionar timestamps nas leituras
 *   6. Implementar calibração (white-balance, dark-balance)
 *
 * ============================================================================
 */
