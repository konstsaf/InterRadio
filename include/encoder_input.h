#pragma once

#include <Arduino.h>
#include <driver/gpio.h>
#include <freertos/FreeRTOS.h>

namespace InterRadioEncoder {

constexpr uint8_t BUTTON_PIN = 10;
constexpr uint8_t CHANNEL_A_PIN = 11;
constexpr uint8_t CHANNEL_B_PIN = 12;

constexpr uint32_t BUTTON_DEBOUNCE_MS = 30;
constexpr uint32_t LONG_PRESS_MS = 800;

enum class Event : uint8_t {
  None,
  RotateCW,
  RotateCCW,
  ButtonShort,
  ButtonLong,
};

class Input {
 public:
  void begin() {
    pinMode(BUTTON_PIN, INPUT_PULLUP);
    pinMode(CHANNEL_A_PIN, INPUT_PULLUP);
    pinMode(CHANNEL_B_PIN, INPUT_PULLUP);

    portENTER_CRITICAL(&rotationMux_);
    previousAB_ = readAB();
    rotationAccumulator_ = 0;
    pendingDetents_ = 0;
    portEXIT_CRITICAL(&rotationMux_);

    buttonRaw_ = digitalRead(BUTTON_PIN);
    buttonStable_ = buttonRaw_;
    buttonChangedAt_ = millis();

    attachInterruptArg(CHANNEL_A_PIN, handleRotationInterrupt, this, CHANGE);
    attachInterruptArg(CHANNEL_B_PIN, handleRotationInterrupt, this, CHANGE);
  }

  Event service() {
    const Event rotationEvent = serviceRotation();
    const Event buttonEvent = serviceButton();

    if (pendingEvent_ != Event::None) {
      const Event result = pendingEvent_;
      pendingEvent_ = Event::None;
      if (rotationEvent != Event::None) {
        pendingEvent_ = rotationEvent;
      } else if (buttonEvent != Event::None) {
        pendingEvent_ = buttonEvent;
      }
      return result;
    }

    if (rotationEvent != Event::None && buttonEvent != Event::None) {
      pendingEvent_ = buttonEvent;
      return rotationEvent;
    }
    return rotationEvent != Event::None ? rotationEvent : buttonEvent;
  }

 private:
  portMUX_TYPE rotationMux_ = portMUX_INITIALIZER_UNLOCKED;
  volatile uint8_t previousAB_ = 0;
  volatile int8_t rotationAccumulator_ = 0;
  volatile int16_t pendingDetents_ = 0;
  int buttonRaw_ = HIGH;
  int buttonStable_ = HIGH;
  uint32_t buttonChangedAt_ = 0;
  uint32_t pressedAt_ = 0;
  bool longPressReported_ = false;
  Event pendingEvent_ = Event::None;

  static void IRAM_ATTR handleRotationInterrupt(void* context) {
    static_cast<Input*>(context)->captureRotation();
  }

  uint8_t IRAM_ATTR readAB() const {
    const uint8_t a = gpio_get_level(static_cast<gpio_num_t>(CHANNEL_A_PIN));
    const uint8_t b = gpio_get_level(static_cast<gpio_num_t>(CHANNEL_B_PIN));
    return static_cast<uint8_t>((a << 1) | b);
  }

  void IRAM_ATTR captureRotation() {
    static constexpr int8_t transitions[16] = {
        0, -1, 1, 0,
        1, 0, 0, -1,
        -1, 0, 0, 1,
        0, 1, -1, 0};

    portENTER_CRITICAL_ISR(&rotationMux_);
    const uint8_t currentAB = readAB();
    const uint8_t index =
        static_cast<uint8_t>((previousAB_ << 2) | currentAB);
    rotationAccumulator_ += transitions[index];
    previousAB_ = currentAB;

    if (rotationAccumulator_ >= 4) {
      rotationAccumulator_ = 0;
      if (pendingDetents_ < INT16_MAX) ++pendingDetents_;
    } else if (rotationAccumulator_ <= -4) {
      rotationAccumulator_ = 0;
      if (pendingDetents_ > INT16_MIN) --pendingDetents_;
    }
    portEXIT_CRITICAL_ISR(&rotationMux_);
  }

  Event serviceRotation() {
    int16_t detents;
    portENTER_CRITICAL(&rotationMux_);
    detents = pendingDetents_;
    if (detents > 0) --pendingDetents_;
    else if (detents < 0) ++pendingDetents_;
    portEXIT_CRITICAL(&rotationMux_);

    if (detents > 0) return Event::RotateCW;
    if (detents < 0) return Event::RotateCCW;
    return Event::None;
  }

  Event serviceButton() {
    const uint32_t now = millis();
    const int raw = digitalRead(BUTTON_PIN);

    if (raw != buttonRaw_) {
      buttonRaw_ = raw;
      buttonChangedAt_ = now;
    }

    if (raw != buttonStable_ &&
        static_cast<uint32_t>(now - buttonChangedAt_) >=
            BUTTON_DEBOUNCE_MS) {
      buttonStable_ = raw;
      if (buttonStable_ == LOW) {
        pressedAt_ = now;
        longPressReported_ = false;
      } else {
        if (!longPressReported_) return Event::ButtonShort;
      }
    }

    if (buttonStable_ == LOW && !longPressReported_ &&
        static_cast<uint32_t>(now - pressedAt_) >= LONG_PRESS_MS) {
      longPressReported_ = true;
      return Event::ButtonLong;
    }
    return Event::None;
  }
};

}  // namespace InterRadioEncoder
