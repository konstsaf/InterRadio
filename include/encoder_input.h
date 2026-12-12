#pragma once

#include <Arduino.h>
#include <soc/gpio_struct.h>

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

    noInterrupts();
    const uint32_t levels = GPIO.in;
    previousAB_ = static_cast<uint8_t>(
        (((levels >> CHANNEL_A_PIN) & 1U) << 1) |
        ((levels >> CHANNEL_B_PIN) & 1U));
    rotationAccumulator_ = 0;
    pendingDetents_ = 0;
    buttonInterruptSeen_ = false;
    interrupts();

    buttonRaw_ = digitalRead(BUTTON_PIN);
    buttonStable_ = buttonRaw_;
    buttonChangedAt_ = millis();

    // begin() can be called once by the boot menu and again by normal
    // startup. Detach first so the object never accumulates registrations.
    detachInterrupt(CHANNEL_A_PIN);
    detachInterrupt(CHANNEL_B_PIN);
    detachInterrupt(BUTTON_PIN);

    // Both quadrature channels are edge-triggered. The ISR only samples the
    // GPIO input register and updates fixed-size counters; application work
    // remains in service() on the main loop.
    attachInterruptArg(CHANNEL_A_PIN, handleRotationInterrupt, this, CHANGE);
    attachInterruptArg(CHANNEL_B_PIN, handleRotationInterrupt, this, CHANGE);
    attachInterruptArg(BUTTON_PIN, handleButtonInterrupt, this, CHANGE);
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
  volatile uint8_t previousAB_ = 0;
  volatile int8_t rotationAccumulator_ = 0;
  volatile int16_t pendingDetents_ = 0;
  volatile bool buttonInterruptSeen_ = false;
  int buttonRaw_ = HIGH;
  int buttonStable_ = HIGH;
  uint32_t buttonChangedAt_ = 0;
  uint32_t pressedAt_ = 0;
  bool longPressReported_ = false;
  Event pendingEvent_ = Event::None;

  static void IRAM_ATTR handleRotationInterrupt(void* context) {
    Input* self = static_cast<Input*>(context);

    // GPIO 10..12 are on the lower GPIO bank on ESP32-S3. Keep the register
    // read and quadrature decoder inline here to avoid flash-resident helper
    // calls from the interrupt context.
    const uint32_t levels = GPIO.in;
    const uint8_t currentAB = static_cast<uint8_t>(
        (((levels >> CHANNEL_A_PIN) & 1U) << 1) |
        ((levels >> CHANNEL_B_PIN) & 1U));
    const uint8_t previousAB = self->previousAB_;
    const uint8_t changed = static_cast<uint8_t>(previousAB ^ currentAB);

    if (changed == 1U || changed == 2U) {
      const bool directionPositive =
          ((previousAB & 1U) != 0U) != ((currentAB & 2U) != 0U);
      const int8_t accumulated = static_cast<int8_t>(
          self->rotationAccumulator_ + (directionPositive ? 1 : -1));
      self->rotationAccumulator_ = accumulated;

      if (accumulated >= 4) {
        self->rotationAccumulator_ = 0;
        const int16_t pending = self->pendingDetents_;
        if (pending < 32767) {
          self->pendingDetents_ = static_cast<int16_t>(pending + 1);
        }
      } else if (accumulated <= -4) {
        self->rotationAccumulator_ = 0;
        const int16_t pending = self->pendingDetents_;
        if (pending > -32768) {
          self->pendingDetents_ = static_cast<int16_t>(pending - 1);
        }
      }
    } else if (changed == 3U) {
      // Both bits changed before the ISR sampled them: discard this invalid
      // transition and resynchronize to the current electrical state.
      self->rotationAccumulator_ = 0;
    }

    self->previousAB_ = currentAB;
  }

  static void IRAM_ATTR handleButtonInterrupt(void* context) {
    static_cast<Input*>(context)->buttonInterruptSeen_ = true;
  }

  Event serviceRotation() {
    int16_t detents;
    noInterrupts();
    detents = pendingDetents_;
    if (detents > 0) {
      pendingDetents_ = static_cast<int16_t>(detents - 1);
    } else if (detents < 0) {
      pendingDetents_ = static_cast<int16_t>(detents + 1);
    }
    interrupts();

    if (detents > 0) return Event::RotateCW;
    if (detents < 0) return Event::RotateCCW;
    return Event::None;
  }

  Event serviceButton() {
    // The GPIO interrupt marks an edge; debounce and press-duration
    // classification deliberately remain in the main loop.
    noInterrupts();
    const bool edgeSeen = buttonInterruptSeen_;
    buttonInterruptSeen_ = false;
    interrupts();

    const uint32_t now = millis();
    const int raw = digitalRead(BUTTON_PIN);
    if (edgeSeen && raw != buttonRaw_) {
      buttonRaw_ = raw;
      buttonChangedAt_ = now;
    }

    // Continue checking the debounce timer even when no new edge arrives.
    if (buttonRaw_ != buttonStable_ &&
        static_cast<uint32_t>(now - buttonChangedAt_) >=
            BUTTON_DEBOUNCE_MS) {
      buttonStable_ = buttonRaw_;
      if (buttonStable_ == LOW) {
        pressedAt_ = now;
        longPressReported_ = false;
      } else if (!longPressReported_) {
        return Event::ButtonShort;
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
