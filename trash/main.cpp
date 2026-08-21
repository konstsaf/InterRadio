#include <Arduino.h>
#include <WiFi.h>
#include <Audio.h>
#include "secrets.h"

// Твои проверенные пины для ESP32-S3
#define I2S_BCLK 15
#define I2S_LRC  16
#define I2S_DOUT 7

Audio audio;

void uiTask(void *pvParameters) {
  while (true) {
    // В будущем тут будет опрос энкодера и экрана
    delay(10);
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n[Init] Запуск радио...");

  // 1. Подключаемся к Wi-Fi
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n[WiFi] Подключено!");

  // 2. Инициализируем аудио (ОБЯЗАТЕЛЬНО пины и громкость!)
  audio.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
  audio.setVolume(15); // Громкость от 0 до 21
  
  // Внутри setup(), перед connecttohost
  audio.setBufsize(256 * 1024, 1024 * 1024); // 256КБ пребуфер, 1МБ общий
  audio.setConnectionTimeout(10000, 10000);
  audio.setTone(0, 0, 0); // Отключаем лишний процессинг эквалайзера

  // 3. Подключаемся к потоку
  audio.connecttohost("http://stream.srg-ssr.ch/m/drs3/mp3_128");

  // 4. Фоновая задача для будущего интерфейса на Ядре 0
  xTaskCreatePinnedToCore(uiTask, "UI", 2048, NULL, 1, NULL, 0);
}

void loop() {
  audio.loop();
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