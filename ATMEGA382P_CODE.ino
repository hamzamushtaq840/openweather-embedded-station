#include <Wire.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_BME280.h>
#include <RTClib.h> 

// --- Configuration ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET    -1
#define SCREEN_ADDRESS 0x3C 
#define BME_ADDRESS 0x76

// Relay Configuration
#define RELAY_PIN 2 // Arduino Pin 2 controls the relay for the chicken coop light

// ** FIX: ESP Communication Configuration **
// Standard baud rate for ATmega <-> ESP communication on this board.
#define ESP_BAUD_RATE 115200 

// 13-Hour Light Window: 6:00 AM to 7:00 PM (19:00)
// This window is used to supplement natural light to reach the 13-hour total.
struct LightSchedule {
  int onHour;
  int offHour;
};

LightSchedule monthlySchedule[13] = {
  {0, 9},   // 0 unused
  {4, 9},   // Jan
  {5, 9},   // Feb
  {5, 9},   // Mar
  {6, 9},   // Apr
  {6, 9},   // May
  {6, 9},   // Jun
  {6, 9},   // Jul
  {6, 9},   // Aug
  {5, 9},   // Sep
  {4, 9},   // Oct
  {4, 9}    // Dec
};

// --- Hardware Objects ---
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
Adafruit_BME280 bme;
RTC_DS3231 rtc; // Real Time Clock object

// =========================================================
// FUNCTION: ESP Communication
// ** FIX: Changed Serial1 to Serial **
// This uses the ATmega's one hardware serial port, which must be
// physically wired to the ESP8266 via DIP switches 1 and 2 ON.
// =========================================================

// Function to send sensor data to the ESP8266 (used in loop)
void sendDataToESP(float temp, float hum, float pres, float alt) {
  // Format data as a comma-separated string: T,H,P,A
  // This uses the same format as if you were sending it via Serial1.
  String dataString = String(temp) + "," + String(hum) + "," + String(pres) + "," + String(alt);

  // ** FIX: Replaced Serial1 with Serial **
  Serial.println(dataString);
}

// Function to check for a response from the ESP8266 (used in loop)
void checkESPResponse() {
  // Check if data is available from the ESP8266
  // ** FIX: Replaced Serial1 with Serial **
  if (Serial.available()) {
    String response = Serial.readStringUntil('\n');
    
    if (response.length() > 0) {
      // Print to the same Serial line. This message will be read by the ESP,
      // not the USB Serial Monitor, when the chips are linked (DIP 1, 2 ON).
      // Serial.print("Response from ESP: ");
      // Serial.println(response);
    }
  }
}

// =========================================================
// FUNCTION: RTC Setup (Run Once to Set Time)
// =========================================================
void setClock() {
  // Use this function once to set the time of your RTC module.
  // After the first upload, comment out the line calling this function in setup().

  // rtc.adjust(DateTime(F(__DATE__), F(__TIME__))); // Sets time to compile time
  
  // Example for manual setting: Year, Month, Day, Hour, Minute, Second
  // rtc.adjust(DateTime(2025, 11, 29, 21, 10, 0)); 
}

bool controlRelay() {
  DateTime now = rtc.now();

  // 1. Get Current Month and Hour
  int currentMonth = now.month();
  int currentHour = now.hour();

  // 2. Lookup the schedule for the current month
  // We use currentMonth as the index (1 to 12)
  int lightOnHour = monthlySchedule[currentMonth].onHour;
  int lightOffHour = monthlySchedule[currentMonth].offHour;

  // --- Console Time Output ---
  // Note: This output is sent to the ESP when DIP 1/2 are ON
  Serial.print(now.hour(), DEC);
  Serial.print(':');
  if (now.minute() < 10) Serial.print('0');
  Serial.print(now.minute(), DEC);
  Serial.print(':');
  if (now.second() < 10) Serial.print('0');
  Serial.print(now.second(), DEC);
  Serial.print(" - Schedule: ON=");
  Serial.print(lightOnHour);
  Serial.print(", OFF=");
  Serial.println(lightOffHour);
  // ---------------------------

  // 3. Check if current time is within the defined window
  bool isLightOnTime = (currentHour >= lightOnHour) && (currentHour < lightOffHour);
  
  // 4. Set Relay State
  if (isLightOnTime) {
    // Light ON (Relay Active LOW/HIGH depends on module, adjusting here)
    digitalWrite(RELAY_PIN, HIGH); 
  } else {
    // Light OFF
    digitalWrite(RELAY_PIN, LOW);
  }

  return isLightOnTime;
}

void setup() {
  // ** FIX: Combined Serial begins and set to ESP_BAUD_RATE **
  // We must use the higher baud rate required for ESP communication.
  // This replaces the old Serial.begin(9600) and the erroring Serial1.begin(ESP_BAUD_RATE).
  Serial.begin(ESP_BAUD_RATE); 

  // Initialize Relay Pin
  pinMode(RELAY_PIN, OUTPUT);
  // Default the light to off initially
  digitalWrite(RELAY_PIN, LOW);

  // Initialize OLED
  if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println(F("OLED Failed"));
    while (true);
  }

  // Initialize BME280
  if (!bme.begin(BME_ADDRESS)) {
    Serial.println(F("BME280 Failed"));
    while (true);
  }

  if (!rtc.begin()) {
    Serial.println(F("RTC Failed or not found"));
    // You might want to stop here if time is critical, or continue without time
  } else {
    // Uncomment the setClock() line below to set the initial time on your RTC module.
    // **ONLY RUN ONCE**, then comment it out again.
    // setClock(); 
  }

  // Startup Animation (Clean Centered Look)
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.println(F("LOADING..."));
  display.display();
  delay(1000);
}

void loop() {
// 1. READ SENSORS
  float temp = bme.readTemperature();
  float hum = bme.readHumidity();
  float pres = bme.readPressure() / 100.0F;
  float alt = bme.readAltitude(1013.25);
  
  // 2. READ TIME AND CONTROL RELAY
  bool isLightOn = controlRelay(); // Check time and set relay state

  // 3. SEND DATA TO ESP8266
  sendDataToESP(temp, hum, pres, alt);

  // 4. CHECK FOR RESPONSE FROM ESP8266
  checkESPResponse();


  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.drawFastHLine(0, 31, SCREEN_WIDTH, SSD1306_WHITE);
  display.drawFastVLine(63, 0, 64, SSD1306_WHITE);

  // ==========================================
  // 1. QUADRANT 1: TEMPERATURE
  // ==========================================
  display.setTextSize(1);
  display.setCursor(5, 2); 
  display.print(F("TEMP"));
  int tempIconX = display.getCursorX() + 2;
  display.fillTriangle(
    tempIconX, 7,      
    tempIconX + 4, 7,   
    tempIconX + 2, 2,   
    SSD1306_WHITE
  );
  display.setTextSize(2); 
  display.setCursor(5, 13); 
  display.print(int(temp));
  int tempUnitX = display.getCursorX(); 
  display.setTextSize(1);
  display.drawCircle(tempUnitX + 8, 15, 1, SSD1306_WHITE); 
  display.setCursor(tempUnitX + 3, 19);
  display.print(F("C"));


  if(isLightOn)
  {
    display.setTextSize(1);
    display.setCursor(50, 1); 
    display.print(F("ON"));
  }
  else
  {
    display.setTextSize(1);
    display.setCursor(50, 1); 
    display.print(F("OFF"));   
  }

  // ==========================================
  // QUADRANT 2: ALTITUDE
  // ==========================================
  display.setTextSize(1);
  display.setCursor(68, 2); 
  display.print(F("ALTITUDE"));
  int altIconX = display.getCursorX() + 2; 
  display.fillTriangle(
    altIconX, 8,        
    altIconX + 6, 8,    
    altIconX + 3, 2,    
    SSD1306_WHITE
  );
  display.setTextSize(2); 
  display.setCursor(68, 13); 
  display.print(int(alt));
  int altUnitX = display.getCursorX() + 2; 
  display.setTextSize(1); 
  display.setCursor(altUnitX, 20); 
  display.print(F("m")); 
  
  // ==========================================
  // QUADRANT 3: HUMIDITY 
  // ==========================================
  display.setTextSize(1);
  display.setCursor(5, 35); 
  display.print(F("HUMIDITY"));
  int humIconX = display.getCursorX() + 2;
  display.drawPixel(humIconX, 40, SSD1306_WHITE); 
  display.drawPixel(humIconX + 1, 39, SSD1306_WHITE);
  display.drawPixel(humIconX + 2, 40, SSD1306_WHITE);
  display.drawPixel(humIconX + 2, 38, SSD1306_WHITE);
  display.drawPixel(humIconX + 3, 37, SSD1306_WHITE);
  display.drawPixel(humIconX + 4, 38, SSD1306_WHITE);
  int barX = 5;
  int barY = 56;
  int barWidth = 55;
  int barHeight = 6;
  display.drawRect(barX, barY, barWidth, barHeight, SSD1306_WHITE); 
  int fillWidth = map(constrain((int)hum, 0, 100), 0, 100, 0, barWidth - 2); 
  if (fillWidth > 0) {
    display.fillRect(barX + 1, barY + 1, fillWidth, barHeight - 2, SSD1306_WHITE);
  }
  display.setTextSize(1); 
  display.setCursor(5, 46); 
  display.print(int(hum));
  display.print(F("%")); 

  // ==========================================
  // QUADRANT 4: PRESSURE 
  // ==========================================
  display.setTextSize(1);
  display.setCursor(68, 35);
  display.print(F("PRESSURE"));
  int presIconX = display.getCursorX() + 2;
  display.drawFastVLine(presIconX + 2, 37, 5, SSD1306_WHITE); 
  display.drawPixel(presIconX + 2, 35, SSD1306_WHITE); 
  display.drawPixel(presIconX + 1, 36, SSD1306_WHITE); 
  display.drawPixel(presIconX + 3, 36, SSD1306_WHITE); 
  display.drawPixel(presIconX, 37, SSD1306_WHITE); 
  display.drawPixel(presIconX + 4, 37, SSD1306_WHITE); 
  display.setTextSize(2); 
  display.setCursor(68, 48); 
  display.print(int(pres));
  int presUnitX = display.getCursorX() + 2; 
  display.setTextSize(1);
  display.setCursor(presUnitX, 55);
  display.print(F("hPa"));

  // ==========================================
  // 6. UPDATE
  // ==========================================
  display.display();
  delay(2000);
}