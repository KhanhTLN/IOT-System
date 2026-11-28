#include <Arduino.h>
#include "camera_pins.h"
#include "camera_config.h"
#include "color_detector.h"
#include "mqtt_manager.h"
#include "web_stream.h"
#include "secrets.h"

// ==============================================================
// 🏭 FIRMWARE TẦNG BIÊN: ESP32-CAM EDGE VISION & MQTT DISPATCHER
// ==============================================================
// Thiết bị: AI-Thinker ESP32-CAM (Cảm biến OV2640)
// Chức năng:
// 1. Thu thập hình ảnh thời gian thực ở độ phân giải QVGA (320x240)
// 2. Chuyển đổi màu Fast RGB565 -> HSV và quét vùng ROI phát hiện hộp (ĐỎ, VÀNG, XANH)
// 3. Tự động xuất bản bản tin MQTT không dây tới ESP32 Actuator và Cloud Backend
// 4. Máy chủ Web Server MJPEG Stream (port 80) giám sát trực tiếp trên trình duyệt
// ==============================================================

ColorDetector detector;

// Biến tính toán hiệu năng (FPS & Nhịp tim)
unsigned long frameCount = 0;
unsigned long lastFpsCheck = 0;
float currentFps = 0.0f;
unsigned long lastHeartbeat = 0;
bool flashState = false;

void handleSerialCommand() {
    if (!Serial.available()) return;
    char cmd = Serial.read();

    if (cmd == 'f' || cmd == 'F') {
        flashState = !flashState;
        setFlashLED(flashState);
        Serial.printf("[Flash] %s đèn LED trợ sáng GPIO 4\n", flashState ? "BẬT" : "TẮT");
    } else if (cmd == 'r' || cmd == 'R') {
        Serial.println("[Manual Test] 🔴 Bắn giả lập sự kiện: HỘP ĐỎ (RED)");
        mqttManager.publishSortingEvent("RED", 1.0f);
    } else if (cmd == 'y' || cmd == 'Y') {
        Serial.println("[Manual Test] 🟡 Bắn giả lập sự kiện: HỘP VÀNG (YELLOW)");
        mqttManager.publishSortingEvent("YELLOW", 1.0f);
    } else if (cmd == 'b' || cmd == 'B') {
        Serial.println("[Manual Test] 🔵 Bắn giả lập sự kiện: HỘP XANH (BLUE)");
        mqttManager.publishSortingEvent("BLUE", 1.0f);
    } else if (cmd == 's' || cmd == 'S') {
        Serial.println("\n--- [ESP32-CAM DIAGNOSTIC] ---");
        Serial.printf("  IP Address   : %s\n", WiFi.localIP().toString().c_str());
        Serial.printf("  MQTT Status  : %s\n", mqttManager.isMQTTConnected() ? "CONNECTED ✅" : "DISCONNECTED ❌");
        Serial.printf("  Current FPS  : %.1f FPS\n", currentFps);
        Serial.printf("  Free Heap    : %d KB\n", ESP.getFreeHeap() / 1024);
        Serial.printf("  Free PSRAM   : %d KB\n", ESP.getFreePsram() / 1024);
        Serial.printf("  Flash LED    : %s\n", flashState ? "ON" : "OFF");
        Serial.println("-------------------------------\n");
    }
}

void setup() {
    Serial.begin(115200);
    delay(200);

    Serial.println("\n==================================================================");
    Serial.println("🏭 HỆ THỐNG IoT PHÂN LOẠI CẤP ĐỘ 4 - NÚT BIÊN THỊ GIÁC ESP32-CAM");
    Serial.println("==================================================================");

    // 1. Khởi tạo cảm biến hình ảnh OV2640 (Độ phân giải QVGA 320x240, RGB565)
    Serial.println("[Setup 1/4] Đang khởi động cảm biến Camera OV2640...");
    if (!initCamera(FRAMESIZE_QVGA, PIXFORMAT_RGB565)) {
        Serial.println("❌ KHỞI TẠO CAMERA THẤT BẠI! Vui lòng kiểm tra cáp dẹt và nguồn 5V!");
        while (true) {
            delay(1000); // Treo an toàn nếu lỗi phần cứng
        }
    }

    // 2. Khởi tạo bộ nhận diện màu ROI (Trung tâm 25% đến 75%, cooldown 2.5s)
    Serial.println("[Setup 2/4] Cấu hình vùng ROI và bộ lọc màu Fast HSV...");
    detector.configureROI(0.25f, 0.75f, 0.25f, 0.75f, 0.18f, 2500);

    // 3. Kết nối mạng Wi-Fi và MQTT Broker Mosquitto
    Serial.println("[Setup 3/4] Khởi động giao tiếp Wi-Fi & MQTT Client...");
    mqttManager.begin(WIFI_SSID, WIFI_PASSWORD, MQTT_BROKER, MQTT_PORT,
                      MQTT_TOPIC_SERVO, MQTT_TOPIC_LOGS, MQTT_TOPIC_STATUS);

    // 4. Khởi động Web Server SCADA Live Stream trên port 80
    Serial.println("[Setup 4/4] Khởi động máy chủ Web Server Live Stream (Port 80)...");
    startWebStreamServer();

    Serial.println("------------------------------------------------------------------");
    Serial.println("✅ ESP32-CAM SẴN SÀNG VẬN HÀNH TỰ CHỦ TẠI TẦNG BIÊN!");
    Serial.println("👉 Mở trình duyệt Web xem trực tiếp tại: http://" + WiFi.localIP().toString());
    Serial.println("👉 Phím tắt Serial Console:");
    Serial.println("   [ f ] : Bật/Tắt đèn Flash LED chiếu sáng phôi");
    Serial.println("   [ r ] : Test bắn lệnh Hộp ĐỎ (RED) qua MQTT");
    Serial.println("   [ y ] : Test bắn lệnh Hộp VÀNG (YELLOW) qua MQTT");
    Serial.println("   [ b ] : Test bắn lệnh Hộp XANH (BLUE) qua MQTT");
    Serial.println("   [ s ] : In báo cáo trạng thái hệ thống");
    Serial.println("==================================================================\n");

    lastFpsCheck = millis();
    lastHeartbeat = millis();
}

void loop() {
    // 1. Duy trì giao tiếp mạng & hàng đợi MQTT (Non-blocking)
    mqttManager.loop();

    // 2. Lắng nghe lệnh điều khiển từ bàn phím Serial
    handleSerialCommand();

    // 3. Thu nhận khung hình từ cảm biến Camera
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
        delay(10);
        return;
    }

    // 4. Chạy thuật toán Fast HSV Color Detection trên vùng ROI
    ColorDetectionResult res = detector.processFrame(fb);

    // 4b. Chuyển tiếp khung hình cho luồng Web Stream MJPEG (Chỉ nén khi có người xem)
    updateWebFrame(fb);

    // 5. Tính toán tốc độ xử lý FPS thực tế
    frameCount++;
    if (millis() - lastFpsCheck >= 1000) {
        currentFps = (float)frameCount * 1000.0f / (millis() - lastFpsCheck);
        frameCount = 0;
        lastFpsCheck = millis();
    }

    // 6. Xử lý sự kiện khi phát hiện hộp sản phẩm (Rising Edge)
    if (res.isTriggered) {
        Serial.printf("\n🎯 [PHÁT HIỆN SẢN PHẨM] >>> HỘP %s (Tin cậy: %.2f | Độ trễ: %lu ms)\n",
                      res.label.c_str(), res.confidence, res.latencyMs);

        // Bắn bản tin MQTT đồng thời tới ESP32 Actuator và Cloud Backend
        mqttManager.publishSortingEvent(res.label, res.confidence);
    }

    // 7. Cập nhật thông số thị giác cho Web Server Dashboard (Kèm thông số HSV tâm ROI)
    updateWebStatus(res.label, res.confidence, currentFps, detector.isCooldownActive(), flashState,
                    res.centerH, res.centerS, res.centerV);

    // 8. Trả lại bộ đệm khung hình cho phần cứng Camera DMA
    esp_camera_fb_return(fb);

    // 9. Báo cáo nhịp tim định kỳ (Heartbeat) mỗi 15 giây
    if (millis() - lastHeartbeat >= 15000) {
        lastHeartbeat = millis();
        mqttManager.publishHeartbeat(currentFps, ESP.getFreeHeap() / 1024);
    }
}
