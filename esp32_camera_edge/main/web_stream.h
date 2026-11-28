#pragma once

#include <Arduino.h>
#include "esp_http_server.h"
#include "esp_camera.h"

// ==============================================================
// KHAI BÁO MÁY CHỦ WEB LIVE STREAM & DEBUG CHO ESP32-CAM (PORT 80)
// ==============================================================

// Khởi tạo Web Server (port 80)
bool startWebStreamServer();

// Dừng Web Server
void stopWebStreamServer();

// Kiểm tra xem có người đang mở web theo dõi không
bool isWebClientActive();

// Chuyển tiếp khung hình từ loop() sang bộ đệm Web Stream (Không xung đột phần cứng)
void updateWebFrame(camera_fb_t *fb);

// Cập nhật thông số thị giác mới nhất kèm thông số HSV tâm ROI để hiển thị lên Dashboard Web
void updateWebStatus(const String& label, float confidence, float fps, bool isCooldown, bool flashOn,
                     uint8_t h = 0, uint8_t s = 0, uint8_t v = 0);
