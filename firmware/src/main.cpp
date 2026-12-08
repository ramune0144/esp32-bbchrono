#include <Arduino.h>

#include "config.h"
#include "display.h"
#include "gates.h"
#include "measure.h"
#include "net.h"
#include "proto.h"
#include "selftest.h"
#include "serial_cli.h"
#include "storage.h"
#include "web.h"

namespace {

uint32_t s_lastStatus = 0;
uint32_t s_flashUntil = 0;

void ledWrite(bool on) {
  digitalWrite(PIN_STATUS_LED, STATUS_LED_ACTIVE_LOW ? !on : on);
}

void ledUpdate() {
  uint32_t now = millis();
  if (now < s_flashUntil) { ledWrite(true); return; }
  if (gates::beamBlockedTooLong() || selftest::anyWarning()) { ledWrite(true); return; }
  ledWrite((now % 1500) < 40);
}

void reportShot(const Shot& s) {
  cli::onShot(s);
  web::broadcast(proto::shotJson(s));
  s_flashUntil = millis() + 80;
}

void measureTask(void*) {
  RawEvent ev;
  Shot shot;
  shotmath::Reject rej;
  for (;;) {
    gates::poll();
    while (gates::pop(ev)) {
      if (measure::process(ev, shot, rej)) {
        reportShot(shot);
        display::onShot(shot);
      } else if (rej != shotmath::REJ_NONE) {
        String msg = measure::rejectDetail(rej, shot);
        display::onReject(measure::rejectName(rej));
        if (!cli::jsonClientAttached()) Serial.println("reject," + msg);
        web::broadcast(proto::eventJson("reject", msg));
      }
    }
    vTaskDelay(1);
  }
}

void houseTask(void*) {
  for (;;) {
    net::poll();
    web::poll();
    selftest::tick();
    ledUpdate();

    String scan;
    if (net::takeScanResult(scan)) {
      web::broadcast(scan);
      if (cli::jsonClientAttached()) Serial.println(scan);
    }

    uint32_t now = millis();
    if ((uint32_t)(now - s_lastStatus) >= STATUS_PUSH_MS) {
      s_lastStatus = now;
      String st = proto::statusJson();
      web::broadcast(st);
      if (cli::jsonClientAttached()) Serial.println(st);
    }

    if (proto::takeRebootRequest()) {
      Serial.flush();
      vTaskDelay(pdMS_TO_TICKS(400));
      ESP.restart();
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

}

void setup() {
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0) < 1500) delay(10);

  setCpuFrequencyMhz(CPU_FREQ_MHZ);

  pinMode(PIN_STATUS_LED, OUTPUT);
  ledWrite(true);

  storage::begin();
  measure::begin();

  selftest::begin();
  delay(IR_SETTLE_MS);

  gates::begin();
  gates::pause();
  selftest::autoCalibrateIfNeeded();

  selftest::runFull();
  delay(IR_SETTLE_MS);

  {
    String bl = storage::s().blocked_level;
    if (bl == "LOW")       gates::setBlockedLevel(false);
    else if (bl == "HIGH") gates::setBlockedLevel(true);
    else                   gates::autoDetectBlockedLevel();
  }
  gates::resume();

  net::begin();
  web::begin();
  cli::begin();
  cli::printBanner();

  display::begin();
  xTaskCreate(measureTask, "measure", 6144, nullptr, 5, nullptr);
  if (display::present()) {
    xTaskCreate(display::task, "disp", 4096, nullptr, 2, nullptr);
  }
  xTaskCreate(houseTask,   "house",   6144, nullptr, 2, nullptr);
}

void loop() {
  cli::poll();

  String cliLine;
  proto::Src cliSrc;
  if (proto::takeCliRequest(cliLine, cliSrc)) {
    String reply;
    cli::runLine(cliLine, reply);
    if (cliSrc == proto::SRC_WS) {
      web::broadcast(reply);
      web::broadcast(proto::okJson(cliLine));
      web::broadcast(proto::configJson());
      web::broadcast(proto::statusJson());
    } else {
      Serial.print(reply);
      Serial.println(proto::okJson(cliLine));
      Serial.println(proto::configJson());
      Serial.println(proto::statusJson());
    }
  }
  vTaskDelay(1);
}
