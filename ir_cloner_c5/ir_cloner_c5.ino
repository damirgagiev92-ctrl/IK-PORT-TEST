#include <Wire.h>
#include <U8g2lib.h>
#include <IRremote.hpp>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>

// --- РАСПИНОВКА ESP32-C5 SUPERMINI ---
#define IR_RX_PIN    1   // ИК-приёмник (OUT)
#define IR_TX_PIN    0   // ИК-передатчик (DAT)
#define BTN_NEXT     12  // Кнопка 1: Листать (RXD)
#define BTN_SEL      11  // Кнопка 2: Выбрать / Выстрелить (TXD)
#define BTN_VGND     10  // Виртуальный GND для кнопок
#define OLED_SDA     8   // Экран SDA
#define OLED_SCL     9   // Экран SCL

// Драйверы экрана (SH1106 по умолчанию, SSD1306 если зажать NEXT при старте)
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2_sh(U8G2_R0, U8X8_PIN_NONE);
U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2_ssd(U8G2_R0, U8X8_PIN_NONE);
U8G2* oled = &u8g2_sh;

WebServer server(80);
Preferences prefs;

String oledInfo = "DRIVER: SH1106 (SDA=8, SCL=9)";
String lastStatus = "GOTOV K RABOTE";

struct SavedIR {
  char title[12];
  char sub[24];
  IRData data;
  bool valid;
};

#define MAX_SLOTS 10
SavedIR slots[MAX_SLOTS];
int slotCount = 0;
int cursor = 0;

void saveToFlash() {
  prefs.begin("bruce_ir", false);
  prefs.putInt("count", slotCount);
  prefs.putBytes("slots", slots, sizeof(slots));
  prefs.end();
}

void loadFromFlash() {
  prefs.begin("bruce_ir", true);
  slotCount = prefs.getInt("count", 0);
  if (slotCount < 0 || slotCount > MAX_SLOTS) slotCount = 0;
  if (slotCount > 0) {
    prefs.getBytes("slots", slots, sizeof(slots));
  }
  prefs.end();
}

void clearFlash() {
  slotCount = 0;
  cursor = 0;
  memset(slots, 0, sizeof(slots));
  prefs.begin("bruce_ir", false);
  prefs.clear();
  prefs.end();
}

void drawBruceMenu() {
  oled->clearBuffer();

  // Жёлтая верхняя шапка
  oled->setDrawColor(1);
  oled->drawBox(0, 0, 128, 15);
  oled->setDrawColor(0);
  oled->setFont(u8g2_font_6x12_tr);
  oled->drawStr(4, 11, "BRUCE IR");
  char cntBuf[12];
  snprintf(cntBuf, sizeof(cntBuf), "[%d/%d]", slotCount, MAX_SLOTS);
  oled->drawStr(88, 11, cntBuf);

  // Голубая центральная карточка
  oled->setDrawColor(1);
  oled->drawRFrame(2, 18, 124, 34, 4);

  if (cursor == 0) {
    oled->setFont(u8g2_font_10x20_tr);
    oled->drawStr(28, 42, "ZAPISAT");
  } else {
    int idx = cursor - 1;
    oled->drawBox(6, 22, 24, 26);
    oled->setDrawColor(0);
    oled->setFont(u8g2_font_10x20_tr);
    char numBuf[4];
    snprintf(numBuf, sizeof(numBuf), "%d", cursor);
    oled->drawStr(13, 42, numBuf);

    oled->setDrawColor(1);
    oled->setFont(u8g2_font_9x15B_tr);
    oled->drawStr(36, 35, slots[idx].title);

    oled->setFont(u8g2_font_6x10_tr);
    oled->drawStr(36, 47, slots[idx].sub);
  }

  // Нижняя панель
  oled->setFont(u8g2_font_6x10_tr);
  oled->drawStr(4, 62, "[RX] NEXT");
  oled->drawStr(74, 62, cursor == 0 ? "[TX] REC" : "[TX] FIRE");
  oled->sendBuffer();
}

void showScreenMsg(const char* big, const char* small) {
  oled->clearBuffer();
  oled->setDrawColor(1);
  oled->drawBox(0, 0, 128, 15);
  oled->setDrawColor(0);
  oled->setFont(u8g2_font_6x12_tr);
  oled->drawStr(4, 11, "BRUCE // IR MODULE");

  oled->setDrawColor(1);
  oled->setFont(u8g2_font_10x20_tr);
  oled->drawStr(14, 38, big);

  oled->setFont(u8g2_font_6x10_tr);
  oled->drawStr(10, 56, small);
  oled->sendBuffer();
}

void recordSignal() {
  if (slotCount >= MAX_SLOTS) {
    lastStatus = "PAMYAT POLNA (10/10)";
    showScreenMsg("FULL!", "Max 10 slots");
    delay(1200);
    drawBruceMenu();
    return;
  }

  showScreenMsg("ZHDU...", "Nazhmi pult (8s)");
  lastStatus = "ZHDU PULT (8 SEK)...";
  IrReceiver.resume();
  unsigned long start = millis();

  while (millis() - start < 8000) {
    if (IrReceiver.decode()) {
      if (IrReceiver.decodedIRData.protocol == UNKNOWN || IrReceiver.decodedIRData.numberOfBits == 0) {
        IrReceiver.resume();
        lastStatus = "OSHIBKA: NEIZVESTNIY SIGNAL";
        showScreenMsg("OSHIBKA!", "Signal ne chitaetsya");
        delay(1200);
        drawBruceMenu();
        return;
      }

      slots[slotCount].data = IrReceiver.decodedIRData;
      slots[slotCount].valid = true;

      String proto = getProtocolString(IrReceiver.decodedIRData.protocol);
      proto.toUpperCase();
      if (proto.length() > 7) proto = proto.substring(0, 7);
      strncpy(slots[slotCount].title, proto.c_str(), sizeof(slots[slotCount].title) - 1);
      slots[slotCount].title[sizeof(slots[slotCount].title) - 1] = '\0';

      snprintf(slots[slotCount].sub, sizeof(slots[slotCount].sub), "CMD: 0x%X", (unsigned int)IrReceiver.decodedIRData.command);

      slotCount++;
      cursor = slotCount;
      saveToFlash();
      IrReceiver.resume();

      lastStatus = "SOHRANENO: " + String(slots[slotCount - 1].title) + " " + String(slots[slotCount - 1].sub);
      showScreenMsg("GOTOVO!", slots[slotCount - 1].sub);
      delay(1000);
      drawBruceMenu();
      return;
    }
    delay(20);
  }

  lastStatus = "PUSTO: PULT NE OTVETIL";
  showScreenMsg("PUSTO!", "Pult ne otvetil");
  delay(1200);
  drawBruceMenu();
}

void sendSignal(int idx) {
  if (idx < 0 || idx >= slotCount || !slots[idx].valid) return;
  showScreenMsg("VYSTREL!", slots[idx].title);
  IrSender.write(&slots[idx].data, 3);
  lastStatus = "VYSTREL: " + String(slots[idx].title) + " (" + String(slots[idx].sub) + ")";
  delay(400);
  drawBruceMenu();
}

String buildHtml() {
  String h = "<!DOCTYPE html><html><head><meta charset='utf-8'>";
  h += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
  h += "<title>BRUCE C5 IR</title><style>";
  h += "body{background:#0b0b0d;color:#ff6a00;font-family:monospace;margin:0;padding:14px;text-align:center;}";
  h += ".hdr{background:#ff6a00;color:#000;padding:10px;font-weight:bold;font-size:20px;border-radius:6px;}";
  h += ".st{border:1px solid #ff6a00;padding:10px;margin:12px 0;border-radius:6px;color:#fff;background:#16161a;}";
  h += ".btn{display:block;width:100%;padding:16px;margin:10px 0;background:#ff6a00;color:#000;font-weight:bold;";
  h += "font-size:18px;border:none;border-radius:8px;text-decoration:none;box-sizing:border-box;}";
  h += ".clr{display:block;width:100%;padding:10px;margin:16px 0;background:#222;color:#ff4444;border:1px solid #ff4444;border-radius:8px;text-decoration:none;box-sizing:border-box;}";
  h += ".card{border:2px solid #ff6a00;border-radius:8px;padding:12px;margin:10px 0;background:#141418;text-align:left;}";
  h += ".fire{float:right;background:#ff6a00;color:#000;padding:10px 16px;border-radius:6px;text-decoration:none;font-weight:bold;}";
  h += "</style></head><body>";
  h += "<div class='hdr'>BRUCE // ESP32-C5 IR</div>";
  h += "<div class='st'>" + lastStatus + "<br><small style='color:#888'>" + oledInfo + "</small></div>";
  h += "<a class='btn' href='/rec'>[+] ZAPISAT PULT (8s)</a>";

  for (int i = 0; i < slotCount; i++) {
    h += "<div class='card'><a class='fire' href='/fire?id=" + String(i) + "'>FIRE</a>";
    h += "<b style='font-size:18px;color:#fff'>" + String(i + 1) + ". " + String(slots[i].title) + "</b><br>";
    h += "<span style='color:#aaa'>" + String(slots[i].sub) + "</span></div>";
  }
  if (slotCount == 0) h += "<p style='color:#666'>Net sohranennyh pultov [0/10]</p>";
  else h += "<a class='clr' href='/clear'>[X] OCHISTIT PAMYAT</a>";
  h += "</body></html>";
  return h;
}

void handleRoot() { server.send(200, "text/html", buildHtml()); }
void handleRec() { recordSignal(); server.sendHeader("Location", "/"); server.send(303); }
void handleFire() {
  if (server.hasArg("id")) sendSignal(server.arg("id").toInt());
  server.sendHeader("Location", "/");
  server.send(303);
}
void handleClear() {
  clearFlash();
  lastStatus = "PAMYAT OCHISHENA";
  drawBruceMenu();
  server.sendHeader("Location", "/");
  server.send(303);
}

void setup() {
  pinMode(BTN_VGND, OUTPUT);
  digitalWrite(BTN_VGND, LOW);
  pinMode(BTN_NEXT, INPUT_PULLUP);
  pinMode(BTN_SEL, INPUT_PULLUP);

  loadFromFlash();

  Wire.begin(OLED_SDA, OLED_SCL);
  if (digitalRead(BTN_NEXT) == LOW) {
    oled = &u8g2_ssd;
    oledInfo = "DRIVER: SSD1306 (SDA=8, SCL=9)";
  }
  oled->setI2CAddress(0x3C * 2);
  oled->begin();
  oled->setContrast(255);
  drawBruceMenu();

  IrReceiver.begin(IR_RX_PIN, DISABLE_LED_FEEDBACK);
  IrSender.begin(IR_TX_PIN);

  WiFi.mode(WIFI_AP);
  WiFi.softAP("BRUCE-C5-IR", "12345678");

  server.on("/", handleRoot);
  server.on("/rec", handleRec);
  server.on("/fire", handleFire);
  server.on("/clear", handleClear);
  server.begin();
}

void loop() {
  server.handleClient();

  if (digitalRead(BTN_NEXT) == LOW) {
    delay(40);
    if (digitalRead(BTN_NEXT) == LOW) {
      int totalItems = slotCount + 1;
      cursor = (cursor + 1) % totalItems;
      drawBruceMenu();
      while (digitalRead(BTN_NEXT) == LOW) delay(10);
    }
  }

  if (digitalRead(BTN_SEL) == LOW) {
    delay(40);
    if (digitalRead(BTN_SEL) == LOW) {
      if (cursor == 0) recordSignal();
      else sendSignal(cursor - 1);
      while (digitalRead(BTN_SEL) == LOW) delay(10);
    }
  }
}
