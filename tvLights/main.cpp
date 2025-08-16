#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <WebSocketsServer.h>
#include <ArduinoOTA.h>
#include <FastLED.h>

// --- WiFi and Network Configuration ---
const char* ssid = "Verastegui";
const char* password = "6162988135";

AsyncWebServer server(80);
WebSocketsServer webSocket = WebSocketsServer(81);

// --- LED Configuration ---
#define LED_PIN     5  // The GPIO pin connected to the data line of the LED strip
#define NUM_LEDS    100
#define BRIGHTNESS  64
#define LED_TYPE    WS2812B
#define COLOR_ORDER GRB
CRGB leds[NUM_LEDS];

// --- Global Variables for LED Effects ---
uint8_t gHue = 0; // rotating "base color" used by many of the patterns
int currentEffect = 0; // 0 = Solid Color, 1 = Rainbow, 2 = Cylon, 3 = Sparkle

// --- HTML, CSS, and JavaScript for the Web Interface ---
// *** CODE BELOW IS THE ONLY PART THAT HAS CHANGED ***
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <title>ESP32 LED Control</title>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <style>
    body { font-family: Arial, sans-serif; background-color: #222; color: #fff; text-align: center; }
    h1 { color: #00aaff; }
    .container { max-width: 600px; margin: auto; background-color: #333; padding: 20px; border-radius: 10px; }
    .color-picker-container { margin: 20px 0; }
    input[type="color"] { width: 100px; height: 100px; border: none; border-radius: 50%; cursor: pointer; padding: 0; }
    .btn-group { margin-top: 20px; }
    .btn { background-color: #00aaff; color: white; padding: 15px 20px; border: none; border-radius: 5px; cursor: pointer; font-size: 16px; margin: 5px; }
    .btn:hover { background-color: #0088cc; }
  </style>
</head>
<body>
  <div class="container">
    <h1>ESP32 LED Control</h1>
    <div class="color-picker-container">
      <h3>Solid Color</h3>
      <!-- Use oninput instead of onchange -->
      <input type="color" id="colorPicker" oninput="handleColorInput()">
    </div>
    <div class="btn-group">
      <h3>Effects</h3>
      <button class="btn" onclick="sendEffect('rainbow')">Rainbow</button>
      <button class="btn" onclick="sendEffect('cylon')">Cylon</button>
      <button class="btn" onclick="sendEffect('sparkle')">Sparkle</button>
    </div>
  </div>

  <script>
    var gateway = `ws://${window.location.hostname}:81/`;
    var websocket;
    
    // --- Throttling variables ---
    // We will only send a color update every 50ms at most
    const throttleTime = 50; 
    let lastSendTime = 0;
    let timeoutId = null;

    window.addEventListener('load', onload);

    function onload(event) {
      initWebSocket();
    }

    function initWebSocket() {
      console.log('Trying to open a WebSocket connection...');
      websocket = new WebSocket(gateway);
      websocket.onopen = onOpen;
      websocket.onclose = onClose;
      websocket.onmessage = onMessage;
    }

    function onOpen(event) {
      console.log('Connection opened');
    }

    function onClose(event) {
      console.log('Connection closed');
      setTimeout(initWebSocket, 2000);
    }

    function onMessage(event) {
      console.log(event.data);
    }

    // New throttled function to handle the color input
    function handleColorInput() {
      const now = new Date().getTime();
      if (now - lastSendTime > throttleTime) {
        sendColor();
        lastSendTime = now;
      } else {
        // If we get an input before the throttle time is up,
        // clear the previous timeout and set a new one to send the *latest* color
        clearTimeout(timeoutId);
        timeoutId = setTimeout(sendColor, throttleTime);
      }
    }

    function sendColor() {
      var color = document.getElementById('colorPicker').value;
      console.log('Color: ' + color);
      websocket.send('color' + color);
    }

    function sendEffect(effect) {
      console.log('Effect: ' + effect);
      websocket.send('effect:' + effect);
    }
  </script>
</body>
</html>
)rawliteral";

// --- The rest of the C++ code is identical to the previous version ---

// --- LED Effect Functions ---
void rainbow() {
  fill_rainbow(leds, NUM_LEDS, gHue, 7);
}

void cylon() {
  static uint8_t hue = 0;
  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i].fadeToBlackBy(40);
  }
  int pos = beatsin16(13, 0, NUM_LEDS - 1);
  leds[pos] += CHSV(hue++, 255, 192);
}

void sparkle() {
  if (random8() < 80) {
    leds[random16(NUM_LEDS)] += CRGB::White;
  }
  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i].fadeToBlackBy(40);
  }
}

// --- WebSocket Event Handler ---
void webSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {
  switch (type) {
    case WStype_DISCONNECTED:
      Serial.printf("[%u] Disconnected!\n", num);
      break;
    case WStype_CONNECTED: {
      IPAddress ip = webSocket.remoteIP(num);
      Serial.printf("[%u] Connected from %d.%d.%d.%d url: %s\n", num, ip[0], ip[1], ip[2], ip[3], payload);
    }
      break;
    case WStype_TEXT:
      Serial.printf("[%u] get Text: %s\n", num, payload);
      String message = String((char*)payload);
      if (message.startsWith("color#")) {
        currentEffect = 0;
        long color = strtol((const char *) &payload[6], NULL, 16);
        fill_solid(leds, NUM_LEDS, (CRGB)color);
      }
      if (message.startsWith("effect:")) {
        String effect = message.substring(7);
        if (effect == "rainbow") {
          currentEffect = 1;
        } else if (effect == "cylon") {
          currentEffect = 2;
        } else if (effect == "sparkle") {
          currentEffect = 3;
        }
      }
      break;
  }
}

// --- Setup Function ---
void setup() {
  Serial.begin(115200);

  // Initialize LEDs
  FastLED.addLeds<LED_TYPE, LED_PIN, COLOR_ORDER>(leds, NUM_LEDS).setCorrection(TypicalLEDStrip);
  FastLED.setBrightness(BRIGHTNESS);
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  FastLED.show();

  // Connect to WiFi
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.println("Connecting to WiFi...");
  }
  Serial.println("\nWiFi connected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  // Start Web Server
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(200, "text/html", index_html);
  });
  server.begin();

  // Start WebSocket Server
  webSocket.begin();
  webSocket.onEvent(webSocketEvent);

  // Start OTA
  ArduinoOTA.begin();
}

// --- Main Loop ---
void loop() {
  webSocket.loop();
  ArduinoOTA.handle();

  switch (currentEffect) {
    case 1:
      rainbow();
      break;
    case 2:
      cylon();
      break;
    case 3:
      sparkle();
      break;
  }

  EVERY_N_MILLISECONDS(20) { gHue++; }
  FastLED.show();
}
