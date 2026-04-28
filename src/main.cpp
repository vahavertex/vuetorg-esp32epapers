// ── Pico-ePaper2.13  v04  ─────────────────────────────────────────
// 2 × e-paper 2.13" 3C (B/W/Red) via 74HC595 CS multiplexer
// Control: WebSocket :81  |  Web UI: HTTP :80
// Russian text supported via U8g2_for_Adafruit_GFX (UTF-8 native)
//
// Required libraries:
//   GxEPD2, U8g2_for_Adafruit_GFX, arduinoWebSockets,
//   ArduinoJson, NTPClient
// ─────────────────────────────────────────────────────────────────

/*
  To use SPI communication protocol, use the following pins:
    SCK – this is the SPI Clock pin
    SDO – MISO
    SDI – MOSI
    CS – Chip Select

  To use I2C communication protocol, the sensor uses the following pins:
    SCK – SCL pin
    SDI – SDA pin

  Сопоставление контактов ESP32 и Pico-ePaper 2.13"
  ------------------------------------------------------------------------------------------------------
  Функция Pico-ePaper	 | Контакты Pico-ePaper	        |   ESP32 (GPIO) |  Примечание
  ------------------------------------------------------------------------------------------------------
  VCC (3.3V)	            VSYS (Power input)	            3.3V	          Питание 3.3V
  GND	                    GND (любой из 1,3,8,13,18)	    GND	            Земля
  DIN (MOSI)	            GP11 (CP20)	                    GPIO 23	        Данные SPI (MOSI)
  CLK (SCK)	              GP10 (CP21)	                    GPIO 18	        Тактовый сигнал SPI (SCK)
  CS (Chip Select)	      GP9 (CP22)	                    GPIO 5	        Выбор чипа (активный низкий)
  DC (Data/Command)	      GP8 (NUN)	                      GPIO 17	        Управление данными/командой
  RST (Reset)	            GP12 (CP19)	                    GPIO 16	        Сброс (активный низкий)
  BUSY (Busy Status)	    GP13 (CP18)	                    GPIO 4	        Флаг занятости дисплея
  ------------------------------------------------------------------------------------------------------
*/
// ФИНАЛЬНАЯ БЕЗОПАСНАЯ КОНФИГУРАЦИЯ:
// 74HC595: GPIO27(DATA), GPIO26(CLOCK), GPIO5(LATCH) - shiftOut()
// E-paper: GPIO23(MOSI), GPIO18(SCK), GPIO19(MISO)   - аппаратный SPI
// Управление: GPIO17(CS), GPIO19(DC), GPIO21(RST), GPIO22(BUSY)

#include "display_epaper_pico.h"
#include "config.h"
#include "wifi_manager.h"
#include "ws_server.h"
#include "web_server.h"
#include "handlers.h"

#include <NTPClient.h>
#include <WiFi.h>
#include <WiFiUdp.h>

static WiFiUDP   ntpUDP;
static NTPClient timeClient(ntpUDP, "pool.ntp.org", 10800, 60000); // UTC+3

static unsigned long lastHeartbeat = 0;
static unsigned long lastNtpSync   = 0;
static bool          networkReady  = false;

// ─────────────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    delay(800);
    Serial.println("\n[System] Pico-ePaper v04 starting");

    // GPIO
    pinMode(kSrData,  OUTPUT);
    pinMode(kSrClock, OUTPUT);
    pinMode(kSrLatch, OUTPUT);

    // pinMode(23, OUTPUT);
    // pinMode(32, OUTPUT);

    // Display init (both screens share the same SPI bus)
    initDisplay();

    // Show splash on screen 0
    selectDisplay(0);
    display.fillScreen(GxEPD_WHITE);
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.setForegroundColor(GxEPD_BLACK);
    u8g2.setCursor(4, 20);
    u8g2.print("Подключение к WiFi...");
    display.display(false);

    // WiFi
    auto creds = loadWiFiConfig();
    networkReady = connectWiFi(creds.ssid, creds.password);

    // Restore last texts from flash
    loadScreenConfigs();

    if (networkReady) {
        // Show IP on screen 0, then render saved text (or clear if empty)
        screenConfigs[0].text = "IP: " + getLocalIP();
        renderScreen(0);

        // WebSocket — all messages go directly to handleMessage()
        initWebSocket(81, [](String const& msg) {
            String mutableMsg = msg;  // create mutable copy
            handleMessage(mutableMsg);
            // handleMessage(msg);
        });

        // HTTP web UI
        initWebServer(7429);

        // NTP
        timeClient.begin();
        timeClient.update();
        lastNtpSync = millis();

        Serial.println("[System] Web UI  : http://" + getLocalIP());
        Serial.println("[System] WebSocket: ws://"  + getLocalIP() + ":81");

        delay(2000);

        // Restore saved texts on both screens after splash
        for (int i = 0; i < TOTAL_DISPLAYS; i++) {
            if (screenConfigs[i].text.length() > 0) {
                renderScreen(i);
            } else {
                clearScreen(i);
            }
        }

    } else {
        screenConfigs[0].text = "WiFi не найден\nПроверьте SSID/пароль";
        renderScreen(0);
        Serial.println("[System] Running without network.");
    }
}

// ─────────────────────────────────────────────────────────────────
void loop() {
    if (!networkReady) return;

    // Reconnect WiFi if dropped
    if (!isWiFiConnected()) {
        Serial.println("[WiFi] Lost — reconnecting...");
        auto creds = loadWiFiConfig();
        networkReady = connectWiFi(creds.ssid, creds.password);
        return;
    }

    loopWebSocket();
    loopWebServer();

    // NTP sync every 60 s
    if (millis() - lastNtpSync > 60000) {
        timeClient.update();
        lastNtpSync = millis();
    }

    // Heartbeat to all WS clients every 5 s
    if (millis() - lastHeartbeat > 5000) {
        lastHeartbeat = millis();
        String hb = String("{\"time\":\"")  + timeClient.getFormattedTime() +
                    "\",\"uptime\":"        + String(millis() / 1000) +
                    ",\"ip\":\""            + getLocalIP() + "\"}";
        broadcastWsMessage(hb);
    }
}
