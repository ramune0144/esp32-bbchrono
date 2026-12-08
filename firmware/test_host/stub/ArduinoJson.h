#pragma once
#include <Arduino.h>
struct DeserializationError {
  bool err = false;
  operator bool() const { return err; }
  const char* c_str() const { return "ok"; }
};
struct JsonVariant {
  template <typename T> bool is() const { return true; }
  template <typename T> T as() const { return T(); }
  operator const char*() const { return ""; }
  String operator|(const char* d) const { return String(d); }
  bool operator|(bool d) const { return d; }
  float operator|(float d) const { return d; }
  long operator|(long d) const { return d; }
};
struct JsonDocument {
  JsonVariant operator[](const char*) const { return JsonVariant(); }
};
inline DeserializationError deserializeJson(JsonDocument&, const String&) { return DeserializationError(); }
