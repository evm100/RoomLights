#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <WebSocketsServer.h>
#include <ArduinoOTA.h>
#include <ArduinoJson.h>

// --- WiFi and Network Configuration ---
const char* ssid = "Verastegui";
const char* password = "6162988135";

AsyncWebServer server(80);
WebSocketsServer webSocket = WebSocketsServer(81);

// --- Light Configuration ---
#define NUM_LIGHTS 5
const int ledPins[NUM_LIGHTS] = {13, 12, 14, 27, 26}; 

// --- PWM Configuration for LEDC ---
const int PWM_FREQ = 5000;
const int PWM_RESOLUTION = 8;

// --- State Management ---
uint8_t brightness[NUM_LIGHTS] = {0, 0, 0, 0, 0};

// --- HTML, CSS, and JavaScript (No changes needed here) ---
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <title>ESP32 Light Control</title>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <style>
    body { font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Helvetica, Arial, sans-serif; background-color: #121212; color: #e0e0e0; text-align: center; margin: 0; padding: 20px;}
    h1 { color: #bb86fc; }
    .container { max-width: 800px; margin: auto; background-color: #1e1e1e; padding: 20px; border-radius: 12px; box-shadow: 0 4px 20px rgba(0,0,0,0.4); }
    .light-control { display: flex; align-items: center; justify-content: space-between; margin: 25px 0; padding: 15px; background-color: #2c2c2c; border-radius: 8px; }
    .light-control label { font-size: 1.2em; flex-basis: 120px; text-align: left; }
    input[type="range"] { flex-grow: 1; -webkit-appearance: none; height: 10px; background: #444; border-radius: 5px; outline: none; transition: background 0.2s; }
    input[type="range"]::-webkit-slider-thumb { -webkit-appearance: none; appearance: none; width: 24px; height: 24px; background: #bb86fc; border-radius: 50%; cursor: pointer; }
    input[type="range"]::-moz-range-thumb { width: 24px; height: 24px; background: #bb86fc; border-radius: 50%; cursor: pointer; }
    .value-display { font-size: 1.2em; font-weight: bold; min-width: 40px; text-align: right; color: #fff; }
  </style>
</head>
<body>
  <div class="container">
    <h1>White Light Control</h1>
    <div id="controls-wrapper"></div>
  </div>

  <script>
    var gateway = `ws://${window.location.hostname}:81/`;
    var websocket;
    const lightNames = ["Light 1", "Light 2", "Light 3", "Strip A", "Strip B"];
    window.addEventListener('load', onload);
    function onload(event) {
      generateControls();
      initWebSocket();
    }
    function generateControls() {
      const wrapper = document.getElementById('controls-wrapper');
      let html = '';
      for (let i = 0; i < lightNames.length; i++) {
        html += `
          <div class="light-control">
            <label for="slider-${i}">${lightNames[i]}</label>
            <input type="range" id="slider-${i}" min="0" max="255" value="0" oninput="sendSliderValue(this)">
            <span class="value-display" id="val-${i}">0</span>
          </div>
        `;
      }
      wrapper.innerHTML = html;
    }
    function initWebSocket() {
      console.log('Trying to open a WebSocket connection...');
      websocket = new WebSocket(gateway);
      websocket.onopen = onOpen;
      websocket.onclose = onClose;
      websocket.onmessage = onMessage;
    }
    function onOpen(event) { console.log('Connection opened'); }
    function onClose(event) { console.log('Connection closed'); setTimeout(initWebSocket, 2000); }
    function onMessage(event) {
      console.log(event.data);
      let data = JSON.parse(event.data);
      if (data.state) {
        for (let i = 0; i < data.state.length; i++) {
          updateSlider(i, data.state[i]);
        }
      }
      if (data.hasOwnProperty('id')) {
        updateSlider(data.id, data.val);
      }
    }
    function updateSlider(id, value) {
      document.getElementById(`slider-${id}`).value = value;
      document.getElementById(`val-${id}`).innerText = value;
    }
    function sendSliderValue(slider) {
      const id = slider.id.split('-')[1];
      const value = slider.value;
      document.getElementById(`val-${id}`).innerText = value;
      websocket.send(`${id}:${value}`);
    }
  </script>
</body>
</html>
)rawliteral";


// --- WebSocket Event Handler ---
void webSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {
  switch (type) {
    case WStype_DISCONNECTED:
      Serial.printf("[%u] Disconnected!\n", num);
      break;

    case WStype_CONNECTED: {
      IPAddress ip = webSocket.remoteIP(num);
      Serial.printf("[%u] Connected from %d.%d.%d.%d\n", num, ip[0], ip[1], ip[2], ip[3]);

      JsonDocument doc;
      JsonArray state = doc["state"].to<JsonArray>();
      for (int i = 0; i < NUM_LIGHTS; i++) {
        state.add(brightness[i]);
      }
      String jsonString;
      serializeJson(doc, jsonString);
      webSocket.sendTXT(num, jsonString);
      break;
    }

    case WStype_TEXT: {
      String message = String((char*)payload);
      int colonIndex = message.indexOf(':');
      if (colonIndex > 0) {
        String idStr = message.substring(0, colonIndex);
        String valStr = message.substring(colonIndex + 1);
        int id = idStr.toInt();
        int val = valStr.toInt();

        if (id >= 0 && id < NUM_LIGHTS) {
          brightness[id] = val;
          ledcWrite(id, brightness[id]);
          Serial.printf("Light %d set to %d\n", id, brightness[id]);

          JsonDocument doc;
          doc["id"] = id;
          doc["val"] = val;
          String jsonString;
          serializeJson(doc, jsonString);
          webSocket.broadcastTXT(jsonString);
        }
      }
      break;
    }
  }
}

void setup() {
  Serial.begin(115200);

  for (int i = 0; i < NUM_LIGHTS; i++) {
    ledcSetup(i, PWM_FREQ, PWM_RESOLUTION);
    ledcAttachPin(ledPins[i], i);
    ledcWrite(i, brightness[i]);
  }

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.println("Connecting to WiFi...");
  }
  Serial.println("\nWiFi connected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(200, "text/html", index_html);
  });
  server.begin();

  webSocket.begin();
  webSocket.onEvent(webSocketEvent);

  ArduinoOTA.begin();
}

void loop() {
  webSocket.loop();
  ArduinoOTA.handle();
}
