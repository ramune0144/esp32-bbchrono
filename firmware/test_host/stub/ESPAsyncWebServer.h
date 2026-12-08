#pragma once
#include <Arduino.h>
#include <functional>
#define HTTP_GET 1
enum AwsEventType { WS_EVT_CONNECT, WS_EVT_DISCONNECT, WS_EVT_DATA, WS_EVT_PONG, WS_EVT_ERROR };
enum AwsFrameType { WS_CONTINUATION, WS_TEXT, WS_BINARY };
struct AwsFrameInfo { bool final; uint64_t index; uint64_t len; uint8_t opcode; };
class AsyncWebServerResponse {
 public:
  void addHeader(const char*, const char*) {}
};
class AsyncWebServerRequest {
 public:
  AsyncWebServerResponse* beginResponse(int, const char*, const uint8_t*, size_t) { return new AsyncWebServerResponse(); }
  AsyncWebServerResponse* beginResponse(int, const char*, const String&) { return new AsyncWebServerResponse(); }
  void send(AsyncWebServerResponse*) {}
  void send(int, const char*, const char*) {}
  bool hasParam(const char*) { return false; }
};
class AsyncWebSocketClient {
 public:
  void text(const String&) {}
};
class AsyncWebSocket {
 public:
  AsyncWebSocket(const char*) {}
  typedef std::function<void(AsyncWebSocket*, AsyncWebSocketClient*, AwsEventType, void*, uint8_t*, size_t)> Handler;
  void onEvent(Handler) {}
  void textAll(const String&) {}
  void cleanupClients() {}
  size_t count() { return 0; }
};
class AsyncWebServer {
 public:
  AsyncWebServer(int) {}
  typedef std::function<void(AsyncWebServerRequest*)> Req;
  void on(const char*, int, Req) {}
  void onNotFound(Req) {}
  void addHandler(AsyncWebSocket*) {}
  void begin() {}
};
