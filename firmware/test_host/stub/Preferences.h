#pragma once
#include <Arduino.h>
class Preferences {
 public:
  bool begin(const char*, bool) { return true; }
  void end() {}
  bool clear() { return true; }
  String getString(const char*, const char* def = "") { return String(def); }
  float getFloat(const char*, float def) { return def; }
  int32_t getInt(const char*, int32_t def) { return def; }
  bool  getBool(const char*, bool def) { return def; }
  bool  isKey(const char*) { return false; }
  size_t putString(const char*, const String& v) { return v.length(); }
  size_t putString(const char*, const char* v) { return strlen(v); }
  size_t putFloat(const char*, float) { return 4; }
  size_t putInt(const char*, int32_t) { return 4; }
  size_t putBool(const char*, bool) { return 1; }
};
