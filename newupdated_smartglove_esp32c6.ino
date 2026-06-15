#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

#define HALL_PIN A0

// XIAO ESP32-C6 I2C pins
#define OLED_SDA D4
#define OLED_SCL D5

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ==================================================
// BLE BLUEPRINT
// ==================================================
#define SERVICE_UUID        "12345678-1234-1234-1234-1234567890ab"
#define CHARACTERISTIC_UUID "abcd1234-5678-90ab-cdef-1234567890ab"

BLEServer* pServer = nullptr;
BLECharacteristic* pCharacteristic = nullptr;
bool deviceConnected = false;

// --------------------------------------------------
// CONFIG
// --------------------------------------------------
const float STEP_MM = 0.1f;
const float MAX_VALID_MM = 14.9f;
const int VALID_TABLE_N = 150;               // 0.0 ... 14.9 mm

// New direct thresholds, already shifted for new zero = 643
const int TOUCH_RAW_THRESHOLD   = 643;       // touch / 0.0 mm zone
const int RELEASE_RAW_THRESHOLD = 637;       // release
const int OUT_OF_RANGE_RAW_THRESHOLD = 421;  // <= 421 = out of range

const unsigned long TOUCH_HOLD_MS = 180;     // hold to start
const unsigned long OUT_OF_RANGE_SLEEP_MS = 10000; // 10 sec
const unsigned long HOLD_TO_SAVE_MS = 4000;        // 4 sec stable save
const unsigned long SAVED_BANNER_MS = 1500;        // show Saved
const int HOLD_RAW_TOLERANCE = 2;                  // stable window
const int LIVE_SEND_INTERVAL_MS = 300;

// ----------
// Tablica
// ----------
const int TABLE_N = 169;

const int rawTable[TABLE_N] = {
  643, 643, 643, 642, 642, 642, 641, 641, 641, 641,
  641, 640, 640, 639, 639, 638, 637, 636, 635, 635,
  634, 633, 632, 631, 631, 629, 627, 624, 622, 620,
  617, 615, 613, 610, 608, 606, 603, 599, 594, 590,
  585, 581, 577, 572, 568, 563, 559, 554, 550, 546,
  541, 537, 532, 528, 523, 519, 514, 510, 505, 501,
  496, 495, 494, 493, 491, 490, 489, 488, 487, 486,
  485, 483, 482, 480, 479, 477, 475, 474, 472, 470,
  469, 467, 465, 464, 462, 461, 460, 459, 459, 458,
  457, 456, 455, 455, 454, 453, 452, 452, 451, 450,
  450, 449, 448, 447, 447, 446, 445, 444, 443, 442,
  441, 440, 439, 438, 437, 436, 435, 435, 434, 434,
  433, 433, 432, 432, 431, 431, 430, 430, 430, 429,
  429, 428, 428, 428, 427, 427, 426, 426, 426, 425,
  425, 425, 425, 424, 424, 424, 423, 423, 423, 422,
  422, 422, 422, 421, 421, 421, 421, 420, 420, 420,
  420, 419, 419, 419, 419, 419, 418, 418, 418
};

// --------------------------------------------------
// Sustoqniq
// --------------------------------------------------
enum State {
  WAIT_START,
  MEASURING
};

State state = WAIT_START;

// --------------------------------------------------
// RUNTIME
// --------------------------------------------------
bool screenSleeping = false;
bool isOutOfRange = false;

int currentRaw = 0;
float currentMM = 0.0f;
float maxMM = 0.0f;

unsigned long outOfRangeSince = 0;
unsigned long lastLiveSendTime = 0;

// touch-to-start
bool touchTimingActive = false;
bool touchRegistered = false;
unsigned long touchStartTime = 0;

// hold-to-save
bool holdActive = false;
int holdReferenceRaw = 0;
unsigned long holdStartTime = 0;
bool saveTriggeredForCurrentHold = false;

float lastSavedMM = -1.0f;
int lastSavedRaw = -1;
unsigned long savedBannerUntil = 0;

// --------------------------------------------------
// BLE CALLBACKS
// --------------------------------------------------
class MyServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) override {
    deviceConnected = true;
    Serial.println("BLE client connected");
  }

  void onDisconnect(BLEServer* pServer) override {
    deviceConnected = false;
    Serial.println("BLE client disconnected");
    BLEDevice::startAdvertising();
  }
};

// --------------------------------------------------
// BLE HELPERS
// --------------------------------------------------
void sendBLEMessage(const String& msg) {
  if (!deviceConnected || pCharacteristic == nullptr) return;

  pCharacteristic->setValue(msg.c_str());
  pCharacteristic->notify();

  Serial.print("BLE -> ");
  Serial.println(msg);
}

void sendLiveValue(float mm) {
  char buffer[32];
  snprintf(buffer, sizeof(buffer), "LIVE:%.2f", mm);
  sendBLEMessage(String(buffer));
}

void sendSavedValue(float mm) {
  char buffer[32];
  snprintf(buffer, sizeof(buffer), "SAVE:%.2f", mm);
  sendBLEMessage(String(buffer));
}

// --------------------------------------------------
// OLED HELPERS
// --------------------------------------------------
void drawCenteredText(const String& text, int y, int size) {
  int16_t x1, y1;
  uint16_t w, h;
  display.setTextSize(size);
  display.getTextBounds(text, 0, y, &x1, &y1, &w, &h);
  int x = (SCREEN_WIDTH - w) / 2;
  display.setCursor(x, y);
  display.print(text);
}

void oledSleep() {
  display.clearDisplay();
  display.display();
  display.ssd1306_command(SSD1306_DISPLAYOFF);
  screenSleeping = true;
}

void oledWake() {
  display.ssd1306_command(SSD1306_DISPLAYON);
  screenSleeping = false;
}

void showWakeScreen() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  drawCenteredText("MiSL", 10, 2);
  drawCenteredText("WAKE", 34, 2);
  drawCenteredText("Measuring...", 56, 1);
  display.display();
  delay(700);
}

// --------------------------------------------------
// STARTUP ANIMATION
// --------------------------------------------------
void misLAnimation() {
  for (int x = 0; x < SCREEN_WIDTH; x += 4) {
    display.clearDisplay();
    for (int i = 0; i <= x; i += 4) {
      display.drawFastVLine(i, 0, SCREEN_HEIGHT, SSD1306_WHITE);
    }
    display.display();
    delay(12);
  }

  for (int i = 0; i < 3; i++) {
    display.clearDisplay();
    display.display();
    delay(70);
    display.fillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, SSD1306_WHITE);
    display.display();
    delay(40);
  }

  display.clearDisplay();
  display.display();

  const char* letters[4] = {"M", "i", "S", "L"};
  int xs[4] = {18, 46, 68, 96};

  for (int j = 0; j < 4; j++) {
    for (int y = -20; y <= 18; y += 3) {
      display.clearDisplay();
      display.setTextColor(SSD1306_WHITE);
      display.setTextSize(3);

      for (int k = 0; k < j; k++) {
        display.setCursor(xs[k], 18);
        display.print(letters[k]);
      }

      display.setCursor(xs[j], y);
      display.print(letters[j]);
      display.display();
      delay(22);
    }

    for (int r = 0; r < 2; r++) {
      display.clearDisplay();
      display.setTextColor(SSD1306_WHITE);
      display.setTextSize(3);
      for (int k = 0; k <= j; k++) {
        display.setCursor(xs[k], 18);
        display.print(letters[k]);
      }
      display.drawRect(4 + r, 8 + r, 120 - 2 * r, 48 - 2 * r, SSD1306_WHITE);
      display.display();
      delay(55);
    }
  }

  for (int n = 0; n <= 100; n += 10) {
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(3);
    display.setCursor(xs[0], 18); display.print("M");
    display.setCursor(xs[1], 18); display.print("i");
    display.setCursor(xs[2], 18); display.print("S");
    display.setCursor(xs[3], 18); display.print("L");

    display.setTextSize(1);
    drawCenteredText("smart measurement", 52, 1);

    for (int x = 0; x < n; x += 2) {
      display.drawPixel(14 + x, 48, SSD1306_WHITE);
    }

    display.display();
    delay(18);
  }

  delay(900);

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  drawCenteredText("MiSL", 16, 3);
  drawCenteredText("SYSTEM READY", 50, 1);
  display.display();
  delay(900);
}

// --------------------------------------------------
// READ
// --------------------------------------------------
int readAvg(int samples = 20) {
  long sum = 0;
  for (int i = 0; i < samples; i++) {
    sum += analogRead(HALL_PIN);
    delay(2);
  }

  int raw12 = sum / samples;
  int raw10 = (raw12 * 1023) / 4095;
  return raw10;
}

// --------------------------------------------------
// RAW -> MM
// --------------------------------------------------
float rawToMM(int raw) {
  if (raw >= rawTable[0]) return 0.0f;
  if (raw <= rawTable[VALID_TABLE_N - 1]) return MAX_VALID_MM;

  for (int i = 0; i < VALID_TABLE_N - 1; i++) {
    int r1 = rawTable[i];
    int r2 = rawTable[i + 1];

    if (raw <= r1 && raw >= r2) {
      int d1 = abs(raw - r1);
      int d2 = abs(raw - r2);

      if (d1 <= d2) return i * STEP_MM;
      return (i + 1) * STEP_MM;
    }
  }

  return 0.0f;
}

// --------------------------------------------------
// RESET HELPERS
// --------------------------------------------------
void resetMeasurementState() {
  maxMM = 0.0f;
  holdActive = false;
  holdReferenceRaw = 0;
  holdStartTime = 0;
  saveTriggeredForCurrentHold = false;
}

void resetTouchStartLogic() {
  touchTimingActive = false;
  touchRegistered = false;
  touchStartTime = 0;
}

void resetHoldTracking() {
  holdActive = false;
  holdReferenceRaw = 0;
  holdStartTime = 0;
  saveTriggeredForCurrentHold = false;
}

// --------------------------------------------------
// DRAW UI
// --------------------------------------------------
void drawScreen(unsigned long now) {
  if (screenSleeping) return;

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  if (state == WAIT_START) {
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.println("READY");

    display.setCursor(0, 14);
    display.println("Touch 0.00 mm");
    display.setCursor(0, 26);
    display.println("to START");

    display.setCursor(0, 44);
    display.print("raw:");
    display.println(currentRaw);

    if (isOutOfRange) {
      display.setCursor(70, 44);
      display.print("OOR");

      if (outOfRangeSince > 0) {
        unsigned long elapsed = now - outOfRangeSince;
        unsigned long leftMs = (elapsed >= OUT_OF_RANGE_SLEEP_MS) ? 0 : (OUT_OF_RANGE_SLEEP_MS - elapsed);
        float leftSec = leftMs / 1000.0f;

        display.setCursor(70, 56);
        display.print(leftSec, 1);
        display.print("s");
      }
    } else {
      display.setCursor(70, 44);
      display.print("mm:");
      display.println(currentMM, 1);
    }
  }
  else if (state == MEASURING) {
    if (isOutOfRange) {
      display.setTextSize(1);
      display.setCursor(0, 0);
      display.println("OUT OF RANGE");

      display.setTextSize(2);
      display.setCursor(0, 14);
      display.println("--.--");

      display.setTextSize(1);
      display.setCursor(0, 46);
      display.print("raw:");
      display.println(currentRaw);

      if (outOfRangeSince > 0) {
        unsigned long elapsed = now - outOfRangeSince;
        unsigned long leftMs = (elapsed >= OUT_OF_RANGE_SLEEP_MS) ? 0 : (OUT_OF_RANGE_SLEEP_MS - elapsed);
        float leftSec = leftMs / 1000.0f;

        display.setCursor(70, 46);
        display.print("sleep:");
        display.print(leftSec, 1);
        display.print("s");
      }
    } else {
      display.setTextSize(1);
      display.setCursor(0, 0);
      display.println("MEASURING");

      display.setTextSize(2);
      display.setCursor(0, 14);
      display.print(currentMM, 2);
      display.println("mm");

      int barWidth = map((int)(currentMM * 10), 0, (int)(MAX_VALID_MM * 10), 0, 120);
      if (barWidth < 0) barWidth = 0;
      if (barWidth > 120) barWidth = 120;

      display.drawRect(4, 40, 120, 8, SSD1306_WHITE);
      display.fillRect(4, 40, barWidth, 8, SSD1306_WHITE);

      display.setTextSize(1);
      display.setCursor(0, 54);
      display.print("raw:");
      display.print(currentRaw);

      display.setCursor(64, 54);
      display.print("max:");
      display.print(maxMM, 1);

      if (now < savedBannerUntil) {
        display.fillRect(78, 0, 50, 12, SSD1306_WHITE);
        display.setTextColor(SSD1306_BLACK);
        display.setCursor(84, 2);
        display.print("Saved");
        display.setTextColor(SSD1306_WHITE);
      } else if (holdActive && !saveTriggeredForCurrentHold) {
        unsigned long heldMs = now - holdStartTime;
        float heldSec = heldMs / 1000.0f;

        display.setCursor(70, 0);
        display.print("hold:");
        display.print(heldSec, 1);
        display.print("s");
      }
    }
  }

  display.display();
}

// --------------------------------------------------
// TOUCH TO START
// --------------------------------------------------
void updateTouchToStart(unsigned long now, bool isTouching, bool isReleased) {
  if (state != WAIT_START) return;
  if (isOutOfRange) {
    resetTouchStartLogic();
    return;
  }

  if (isTouching && !touchRegistered) {
    if (!touchTimingActive) {
      touchTimingActive = true;
      touchStartTime = now;
    } else {
      if ((now - touchStartTime) >= TOUCH_HOLD_MS) {
        touchRegistered = true;
        state = MEASURING;
        resetMeasurementState();
        maxMM = currentMM;
        sendBLEMessage("STATUS:MEASURING");
        Serial.println("START MEASURING");
      }
    }
  }

  if (isReleased) {
    resetTouchStartLogic();
  }
}

// --------------------------------------------------
// HOLD TO SAVE
// --------------------------------------------------
void updateHoldLogic(unsigned long now) {
  if (state != MEASURING) {
    resetHoldTracking();
    return;
  }

  if (isOutOfRange) {
    resetHoldTracking();
    return;
  }

  if (!holdActive) {
    holdActive = true;
    holdReferenceRaw = currentRaw;
    holdStartTime = now;
    saveTriggeredForCurrentHold = false;
    return;
  }

  if (abs(currentRaw - holdReferenceRaw) <= HOLD_RAW_TOLERANCE) {
    if (!saveTriggeredForCurrentHold && (now - holdStartTime) >= HOLD_TO_SAVE_MS) {
      saveTriggeredForCurrentHold = true;
      lastSavedMM = currentMM;
      lastSavedRaw = currentRaw;
      savedBannerUntil = now + SAVED_BANNER_MS;

      sendSavedValue(currentMM);

      Serial.print("SAVED -> raw=");
      Serial.print(currentRaw);
      Serial.print("  mm=");
      Serial.println(currentMM, 2);
    }
  } else {
    holdReferenceRaw = currentRaw;
    holdStartTime = now;
    saveTriggeredForCurrentHold = false;
  }
}

// --------------------------------------------------
// OUT OF RANGE / SLEEP
// --------------------------------------------------
void updateOutOfRangeLogic(unsigned long now) {
  isOutOfRange = (currentRaw <= OUT_OF_RANGE_RAW_THRESHOLD);

  if (isOutOfRange) {
    if (outOfRangeSince == 0) {
      outOfRangeSince = now;
      sendBLEMessage("STATUS:OUT_OF_RANGE");
    }

    if (!screenSleeping && (now - outOfRangeSince) >= OUT_OF_RANGE_SLEEP_MS) {
      oledSleep();
      sendBLEMessage("STATUS:SLEEP");
      Serial.println("OLED SLEEP");
    }
  } else {
    outOfRangeSince = 0;
  }
}

// --------------------------------------------------
// WAKE ONLY AT 0.0 MM ZONE
// Directly start measuring after wake
// --------------------------------------------------
void handleWakeFromSleep(bool isTouchingZero) {
  if (!screenSleeping) return;

  if (isTouchingZero) {
    oledWake();
    showWakeScreen();

    state = MEASURING;
    resetTouchStartLogic();
    resetHoldTracking();
    maxMM = currentMM;
    savedBannerUntil = 0;
    outOfRangeSince = 0;

    sendBLEMessage("STATUS:WAKE");
    sendBLEMessage("STATUS:MEASURING");
    Serial.println("OLED WAKE -> MEASURING");
  }
}

// --------------------------------------------------
// LIVE BLE
// --------------------------------------------------
void updateBLELive(unsigned long now) {
  if (screenSleeping) return;
  if (state != MEASURING) return;
  if (isOutOfRange) return;

  if ((now - lastLiveSendTime) >= LIVE_SEND_INTERVAL_MS) {
    lastLiveSendTime = now;
    sendLiveValue(currentMM);
  }
}

// --------------------------------------------------
// SETUP BLE
// --------------------------------------------------
void setupBLE() {
  BLEDevice::init("MiSL-Glove");

  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new MyServerCallbacks());

  BLEService* pService = pServer->createService(SERVICE_UUID);

  pCharacteristic = pService->createCharacteristic(
    CHARACTERISTIC_UUID,
    BLECharacteristic::PROPERTY_READ |
    BLECharacteristic::PROPERTY_NOTIFY
  );

  pCharacteristic->addDescriptor(new BLE2902());
  pCharacteristic->setValue("MiSL Ready");

  pService->start();

  BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->start();

  Serial.println("BLE READY");
}

// --------------------------------------------------
// SETUP
// --------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(300);

  analogReadResolution(12);
  Wire.begin(OLED_SDA, OLED_SCL);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED not found");
    while (true) {
      delay(100);
    }
  }

  display.clearDisplay();
  display.display();

  misLAnimation();
  setupBLE();

  currentRaw = readAvg(20);

  if (currentRaw <= OUT_OF_RANGE_RAW_THRESHOLD) {
    currentMM = 0.0f;
    isOutOfRange = true;
  } else {
    currentMM = rawToMM(currentRaw);
    isOutOfRange = false;
  }

  state = WAIT_START;
  maxMM = 0.0f;

  Serial.println("SYSTEM READY");
  Serial.print("TOUCH_RAW_THRESHOLD = ");
  Serial.println(TOUCH_RAW_THRESHOLD);
  Serial.print("RELEASE_RAW_THRESHOLD = ");
  Serial.println(RELEASE_RAW_THRESHOLD);
  Serial.print("OUT_OF_RANGE_RAW_THRESHOLD = ");
  Serial.println(OUT_OF_RANGE_RAW_THRESHOLD);

  sendBLEMessage("STATUS:READY");
  sendBLEMessage("STATUS:WAIT_START");
}

// --------------------------------------------------
// LOOP
// --------------------------------------------------
void loop() {
  unsigned long now = millis();

  currentRaw = readAvg(20);

  if (currentRaw <= OUT_OF_RANGE_RAW_THRESHOLD) {
    currentMM = 0.0f;
  } else {
    currentMM = rawToMM(currentRaw);
  }

  bool isTouchingZero = (currentRaw >= TOUCH_RAW_THRESHOLD);
  bool isReleased = (currentRaw <= RELEASE_RAW_THRESHOLD);

  // wake only when back to 0.0 mm zone
  handleWakeFromSleep(isTouchingZero);

  if (screenSleeping) {
    delay(80);
    return;
  }

  updateOutOfRangeLogic(now);

  if (state == WAIT_START) {
    updateTouchToStart(now, isTouchingZero, isReleased);
  }

  if (state == MEASURING && !isOutOfRange) {
    if (currentMM > maxMM) {
      maxMM = currentMM;
    }
  }

  updateHoldLogic(now);
  updateBLELive(now);
  drawScreen(now);

  Serial.print("state=");
  Serial.print(state == WAIT_START ? "WAIT_START" : "MEASURING");
  Serial.print("  raw=");
  Serial.print(currentRaw);
  Serial.print("  mm=");
  Serial.print(currentMM, 2);
  Serial.print("  outOfRange=");
  Serial.print(isOutOfRange ? "YES" : "NO");
  Serial.print("  sleeping=");
  Serial.print(screenSleeping ? "YES" : "NO");
  Serial.print("  touch0=");
  Serial.print(isTouchingZero ? "YES" : "NO");
  Serial.print("  saved=");
  Serial.println((now < savedBannerUntil) ? "YES" : "NO");

  delay(80);
}