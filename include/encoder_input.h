#pragma once

#include <Arduino.h>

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

    previousAB_ = readAB();
    buttonRaw_ = digitalRead(BUTTON_PIN);
    buttonStable_ = buttonRaw_;
    buttonChangedAt_ = millis();

    Serial.printf(
        "[ENCODER] Ready: SW=GPIO%u, A=GPIO%u, B=GPIO%u; "
        "initial AB=%u%u, button=%s\n",
        BUTTON_PIN, CHANNEL_A_PIN, CHANNEL_B_PIN,
        (previousAB_ >> 1) & 1U, previousAB_ & 1U,
        buttonStable_ == LOW ? "pressed" : "released");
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
  uint8_t previousAB_ = 0;
  int8_t rotationAccumulator_ = 0;
  int buttonRaw_ = HIGH;
  int buttonStable_ = HIGH;
  uint32_t buttonChangedAt_ = 0;
  uint32_t pressedAt_ = 0;
  bool longPressReported_ = false;
  Event pendingEvent_ = Event::None;

  uint8_t readAB() const {
    const uint8_t a = digitalRead(CHANNEL_A_PIN) == HIGH ? 1U : 0U;
    const uint8_t b = digitalRead(CHANNEL_B_PIN) == HIGH ? 1U : 0U;
    return static_cast<uint8_t>((a << 1) | b);
  }

  Event serviceRotation() {
    // Polling avoids an interrupt handler and keeps encoder handling out of
    // the audio callback path. Invalid two-bit jumps are ignored.
    static const int8_t transitions[16] = {
        0, -1, 1, 0,
        1, 0, 0, -1,
        -1, 0, 0, 1,
        0, 1, -1, 0};

    const uint8_t currentAB = readAB();
    const uint8_t index =
        static_cast<uint8_t>((previousAB_ << 2) | currentAB);
    rotationAccumulator_ += transitions[index];
    previousAB_ = currentAB;

    if (rotationAccumulator_ >= 4) {
      rotationAccumulator_ = 0;
      return Event::RotateCW;
    }
    if (rotationAccumulator_ <= -4) {
      rotationAccumulator_ = 0;
      return Event::RotateCCW;
    }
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
        const uint32_t duration = now - pressedAt_;
        if (!longPressReported_) {
          Serial.printf("[ENCODER] BUTTON SHORT (%lu ms)\n",
                        static_cast<unsigned long>(duration));
          return Event::ButtonShort;
        }
      }
    }

    if (buttonStable_ == LOW && !longPressReported_ &&
        static_cast<uint32_t>(now - pressedAt_) >= LONG_PRESS_MS) {
      longPressReported_ = true;
      Serial.printf("[ENCODER] BUTTON LONG (%lu ms)\n",
                    static_cast<unsigned long>(now - pressedAt_));
      return Event::ButtonLong;
    }
    return Event::None;
  }
};

}  // namespace InterRadioEncoder
