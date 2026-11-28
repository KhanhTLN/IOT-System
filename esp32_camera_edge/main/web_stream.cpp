#include <Arduino.h>
#include "web_stream.h"
#include "img_converters.h"
#include "camera_config.h"

// ==============================================================
// GIẢI PHÁP 2 SERVER RIÊNG BIỆT (CHỐNG NGHẼN LUỒNG CỦA ESP32)
// - camera_httpd (Cổng 80): Dashboard HTML, API /status, /flash, /capture
// - stream_httpd (Cổng 81): Luồng video MJPEG /stream (Không làm treo Cổng 80)
// ==============================================================
static httpd_handle_t camera_httpd = NULL;
static httpd_handle_t stream_httpd = NULL;

// Biến trạng thái nhận diện màu sắc
static String g_currentLabel = "NONE";
static float g_currentConfidence = 0.0f;
static float g_currentFps = 0.0f;
static bool g_isCooldown = false;
static bool g_flashOn = false;
static uint8_t g_centerH = 0;
static uint8_t g_centerS = 0;
static uint8_t g_centerV = 0;

// Bộ đệm chia sẻ khung hình JPEG
static uint8_t *g_latestJpg = NULL;
static size_t g_latestJpgLen = 0;
static SemaphoreHandle_t g_jpgMutex = NULL;
static unsigned long g_lastWebAccess = 0;

#define PART_BOUNDARY "123456789000000000000987654321"
static const char* _STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
static const char* _STREAM_BOUNDARY = "\r\n--" PART_BOUNDARY "\r\n";
static const char* _STREAM_PART = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

bool isWebClientActive() {
    return (millis() - g_lastWebAccess < 6000);
}

void updateWebFrame(camera_fb_t *fb) {
    if (!fb || !isWebClientActive()) return;

    static unsigned long lastCompress = 0;
    if (millis() - lastCompress < 70) {
        return;
    }
    lastCompress = millis();

    uint8_t *jpg_buf = NULL;
    size_t jpg_len = 0;

    if (fb->format == PIXFORMAT_RGB565) {
        fmt2jpg(fb->buf, fb->len, fb->width, fb->height, PIXFORMAT_RGB565, 45, &jpg_buf, &jpg_len);
    } else if (fb->format == PIXFORMAT_JPEG) {
        jpg_buf = (uint8_t *)malloc(fb->len);
        if (jpg_buf) {
            memcpy(jpg_buf, fb->buf, fb->len);
            jpg_len = fb->len;
        }
    }

    if (jpg_buf && jpg_len > 0) {
        if (g_jpgMutex && xSemaphoreTake(g_jpgMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            if (g_latestJpg) {
                free(g_latestJpg);
            }
            g_latestJpg = jpg_buf;
            g_latestJpgLen = jpg_len;
            xSemaphoreGive(g_jpgMutex);
        } else {
            free(jpg_buf);
        }
    }
}

void updateWebStatus(const String& label, float confidence, float fps, bool isCooldown, bool flashOn,
                     uint8_t h, uint8_t s, uint8_t v) {
    g_currentLabel = label;
    g_currentConfidence = confidence;
    g_currentFps = fps;
    g_isCooldown = isCooldown;
    g_flashOn = flashOn;
    g_centerH = h;
    g_centerS = s;
    g_centerV = v;
}

// --------------------------------------------------------------
// 1. ENDPOINT /status (Cổng 80) : Trả về JSON trạng thái (Siêu tốc 1ms)
// --------------------------------------------------------------
static esp_err_t status_handler(httpd_req_t *req) {
    g_lastWebAccess = millis();
    char json_response[256];
    snprintf(json_response, sizeof(json_response),
             "{\"color\":\"%s\",\"confidence\":%.2f,\"fps\":%.1f,\"cooldown\":%s,\"flash\":%s,\"h\":%d,\"s\":%d,\"v\":%d}",
             g_currentLabel.c_str(), g_currentConfidence, g_currentFps,
             g_isCooldown ? "true" : "false", g_flashOn ? "true" : "false",
             g_centerH, g_centerS, g_centerV);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    return httpd_resp_send(req, json_response, HTTPD_RESP_USE_STRLEN);
}

// --------------------------------------------------------------
// 2. ENDPOINT /flash (Cổng 80) : Bật/Tắt đèn Flash LED qua Web
// --------------------------------------------------------------
static esp_err_t flash_handler(httpd_req_t *req) {
    g_lastWebAccess = millis();
    g_flashOn = !g_flashOn;
    setFlashLED(g_flashOn);

    char resp[64];
    snprintf(resp, sizeof(resp), "{\"flash\":%s}", g_flashOn ? "true" : "false");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    return httpd_resp_send(req, resp, HTTPD_RESP_USE_STRLEN);
}

// --------------------------------------------------------------
// 3. ENDPOINT /capture (Cổng 80) : Ảnh chụp đơn
// --------------------------------------------------------------
static esp_err_t capture_handler(httpd_req_t *req) {
    g_lastWebAccess = millis();

    esp_err_t res = ESP_FAIL;
    if (g_jpgMutex && xSemaphoreTake(g_jpgMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        if (g_latestJpg && g_latestJpgLen > 0) {
            httpd_resp_set_type(req, "image/jpeg");
            httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=capture.jpg");
            httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
            res = httpd_resp_send(req, (const char *)g_latestJpg, g_latestJpgLen);
        }
        xSemaphoreGive(g_jpgMutex);
    }

    if (res != ESP_OK) {
        httpd_resp_send_500(req);
    }
    return res;
}

// --------------------------------------------------------------
// 4. ENDPOINT /stream (Cổng 81) : Luồng Video MJPEG chạy trên Task riêng
// --------------------------------------------------------------
static esp_err_t stream_handler(httpd_req_t *req) {
    esp_err_t res = ESP_OK;
    char part_buf[64];

    g_lastWebAccess = millis();

    res = httpd_resp_set_type(req, _STREAM_CONTENT_TYPE);
    if (res != ESP_OK) return res;

    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

    while (true) {
        g_lastWebAccess = millis();

        if (g_jpgMutex && xSemaphoreTake(g_jpgMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            if (g_latestJpg && g_latestJpgLen > 0) {
                res = httpd_resp_send_chunk(req, _STREAM_BOUNDARY, strlen(_STREAM_BOUNDARY));
                if (res == ESP_OK) {
                    size_t hlen = snprintf(part_buf, sizeof(part_buf), _STREAM_PART, g_latestJpgLen);
                    res = httpd_resp_send_chunk(req, part_buf, hlen);
                }
                if (res == ESP_OK) {
                    res = httpd_resp_send_chunk(req, (const char *)g_latestJpg, g_latestJpgLen);
                }
            }
            xSemaphoreGive(g_jpgMutex);
        }

        if (res != ESP_OK) {
            break; // Trình duyệt đóng tab
        }

        vTaskDelay(pdMS_TO_TICKS(40));
    }

    return res;
}

// --------------------------------------------------------------
// 5. ENDPOINT / (Cổng 80) : Giao diện SCADA Web Dashboard
// --------------------------------------------------------------
static const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title>ESP32-CAM Edge SCADA Node</title>
    <style>
        body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; background: #0f172a; color: #f8fafc; margin: 0; padding: 20px; text-align: center; }
        .card { background: #1e293b; max-width: 500px; margin: 0 auto; border-radius: 12px; padding: 20px; box-shadow: 0 10px 25px rgba(0,0,0,0.5); border: 1px solid #334155; }
        h2 { margin-top: 0; color: #38bdf8; font-size: 1.5rem; }
        .stream-box { position: relative; width: 320px; height: 240px; margin: 15px auto; background: #000; border-radius: 8px; overflow: hidden; border: 2px solid #475569; }
        .stream-img { width: 100%; height: 100%; object-fit: cover; display: block; }
        .roi-overlay { position: absolute; top: 25%; left: 25%; width: 50%; height: 50%; border: 2px dashed #f59e0b; pointer-events: none; box-sizing: border-box; }
        .badge { display: inline-block; padding: 8px 20px; border-radius: 20px; font-weight: bold; font-size: 1.3rem; margin: 10px 0; transition: all 0.2s ease; }
        .badge-NONE { background: #475569; color: #cbd5e1; }
        .badge-RED { background: #ef4444; color: #fff; box-shadow: 0 0 20px #ef4444; transform: scale(1.05); }
        .badge-YELLOW { background: #eab308; color: #000; box-shadow: 0 0 20px #eab308; transform: scale(1.05); }
        .badge-BLUE { background: #3b82f6; color: #fff; box-shadow: 0 0 20px #3b82f6; transform: scale(1.05); }
        .stats { display: flex; justify-content: space-around; margin: 10px 0; font-size: 0.9rem; color: #94a3b8; }
        .hsv-box { background: #0f172a; border: 1px solid #334155; border-radius: 8px; padding: 6px 12px; margin: 10px auto; font-size: 0.95rem; max-width: 280px; }
        .btn { background: #0284c7; color: white; border: none; padding: 10px 20px; border-radius: 8px; font-weight: bold; cursor: pointer; margin: 5px; }
        .btn:hover { background: #0369a1; }
    </style>
</head>
<body>
    <div class="card">
        <h2>🏭 ESP32-CAM Edge Node</h2>
        <div class="stream-box">
            <!-- Thẻ ảnh tự động nạp luồng video từ cổng 81 -->
            <img id="cam-img" class="stream-img" src="" alt="Camera Live Video Stream">
            <div class="roi-overlay" title="Vùng nhận diện ROI"></div>
        </div>
        <div>Trạng thái nhận diện:</div>
        <div id="color-badge" class="badge badge-NONE">NONE</div>
        
        <div class="hsv-box">
            Tâm ROI: <b id="hsv-val" style="color:#fbbf24">H:0 | S:0 | V:0</b>
        </div>

        <div class="stats">
            <div>Độ tin cậy: <b id="conf-val" style="color:#f8fafc">0%</b></div>
            <div>Tốc độ: <b id="fps-val" style="color:#38bdf8">0 FPS</b></div>
        </div>
        <button class="btn" onclick="toggleFlash()">💡 Bật / Tắt Đèn Flash</button>
    </div>
    <script>
        // 1. Tự động gắn luồng video từ Cổng 81 độc lập
        var host = window.location.hostname;
        var img = document.getElementById('cam-img');
        img.src = "http://" + host + ":81/stream";

        // Fallback: nếu cổng 81 bị chặn thì chuyển sang /capture cổng 80
        img.onerror = function() {
            img.src = "/capture?t=" + new Date().getTime();
        };

        // 2. Định kỳ 200ms lấy trạng thái nhận diện màu từ Cổng 80 (Cổng 80 không bị nghẽn)
        function updateStatus() {
            fetch('/status')
                .then(r => r.json())
                .then(data => {
                    var badge = document.getElementById('color-badge');
                    badge.innerText = data.color;
                    badge.className = 'badge badge-' + data.color;
                    document.getElementById('conf-val').innerText = Math.round(data.confidence * 100) + '%';
                    document.getElementById('fps-val').innerText = data.fps + ' FPS';
                    if (data.h !== undefined) {
                        document.getElementById('hsv-val').innerText = 'H: ' + data.h + ' | S: ' + data.s + ' | V: ' + data.v;
                    }
                })
                .catch(e => console.log('Status polling error:', e));
        }
        setInterval(updateStatus, 200);

        function toggleFlash() {
            fetch('/flash').catch(e => console.log(e));
        }
    </script>
</body>
</html>
)rawliteral";

static esp_err_t index_handler(httpd_req_t *req) {
    g_lastWebAccess = millis();
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

bool startWebStreamServer() {
    if (!g_jpgMutex) {
        g_jpgMutex = xSemaphoreCreateMutex();
    }

    // -------------------------------------------------------------
    // SERVER 1: CỔNG 80 (Dashboard HTML, Status JSON, Flash LED)
    // -------------------------------------------------------------
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.ctrl_port = 32768;
    config.max_open_sockets = 4;

    httpd_uri_t index_uri = {
        .uri       = "/",
        .method    = HTTP_GET,
        .handler   = index_handler,
        .user_ctx  = NULL
    };

    httpd_uri_t status_uri = {
        .uri       = "/status",
        .method    = HTTP_GET,
        .handler   = status_handler,
        .user_ctx  = NULL
    };

    httpd_uri_t flash_uri = {
        .uri       = "/flash",
        .method    = HTTP_GET,
        .handler   = flash_handler,
        .user_ctx  = NULL
    };

    httpd_uri_t capture_uri = {
        .uri       = "/capture",
        .method    = HTTP_GET,
        .handler   = capture_handler,
        .user_ctx  = NULL
    };

    if (httpd_start(&camera_httpd, &config) == ESP_OK) {
        httpd_register_uri_handler(camera_httpd, &index_uri);
        httpd_register_uri_handler(camera_httpd, &status_uri);
        httpd_register_uri_handler(camera_httpd, &flash_uri);
        httpd_register_uri_handler(camera_httpd, &capture_uri);
        Serial.println("🌐 [Web Server] Máy chủ Dashboard SCADA khởi động thành công trên cổng 80!");
    } else {
        Serial.println("❌ [Web Server Error] Không thể khởi động Web Server cổng 80!");
        return false;
    }

    // -------------------------------------------------------------
    // SERVER 2: CỔNG 81 (Chuyên phục vụ luồng Video MJPEG Stream độc lập)
    // -------------------------------------------------------------
    httpd_config_t stream_config = HTTPD_DEFAULT_CONFIG();
    stream_config.server_port = 81;
    stream_config.ctrl_port = 32769;
    stream_config.max_open_sockets = 2;

    httpd_uri_t stream_uri = {
        .uri       = "/stream",
        .method    = HTTP_GET,
        .handler   = stream_handler,
        .user_ctx  = NULL
    };

    if (httpd_start(&stream_httpd, &stream_config) == ESP_OK) {
        httpd_register_uri_handler(stream_httpd, &stream_uri);
        Serial.println("🎥 [Stream Server] Máy chủ MJPEG Stream khởi động thành công trên cổng 81!");
    } else {
        Serial.println("❌ [Stream Server Error] Không thể khởi động Stream Server cổng 81!");
    }

    return true;
}

void stopWebStreamServer() {
    if (camera_httpd) {
        httpd_stop(camera_httpd);
        camera_httpd = NULL;
    }
    if (stream_httpd) {
        httpd_stop(stream_httpd);
        stream_httpd = NULL;
    }
    if (g_jpgMutex) {
        vSemaphoreDelete(g_jpgMutex);
        g_jpgMutex = NULL;
    }
}
