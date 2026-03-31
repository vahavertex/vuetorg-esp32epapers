// #include <GxEPD2_BW.h>
#include <GxEPD2_3C.h>
#include <WiFi.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Fonts/FreeMonoBold9pt7b.h>
// Маленькие шрифты (от меньшего к большему)
#include <Fonts/FreeMono9pt7b.h>          // 9pt - стандартный
// #include <Fonts/FreeMonoBold9pt7b.h>      // 9pt жирный
// #include <Fonts/FreeSans9pt7b.h>          // 9pt sans
// #include <Fonts/FreeSansBold9pt7b.h>      // 9pt sans жирный

// Очень маленькие битовые шрифты (растровые)
// #include <Fonts/Org_01.h>                 // 5x7 пикселей
// #include <Fonts/Picopixel.h>              // 3x5 пикселей
// #include <Fonts/TomThumb.h>               // 3x5 пикселей
// #include <Fonts/FreeSerif9pt7b.h>         // 9pt с засечками
// #include <Fonts/FreeSerifBold9pt7b.h>     // 9pt с засечками жирный

// Средние шрифты
// #include <Fonts/FreeMono12pt7b.h>         // 12pt
// #include <Fonts/FreeSans12pt7b.h>         // 12pt sans
// #include <Fonts/FreeSerif12pt7b.h>        // 12pt с засечками

// Дополнительные из расширенных библиотек
// (если установлены)
// #include <Fonts/FreeMono8pt7b.h>      // 8pt (если есть)
// #include <Fonts/FreeSans8pt7b.h>      // 8pt sans (если есть)

//                                                                                                            ****************
const char* progname = "\n*********************************************************\n* This prog name: Pico-ePaper2.13_time_display_v03.ino  *\n*********************************************************\n";
// В этой версии добавлена работа через MQTT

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

// Pico-ePaper2.13 display
#define EPD_CS      5    // 
#define EPD_DC      17   //
#define EPD_RST     16   //
#define EPD_BUSY    4    //

// Shift Register 74HC595
#define SR_DATA      27  // MOSI (VSPID) - DATA pin 74HC595 (DS)
#define SR_CLOCK     26  // SCK (VSPICLK) - SH_CP pin 74HC595
#define SR_LATCH     25   // CS (произвольный) - ST_CP pin 74HC595

// Конфигурация системы дисплеев
#ifndef TOTAL_DISPLAYS
#define TOTAL_DISPLAYS 3  // Измените на ваше количество
#endif

// Цвета для 3-цветного дисплея
#define COLOR_BLACK GxEPD_BLACK
#define COLOR_WHITE GxEPD_WHITE
#define COLOR_RED GxEPD_RED
// Для желтого дисплея: #define COLOR_YELLOW GxEPD_YELLOW

// Структура для конфигурации отображения
struct DisplayConfig {
  String text;
  const GFXfont* font;
  uint16_t textColor;
  uint16_t bgColor;
  uint16_t accentColor; // Цвет для акцентов/выделения
  int fontSize;
  int lineHeight;
  int maxLines;
  int charsPerLine;
  int xPos;
  int yStart;
  bool centerText;
  bool wrapText;
  bool partialUpdate;
  bool smallBitmapFont;
  bool useAccentColor; // Использовать ли accentColor для части текста
  String accentText;   // Текст, который нужно выделить accentColor
};

DisplayConfig currentConfig;

// Доступные шрифты
struct FontInfo {
  const GFXfont* font;
  const char* name;
  int height;
  int isBitmap;
};

FontInfo availableFonts[] = {
  {nullptr, "picopixel", 5, 1},
  {nullptr, "tomthumb", 6, 1},
  {nullptr, "org_01", 8, 1},
  {&FreeMono9pt7b, "mono9", 14, 0},
  {&FreeMonoBold9pt7b, "mono9bold", 14, 0},
  {&FreeSans9pt7b, "sans9", 16, 0},
  {&FreeSansBold9pt7b, "sans9bold", 16, 0},
};

const int fontCount = sizeof(availableFonts) / sizeof(availableFonts[0]);

// Настройки MQTT
const char* mqtt_server = "192.168.16.91";// "broker.hivemq.com"; // или ваш MQTT-брокер
const char* mqtt_topic = "epaper/display/text";
const char* mqtt_config_topic = "epaper/display/config";
const char* mqtt_client_id = "esp32-epaper";

WiFiClient espClient;
PubSubClient client(espClient);

WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", 10800, 60000); // GMT+3 (10800 сек)

// GxEPD2_3С<GxEPD2_213_Z98c, GxEPD2_213_Z98c::HEIGHT> display(GxEPD2_213_Z98c(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY));
GxEPD2_3C<GxEPD2_213_Z98c, GxEPD2_213_Z98c::HEIGHT> display(GxEPD2_213_Z98c(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY));

// Настройки Wi-Fi
const char* ssid = "CIR";
const char* password = "CIR2024GGNTU";

// Структура для конфигурации отображения
struct DisplayConfig {
  String text;
  const GFXfont* font;
  uint16_t textColor;
  uint16_t bgColor;
  int fontSize;
  int lineHeight;
  int maxLines;
  int charsPerLine;
  int xPos;
  int yStart;
  bool centerText;
  bool wrapText;
  bool partialUpdate;
};

DisplayConfig currentConfig;

String currentText = ""; // Текущий текст на дисплее
unsigned long lastUpdate = 0;

// const uint8_t totalDisplays = 3;  // Количество дисплеев в системе
uint8_t currentDisplay  = 0;              // Current dissplay

void selectDisplay(uint8_t displayNumber = 0) {
  digitalWrite(SR_LATCH, LOW);
  for (int i = TOTAL_DISPLAYS - 1; i >= 0; i--) {
    if(i == displayNumber) shiftOut(SR_DATA, SR_CLOCK, MSBFIRST, 0xff);
    else shiftOut(SR_DATA, SR_CLOCK, MSBFIRST, 0x00);
  }
  digitalWrite(SR_LATCH, HIGH);
}

void WiFiEvent(WiFiEvent_t event) {
    switch(event) {
        case ARDUINO_EVENT_WIFI_STA_GOT_IP:
            Serial.print("\nGot IP: ");
            Serial.println(WiFi.localIP());
            break;
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            Serial.println("\nWiFi disconnected");
            // Пробуем переподключиться через 5 секунд
            delay(5000);
            WiFi.reconnect();
            break;
        default:
            break;
    }
}

void setup() {
  Serial.begin(115200);  
  Serial.println(progname);

  pinMode(SR_DATA, OUTPUT);
  pinMode(SR_CLOCK, OUTPUT);
  pinMode(SR_LATCH, OUTPUT);
  
  selectDisplay();  

  display.init();  
  display.setRotation(1);
  display.setTextColor(GxEPD_BLACK);
  // display.setFont(&FreeMonoBold9pt7b);
  display.setFont(&FreeMono9pt7b);
  // display.setFont(&FreeMono12pt7b);

  // Начальный экран
  display.fillScreen(GxEPD_WHITE);
  display.setCursor(10, 30);
  display.print("Connecting WiFi...");
  display.display(false);
  Serial.println("display.init();  -----  OK");

  setupWiFi();
  setupMQTT();
  
  // Очистка и отображение приветственного сообщения
  clearDisplay();
  displayText("Ready for MQTT", 10, 30);
    
  timeClient.begin();
  timeClient.update();
  Serial.println("timeClient.begin();  -----  OK");

}   // setup()

void loop() {
  if (!client.connected()) {
    reconnectMQTT();
  }
  client.loop();

  timeClient.update();
  
  // // currentDisplay = (currentDisplay % TOTAL_DISPLAYS) + 1;
  // currentDisplay = (currentDisplay + 1) % TOTAL_DISPLAYS;
  // Serial.printf("\nCurrent desplay %d\n", currentDisplay);
  // selectDisplay(currentDisplay);

  // display.firstPage();
  // do {
  //   display.setCursor(10, 10);
  //   display.print("Time: ");
  //   display.println(timeClient.getFormattedTime()); // Формат "HH:MM:SS"
  //   display.printf("SSID: %s network. \n ", ssid);
  //   display.printf("Current desplay %d", currentDisplay);
  // } while (display.nextPage());

  // delay(5000); // Обновление каждую 5 секунду

  // Автоматическое обновление каждые 30 минут для предотвращения burn-in
  if (millis() - lastUpdate > 30 * 60 * 1000 && currentText != "") {
    refreshDisplay();
    lastUpdate = millis();
  }

}   // loop()

void setupWiFi() {
  delay(10);
  Serial.println();
  Serial.print("Connecting to ");
  Serial.println(ssid);
  WiFi.onEvent(WiFiEvent);
  WiFi.begin(ssid, password);
  Serial.println("WiFi.begin(ssid, password);  -----  OK");
  
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  
  Serial.println("");
  Serial.println("WiFi connected");
  Serial.println("IP address: ");
  Serial.println(WiFi.localIP());
}

void setupMQTT() {
  client.setServer(mqtt_server, 1883);
  client.setCallback(mqttCallback);
}

void reconnectMQTT() {
  while (!client.connected()) {
    Serial.print("Attempting MQTT connection...");
    
    if (client.connect(mqtt_client_id)) {
      Serial.println("connected");
      client.subscribe(mqtt_topic);
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" try again in 5 seconds");
      delay(5000);
    }
  }
}

// Обработчик MQTT сообщений
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  // Serial.print("Message arrived ["); Serial.print(topic); Serial.print("]: ");
  Serial.printf("Message arrived [%s]: ", topic);
  String topicStr = String(topic);
  // ------------    Обычный вариант + улудшение:
  // String message = "";
  // message.reserve(length + 1); // Резервируем память один раз до цикла, чтобы избежать переаллокаций
  // for (int i = 0; i < length; i++) {
  //   message += (char)payload[i];
  // }  

  // ------------    Оптимизированный подход: 
  // Создаем буфер нужного размера (+1 для завершающего нуля)
  char message[length + 1];
  
  // Копируем байты из payload в наш буфер
  // Функция memcpy эффективнее, чем цикл поэлементного копирования
  memcpy(message, payload, length);
  
  // Добавляем завершающий нулевой символ, чтобы строка была корректной C-строкой
  message[length] = '\0';
  Serial.println(message);

  if (topicStr == mqtt_topic) {
    // Простой текстовый режим Обновляем текст на дисплее
    currentText = message;
    clearDisplay();
    displayText(message, 10, 30);
    lastUpdate = millis();
    
  } else if (topicStr == mqtt_config_topic) {
    // JSON конфигурация
    handleJsonConfig(message);
  }


  // // Пример обработки команды:
  //   if (strcmp(topic, subscribeTopic) == 0) { // Используем strcmp вместо String сравнения
  //       if (strcmp(messageTemp, "on") == 0) {
  //           Serial.println("Изменение состояния: ВКЛ");
  //           // ...
  //       } else if (strcmp(messageTemp, "off") == 0) {
  //           Serial.println("Изменение состояния: ВЫКЛ");
  //           // ...
  //       }
  //   }
  
  
}

// Обработка JSON конфигурации
void handleJsonConfig(String jsonStr) {
  StaticJsonDocument<512> doc;
  DeserializationError error = deserializeJson(doc, jsonStr);
  
  if (error) {
    Serial.print("JSON parse failed: ");
    Serial.println(error.c_str());
    return;
  }
  
  DisplayConfig newConfig = currentConfig;
  
  // Текст
  if (doc.containsKey("text")) {
    newConfig.text = doc["text"].as<String>();
  }
  
  // // Шрифт
  // if (doc.containsKey("font")) {
  //   String fontName = doc["font"].as<String>();
  //   newConfig.font = getFontByName(fontName);
  //   if (newConfig.font == NULL) {
  //     newConfig.font = currentConfig.font;
  //   }
  // }
  
  // // Цвет текста
  // if (doc.containsKey("textColor")) {
  //   String color = doc["textColor"].as<String>();
  //   newConfig.textColor = parseColor(color);
  // }
  
  // // Цвет фона
  // if (doc.containsKey("bgColor")) {
  //   String color = doc["bgColor"].as<String>();
  //   newConfig.bgColor = parseColor(color);
  // }
  
  // // Позиция
  // if (doc.containsKey("xPos")) {
  //   newConfig.xPos = doc["xPos"];
  // }
  
  // if (doc.containsKey("yStart")) {
  //   newConfig.yStart = doc["yStart"];
  // }
  
  // // Выравнивание
  // if (doc.containsKey("center")) {
  //   newConfig.centerText = doc["center"];
  // }
  
  // if (doc.containsKey("wrap")) {
  //   newConfig.wrapText = doc["wrap"];
  // }
  
  // // Ручные настройки (если нужно переопределить авторасчет)
  // if (doc.containsKey("maxLines")) {
  //   newConfig.maxLines = doc["maxLines"];
  // }
  
  // if (doc.containsKey("charsPerLine")) {
  //   newConfig.charsPerLine = doc["charsPerLine"];
  // }
  
  // if (doc.containsKey("lineHeight")) {
  //   newConfig.lineHeight = doc["lineHeight"];
  // }
  
  // // Тип обновления
  // if (doc.containsKey("partialUpdate")) {
  //   newConfig.partialUpdate = doc["partialUpdate"];
  // }
  
  // Применяем новую конфигурацию
  // currentConfig = newConfig;
  // displayTextWithConfig(currentConfig.text, currentConfig);
}

// Отображение текста с поддержкой цветов
void displayTextWithConfig(String text, DisplayConfig &config) {
  // config.text = text;
  // calculateDisplayParameters(config);
  
  // // Очистка дисплея с цветом фона
  // if (!config.partialUpdate) {
  //   display.fillScreen(config.bgColor);
  // }
  
  // int y = config.yStart;
  // int lineCount = 0;
  // String remainingText = text;
  
  // while (remainingText.length() > 0 && lineCount < config.maxLines) {
  //   String line = extractFormattedLine(remainingText, config);
    
  //   // Проверяем, нужно ли выделять эту строку цветом
  //   bool useAccent = config.useAccentColor && 
  //                   (config.accentText == "" || line.indexOf(config.accentText) != -1);
    
  //   uint16_t lineColor = useAccent ? config.accentColor : config.textColor;
    
  //   display.setFont(config.font);
  //   display.setTextColor(lineColor);
    
  //   int x = config.xPos;
  //   if (config.centerText) {
  //     int16_t x1, y1;
  //     uint16_t w, h;
  //     display.getTextBounds(line.c_str(), 0, 0, &x1, &y1, &w, &h);
  //     x = (display.width() - w) / 2;
  //   }
    
  //   // Если нужно выделить часть текста в строке
  //   if (useAccent && config.accentText != "" && line.indexOf(config.accentText) != -1) {
  //     displayMultiColorLine(line, config.accentText, x, y, config);
  //   } else {
  //     display.setCursor(x, y);
  //     display.print(line);
  //   }
    
  //   y += config.lineHeight;
  //   lineCount++;
  // }
  
  // // Многоточие для обрезанного текста
  // if (remainingText.length() > 0 && lineCount == config.maxLines) {
  //   display.setFont(config.font);
  //   display.setTextColor(config.textColor);
  //   int x = config.xPos;
  //   if (config.centerText) {
  //     int16_t x1, y1;
  //     uint16_t w, h;
  //     display.getTextBounds("...", 0, 0, &x1, &y1, &w, &h);
  //     x = (display.width() - w) / 2;
  //   }
  //   display.setCursor(x, y);
  //   display.print("...");
  // }
  
  // display.display(config.partialUpdate);
}


void clearDisplay() {
  display.fillScreen(GxEPD_WHITE);
  display.display(true);
}

void displayText(String text, int x, int y) {
  display.setCursor(x, y);
  display.print(text);
  display.display(true);
}

// void displayMultiLineText(String text, int startX, int startY, int lineHeight) {
//   clearDisplay();
  
//   int y = startY;
//   int maxLines = 5; // Максимум строк
//   int charPerLine = 20; // Символов в строке
  
//   for (int i = 0; i < text.length(); i += charPerLine) {
//     String line = text.substring(i, min(i + charPerLine, text.length()));
//     display.setCursor(startX, y);
//     display.print(line);
//     y += lineHeight;
    
//     if (y > display.height() - lineHeight) {
//       break;
//     }
//   }
//   display.display(true);
// }

void refreshDisplay() {
  // Частичное обновление для предотвращения burn-in
  display.display(true);
}

// Установка конфигурации по умолчанию
void setDefaultConfig() {
  currentConfig.text = "";
  currentConfig.font = availableFonts[3].font; // mono9 по умолчанию
  currentConfig.textColor = COLOR_BLACK;
  currentConfig.bgColor = COLOR_WHITE;
  currentConfig.accentColor = COLOR_RED;
  currentConfig.fontSize = 9;
  currentConfig.lineHeight = 20;
  currentConfig.maxLines = 0;
  currentConfig.charsPerLine = 0;
  currentConfig.xPos = 5;
  currentConfig.yStart = 20;
  currentConfig.centerText = false;
  currentConfig.wrapText = true;
  currentConfig.partialUpdate = false;
  currentConfig.smallBitmapFont = false;
  currentConfig.useAccentColor = false;
  currentConfig.accentText = "";
}
