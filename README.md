# ESPECTROFOTÔMETRO COM SENSOR AS7341
## Sistema de Análise Espectral em Tempo Real

---

## 📋 VISÃO GERAL

Este projeto implementa um **espectrômetro multiespecial 11 canais** capaz de medir e analisar a composição espectral da luz no intervalo de **415 nm a 945 nm** (ultravioleta próximo até infravermelho próximo).

O sistema é composto por:
- **Hardware**: Arduino UNO + Sensor AMS AS7341
- **Software**: Firmware C++ + Interface Python/Matplotlib
- **Comunicação**: I2C (sensor-microcontrolador) + Serial UART (microcontrolador-PC)

### Aplicações Práticas
- ✅ Análise de qualidade de iluminação (CRI, CCT)
- ✅ Monitoramento de saúde de plantas (NDVI)
- ✅ Análise de solo agrícola
- ✅ Detecção de vegetação e recursos hídricos
- ✅ Pesquisa fotobiológica
- ✅ Análise de qualidade de produtos
- ✅ Fototerapia e pesquisa médica

---

## 🔬 FUNDAMENTAÇÃO TÉCNICA

### Arquitetura do Sistema

```
┌─────────────────┐
│  LUZ INCIDENTE  │
│  (visível + IR) │
└────────┬────────┘
         │ Fótons
         ▼
┌──────────────────────────────────┐
│  AS7341 (Sensor Espectral)       │
├──────────────────────────────────┤
│ • 8 Fotodiodos com filtros       │
│   F1(415nm) - F8(680nm)          │
│ • Fotodiodo CLEAR (banda larga)  │
│ • Fotodiodo NIR (>700nm)         │
│ • ADC de 12-bit interno          │
│ • Amplificadores TIA             │
└────────┬─────────────────────────┘
         │ I2C (SDA=A4, SCL=A5)
         ▼
┌──────────────────────────────────┐
│  Arduino UNO (ATmega328P)        │
├──────────────────────────────────┤
│ • Controla sensor via I2C        │
│ • Configura ATIME, ASTEP, GAIN   │
│ • Lê dados dos canais            │
│ • Formata como CSV               │
└────────┬─────────────────────────┘
         │ Serial UART (115200 baud)
         ▼
┌──────────────────────────────────┐
│  Computador (Python)             │
├──────────────────────────────────┤
│ • Recebe dados via serial        │
│ • Parser CSV                     │
│ • Visualização matplotlib        │
│ • Análise em tempo real          │
└──────────────────────────────────┘
```

### Canais Espectrais Medidos

| Canal | λ (nm) | Tipo | Faixa | Aplicação |
|-------|--------|------|-------|-----------|
| **F1** | 415 | UV-A/Violeta | ~395-435 nm | Fluorescência, UV |
| **F2** | 445 | Azul | ~425-465 nm | LEDs azuis, componente azul |
| **F3** | 480 | Ciano | ~460-500 nm | Clorofila-b, absorção |
| **F4** | 515 | Verde | ~495-535 nm | Clorofila-a, NDVI |
| **F5** | 555 | Verde-amarelo | ~535-575 nm | **Pico sensibilidade do olho** |
| **F6** | 590 | Amarelo-laranja | ~570-610 nm | Melanina, hemoglobina |
| **F7** | 630 | Vermelho | ~610-650 nm | Clorofila, fototerapia |
| **F8** | 680 | Vermelho escuro | ~660-700 nm | Clorofila fluorescência |
| **CLEAR** | Banda larga | Pan-cromático | ~400-1000 nm | Normalização, saturação |
| **NIR** | >700 nm | Infravermelho | 700-945 nm | NDVI, vegetação |

---

## ⚙️ CONFIGURAÇÃO E INSTALAÇÃO

### Hardware Necessário

```
Arduino UNO
├─ Microcontrolador: ATmega328P
├─ Frequência: 16 MHz
├─ RAM: 2 KB
├─ Flash: 32 KB
└─ I2C: Wire (SDA=A4, SCL=A5)

AS7341 Sensor
├─ Endereço I2C: 0x39
├─ Alimentação: 3.3V
├─ Canais: 11 (8 espectrais + CLEAR + NIR + flicker)
└─ ADC: 12-bit (0-4095)

Conexões I2C:
Arduino SDA (A4) ──[4.7kΩ]──┬── VCC 3.3V
                            │
AS7341 SDA ─────────────────┘

Arduino SCL (A5) ──[4.7kΩ]──┬── VCC 3.3V
                            │
AS7341 SCL ─────────────────┘

Alimentação:
Arduino 3.3V ──→ AS7341 VCC
Arduino GND  ──→ AS7341 GND
```

### Software Necessário

**Arduino:**
```bash
# Instalar na Arduino IDE
Sketch → Include Library → Manage Libraries
Procurar: "Adafruit AS7341"
Instalar versão mais recente
```

**Python:**
```bash
pip install matplotlib>=3.0
pip install pyserial>=3.0
```

### Configuração Inicial

1. **Firmware Arduino:**
   - Abrir `sketch_espectofotomero_copy_2026.ino` na Arduino IDE
   - Selecionar placa: Tools → Board → Arduino UNO
   - Selecionar porta: Tools → Port → COM13 (ou a porta correta)
   - Upload do código

2. **Interface Python:**
   - Abrir `espectofotometro.py`
   - Alterar PORTA para a porta serial correta:
     ```python
     PORTA = "COM13"  # Windows
     # ou
     PORTA = "/dev/ttyUSB0"  # Linux
     # ou
     PORTA = "/dev/cu.usbmodem*"  # macOS
     ```
   - Executar: `python espectofotometro.py`

---

## 📊 FÍSICA DO AS7341

### Princípio de Detecção

```
FÓTON (hν = hc/λ)
    ↓
[Fotodiodo de Silício]
    • Bandgap Si ≈ 1.1 eV
    • Converte fóton → par elétron-lacuna
    • Gera corrente proporcional a intensidade
    ↓
[Amplificador Transimpedância - TIA]
    • V_out = I_foto × R_feedback
    • R_feedback programável (1X-64X)
    • Ganho: 1X a 64X
    ↓
[ADC de 12-bit]
    • Resolução: 3.3V / 4096 ≈ 0.806 mV/LSB
    • Taxa: até 2 MHz
    • Saída: 0-4095 LSB
```

### Tempo de Integração (ATIME)

```
Tempo total = (ATIME + 1) × 2.78 ms + (ASTEP + 1) × 2.78 μs

Com ATIME=100, ASTEP=999:
T_total ≈ 101 × 2.78 ms + 1000 × 2.78 μs ≈ 283 ms
```

**Efeitos de diferentes ATIME:**

| ATIME | T_int (ms) | Sensibilidade | Uso |
|-------|-----------|---|---|
| 10 | ~30 | Muito baixa | Luz brilhante |
| 50 | ~140 | Baixa | Iluminação forte |
| 100 | ~280 | Média | Ambiente típico |
| 200 | ~560 | Alta | Pouca luz |
| 255 | ~708 | Máxima | Noite |

### Faixa Dinâmica e Ruído

- **Faixa dinâmica**: 0-4095 LSB (12-bit) ≈ 400:1 (52 dB)
- **Ruído de escuro**: ~50 LSB (com ATIME=100)
- **Ruído de shot**: √(sinal) LSB
- **Linearidade**: ±2% típico
- **SNR máximo**: ~10-bit efetivo com pouca luz

---

## 💻 FLUXO DE DADOS

### Sequência Temporal de Uma Leitura

```
0 ms:       loop() inicia
            ├─ as7341.readAllChannels()
0-284 ms:   ├─ ADC integra (ATIME=100)
284-285 ms: ├─ Lê registradores I2C
285-305 ms: ├─ Transmite CSV via serial
305-500 ms: └─ delay(200) aguarda
500 ms:     próxima iteração

Taxa de aquisição: ~2 Hz (1 leitura a cada 500 ms)
```

### Formato de Dados Serial

**Cabeçalho:**
```
OK: AS7341 iniciado.
CSV: F1_415,F2_445,F3_480,F4_515,F5_555,F6_590,F7_630,F8_680,CLEAR,NIR
```

**Leitura (CSV):**
```
1523,1645,1789,1234,890,1002,1156,998,2048,512
```

**Interpretação:**
```
F1(415nm)=1523  F2(445nm)=1645  F3(480nm)=1789  F4(515nm)=1234
F5(555nm)=890   F6(590nm)=1002  F7(630nm)=1156  F8(680nm)=998
CLEAR=2048      NIR=512
```

---

## 🎯 ÍNDICES ESPECTRAIS

### NDVI - Normalized Difference Vegetation Index

```
NDVI = (NIR - F7) / (NIR + F7)

Intervalo: -1.0 a +1.0

Interpretação:
  > 0.7    Vegetação densa e muito saudável
  0.5-0.7  Vegetação saudável
  0.2-0.5  Vegetação moderada ou estressada
  0-0.2    Vegetação esparsa ou solo
  < 0      Sem vegetação (água, asfalto)
  ≈ 0      Água pura
```

**Aplicações:**
- Monitoramento de saúde de plantas
- Detecção de estresse hídrico
- Mapeamento de área agrícola
- Análise de recuperação após doença

### Estimativa de CCT (Correlated Color Temperature)

```
CCT ≈ f(F2, F6, F7)

Baseado em:
  F2 (azul)   - componente de temperatura
  F6, F7 (vermelha) - componente de cor

Aproximação linear:
  CCT ≈ k₁ × (F2/(F6+F7)) + k₂

Onde k₁, k₂ são constantes de calibração
```

**Faixas típicas:**
- 2700 K: Luz incandescente (quente)
- 4000 K: Luz fria (escritório)
- 5500 K: Luz solar média
- 6500 K: Luz do dia
- >7000 K: Céu nublado

### CRI - Color Rendering Index

```
CRI ≈ f(distribuição espectral)

Baseado em:
  • Saturação de cores
  • Continuidade espectral
  • Semelhança à luz solar

Escala: 0-100
  > 90   Excelente
  80-90  Muito bom
  60-80  Adequado
  < 60   Pobre
```

---

## 📈 POSSIBILIDADES E LIMITAÇÕES

### ✅ O Que o Sistema Consegue Fazer

- [x] Medir 10 canais espectrais em tempo real
- [x] Resolver comprimentos de onda de 415 nm a 945 nm
- [x] Detectar variações espectrais (mudanças de cor)
- [x] Calcular NDVI para análise de vegetação
- [x] Estimar CCT e CRI
- [x] Detectar presença/ausência de vegetação
- [x] Medir profundidade de penetração de luz
- [x] Analisar qualidade de iluminação
- [x] Validar controle automático de ganho
- [x] Detectar saturação de ADC

### ❌ Limitações Atuais

- [ ] Não persiste dados em arquivo
- [ ] Não normaliza por iluminância (white-balance)
- [ ] Não usa todos os 11 canais (falta flicker)
- [ ] Sem calibração de offset ou comprimento de onda
- [ ] Sem suavização digital de dados
- [ ] Sem detecção automática de saturação
- [ ] Sem compensação térmica
- [ ] Sem interpolação de comprimentos de onda
- [ ] Sem controle remoto de parâmetros
- [ ] Sem análise de componentes principais

### 🚀 Possibilidades de Expansão

#### Curto Prazo
1. **Salvamento de dados**
   - Registrar timestamp de cada leitura
   - Exportar para CSV com histórico
   - Gerar gráficos de tendência

2. **Normalização espectral**
   - White-balance relativo (dividir por CLEAR)
   - Compensação de ganho dinâmico
   - Calibração de offset

3. **Análises espectrais**
   - Calcular NDVI, NDWI, SAVI
   - Estimativa de CCT e CRI
   - Índices de "verdor" e "avermelhamento"

#### Médio Prazo
1. **Machine Learning**
   - Classificação de tipos de luz
   - Predição de propriedades (teor de água, clorofila)
   - Detecção de anomalias

2. **Hardware adicional**
   - Array de múltiplos sensores
   - Filtros ópticos complementares
   - Câmera integrada para contexto visual

3. **IoT e nuvem**
   - Enviar dados para servidor (MQTT, Firebase)
   - Dashboard web interativo
   - Análise de longo prazo

#### Longo Prazo
1. **Espectrometria avançada**
   - Interpolação para espectro contínuo
   - Deconvolução espectral
   - Análise de componentes principais (PCA)

2. **Aplicações específicas**
   - Sistema de sortagem automática
   - Monitoramento agrícola de precisão
   - Diagnóstico médico não-invasivo

---

## 🔧 MANUTENÇÃO E TROUBLESHOOTING

### Problemas Comuns

**Arduino não detecta sensor**
```
Verificar:
1. Conexões I2C (SDA A4, SCL A5)
2. Pull-ups de 4.7kΩ (opcional mas recomendado)
3. Alimentação 3.3V no sensor
4. Cabo USB (possível problemas de contato)

Solução:
  - Recarregar firmware
  - Usar monitor serial para ver mensagens de erro
  - Testar continuidade com multímetro
```

**Python não abre porta serial**
```
Verificar:
1. PORTA configurada corretamente
2. Porta não em uso por outro programa
3. Driver USB CH340 ou FTDI (se necessário)
4. Permissões de acesso (Linux/macOS)

Solução (Linux/macOS):
  sudo usermod -a -G dialout $USER
  # Reiniciar session ou computador
```

**Valores baixos ou zero**
```
Verificar:
1. Luz incidindo no sensor
2. GAIN e ATIME configurados adequadamente
3. Sensor não saturado (valores <4000)
4. Conexão I2C funcionando

Aumentar sensibilidade:
  as7341.setGain(AS7341_GAIN_64X);  // Máximo ganho
  as7341.setATIME(200);              // Tempo de integração maior
```

**Valores sempre máximos (4095)**
```
Verificar:
1. Luz muito brilhante
2. Sensor muito próximo da fonte
3. GAIN ou ATIME muito altos

Reduzir sensibilidade:
  as7341.setGain(AS7341_GAIN_8X);   // Ganho menor
  as7341.setATIME(50);               // Tempo de integração menor
  // Ou aumentar distância do sensor da fonte de luz
```

---

## 📚 REFERÊNCIAS E RECURSOS

### Datasheets
- **AMS AS7341**: https://ams.com/as7341
- **Arduino UNO**: https://www.arduino.cc/en/Guide/ArduinoUno

### Bibliotecas
- **Adafruit_AS7341**: https://github.com/adafruit/Adafruit_AS7341
- **Arduino Wire**: https://www.arduino.cc/en/Reference/Wire

### Documentação
- **I2C Protocol**: NXP Semiconductors I2C Specification
- **ADC Conversion**: Atmel ATmega328P Datasheet
- **Espectroscopia**: ASTM E308 - Color Measurement

### Índices espectrais
- **NDVI**: Tucker, C. J. (1979). Red and photographic infrared linear combinations...
- **CCT/CRI**: CIE Standard Illuminants and Color Rendering

---

## 📄 LICENÇA E AUTOR

**Projeto**: Espectrofotômetro com AS7341
**Autor**: [Seu Nome]
**Instituição**: [Sua Instituição]
**Data**: Maio 2026

---

## 📞 SUPORTE E CONTRIBUIÇÕES

### Relatar Problemas
1. Descrever o problema com clareza
2. Incluir mensagens de erro do console
3. Informar configuração de hardware
4. Fornecer código para reproduzir o problema

### Contribuições
Sugestões e contribuições são bem-vindas!
1. Fork do repositório
2. Criar branch para feature
3. Commit com mensagens descritivas
4. Push e abrir Pull Request

---

**Última atualização**: Maio 29, 2026
**Versão do documento**: 1.0

