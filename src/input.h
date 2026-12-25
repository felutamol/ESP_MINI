#pragma once
#include <Arduino.h>
#include <esp_timer.h>
#include "config.h"

enum ButtonEvent : uint8_t {
  BTN_NONE = 0,
  BTN_SINGLE_CLICK,
  BTN_DOUBLE_CLICK,
  BTN_TRIPLE_CLICK,
  BTN_LONG_PRESS
};

class ButtonInput {
  static volatile bool     _edgePending;
  static volatile uint32_t _lastEdgeMs;

  bool     _stablePressed  = false;
  bool     _lastRawPressed = false;
  uint32_t _lastBounceMs   = 0;
  uint32_t _pressStartMs   = 0;
  uint32_t _lastReleaseMs  = 0;
  uint32_t _lastDurationMs = 0;
  uint8_t  _clickCount     = 0;
  bool     _longFired      = false;

  bool     _logPressedEvt  = false;
  bool     _logReleasedEvt = false;

  static void IRAM_ATTR isrEdge() {
    _edgePending = true;
    _lastEdgeMs  = static_cast<uint32_t>(esp_timer_get_time() / 1000ULL);
  }

public:
  void begin() {
    pinMode(PIN_BTN_INT, INPUT_PULLUP);
    bool initPressed = (digitalRead(PIN_BTN_INT) == LOW);
    _stablePressed  = initPressed;
    _lastRawPressed = initPressed;
    attachInterrupt(digitalPinToInterrupt(PIN_BTN_INT), isrEdge, CHANGE);
  }

  ButtonEvent poll(uint32_t nowMs) {
    bool sawEdge = false;
    uint32_t edgeTime = nowMs;

    if (_edgePending) {
      noInterrupts();
      sawEdge      = _edgePending;
      edgeTime     = _lastEdgeMs;
      _edgePending = false;
      interrupts();

      if (static_cast<int32_t>(edgeTime - nowMs) > 0) {
        edgeTime = nowMs;
      }
    }

    bool rawPressed = (digitalRead(PIN_BTN_INT) == LOW);
    if (sawEdge || rawPressed != _lastRawPressed) {
      if (rawPressed != _lastRawPressed) {
        _lastRawPressed = rawPressed;
        _lastBounceMs   = sawEdge ? edgeTime : nowMs;
      }
    }

    if (static_cast<int32_t>(nowMs - _lastBounceMs) >= static_cast<int32_t>(EDGE_DEBOUNCE_MS) &&
        rawPressed != _stablePressed) {
      _stablePressed = rawPressed;
      if (_stablePressed) {
        _pressStartMs  = nowMs;
        _longFired     = false;
        _logPressedEvt = true;
      } else {
        _lastDurationMs = nowMs - _pressStartMs;
        _logReleasedEvt = true;
        if (!_longFired) {
          _clickCount++;
          _lastReleaseMs = nowMs;
        }
        _longFired = false;
      }
    }

    if (_stablePressed && !_longFired && (nowMs - _pressStartMs) >= LONG_PRESS_MS) {
      _longFired      = true;
      _clickCount     = 0;
      _lastDurationMs = nowMs - _pressStartMs;
      return BTN_LONG_PRESS;
    }

    if (!_stablePressed && _clickCount > 0 && (nowMs - _lastReleaseMs) >= CLICK_WIN_MS) {
      uint8_t n = _clickCount;
      _clickCount = 0;
      if (n == 1) return BTN_SINGLE_CLICK;
      if (n == 2) return BTN_DOUBLE_CLICK;
      return BTN_TRIPLE_CLICK;
    }

    return BTN_NONE;
  }

  bool consumePressLog() {
    if (!_logPressedEvt) return false;
    _logPressedEvt = false;
    return true;
  }

  bool consumeReleaseLog(uint32_t &durOut) {
    if (!_logReleasedEvt) return false;
    _logReleasedEvt = false;
    durOut = _lastDurationMs;
    return true;
  }

  uint32_t lastDurationMs() const { return _lastDurationMs; }
};

volatile bool     ButtonInput::_edgePending = false;
volatile uint32_t ButtonInput::_lastEdgeMs  = 0;
