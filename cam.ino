#include "esp_camera.h"
#include <WiFi.h>
#include <WebServer.h>

const char* ssid = "";
const char* password = "";

WebServer server(80);

// --- Button Pin ---
#define BUTTON_PIN 20

// --- Pin Definitions Mapped to Your Board ---
#define PWDN_GPIO_NUM -1
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM 37
#define SIOD_GPIO_NUM 35
#define SIOC_GPIO_NUM 9

#define Y9_GPIO_NUM 17  // D7
#define Y8_GPIO_NUM 38  // D6
#define Y7_GPIO_NUM 16  // D5
#define Y6_GPIO_NUM 39  // D4
#define Y5_GPIO_NUM 15  // D3
#define Y4_GPIO_NUM 40  // D2
#define Y3_GPIO_NUM 7   // D1
#define Y2_GPIO_NUM 41  // D0

#define VSYNC_GPIO_NUM 8  // VS
#define HREF_GPIO_NUM 36  // HS
#define PCLK_GPIO_NUM 18  // PLK

unsigned long last_debounce_time = 0;
const unsigned long debounce_delay = 300;

// --- Upgraded Web Page Payload for Live Streaming ---
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <title>ESP32-S3 OV7670 Webcam</title>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <style>
    body { background: #1a1a1a; color: #fff; font-family: sans-serif; text-align: center; margin-top: 30px; }
    canvas { border: 3px solid #444; border-radius: 8px; max-width: 90%; width: 640px; image-rendering: pixelated; background: #000; }
    .controls { margin-top: 15px; }
    button { background: #0084ff; color: #fff; border: none; padding: 12px 24px; font-size: 16px; border-radius: 5px; cursor: pointer; margin: 0 5px; transition: 0.3s; }
    button:hover { background: #0066cc; }
    button.stop { background: #f44336; }
    button.stop:hover { background: #d32f2f; }
    button:disabled { background: #555; cursor: not-allowed; }
    #status { margin-top: 15px; font-size: 16px; font-weight: bold; }
    .success { color: #4CAF50; }
    .error { color: #f44336; }
    .info { color: #2196F3; }
    .ready { color: #aaa; }
    .streaming { color: #ffeb3b; }
  </style>
</head>
<body>
  <h2>ESP32-S3 + OV7670 Live Webcam</h2>
  <canvas id="canvas" width="320" height="240"></canvas>
  <br>
  <div class="controls">
    <button id="streamBtn" onclick="toggleStream()">Start Stream</button>
    <button id="capBtn" onclick="saveImage()">Take Snapshot</button>
  </div>
  <div id="status" class="ready">Ready</div>

  <script>
    let isStreaming = false;
    let streamGeneration = 0;
    let canvas, ctx, imgData;

    window.onload = () => {
      canvas = document.getElementById('canvas');
      ctx = canvas.getContext('2d');
      imgData = ctx.createImageData(320, 240);
    };

    function updateStatus(msg, type) {
      const el = document.getElementById('status');
      el.innerText = msg;
      el.className = type;
    }

    function saveImage() {
      const link = document.createElement('a');
      const d = new Date();
      const timestamp = d.getFullYear() + "-" + (d.getMonth()+1) + "-" + d.getDate() + "_" + d.getHours() + "-" + d.getMinutes() + "-" + d.getSeconds();
      link.download = 'ESP32_Capture_' + timestamp + '.png';
      link.href = canvas.toDataURL('image/png');
      link.click();
    }

    function toggleStream() {
      const streamBtn = document.getElementById('streamBtn');
      if (!isStreaming) {
        isStreaming = true;
        streamBtn.innerText = "Stop Stream";
        streamBtn.classList.add("stop");
        updateStatus('Streaming live...', 'streaming');
        fetchNextFrame(++streamGeneration); // Kick off a new loop
      } else {
        isStreaming = false;
        ++streamGeneration; // Ignore pending responses from this loop
        streamBtn.innerText = "Start Stream";
        streamBtn.classList.remove("stop");
        updateStatus('Stream paused', 'ready');
      }
    }

    async function fetchNextFrame(generation) {
      const isCurrent = () => isStreaming && generation === streamGeneration;
      if (!isCurrent()) return;

      try {
        const res = await fetch('/raw');
        if (!res.ok) throw new Error('ESP32 busy or offline');
        
        const buf = await res.arrayBuffer();
        if (!isCurrent()) return;
        const expectedBytes = canvas.width * canvas.height * 2;
        if (buf.byteLength !== expectedBytes) throw new Error('Incomplete RGB565 frame');
        const view = new DataView(buf);
        const data = imgData.data;

        // Decode RGB565 to RGBA
        for (let i = 0; i < view.byteLength / 2; i++) {
          const p = view.getUint16(i * 2, false);
          data[i * 4]     = ((p >> 11) & 0x1F) * 255 / 31; // R
          data[i * 4 + 1] = ((p >> 5)  & 0x3F) * 255 / 63; // G
          data[i * 4 + 2] = (p         & 0x1F) * 255 / 31; // B
          data[i * 4 + 3] = 255;                           // Alpha
        }
        ctx.putImageData(imgData, 0, 0);
        updateStatus('Streaming live...', 'streaming');

      } catch (err) {
        if (!isCurrent()) return;
        console.error(err);
        updateStatus('Error: Connection lost or slow', 'error');
        // Add a slight delay before retrying to prevent crashing the browser if ESP resets
        await new Promise(r => setTimeout(r, 1000)); 
      }

      // If still streaming, immediately fetch the next frame once decoding finishes
      if (isCurrent()) {
        requestAnimationFrame(() => fetchNextFrame(generation)); 
      }
    }
  </script>
</body>
</html>
)rawliteral";

// Serve raw frame buffer directly to the browser
void handleRaw() {
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) {
    server.send(500, "text/plain", "Camera Capture Failed");
    return;
  }

  // Send the image data
  server.setContentLength(fb->len);
  server.send(200, "application/octet-stream", "");
  WiFiClient client = server.client();
  client.write(fb->buf, fb->len);

  // Instantly erase the picture from ESP32 RAM to prevent overflow
  esp_camera_fb_return(fb);
}

void handleRoot() {
  server.send_P(200, "text/html", INDEX_HTML);
}

void setup() {
  Serial.begin(115200);
  delay(1500);

  pinMode(BUTTON_PIN, INPUT_PULLUP);

  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;

  config.xclk_freq_hz = 10000000;          // 10 MHz
  config.pixel_format = PIXFORMAT_RGB565;  // Native OV7670 format
  config.frame_size = FRAMESIZE_QVGA;      // 320x240
  config.fb_count = 1;                     // Use 1 buffer to force fresh frames during loop
  config.fb_location = CAMERA_FB_IN_DRAM;
  config.grab_mode = CAMERA_GRAB_LATEST;

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera initialization failed: 0x%x\n", err);
    return;
  }

  // --- Improve OV7670 Image Quality (Safe Version) ---
  sensor_t* s = esp_camera_sensor_get();
  if (s != NULL) {
    if (s->set_brightness) s->set_brightness(s, 0);
    if (s->set_contrast) s->set_contrast(s, 1);
    if (s->set_saturation) s->set_saturation(s, 1);
    if (s->set_whitebal) s->set_whitebal(s, 1);
    if (s->set_awb_gain) s->set_awb_gain(s, 1);
    if (s->set_exposure_ctrl) s->set_exposure_ctrl(s, 1);
  }

  Serial.println("OV7670 initialized successfully!");

  WiFi.begin(ssid, password);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWi-Fi Connected!");
  Serial.print("Camera URL: http://");
  Serial.println(WiFi.localIP());

  server.on("/", HTTP_GET, handleRoot);
  server.on("/raw", HTTP_GET, handleRaw);
  server.begin();
}

void loop() {
  server.handleClient();

  // Hardware Shutter Button check
  if (digitalRead(BUTTON_PIN) == LOW) {
    if (millis() - last_debounce_time > debounce_delay) {
      Serial.println("Shutter button pressed!");
      last_debounce_time = millis();
    }
  }
}
