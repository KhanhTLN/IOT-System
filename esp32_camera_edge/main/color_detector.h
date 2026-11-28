#pragma once

#include <Arduino.h>
#include "esp_camera.h"

// ==============================================================
// KHAI BÁO CẤU TRÚC VÀ THUẬT TOÁN NHẬN DIỆN MÀU SẮC TRÊN CHIP
// ==============================================================

// Cấu trúc kết quả phân tích khung hình
struct ColorDetectionResult {
    String label;           // "RED", "YELLOW", "BLUE", hoặc "NONE"
    float confidence;       // Tỷ lệ tin cậy từ 0.00 đến 1.00
    int redPixels;          // Số pixel màu Đỏ đếm được trong ROI
    int yellowPixels;       // Số pixel màu Vàng đếm được trong ROI
    int bluePixels;         // Số pixel màu Xanh đếm được trong ROI
    int totalRoiPixels;     // Tổng số pixel trong vùng ROI
    bool isTriggered;       // true nếu vừa kích hoạt một sự kiện phân loại mới (Rising Edge)
    unsigned long latencyMs;// Thời gian tính toán thuật toán (mili-giây)
    uint8_t centerH;        // Giá trị Hue của điểm tâm ROI (hỗ trợ cân chỉnh)
    uint8_t centerS;        // Giá trị Saturation của điểm tâm ROI
    uint8_t centerV;        // Giá trị Value của điểm tâm ROI
};

// Cấu trúc Vùng Quan Tâm ROI (Region of Interest)
struct ROIConfig {
    float xStartRatio; // Vị trí bắt đầu trục X (0.0 đến 1.0)
    float xEndRatio;   // Vị trí kết thúc trục X (0.0 đến 1.0)
    float yStartRatio; // Vị trí bắt đầu trục Y (0.0 đến 1.0)
    float yEndRatio;   // Vị trí kết thúc trục Y (0.0 đến 1.0)
    float minColorRatio; // Tỷ lệ pixel màu tối thiểu để coi là phát hiện hợp lệ (mặc định 0.12 = 12%)
    unsigned long cooldownMs; // Thời gian nghỉ chống bắn trùng lặp (mili-giây, vd: 2500ms)
};

class ColorDetector {
public:
    ColorDetector();

    // Cấu hình vùng ROI và tham số kích hoạt
    void configureROI(float xStart, float xEnd, float yStart, float yEnd, float minRatio = 0.12f, unsigned long cooldown = 2500);

    // Xử lý khung hình camera (RGB565) và trả về kết quả nhận diện
    ColorDetectionResult processFrame(camera_fb_t *fb);

    // Chuyển đổi màu 16-bit RGB565 sang RGB 24-bit
    static inline void rgb565ToRgb888(uint8_t byte1, uint8_t byte2, uint8_t &r, uint8_t &g, uint8_t &b) {
        r = (byte1 & 0xF8);
        g = ((byte1 & 0x07) << 5) | ((byte2 & 0xE0) >> 3);
        b = (byte2 & 0x1F) << 3;
    }

    // Thuật toán Fast Integer RGB to HSV (H: 0-179, S: 0-255, V: 0-255)
    static void rgbToHsv(uint8_t r, uint8_t g, uint8_t b, uint8_t &h, uint8_t &s, uint8_t &v);

    // 🔴 Kiểm tra pixel có thuộc dải màu Đỏ không
    static inline bool isRed(uint8_t h, uint8_t s, uint8_t v) {
        // Màu đỏ ở 2 đầu dải Hue: 0-10 hoặc 165-179, S >= 85, V >= 60
        return ((h <= 10 || h >= 165) && s >= 85 && v >= 60);
    }

    // 🟡 Kiểm tra pixel có thuộc dải màu Vàng không (Đã mở rộng tối ưu độ nhạy)
    static inline bool isYellow(uint8_t h, uint8_t s, uint8_t v) {
        // Màu vàng bao gồm vàng cam (11-18), vàng tươi (19-35), vàng chanh (36-44)
        // Độ bão hòa hạ xuống 50 để bắt tốt bề mặt bóng phản xạ sáng của hộp vàng
        return (h >= 11 && h <= 44 && s >= 50 && v >= 50);
    }

    // 🔵 Kiểm tra pixel có thuộc dải màu Xanh (Blue hoặc Green) không
    static inline bool isBlue(uint8_t h, uint8_t s, uint8_t v) {
        // Xanh dương: Hue 85 đến 135, S >= 70, V >= 45
        return ((h >= 85 && h <= 135) && s >= 70 && v >= 45);
    }

    // Lấy thông tin nhãn màu được kích hoạt gần nhất
    String getLastTriggeredColor() const { return _lastDetectedColor; }
    bool isCooldownActive() const;

private:
    ROIConfig _roi;
    String _lastDetectedColor;
    unsigned long _lastTriggerTime;
    bool _isLocked;
};
