#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <SPI.h>
#include <MFRC522.h>
#include <RTClib.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ================= WIFI =================
const char* ssid = "GNXS-2.4G-63F500";
const char* password = "BC62D263F500";
const char* serverURL = "http://192.168.1.59:5000/verify";

// ================= OLED =================
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_ADDR 0x3C
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// ================= RTC ==================
RTC_DS3231 rtc;

// ================= RFID =================
#define RFID_SS   5
#define RFID_RST 27
MFRC522 mfrc522(RFID_SS, RFID_RST);

// ================= BUTTON ===============
#define BTN_CONFIRM 32

// ================= PRINTER ==============
#define PRINTER_TX 17
#define PRINTER_RX 16
HardwareSerial printer(2);

// ================= STATE =================
enum State {
  IDLE,
  VERIFYING,
  VERIFIED_WAIT,
  DENIED_WAIT,
  PRINTING
};
State state = IDLE;

// ================= DATA ==================
String name_, roll_, dept_, faculty_;
int lateCount = 0;

// =========================================================
void setup() {
  Serial.begin(115200);

  Wire.begin(21, 22);
  Wire.setClock(100000);

  SPI.begin(18, 19, 23, RFID_SS);
  pinMode(BTN_CONFIRM, INPUT_PULLUP);

  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    while (1);
  }
  display.clearDisplay();
  display.display();
  display.setTextColor(SSD1306_WHITE);

  rtc.begin();
  mfrc522.PCD_Init();

  printer.begin(9600, SERIAL_8N1, PRINTER_RX, PRINTER_TX);
  printerInit();

  showMessage("Connecting WiFi...");
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) delay(300);

  showIdle();
}

// =========================================================
void loop() {

  if (digitalRead(BTN_CONFIRM) == LOW) {
    delay(50);
    if (digitalRead(BTN_CONFIRM) == LOW) {

      if (state == VERIFIED_WAIT) {
        state = PRINTING;
        showPrinting();
        printTicket();
      }

      resetToIdle();
      while (digitalRead(BTN_CONFIRM) == LOW);
    }
  }

  if (state != IDLE) return;

  if (!mfrc522.PICC_IsNewCardPresent()) return;
  if (!mfrc522.PICC_ReadCardSerial()) return;

  state = VERIFYING;
  showVerifying();

  String uid = readUID();

  // 🔴 DEBUG UID (ADDED)
  Serial.print("UID READ FROM CARD: ");
  Serial.println(uid);

  if (verifyWithServer(uid)) {
    showVerified();
    state = VERIFIED_WAIT;
  } else {
    state = DENIED_WAIT;
  }

  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();
}

// =========================================================
// ================= DISPLAY ===============================
void showIdle() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(25, 22);
  display.println("CAMPUS PASS");
  display.setCursor(30, 38);
  display.println("Tap ID Card");
  display.display();
}

void showVerifying() {
  display.clearDisplay();
  display.setCursor(28, 28);
  display.println("Verifying...");
  display.display();
}

void showVerified() {
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println(name_);
  display.println(dept_);
  display.println();
  display.println("VERIFIED");
  display.println();
  display.println("Press to confirm");
  display.println("ticket");
  display.display();
}

void showDeniedReason(String reason) {
  display.clearDisplay();
  display.setCursor(0, 20);
  display.println("ACCESS DENIED");
  display.println();
  display.println(reason);
  display.println();
  display.println("Press button");
  display.display();
}

void showPrinting() {
  display.clearDisplay();
  display.setCursor(10, 26);
  display.println("Printing ticket...");
  display.println("Please wait");
  display.display();
}

void showMessage(const char* msg) {
  display.clearDisplay();
  display.setCursor(0, 28);
  display.println(msg);
  display.display();
}

// =========================================================
// ================= NETWORK ===============================
bool verifyWithServer(String uid) {
  HTTPClient http;
  http.begin(serverURL);
  http.addHeader("Content-Type", "application/json");

  String payload = "{\"uid\":\"" + uid + "\"}";
  int code = http.POST(payload);

  if (code != 200) {
    http.end();
    return false;
  }

  String res = http.getString();
  http.end();

  // 🔴 DEBUG SERVER RESPONSE (ADDED)
  Serial.println("SERVER RESPONSE:");
  Serial.println(res);

  if (res.indexOf("\"status\":\"VERIFIED\"") < 0) {
    String reason = extract(res, "reason");
    showDeniedReason(reason);
    return false;
  }

  name_     = extract(res, "name");
  roll_     = extract(res, "roll");
  dept_     = extract(res, "dept");
  faculty_  = extract(res, "faculty");
  lateCount = extract(res, "late_count").toInt();

  return true;
}

// =========================================================
// ================= PRINT ===============================
void printTicket() {
  DateTime now = rtc.now();

  printer.println("================================");
  printer.println(" MAR BASELIOS COLLEGE OF");
  printer.println(" ENGINEERING AND TECHNOLOGY");
  printer.println("================================");
  printer.println(" LATE ATTENDANCE TICKET");
  printer.println(" VALID FOR 5 MINUTES ONLY");
  printer.println("--------------------------------");

  printer.print("Name : "); printer.println(name_);
  printer.print("Roll : "); printer.println(roll_);
  printer.print("Dept : "); printer.println(dept_);
  printer.print("Late Count : "); printer.println(lateCount);

  printer.println("--------------------------------");
  printer.print("Time : ");
  printer.printf("%02d:%02d:%02d\n",
                 now.hour(), now.minute(), now.second());

  printer.print("Approved By : ");
  printer.println(faculty_);

  printer.println("--------------------------------");
  printer.println("Student permitted to enter");
  printer.println("class with attendance");
  printer.println("--------------------------------");

  printer.println("\n\n");
  printer.write(0x1D); printer.write(0x56); printer.write(0x00);
}

// =========================================================
// ================= HELPERS ===============================
String readUID() {
  String uid = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    if (mfrc522.uid.uidByte[i] < 0x10) uid += "0";
    uid += String(mfrc522.uid.uidByte[i], HEX);
  }
  uid.toUpperCase();
  return uid;
}

// 🔴 FIXED JSON PARSER (REPLACED)
String extract(String src, String key) {
  String pattern = "\"" + key + "\":";
  int i = src.indexOf(pattern);
  if (i < 0) return "";

  i += pattern.length();

  if (src[i] == '"') {
    i++;
    int j = src.indexOf("\"", i);
    return src.substring(i, j);
  }

  int j = src.indexOf(",", i);
  if (j < 0) j = src.indexOf("}", i);
  return src.substring(i, j);
}

void printerInit() {
  printer.write(0x1B); printer.write(0x40);
  printer.write(0x1B); printer.write(0x74); printer.write(0x00);
}

void resetToIdle() {
  state = IDLE;
  name_ = roll_ = dept_ = faculty_ = "";
  lateCount = 0;
  showIdle();
}
