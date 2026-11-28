#pragma once

#include <Arduino.h>
#include "esp_camera.h"
#include "camera_pins.h"

// ==============================================================
// CẤU HÌNH CẢM BIẾN CAMERA OV2640 TRÊN ESP32-CAM
// ==============================================================

// Cấu hình độ phân giải tối ưu hóa tốc độ cao (FPS):
// - FRAMESIZE_HQVGA (240x176): Khuyên dùng cho băng chuyền -> Tốc độ đạt 22 - 28 FPS cực mượt!
// - FRAMESIZE_QVGA  (320x240): Hình ảnh lớn hơn -> Tốc độ đạt 18 - 22 FPS
// - FRAMESIZE_QQVGA (160x120): Siêu tốc độ -> Tốc độ đạt 30 - 40 FPS
#define DEFAULT_FRAME_SIZE FRAMESIZE_HQVGA

// Cấu hình định dạng pixel:
// - PIXFORMAT_RGB565: Đọc mảng màu 16-bit trực tiếp, xử lý tức thì không tốn CPU giải nén
#define DEFAULT_PIX_FORMAT PIXFORMAT_RGB565

inline bool initCamera(framesize_t frameSize = DEFAULT_FRAME_SIZE, pixformat_t pixFormat = DEFAULT_PIX_FORMAT) {
    camera_config_t config;
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer   = LEDC_TIMER_0;
    config.pin_d0       = Y2_GPIO_NUM;
    config.pin_d1       = Y3_GPIO_NUM;
    config.pin_d2       = Y4_GPIO_NUM;
    config.pin_d3       = Y5_GPIO_NUM;
    config.pin_d4       = Y6_GPIO_NUM;
    config.pin_d5       = Y7_GPIO_NUM;
    config.pin_d6       = Y8_GPIO_NUM;
    config.pin_d7       = Y9_GPIO_NUM;
    config.pin_xclk     = XCLK_GPIO_NUM;
    config.pin_pclk     = PCLK_GPIO_NUM;
    config.pin_vsync    = VSYNC_GPIO_NUM;
    config.pin_href     = HREF_GPIO_NUM;
    config.pin_sccb_sda = SIOD_GPIO_NUM;
    config.pin_sccb_scl = SIOC_GPIO_NUM;
    config.pin_pwdn     = PWDN_GPIO_NUM;
    config.pin_reset    = RESET_GPIO_NUM;
    config.xclk_freq_hz = 20000000; // 20MHz clock chuẩn ổn định
    config.pixel_format = pixFormat;
    config.frame_size   = frameSize;
    config.jpeg_quality = 12; // 0-63 (chỉ dùng khi xuất JPEG)
    config.fb_count     = 2;  // Double buffering giúp DMA nạp gối đầu đạt FPS cao
    config.fb_location  = CAMERA_FB_IN_PSRAM;
    config.grab_mode    = CAMERA_GRAB_LATEST; // Luôn lấy frame mới nhất, không trễ

    // Nếu không có PSRAM, chuyển sang dùng bộ nhớ nội và giảm buffer
    if (!psramFound()) {
        Serial.println("⚠️ [Camera Warning] Không tìm thấy PSRAM ngoại! Chuyển sang DRAM nội...");
        config.fb_location = CAMERA_FB_IN_DRAM;
        config.fb_count = 1;
        if (frameSize > FRAMESIZE_HQVGA) {
            config.frame_size = FRAMESIZE_HQVGA;
        }
    }

    // Khởi tạo camera
    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
        Serial.printf("❌ [Camera Error] Khởi tạo Camera thất bại! Mã lỗi: 0x%x\n", err);
        return false;
    }

    // Tinh chỉnh cảm biến OV2640 cho phân loại màu sắc
    sensor_t *s = esp_camera_sensor_get();
    if (s != nullptr) {
        s->set_brightness(s, 0);     // -2 đến 2 (0 = trung tính)
        s->set_contrast(s, 1);       // Tăng nhẹ tương phản để tách biên màu sắc
        s->set_saturation(s, 1);     // Tăng nhẹ độ đậm màu
        s->set_whitebal(s, 1);       // Bật Auto White Balance (Cân bằng trắng)
        s->set_awb_gain(s, 1);       // Bật AWB Gain
        s->set_wb_mode(s, 0);        // 0: Tự động
        s->set_vflip(s, 0);          // Lật dọc khung hình nếu cần (0 hoặc 1)
        s->set_hmirror(s, 0);        // Lật ngang khung hình nếu cần (0 hoặc 1)
    }

    // Cấu hình chân đèn Flash LED chiếu sáng phôi
    pinMode(FLASH_LED_PIN, OUTPUT);
    digitalWrite(FLASH_LED_PIN, LOW); // Mặc định tắt đèn

    Serial.println("✅ [Camera] Khởi tạo cảm biến OV2640 thành công!");
    return true;
}

inline void setFlashLED(bool enable) {
    digitalWrite(FLASH_LED_PIN, enable ? HIGH : LOW);
}
