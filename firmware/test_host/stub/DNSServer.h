#pragma once
#include <WiFi.h>
enum class DNSReplyCode { NoError, ServerFailure, NonExistentDomain };
class DNSServer {
 public:
  void setErrorReplyCode(DNSReplyCode) {}
  bool start(uint16_t, const char*, const IPAddress&) { return true; }
  void stop() {}
  void processNextRequest() {}
};
