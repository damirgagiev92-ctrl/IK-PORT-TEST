#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <IRremote.hpp>

// --- ТВОИ ПИНЫ ESP32-C5 SUPERMINI ---
#define IR_RX_PIN    1   // ИК-приёмник (OUT)
#define IR_TX_PIN    0   // ИК-передатчик (DAT)
#define BTN_NEXT     12  // Кнопка 1: Листать (RXD)
#define BTN_SEL      11  // Кнопка 2: Выбрать / Выстрелить (TXD)
#define BTN_VGND     10  // Виртуальный GND для кнопок

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// --- ПИКСЕЛЬНЫЕ ИКОНКИ 16x16 В СТИЛЕ BRUCE ---
const unsigned char PROGMEM icon_ir[] = {
  0x03,0xC0, 0x0C,0x30, 0x10,0x08, 0x23,0xC4,
  0x44,0x22, 0x49,0x92, 0x92,0x49, 0x95,0xA9,
  0x95,0xA9, 0x92,0x49, 0x49,0x92, 0x44,0x22,
  0x23,0xC4, 0x10,0x08, 0x0C,0x30, 0x03,0xC0
};

const unsigned char PROGMEM icon_ok[] = {
  0x00,0x00, 0x00,0x02, 0x00,0x06, 0x00,0x0C,
  0x00,0x18, 0x00,0x30, 0x00,0x60, 0x40,0xC0,
  0x61,0x80, 0x33,0x00, 0x1E,0x00, 0x0C,0x00,
  0x00,0x00, 0x00,0x00, 0x00,0x00, 0x00,0x00
};

const unsigned char PROGMEM icon_err[] = {
  0x00,0x00, 0x40,0x02, 0x60,0x06, 0x30,0x0C,
  0x18,0x18, 0x0C,0x30, 0x06,0x60, 0x03,0xC0,
  0x03,0xC0, 0x06,0x60, 0x0C,0x30, 0x18,0x18,
  0x30,0x0C, 0x60,0x06, 0x40,0x02, 0x00,0x00
};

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

bool initAutoOLED() {
  int pairs[][2] = {{8,9}, {9,8}, {4,3}, {3,4}, {2,3}, {3,2}, {4,5}, {5,4}};
  for (int i = 0; i < 8; i++) {
    Wire.end();
    delay(20);
    Wire.begin(pairs[i][0], pairs[i][1]);
    if (display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) return true;
    if (display.begin(SSD1306_SWITCHCAPVCC, 0x3D)) return true;
  }
  return false;
}

void showSplash() {
  display.clearDisplay();
  display.drawRect(0, 0, 128, 64, SSD1306_WHITE);
  display.drawBitmap(14, 14, icon_ir, 16, 16, SSD1306_WHITE);
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(2);
  display.setCursor(38, 14);
  display.print("BRUCE");
  display.setTextSize(1);
  display.setCursor(20, 42);
  display.print("ESP32-C5 IR EDITION");
  display.display();
  delay(1400);
}

void showStatusCard(const unsigned char* bmp, const char* bigText, const char* subText, int waitMs) {
  display.clearDisplay();
  display.fillRect(0, 0, 128, 14, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  display.setTextSize(1);
  display.setCursor(4, 3);
  display.print("BRUCE // IR MODULE");

  if (bmp != nullptr) {
    display.drawBitmap(56, 18, bmp, 16, 16, SSD1306_WHITE);
  }

  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(2);
  int16_t x1, y1;
  uint16_t w, h;
  display.getTextBounds(bigText, 0, 0, &x1, &y1, &w, &h);
  int x = (w < 128) ? (128 - w) / 2 : 0;
  display.setCursor(x, 38);
  display.print(bigText);

  display.setTextSize(1);
  display.getTextBounds(subText, 0, 0, &x1, &y1, &w, &h);
  x = (w < 128) ? (128 - w) / 2 : 0;
  display.setCursor(x, 55);
  display.print(subText);

  display.display();
  if (waitMs > 0) delay(waitMs);
}

void drawBruceMenu() {
  display.clearDisplay();

  // Верхняя шапка Bruce
  display.fillRect(0, 0, 128, 14, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  display.setTextSize(1);
  display.setCursor(4, 3);
  display.print("BRUCE IR");
  display.setCursor(86, 3);
  display.printf("[%d/%d]", slotCount, MAX_SLOTS);

  // Карточка выбранного пункта крупным шрифтом
  display.drawRoundRect(2, 18, 124, 34, 4, SSD1306_WHITE);

  if (cursor == 0) {
    display.drawBitmap(10, 27, icon_ir, 16, 16, SSD1306_WHITE);
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(2);
    display.setCursor(34, 27);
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

  // Нижняя панель подсказок
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(4, 55);
  display.print("[RX] NEXT");
  display.setCursor(74, 55);
  display.print(cursor == 0 ? "[TX] REC" : "[TX] FIRE");

  display.display();
}

void recordSignal() {
  if (slotCount >= MAX_SLOTS) {
    showStatusCard(icon_err, "FULL!", "Max 10 slots", 1500);
    return;
  }

  showStatusCard(icon_ir, "ZHDU...", "Nazhmi TV pult (8s)", 0);
  IrReceiver.resume();
  unsigned long start = millis();

  while (millis() - start < 8000) {
    if (IrReceiver.decode()) {
      if (IrReceiver.decodedIRData.protocol == UNKNOWN || IrReceiver.decodedIRData.numberOfBits == 0) {
        IrReceiver.resume();
        showStatusCard(icon_err, "OSHIBKA!", "Signal ne chitaetsya", 1800);
        return;
      }

      slots[slotCount].data = IrReceiver.decodedIRData;
      slots[slotCount].valid = true;

      String proto = getProtocolString(IrReceiver.decodedIRData.protocol);
      proto.toUpperCase();
      if (proto.length() > 7) proto = proto.substring(0, 7);
      slots[slotCount].title = proto;

      char subBuf[20];
      snprintf(subBuf, sizeof(subBuf), "CMD: 0x%X", (unsigned int)IrReceiver.decodedIRData.command);
      slots[slotCount].sub = String(subBuf);

      slotCount++;
      cursor = slotCount;
      IrReceiver.resume();
      showStatusCard(icon_ok, "GOTOVO!", subBuf, 1500);
      return;
    }
    delay(20);
  }

  showStatusCard(icon_err, "PUSTO!", "Pult ne otvetil", 1800);
}

void sendSignal(int idx) {
  if (idx < 0 || idx >= slotCount || !slots[idx].valid) return;
  showStatusCard(icon_ir, "VYSTREL!", slots[idx].title.c_str(), 0);
  IrSender.write(&slots[idx].data, 3);
  delay(700);
}

void setup() {
  pinMode(BTN_VGND, OUTPUT);
  digitalWrite(BTN_VGND, LOW);

  pinMode(BTN_NEXT, INPUT_PULLUP);
  pinMode(BTN_SEL, INPUT_PULLUP);

  initAutoOLED();
  showSplash();
  drawBruceMenu();

  IrReceiver.begin(IR_RX_PIN, DISABLE_LED_FEEDBACK);
  IrSender.begin(IR_TX_PIN);
}

void loop() {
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
      if (cursor == 0) {
        recordSignal();
      } else {
        sendSignal(cursor - 1);
      }
      drawBruceMenu();
      while (digitalRead(BTN_SEL) == LOW) delay(10);
    }
  }
}
