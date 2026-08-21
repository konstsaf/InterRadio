#include <Arduino.h>
#include <WiFi.h>
#include <Audio.h>
#include <ESP32Encoder.h>
#include "secrets.h"
#include "display.h"

// Пины I2S
#define I2S_BCLK 15
#define I2S_LRC  16
#define I2S_DOUT 7

// Пины энкодера
#define ENC_PIN_A 5
#define ENC_PIN_B 4
#define ENC_PIN_BTN 6

Audio audio;
ESP32Encoder encoder;

int currentVolume = 8;
long lastEncoderCount = 0;
const char* currentStationName = "Swiss Radio";
unsigned long lastDisplayUpdate = 0;

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n[Init] Запуск радио (однопоточный режим)...");

  // 1. Инициализация дисплея
  initDisplay();

  // 2. Инициализация энкодера
  ESP32Encoder::useInternalWeakPullResistors = puType::up;
  encoder.attachHalfQuad(ENC_PIN_A, ENC_PIN_B);
  encoder.clearCount();
  lastEncoderCount = 0;
  pinMode(ENC_PIN_BTN, INPUT_PULLUP);

  // 3. Подключаемся к Wi-Fi
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n[WiFi] Подключено!");

  // 4. Инициализируем аудио
  audio.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
  audio.setVolume(currentVolume); 
  
  audio.setBufsize(256 * 1024, 1024 * 1024);
  audio.setConnectionTimeout(10000, 10000);
  audio.setTone(0, 0, 0);

  // 5. Подключаемся к потоку
  audio.connecttohost("http://stream.srg-ssr.ch/m/drs3/mp3_128");

  // Первичная отрисовка экрана
  drawUI(currentStationName, currentVolume, true);
}

void loop() {
  // Аудио крутится постоянно
  audio.loop();

  // Опрос энкодера в главном цикле
  long currentCount = encoder.getCount() / 2;
  if (currentCount != lastEncoderCount) {
    int delta = currentCount - lastEncoderCount;
    lastEncoderCount = currentCount;

    currentVolume += delta;
    currentVolume = constrain(currentVolume, 0, 21);
    
    audio.setVolume(currentVolume);
    Serial.printf("[Encoder] Volume changed: %d\n", currentVolume);

    // Сразу обновляем экран
    drawUI(currentStationName, currentVolume, true);
  }
}

void audio_info(const char *info){ 
  Serial.print("[Audio Info] ");
  Serial.println(info); 
}

void audio_showstation(const char *info){
  Serial.print("[Station] ");
  Serial.println(info);
}

void audio_showstreamtitle(const char *info){
  Serial.print("[Stream Title] ");
  Serial.println(info);
}