#include <Wire.h>
#include "Adafruit_AS7341.h"

Adafruit_AS7341 as7341;

void setup() {
  Serial.begin(115200);
  while (!Serial) {
    delay(10);
  }

  Wire.begin();  // no UNO: SDA=A4, SCL=A5

  if (!as7341.begin()) {
    Serial.println("ERRO: AS7341 nao encontrado (I2C 0x39). Verifique SDA/SCL/VIN/GND.");
    while (1) {
      delay(1000);
    }
  }

  // Configuracao inicial (boa para começar)
  as7341.setATIME(100);               // tempo de integracao
  as7341.setASTEP(999);               // passo
  as7341.setGain(AS7341_GAIN_64X);    // ganho

  Serial.println("OK: AS7341 iniciado.");
  Serial.println("CSV: F1_415,F2_445,F3_480,F4_515,F5_555,F6_590,F7_630,F8_680,CLEAR,NIR");
}

void loop() {
  bool ok = as7341.readAllChannels();
  if (!ok) {
    Serial.println("ERRO: falha na leitura dos canais.");
    delay(200);
    return;
  }

  uint16_t f1  = as7341.getChannel(AS7341_CHANNEL_415nm_F1);
  uint16_t f2  = as7341.getChannel(AS7341_CHANNEL_445nm_F2);
  uint16_t f3  = as7341.getChannel(AS7341_CHANNEL_480nm_F3);
  uint16_t f4  = as7341.getChannel(AS7341_CHANNEL_515nm_F4);
  uint16_t f5  = as7341.getChannel(AS7341_CHANNEL_555nm_F5);
  uint16_t f6  = as7341.getChannel(AS7341_CHANNEL_590nm_F6);
  uint16_t f7  = as7341.getChannel(AS7341_CHANNEL_630nm_F7);
  uint16_t f8  = as7341.getChannel(AS7341_CHANNEL_680nm_F8);
  uint16_t clr = as7341.getChannel(AS7341_CHANNEL_CLEAR);
  uint16_t nir = as7341.getChannel(AS7341_CHANNEL_NIR);

  // Saida em CSV (10 valores)
  Serial.print(f1);  Serial.print(",");
  Serial.print(f2);  Serial.print(",");
  Serial.print(f3);  Serial.print(",");
  Serial.print(f4);  Serial.print(",");
  Serial.print(f5);  Serial.print(",");
  Serial.print(f6);  Serial.print(",");
  Serial.print(f7);  Serial.print(",");
  Serial.print(f8);  Serial.print(",");
  Serial.print(clr); Serial.print(",");
  Serial.println(nir);

  delay(200);
}
