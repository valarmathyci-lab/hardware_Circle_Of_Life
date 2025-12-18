#include <ESP8266WiFi.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "Adafruit_MQTT.h"
#include "Adafruit_MQTT_Client.h"
#include <ESP8266WebServer.h>
#include <WebSocketsServer.h>

// OLED display settings
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// WiFi settings
const char* ssid = "Jayapriya's_motoedge60pro";
const char* password = "janu2010";

// Adafruit IO settings
#define AIO_SERVER "io.adafruit.com"
#define AIO_SERVERPORT 1883
#define IO_USERNAME "jayapriya_s"      // Replace with your Adafruit IO username
#define IO_KEY "aio_nofs74W4BL17y6ZJKgVNSIWoupDi" // Replace with your Adafruit IO key
 
// Data wire is plugged into GPIO 2 (D4 on NodeMCU)
#define ONE_WIRE_BUS D4

// Setup a oneWire instance to communicate with any OneWire device
OneWire oneWire(ONE_WIRE_BUS);

// Pass oneWire reference to DallasTemperature library
DallasTemperature sensors(&oneWire);

// Sensor and actuator pins
const int analogInPin = A0;
const int led1Pin = D6;  // GPIO 12
const int led2Pin = D3;  // GPIO 0
const int led3Pin = D5;  // GPIO 14
const int pumpPin = D7;  // GPIO 16

// Create an ESP8266 WiFiClient class to connect to the MQTT server.
WiFiClient client;

// Setup the MQTT client class by passing in the WiFi client and MQTT server and login details.
Adafruit_MQTT_Client mqtt(&client, AIO_SERVER, AIO_SERVERPORT, IO_USERNAME, IO_KEY);

// Setup feeds for temperature and water level
Adafruit_MQTT_Publish temperatureFeed = Adafruit_MQTT_Publish(&mqtt, IO_USERNAME "/feeds/TEMP");
Adafruit_MQTT_Publish temperatureFFeed = Adafruit_MQTT_Publish(&mqtt, IO_USERNAME "/feeds/TEMP_IN_F");
Adafruit_MQTT_Publish waterLevelFeed = Adafruit_MQTT_Publish(&mqtt, IO_USERNAME "/feeds/WATERLEVEL");

// WebSocket settings
WebSocketsServer webSocket = WebSocketsServer(81);

// PushingBox settings
const char* pushingboxHost = "api.pushingbox.com";
const char* pushingboxDevid = "v6DA5DB92A7CD853";

unsigned long lastPublishTime = 0;
const unsigned long publishInterval = 9000; // 9 seconds

void setup() {
    // Start serial communication
    Serial.begin(115200);
    Serial.println("Dallas Temperature IC Control Library Demo");

    // Initialize WiFi
    WiFi.begin(ssid, password);
    Serial.print("Connecting to WiFi...");
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.println("Connected to WiFi");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());

    // Start up the temperature sensor library
    sensors.begin();

    // Initialize OLED display
    if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
        Serial.println(F("SSD1306 allocation failed"));
        for (;;); // Don't proceed, loop forever
    }

    display.clearDisplay();

    // Initialize sensor and actuator pins
    pinMode(led1Pin, OUTPUT);
    pinMode(led2Pin, OUTPUT);
    pinMode(led3Pin, OUTPUT);
    pinMode(pumpPin, OUTPUT);

    // Start WebSocket server
    webSocket.begin();
    webSocket.onEvent(webSocketEvent);
}

void loop() {
    // Ensure the connection to the MQTT server is alive.
    MQTT_connect();

    // Request temperature measurement
    sensors.requestTemperatures();

    // Fetch the temperature in Celsius
    float temperatureC = sensors.getTempCByIndex(0);

    // Convert to Fahrenheit
    float temperatureF = sensors.toFahrenheit(temperatureC);

    // Read water level
    int sensorValue = analogRead(analogInPin);
    Serial.print("WATERLEVEL = ");
    Serial.println(sensorValue);

    // Control LEDs and pump based on water level
    if (sensorValue >= 200 && sensorValue <= 400) {
        digitalWrite(led1Pin, HIGH);
        digitalWrite(led2Pin, LOW);
        digitalWrite(led3Pin, LOW);
        digitalWrite(pumpPin, LOW); // Pump ON
        sendToPushingBox("Water level is low!");
    } else if (sensorValue >= 401 && sensorValue <= 509) {
        digitalWrite(led1Pin, LOW);
        digitalWrite(led2Pin, HIGH);
        digitalWrite(led3Pin, LOW);
        digitalWrite(pumpPin, LOW);  // Pump OFF
    } else if (sensorValue >= 510 && sensorValue <= 700) {
        digitalWrite(led1Pin, LOW);
        digitalWrite(led2Pin, LOW);
        digitalWrite(led3Pin, HIGH);
        digitalWrite(pumpPin, LOW);  // Pump OFF
    } else {
        digitalWrite(led1Pin, LOW);
        digitalWrite(led2Pin, LOW);
        digitalWrite(led3Pin, LOW);
        digitalWrite(pumpPin, HIGH);  // Pump OFF
    }

    // Print the temperature in Celsius and Fahrenheit to Serial Monitor
    Serial.print("Temperature: ");
    Serial.print(temperatureC);
    Serial.print("°C  |  ");
    Serial.print(temperatureF);
    Serial.println("°F");

    // Update the OLED display
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(0, 0);
    display.print("Temp:");
    display.print(temperatureC);
    display.print(" C |");
    display.setTextSize(1);
    display.print(temperatureF);
    display.println(" F");
    display.setTextSize(1);
    display.setCursor(0, 16);
    display.print("Water: ");
    display.print(sensorValue);
    display.display();

    // Check if it's time to publish data
    unsigned long currentTime = millis();
    if (currentTime - lastPublishTime >= publishInterval) {
        // Publish the temperature and water level to Adafruit IO
        if (!temperatureFeed.publish(temperatureC)) {
            Serial.println(F("Failed to publish temperature"));
        } else {
            Serial.println(F("Temperature published!"));
        }
        if (!temperatureFFeed.publish(temperatureF)) {
            Serial.println(F("Failed to publish temperature"));
        } else {
            Serial.println(F("Temperature published!"));
        }
        if (!waterLevelFeed.publish(sensorValue)) {
            Serial.println(F("Failed to publish water level"));
        } else {
            Serial.println(F("Water level published!"));
        }

        // Send sensor data over WebSocket
        String data = String(temperatureC) + "," + String(temperatureF) + "," + String(sensorValue);
        webSocket.sendTXT(0, data);  // Send data to all connected clients

        // Update the last publish time
        lastPublishTime = currentTime;
    }

    // Handle WebSocket events
    webSocket.loop();

    // Wait for 1 second before the next loop
    delay(1000);
}

// Function to connect to Adafruit IO
void MQTT_connect() {
    int8_t ret;

    // Stop if already connected.
    if (mqtt.connected()) {
        return;
    }

    Serial.print("Connecting to MQTT... ");

    while ((ret = mqtt.connect()) != 0) { // connect will return 0 for connected
        Serial.println(mqtt.connectErrorString(ret));
        Serial.println("Retrying MQTT connection in 5 seconds...");
        mqtt.disconnect();
        delay(5000);  // wait 5 seconds
    }
    Serial.println("MQTT Connected!");
}

// Function to send notification via PushingBox
void sendToPushingBox(String message) {
    Serial.print("Connecting to ");
    Serial.println(pushingboxHost);

    WiFiClient client;
    const int httpPort = 80;
    if (!client.connect(pushingboxHost, httpPort)) {
        Serial.println("Connection to PushingBox failed");
        return;
    }

    // URL encode the message
    message.replace(" ", "%20");

    String url = "/pushingbox?devid=";
    url += pushingboxDevid;
    url += "&message=";
    url += message;

    Serial.print("Requesting URL: ");
    Serial.println(url);

    client.print(String("GET ") + url + " HTTP/1.1\r\n" +
                 "Host: " + pushingboxHost + "\r\n" +
                 "Connection: close\r\n\r\n");

    unsigned long timeout = millis();
    while (client.available() == 0) {
        if (millis() - timeout > 5000) {
            Serial.println(">>> Client Timeout !");
            client.stop();
            return;
        }
    }

    // Read all the lines of the reply from server
    while (client.available()) {
        String line = client.readStringUntil('\n');
        Serial.println(line);
    }

    Serial.println("Notification sent!");
}

// WebSocket event handling
void webSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {
    switch (type) {
        case WStype_DISCONNECTED:
            Serial.printf("Client %u disconnected\n", num);
            break;
        case WStype_CONNECTED: {
            IPAddress ip = webSocket.remoteIP(num);
            Serial.printf("Client %u connected from %d.%d.%d.%d\n", num, ip[0], ip[1], ip[2], ip[3]);
            break;
        }
        case WStype_TEXT:
            Serial.printf("Message from client %u: %s\n", num, payload);
            break;
    }
}
