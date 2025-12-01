#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <EEPROM.h>

// ----------------------------------------------------------------------------------
// --- USER CONFIGURATION (MANDATORY TO REPLACE PLACEHOLDERS) ---
// ----------------------------------------------------------------------------------
#define WIFI_SSID "YOUR_WIFI_NAME"             // **REPLACE** with your WiFi SSID
#define WIFI_PASS "YOUR_WIFI_PASSWORD"         // **REPLACE** with your WiFi Password
#define OWM_API_KEY "YOUR_OPENWEATHERMAP_API_KEY" // **REPLACE** with your API key

// Station Metadata
#define EXTERNAL_ID "MY_ARDUINO_UNO_001" // Unique ID for your station
#define STATION_NAME "Hamza_Uno_Station"
#define LAT 33.6844                               // **REPLACE** with your latitude
#define LON 73.0479                               // **REPLACE** with your longitude
#define ALT 520                                   // altitude in meters

// ----------------------------------------------------------------------------------

// OWM API Endpoints
const char* OWM_BASE = "http://api.openweathermap.org/data/3.0";
const char* STATION_ENDPOINT = "/stations?appid=";
const char* MEASUREMENT_ENDPOINT = "/measurements?appid=";

// EEPROM Config for Station ID
const int EEPROM_SIZE = 128;
const int STATION_ID_ADDR = 0; 

// Communication with ATmega328P uses 115200 baud
#define BAUD_RATE 115200 

WiFiClient client;
String g_stationId = "";

// --- EEPROM and Registration Functions (Standard OpenWeatherMap setup) ---

String readStationIdFromEEPROM() {
  char buf[64];
  for (int i=0;i<64;i++) buf[i] = EEPROM.read(STATION_ID_ADDR + i);
  buf[63]=0;
  String s = String(buf);
  s.trim();
  return s;
}

void writeStationIdToEEPROM(const String &s) {
  int maxlen = 63;
  for (int i=0;i<maxlen;i++) {
    if (i < (int)s.length()) EEPROM.write(STATION_ID_ADDR + i, s[i]);
    else EEPROM.write(STATION_ID_ADDR + i, 0);
  }
  EEPROM.commit();
}

bool registerStation(String &outStationId) {
  HTTPClient http;
  String url = String(OWM_BASE) + STATION_ENDPOINT + OWM_API_KEY;
  http.begin(client, url);
  http.addHeader("Content-Type", "application/json");
  String payload = "{";
  payload += "\"external_id\":\"" + String(EXTERNAL_ID) + "\",";
  payload += "\"name\":\"" + String(STATION_NAME) + "\",";
  payload += "\"latitude\":" + String(LAT, 6) + ",";
  payload += "\"longitude\":" + String(LON, 6) + ",";
  payload += "\"altitude\":" + String(ALT);
  payload += "}";
  int code = http.POST(payload);
  Serial.print("Register code: "); Serial.println(code);
  if (code == 201) { // 201 Created
    String resp = http.getString();
    int p = resp.indexOf("\"ID\"");
    if (p < 0) p = resp.indexOf("\"id\"");
    String id = "";
    if (p >= 0) {
      int colon = resp.indexOf(":", p);
      int quote1 = resp.indexOf("\"", colon+1);
      int quote2 = resp.indexOf("\"", quote1+1);
      if (quote1 >=0 && quote2 > quote1) id = resp.substring(quote1+1, quote2);
    }
    if (id.length() > 0) {
      outStationId = id;
      http.end();
      return true;
    } else {
      Serial.println("Could not parse ID from response:");
      Serial.println(resp);
    }
  } else {
    Serial.print("Registration failed, response: ");
    Serial.println(http.getString());
  }
  http.end();
  return false;
}

// Function to post sensor data to OpenWeatherMap
bool postMeasurement(const String &station_id, long dt, float temp, float hum, float press, float alt) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi not connected. Skipping POST.");
    return false;
  }
  
  HTTPClient http;
  String url = String(OWM_BASE) + MEASUREMENT_ENDPOINT + OWM_API_KEY;
  http.begin(client, url);
  http.addHeader("Content-Type", "application/json");

  // Build measurement array with one object
  String payload = "[{";
  payload += "\"station_id\":\"" + station_id + "\",";
  payload += "\"dt\":" + String(dt) + ","; // dt is unix timestamp
  payload += "\"temperature\":" + String(temp,2) + ",";
  payload += "\"pressure\":" + String(press,2) + ",";
  payload += "\"humidity\":" + String(hum,2);
  payload += "}]";

  Serial.print("Payload size: "); Serial.println(payload.length());
  // Serial.println(payload); // Uncomment this line to see the full JSON payload

  int code = http.POST(payload);
  Serial.print("POST measurement code: "); Serial.println(code);
  
  if (code == 204) { // 204 No Content (Success)
    Serial.println("Measurement posted successfully (HTTP 204).");
    http.end();
    return true;
  } else {
    String resp = http.getString();
    Serial.println("POST failed. Response:");
    Serial.println(resp);
  }
  http.end();
  return false;
}

// --- Setup and Loop ---

void setup() {
  // Use 115200 baud for communication with both the ATmega and the USB Serial Monitor (if switches allow)
  Serial.begin(BAUD_RATE); 
  delay(100);
  Serial.println("\nESP8266 Booting...");
  Serial.println("----------------------------------------------------------------------------------");
  Serial.println("NOTE: For the ESP to talk to the USB Monitor, ensure DIP Switches S4, S6, S7 are ON.");
  Serial.println("----------------------------------------------------------------------------------");

  EEPROM.begin(EEPROM_SIZE);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Connecting WiFi");
  int t = 0;
  while (WiFi.status() != WL_CONNECTED && t < 30) {
    delay(500);
    Serial.print(".");
    t++;
  }
  Serial.println();
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi Connected. IP: "); Serial.println(WiFi.localIP());
    
    g_stationId = readStationIdFromEEPROM();
    Serial.print("Stored OWM Station ID: "); Serial.println(g_stationId);

    if (g_stationId.length() == 0) {
      Serial.println("Station ID not found. Registering station with OpenWeatherMap...");
      String newId;
      if (registerStation(newId)) {
        Serial.print("New Station ID registered: "); Serial.println(newId);
        writeStationIdToEEPROM(newId);
        g_stationId = newId;
      } else {
        Serial.println("Station registration FAILED. Check API key and configuration.");
      }
    }
  } else {
    Serial.println("WiFi failed to connect. Posting measurements will be skipped.");
  }
  Serial.println("Ready to receive sensor data from ATmega328P...");
}

void loop() {
  // Check for ATmega data
  if (Serial.available()) {
    String line = Serial.readStringUntil('\n'); 
    line.trim();

    // Expected format from ATmega: DATA,<temp>,<hum>,<pres>,<alt>,<unix_ts>
    if (line.startsWith("DATA,")) {
      Serial.print("Received: "); Serial.println(line);

      // Extract the CSV part after "DATA,"
      String dataCsv = line.substring(5); // Start after "DATA," (5 characters)
      
      float temp = 0.0, hum = 0.0, pres = 0.0, alt = 0.0;
      long ts = 0;
      int idx = 0;
      int lastPos = 0;

      // Manual CSV parsing loop for 5 expected values
      for (int i = 0; i <= dataCsv.length(); i++) {
        if (i == dataCsv.length() || dataCsv[i] == ',') {
          String part = dataCsv.substring(lastPos, i);
          part.trim();
          
          if (idx == 0) temp = part.toFloat();
          else if (idx == 1) hum = part.toFloat();
          else if (idx == 2) pres = part.toFloat();
          else if (idx == 3) alt = part.toFloat();
          else if (idx == 4) ts = part.toInt(); // Unix Timestamp
          
          idx++;
          lastPos = i + 1;
        }
      }

      // Check if we received all 5 values (0 to 4)
      if (idx == 5) {
        Serial.print("Parsed Data: Temp="); Serial.print(temp); 
        Serial.print(" Hum="); Serial.print(hum);
        Serial.print(" Press="); Serial.print(pres);
        Serial.print(" TS="); Serial.println(ts);

        // POST Data to OpenWeatherMap
        if (g_stationId.length() > 0 && WiFi.status() == WL_CONNECTED) {
          bool ok = postMeasurement(g_stationId, ts, temp, hum, pres, alt);
          // Send status back to ATmega
          Serial.println(ok ? "POST_OK" : "POST_FAIL");
        } else {
          Serial.println("POST_FAIL_CONFIG"); 
        }
      } else {
        Serial.print("Error: Expected 5 data points, received ");
        Serial.print(idx);
        Serial.println(" points.");
        Serial.println("POST_FAIL_PARSE");
      }
    } else if (line.length() > 0) {
      // Catch other serial prints from ATmega (like time log)
      // Serial.print("ATmega Log: "); Serial.println(line); 
    }
  }

  // Basic WiFi retry logic
  if (WiFi.status() != WL_CONNECTED) {
    static unsigned long lastRetry = 0;
    if (millis() - lastRetry > 60000) { // Retry every 60s
      Serial.println("Retrying WiFi connection...");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASS);
      lastRetry = millis();
    }
  }
}