#include "web.h"

#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>

#include "config.h"
#include "net.h"
#include "proto.h"
#include "storage.h"
#include "web_assets.h"

namespace web {
namespace {

AsyncWebServer    s_server(80);
AsyncWebSocket    s_ws("/ws");
uint32_t          s_lastHb = 0;

void sendLines(AsyncWebSocketClient* c, const String& payload) {
  int start = 0;
  while (start < (int)payload.length()) {
    int nl = payload.indexOf('\n', start);
    if (nl < 0) nl = payload.length();
    if (nl > start) {
      String line = payload.substring(start, nl);
      if (c) c->text(line);
      else   s_ws.textAll(line);
    }
    start = nl + 1;
  }
}

void sendPage(AsyncWebServerRequest* req, bool asDownload) {
  AsyncWebServerResponse* res =
      req->beginResponse(200, "text/html", INDEX_HTML_GZ, INDEX_HTML_GZ_LEN);
  res->addHeader("Content-Encoding", "gzip");
  res->addHeader("Cache-Control", "no-cache");
  if (asDownload) res->addHeader("Content-Disposition", "attachment; filename=\"webserial.html\"");
  req->send(res);
}

void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
               AwsEventType type, void* arg, uint8_t* data, size_t len) {
  (void)server;
  if (type == WS_EVT_CONNECT) {
    client->keepAlivePeriod(WS_KEEPALIVE_S);
    if (client->client()) client->client()->setAckTimeout(WS_ACK_TIMEOUT_MS);
    sendLines(client, proto::configJson());
    sendLines(client, proto::historyJson());
    sendLines(client, proto::statusJson());
    return;
  }
  if (type != WS_EVT_DATA) return;

  AwsFrameInfo* info = (AwsFrameInfo*)arg;
  if (!info->final || info->index != 0 || info->len != len) return;
  if (info->opcode != WS_TEXT) return;

  String msg;
  msg.reserve(len + 1);
  for (size_t i = 0; i < len; i++) msg += (char)data[i];
  msg.trim();
  if (!msg.startsWith("{")) return;

  String reply = proto::handleCommand(msg, proto::SRC_WS);
  sendLines(nullptr, reply);
}

void redirectToPortal(AsyncWebServerRequest* req) {
  String url = "http://" + net::ip() + "/";
  AsyncWebServerResponse* res = req->beginResponse(302, "text/plain", "redirect");
  res->addHeader("Location", url.c_str());
  req->send(res);
}

}

bool s_started = false;

void begin() {
  if (s_started || net::mode() == net::MODE_OFF) return;
  s_ws.onEvent(onWsEvent);
  s_server.addHandler(&s_ws);

  s_server.on("/", HTTP_GET, [](AsyncWebServerRequest* r) { sendPage(r, false); });
  s_server.on("/index.html", HTTP_GET, [](AsyncWebServerRequest* r) { sendPage(r, false); });
  s_server.on("/webserial.html", HTTP_GET, [](AsyncWebServerRequest* r) {
    sendPage(r, r->hasParam("dl"));
  });

  s_server.on("/api/info", HTTP_GET, [](AsyncWebServerRequest* r) {
    String j = "{\"type\":\"info\",\"device\":\"chrono\",\"fw\":\"" FW_VERSION
               "\",\"proto_version\":" + String(PROTO_VERSION) +
               ",\"ws\":\"/ws\"}";
    AsyncWebServerResponse* res = r->beginResponse(200, "application/json", j);
    res->addHeader("Cache-Control", "no-store");
    r->send(res);
  });

  const char* portalPaths[] = {"/generate_204", "/gen_204", "/hotspot-detect.html",
                               "/library/test/success.html", "/ncsi.txt",
                               "/connecttest.txt", "/redirect", "/fwlink",
                               "/canonical.html", "/success.txt"};
  for (const char* p : portalPaths)
    s_server.on(p, HTTP_GET, [](AsyncWebServerRequest* r) { redirectToPortal(r); });

  s_server.onNotFound([](AsyncWebServerRequest* r) {
    if (net::mode() == net::MODE_AP) redirectToPortal(r);
    else r->send(404, "text/plain", "not found");
  });

  s_server.begin();
  s_started = true;
}

void poll() {
  if (!s_started) { begin(); return; }
  s_ws.cleanupClients();

  if (s_ws.count() == 0) return;
  const uint32_t now = millis();
  if (now - s_lastHb < WS_HB_MS) return;
  s_lastHb = now;
  char line[40];
  snprintf(line, sizeof(line), "{\"type\":\"hb\",\"up\":%lu}", (unsigned long)now);
  s_ws.textAll(line);
}

void broadcast(const String& payload) {
  if (s_ws.count() == 0) return;
  sendLines(nullptr, payload);
}

int clientCount() { return (int)s_ws.count(); }

}
