#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string>
#include <ctype.h>

class String {
 public:
  std::string s;
  String() {}
  String(const char* p) : s(p ? p : "") {}
  String(const std::string& x) : s(x) {}
  String(char c) { s = std::string(1, c); }
  String(int v) { char b[32]; snprintf(b, 32, "%d", v); s = b; }
  String(long v) { char b[32]; snprintf(b, 32, "%ld", v); s = b; }
  String(unsigned v) { char b[32]; snprintf(b, 32, "%u", v); s = b; }
  String(unsigned long v) { char b[32]; snprintf(b, 32, "%lu", v); s = b; }
  String(double v, int dec) { char b[64]; snprintf(b, 64, "%.*f", dec, v); s = b; }
  String(float v, int dec) { char b[64]; snprintf(b, 64, "%.*f", dec, (double)v); s = b; }
  const char* c_str() const { return s.c_str(); }
  size_t length() const { return s.size(); }
  char operator[](size_t i) const { return s[i]; }
  void trim() { while (!s.empty() && isspace((unsigned char)s.front())) s.erase(s.begin());
                while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back(); }
  void toLowerCase() { for (auto& c : s) c = tolower((unsigned char)c); }
  int indexOf(char c, int from = 0) const { auto p = s.find(c, from); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(const char* c, int from = 0) const { auto p = s.find(c, from); return p == std::string::npos ? -1 : (int)p; }
  int lastIndexOf(char c) const { auto p = s.rfind(c); return p == std::string::npos ? -1 : (int)p; }
  String substring(int a) const { return String(s.substr(a)); }
  String substring(int a, int b) const { return String(s.substr(a, b - a)); }
  bool startsWith(const char* p) const { return s.rfind(p, 0) == 0; }
  bool startsWith(const String& p) const { return s.rfind(p.s, 0) == 0; }
  bool endsWith(const char* p) const { size_t n = strlen(p); return s.size() >= n && s.compare(s.size()-n, n, p) == 0; }
  float toFloat() const { return (float)atof(s.c_str()); }
  long toInt() const { return atol(s.c_str()); }
  void replace(const char* a, const char* b) { size_t p = 0; size_t la = strlen(a);
    while ((p = s.find(a, p)) != std::string::npos) { s.replace(p, la, b); p += strlen(b); } }
  void reserve(size_t) {}
  String& operator+=(const String& o) { s += o.s; return *this; }
  String& operator+=(const char* o) { s += o; return *this; }
  String& operator+=(char o) { s += o; return *this; }
  bool operator==(const String& o) const { return s == o.s; }
  bool operator==(const char* o) const { return s == o; }
  bool operator!=(const String& o) const { return s != o.s; }
  bool operator!=(const char* o) const { return s != o; }
};
inline String operator+(const String& a, const String& b) { return String(a.s + b.s); }
inline String operator+(const String& a, const char* b) { return String(a.s + b); }
inline String operator+(const char* a, const String& b) { return String(std::string(a) + b.s); }
inline String operator+(const String& a, char b) { return String(a.s + b); }
inline String operator+(const String& a, int b) { return a + String(b); }
inline String operator+(const String& a, long b) { return a + String(b); }
inline String operator+(const String& a, unsigned b) { return a + String(b); }
inline String operator+(const String& a, unsigned long b) { return a + String(b); }
inline String operator+(const String& a, double b) { return a + String(b, 2); }

#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#define IRAM_ATTR
#define PROGMEM
typedef uint8_t byte;
extern uint64_t sim_now_us;
extern uint32_t sim_cycles;
inline uint32_t millis() { return (uint32_t)(sim_now_us / 1000ULL); }
inline uint64_t micros() { return sim_now_us; }
inline void delay(uint32_t) {}
inline void delayMicroseconds(uint32_t) {}
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline int  digitalRead(int) { return 0; }
inline int      analogRead(int) { return 0; }
inline uint32_t analogReadMilliVolts(int) { return 0; }
inline void analogReadResolution(int) {}
enum adc_attenuation_t { ADC_0db, ADC_2_5db, ADC_6db, ADC_11db };
inline void analogSetPinAttenuation(int, adc_attenuation_t) {}
inline bool ledcAttachChannel(uint8_t, uint32_t, uint8_t, uint8_t) { return true; }
inline bool ledcDetach(uint8_t) { return true; }
inline bool ledcWrite(uint8_t, uint32_t) { return true; }
inline uint32_t ledcReadFreq(uint8_t) { return 20000; }
#define log_i(...) ((void)0)
#define log_w(...) ((void)0)
#define log_e(...) ((void)0)

inline bool setCpuFrequencyMhz(uint32_t) { return true; }
inline uint32_t getCpuFrequencyMhz() { return 160; }

struct SerialStub {
  bool quiet = false;
  void begin(unsigned long) {}
  int available() { return 0; }
  int read() { return -1; }
  void println(const String& v) { if (!quiet) printf("%s\n", v.c_str()); }
  void println(const char* v) { if (!quiet) printf("%s\n", v); }
  void print(const String& v) { if (!quiet) printf("%s", v.c_str()); }
  void print(const char* v) { if (!quiet) printf("%s", v); }
  void flush() { fflush(stdout); }
  operator bool() const { return true; }
};
extern SerialStub Serial;

struct EspStub { uint32_t getFreeHeap() { return 100000; } void restart() {} };
extern EspStub ESP;

typedef void* SemaphoreHandle_t;
typedef void* TaskHandle_t;
typedef uint32_t TickType_t;
typedef int BaseType_t;
#define portMAX_DELAY 0xffffffff
#define pdMS_TO_TICKS(x) (x)
#define pdTRUE 1
#define pdFALSE 0
#define portMUX_INITIALIZER_UNLOCKED {}
struct portMUX_TYPE { int dummy; };
inline void portENTER_CRITICAL(portMUX_TYPE*) {}
inline void portEXIT_CRITICAL(portMUX_TYPE*) {}
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return (SemaphoreHandle_t)1; }
inline BaseType_t xSemaphoreTake(SemaphoreHandle_t, TickType_t) { return 1; }
inline BaseType_t xSemaphoreGive(SemaphoreHandle_t) { return 1; }
inline void vTaskDelay(TickType_t) {}
inline BaseType_t xTaskCreate(void (*)(void*), const char*, uint32_t, void*, int, TaskHandle_t*) { return 1; }
