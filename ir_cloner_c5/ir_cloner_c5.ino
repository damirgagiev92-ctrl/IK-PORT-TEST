#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <IRremote.hpp>
#include <WiFi.h>
#include <WebServer.h>

// --- ТВОИ ПИНЫ ESP32-C5 SUPERMINI ---
#define IR_RX_PIN    1   // ИК-приёмник (OUT)
#define IR_TX_PIN    0   // ИК-передатчик (DAT)
#define BTN_NEXT     12  // Кнопка 1: Листать (RXD)
#define BTN_SEL      11  // Кнопка 2: Выбрать / Выстрелить (TXD)
#define BTN_VGND     10  // Виртуальный GND для кнопок
#define OLED_SDA     8   // Экран SDA
#define OLED_SCL     9   // Экран SCL

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
WebServer server(80);

bool oledOk = false;
String oledInfo = "OLED: NOT FOUND";
String lastStatus = "GOTOV K RABOTE";

struct SavedIR {
  String title;
  String sub;
  IRData data;
  bool valid;
};

#define MAX_SLOTS 10
SavedIR slots[MAX_SLOTS];
int slotCount = 0;
int cursor = 0;

bool initCleanOLED() {
  // 1. Чистый запуск 8 (SDA), 9 (SCL) без Wire.end()
  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.setClock(100000);
  if (display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    oledInfo = "OK: 0x3C (SDA=8, SCL=9)";
    return true;
  }
  if (display.begin(SSD1306_SWITCHCAPVCC, 0x3D)) {
    oledInfo = "OK: 0x3D (SDA=8, SCL=9)";
    return true;
  }

  // 2. Если провода SDA/SCL перепутаны местами (9 и 8)
  Wire.setPins(OLED_SCL, OLED_SDA);
  if (display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    oledInfo = "OK: 0x3C (SDA=9, SCL=8)";
    return true;
  }
  if (display.begin(SSD1306_SWITCHCAPVCC, 0x3D)) {
    oledInfo = "OK: 0x3D (SDA=9, SCL=8)";
    return true;
  }

  return false;
}

void drawBruceMenu() {
  if (!oledOk) return;
  display.clearDisplay();
  display.fillRect(0, 0, 128, 14, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  display.setTextSize(1);
  display.setCursor(4, 3);
  display.print("BRUCE IR");
  display.setCursor(86, 3);
  display.printf("[%d/%d]", slotCount, MAX_SLOTS);

  display.drawRoundRect(2, 18, 124, 34, 4, SSD1306_WHITE);
  if (cursor == 0) {
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(2);
    display.setCursor(22, 27);
    display.print("ZAPISAT");
  } else {
    int idx = cursor - 1;
    display.fillRect(6, 22, 24, 26, SSD1306_WHITE);
    display.setTextColor(SSD1306_BLACK);
    display.setTextSize(2);
    display.setCursor(12, 27);
    display.print(cursor);

    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(2);
    display.setCursor(36, 22);
    display.print(slots[idx].title);

    display.setTextSize(1);
    display.setCursor(36, 40);
    display.print(slots[idx].sub);
  }
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(4, 55);
  display.print("[RX] NEXT  [TX] OK");
  display.display();
}

void recordSignal() {
  if (slotCount >= MAX_SLOTS) {
    lastStatus = "PAMYAT POLNA (10/10)";
    return;
  }
  if (oledOk) {
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(2);
    display.setCursor(16, 20);
    display.print("ZHDU...");
    display.setTextSize(1);
    display.setCursor(10, 44);
    display.print("Nazhmi pult (8s)");
    display.display();
  }
  lastStatus = "ZHDU PULT (8 SEK)...";
  IrReceiver.resume();
  unsigned long start = millis();

  while (millis() - start < 8000) {
    if (IrReceiver.decode()) {
      if (IrReceiver.decodedIRData.protocol == UNKNOWN || IrReceiver.decodedIRData.numberOfBits == 0) {
        IrReceiver.resume();
        lastStatus = "OSHIBKA: NEIZVESTNIY SIGNAL";
        drawBruceMenu();
        return;
      }

      slots[slotCount].data = IrReceiver.decodedIRData;
      slots[slotCount].valid = true;

      String proto = getProtocolString(IrReceiver.decodedIRData.protocol);
      proto.toUpperCase();
      if (proto.length() > 7) proto = proto.substring(0, 7);
      slots[slotCount].title = proto;

      char subBuf[24];
      snprintf(subBuf, sizeof(subBuf), "CMD: 0x%X", (unsigned int)IrReceiver.decodedIRData.command);
      slots[slotCount].sub = String(subBuf);

      slotCount++;
      cursor = slotCount;
      IrReceiver.resume();
      lastStatus = "ZAPISANO: " + proto + " " + String(subBuf);
      drawBruceMenu();
      return;
    }
    delay(20);
  }
  lastStatus = "PUSTO: PULT NE OTVETIL";
  drawBruceMenu();
}

void sendSignal(int idx) {
  if (idx < 0 || idx >= slotCount || !slots[idx].valid) return;
  if (oledOk) {
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(2);
    display.setCursor(12, 24);
    display.print("VYSTREL!");
    display.display();
  }
  IrSender.write(&slots[idx].data, 3);
  lastStatus = "VYSTREL: " + slots[idx].title + " (" + slots[idx].sub + ")";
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
  h += ".card{border:2px solid #ff6a00;border-radius:8px;padding:12px;margin:10px 0;background:#141418;text-align:left;}";
  h += ".fire{float:right;background:#ff6a00;color:#000;padding:10px 16px;border-radius:6px;text-decoration:none;font-weight:bold;}";
  h += "</style></head><body>";
  h += "<div class='hdr'>BRUCE // ESP32-C5 IR</div>";
  h += "<div class='st'>" + lastStatus + "<br><small style='color:#888'>" + oledInfo + "</small></div>";
  h += "<a class='btn' href='/rec'>[+] ZAPISAT PULT (8s)</a>";

  for (int i = 0; i < slotCount; i++) {
    h += "<div class='card'><a class='fire' href='/fire?id=" + String(i) + "'>FIRE</a>";
    h += "<b style='font-size:18px;color:#fff'>" + String(i + 1) + ". " + slots[i].title + "</b><br>";
    h += "<span style='color:#aaa'>" + slots[i].sub + "</span></div>";
  }
  if (slotCount == 0) h += "<p style='color:#666'>Poka net zapisannyh pultov [" + String(slotCount) + "/10]</p>";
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

void setup() {
  pinMode(BTN_VGND, OUTPUT);
  digitalWrite(BTN_VGND, LOW);
  pinMode(BTN_NEXT, INPUT_PULLUP);
  pinMode(BTN_SEL, INPUT_PULLUP);

  oledOk = initCleanOLED();
  drawBruceMenu();

  IrReceiver.begin(IR_RX_PIN, DISABLE_LED_FEEDBACK);
  IrSender.begin(IR_TX_PIN);

  WiFi.mode(WIFI_AP);
  WiFi.softAP("BRUCE-C5-IR", "12345678");

  server.on("/", handleRoot);
  server.on("/rec", handleRec);
  server.on("/fire", handleFire);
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
