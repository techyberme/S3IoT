#include <Arduino.h>
#include "secrets.h"
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "WiFi.h"
#include <Adafruit_NeoPixel.h>
#include <time.h>
#include <U8g2lib.h>
#include <Wire.h>
#define RGB_PIN 48      // Common for ESP32-S3 DevKits; check your specific board!
#define NUM_PIXELS 1

Adafruit_NeoPixel pixels(NUM_PIXELS, RGB_PIN, NEO_GRB + NEO_KHZ800);
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, /* reset=*/ U8X8_PIN_NONE);
const int LEDPin = 13;
const int PIRPin = 2;
#define AWS_IOT_PUBLISH_TOPIC   "esp32/pub"
#define AWS_IOT_SUBSCRIBE_TOPIC "esp32/sub"
unsigned long lastBurstTime = 0;
const long BURST_INTERVAL = 5000; // 5 seconds"

int occupied =0;

WiFiClientSecure net = WiFiClientSecure();
PubSubClient client(net);
void messageHandler(char* topic, byte* payload, unsigned int length);
void connectAWS()
{
  // Configure WiFiClientSecure to use the AWS IoT device credentials
  net.setCACert(AWS_CERT_CA);
  net.setCertificate(AWS_CERT_CRT);
  net.setPrivateKey(AWS_CERT_PRIVATE);
  // Connect to the MQTT broker on the AWS endpoint we defined earlier
  client.setServer(AWS_IOT_ENDPOINT, 8883);

  // Create a message handler
  client.setCallback(messageHandler);

  Serial.println("Connecting to AWS IOT");

  while (!client.connect(THINGNAME))
  {
    Serial.print("Intentando conectar... Estado MQTT: ");
    Serial.println(client.state()); // Esto es vital
    delay(100);
  }

  if (!client.connected())
  {
    Serial.println("AWS IoT Timeout!");
    return;
  }

  // Subscribe to a topic
  client.subscribe(AWS_IOT_SUBSCRIBE_TOPIC);

  Serial.println("AWS IoT Connected!");
  client.setCallback(messageHandler);
}

void updateLED(int occupied) {
  if (occupied > 10) {
    pixels.setPixelColor(0, pixels.Color(255, 0, 0)); // Red for occupied
  } 
  else if(occupied > 5){
    pixels.setPixelColor(0, pixels.Color(255, 165, 0)); // Red for occupied
  }
  else {
    pixels.setPixelColor(0, pixels.Color(0, 255, 0)); // Green for free
  }
  pixels.show();
}
void publishMessage(int val)
{
  JsonDocument doc;
  occupied = !occupied;

  // Hardcoded metadata as per your requirement
  doc["device_id"] = "pi-zone-A";
  doc["sensor_id"] = "spot-04";
  doc["is_occupied"] = occupied; // Boolean type
  doc["occupancy_type"] = "infrared";
  
  // For the timestamp, you should ideally use the internal RTC 
  // since you already synced time in setup()
  char timeBuffer[25];
  time_t now = time(nullptr);
  struct tm timeinfo;
  gmtime_r(&now, &timeinfo);
  strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%dT%H:%M:%SZ", &timeinfo);
  
  doc["timestamp"] = timeBuffer;

  char jsonBuffer[512];
  serializeJson(doc, jsonBuffer);

  client.publish(AWS_IOT_PUBLISH_TOPIC, jsonBuffer);
  updateLED(occupied);
  Serial.println("Published complex JSON");
}

void messageHandler(char* topic, byte* payload, unsigned int length)
{
  Serial.print("incoming: ");
  Serial.println(topic);

  JsonDocument doc; 
  deserializeJson(doc, payload, length);
  const char* message = doc["message"];
  Serial.println(message);
}
void publishSpotData(const char* spotId, bool state) {
  JsonDocument doc;

  // Identity Data
  doc["device_id"] = "pi-zone-A";
  doc["sensor_id"] = spotId; // Uses the dynamic ID passed from the loop

  // Sensor Data
  doc["is_occupied"] = state; 
  doc["occupancy_type"] = "infrared";

  // Timestamp (New time for each burst)
  char timeBuffer[25];
  time_t now = time(nullptr);
  struct tm timeinfo;
  gmtime_r(&now, &timeinfo);
  strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%dT%H:%M:%SZ", &timeinfo);
  doc["timestamp"] = timeBuffer;

  char jsonBuffer[512];
  serializeJson(doc, jsonBuffer);

  client.publish(AWS_IOT_PUBLISH_TOPIC, jsonBuffer);
  
}

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.println("Connecting to Wi-Fi");
  Serial.println(WiFi.localIP());
  pixels.begin();
  pixels.setBrightness(20);
  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print("._");
  }
  Serial.println("Connected to wifi");


  // Serial.println(WiFi.localIP());
  // IPAddress dns1(8, 8, 8, 8);
  // IPAddress dns2(1, 1, 1, 1);
  // WiFi.config(WiFi.localIP(), WiFi.gatewayIP(), WiFi.subnetMask(), dns1, dns2);
  
  
  // SYNC TIME - AWS will reject you without this
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");
  Serial.print("Waiting for NTP time sync...");
  time_t now = time(nullptr);
  while (time(nullptr) < 1600000000) {
    delay(500);
    Serial.print(".*");
  }
  Serial.println("\nTime synchronized!");
  connectAWS(); // Your WiFi connection logic
  pinMode(LEDPin, OUTPUT);
  pinMode(PIRPin, INPUT);
}


void loop()
{
  // Check connection status
  if (!client.connected()) {
    connectAWS();
  }
  client.loop();

  // Send the current counter value
  // publishMessage(counter);

  // Increment and reset logic
  unsigned long now = millis();

  // 2. Burst Logic
  if (now - lastBurstTime > BURST_INTERVAL) {
    lastBurstTime = now;
    Serial.println("--- Starting Burst for 12 Spots ---");

    // Loop through 12 spots (spot-00 to spot-11)
    for (int i = 0; i < 12; i++) {
      
      // Generate unique ID: "spot-00", "spot-01", etc.
      char spotID[10];
      sprintf(spotID, "spot-%02d", i); 

      // Simulate random occupancy (50% chance)
      // random(0, 2) returns 0 or 1
      bool isOccupied = random(0, 2); 
      if (isOccupied){
        occupied += 1;
      }
      // Publish this specific spot's data
      publishSpotData(spotID, isOccupied);
      
      // Tiny delay between messages to prevent choking the ESP32 buffer
      // 10ms is usually enough to let the network stack breathe
      delay(10); 
    }
    updateLED(occupied);
    occupied = 0;
      
  
    Serial.println("--- Burst Complete ---");
  }
}
