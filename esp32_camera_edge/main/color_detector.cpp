#include "color_detector.h"

ColorDetector::ColorDetector() {
    // Mặc định ROI ở giữa khung hình (từ 25% đến 75% chiều rộng và chiều cao)
    _roi.xStartRatio = 0.25f;
    _roi.xEndRatio   = 0.75f;
    _roi.yStartRatio = 0.25f;
    _roi.yEndRatio   = 0.75f;
    _roi.minColorRatio = 0.12f;     // Tối thiểu 12% diện tích ROI (nhạy hơn với hộp vừa tiến vào)
    _roi.cooldownMs    = 2500;      // 2.5 giây chống bắn trùng

    _lastDetectedColor = "NONE";
    _lastTriggerTime   = 0;
    _isLocked          = false;
}

void ColorDetector::configureROI(float xStart, float xEnd, float yStart, float yEnd, float minRatio, unsigned long cooldown) {
    _roi.xStartRatio   = xStart;
    _roi.xEndRatio     = xEnd;
    _roi.yStartRatio   = yStart;
    _roi.yEndRatio     = yEnd;
    _roi.minColorRatio = minRatio;
    _roi.cooldownMs    = cooldown;
}

bool ColorDetector::isCooldownActive() const {
    return (millis() - _lastTriggerTime < _roi.cooldownMs);
}

void ColorDetector::rgbToHsv(uint8_t r, uint8_t g, uint8_t b, uint8_t &h, uint8_t &s, uint8_t &v) {
    uint8_t cMax = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
    uint8_t cMin = (r < g) ? ((r < b) ? r : b) : ((g < b) ? g : b);
    uint8_t delta = cMax - cMin;

    // 1. Value (Độ sáng)
    v = cMax;

    // 2. Saturation (Độ bão hòa)
    if (cMax == 0) {
        s = 0;
        h = 0;
        return;
    }
    s = (uint8_t)((255 * (int)delta) / cMax);

    // 3. Hue (Tông màu trên dải 0-179 tương thích OpenCV)
    if (delta == 0) {
        h = 0;
    } else {
        int tempH = 0;
        if (cMax == r) {
            tempH = 30 * (g - b) / delta;
        } else if (cMax == g) {
            tempH = 60 + 30 * (b - r) / delta;
        } else {
            tempH = 120 + 30 * (r - g) / delta;
        }

        if (tempH < 0) tempH += 180;
        if (tempH >= 180) tempH %= 180;
        h = (uint8_t)tempH;
    }
}

ColorDetectionResult ColorDetector::processFrame(camera_fb_t *fb) {
    ColorDetectionResult res;
    res.label = "NONE";
    res.confidence = 0.0f;
    res.redPixels = 0;
    res.yellowPixels = 0;
    res.bluePixels = 0;
    res.totalRoiPixels = 0;
    res.isTriggered = false;
    res.latencyMs = 0;
    res.centerH = 0;
    res.centerS = 0;
    res.centerV = 0;

    if (!fb || fb->format != PIXFORMAT_RGB565) {
        return res;
    }

    unsigned long startTime = millis();

    int width  = fb->width;
    int height = fb->height;

    // Tính tọa độ pixel tuyệt đối của vùng ROI
    int xMin = (int)(width  * _roi.xStartRatio);
    int xMax = (int)(width  * _roi.xEndRatio);
    int yMin = (int)(height * _roi.yStartRatio);
    int yMax = (int)(height * _roi.yEndRatio);

    uint8_t *buf = fb->buf;

    // Lấy thông số HSV của điểm chính giữa ROI để debug và hiển thị trực quan
    int midX = (xMin + xMax) / 2;
    int midY = (yMin + yMax) / 2;
    int midIdx = midY * width * 2 + midX * 2;
    uint8_t mr, mg, mb;
    rgb565ToRgb888(buf[midIdx], buf[midIdx + 1], mr, mg, mb);
    rgbToHsv(mr, mg, mb, res.centerH, res.centerS, res.centerV);

    // Bước nhảy quét (step = 3 giúp tăng tốc gấp 9 lần mà vẫn cực kỳ chuẩn xác cho nhận diện hộp)
    const int step = 3;

    for (int y = yMin; y < yMax; y += step) {
        int rowOffset = y * width * 2;
        for (int x = xMin; x < xMax; x += step) {
            int idx = rowOffset + x * 2;
            uint8_t byte1 = buf[idx];
            uint8_t byte2 = buf[idx + 1];

            uint8_t r, g, b;
            rgb565ToRgb888(byte1, byte2, r, g, b);

            uint8_t h, s, v;
            rgbToHsv(r, g, b, h, s, v);

            res.totalRoiPixels++;

            if (isYellow(h, s, v)) {
                res.yellowPixels++;
            } else if (isRed(h, s, v)) {
                res.redPixels++;
            } else if (isBlue(h, s, v)) {
                res.bluePixels++;
            }
        }
    }

    if (res.totalRoiPixels == 0) {
        return res;
    }

    // Tính tỷ lệ phần trăm pixel của từng màu trong ROI
    float redRatio    = (float)res.redPixels    / res.totalRoiPixels;
    float yellowRatio = (float)res.yellowPixels / res.totalRoiPixels;
    float blueRatio   = (float)res.bluePixels   / res.totalRoiPixels;

    // Tìm màu chiếm ưu thế lớn nhất
    String dominantColor = "NONE";
    float maxRatio = 0.0f;

    if (yellowRatio >= _roi.minColorRatio && yellowRatio > maxRatio) {
        dominantColor = "YELLOW";
        maxRatio = yellowRatio;
    }
    if (redRatio >= _roi.minColorRatio && redRatio > maxRatio) {
        dominantColor = "RED";
        maxRatio = redRatio;
    }
    if (blueRatio >= _roi.minColorRatio && blueRatio > maxRatio) {
        dominantColor = "BLUE";
        maxRatio = blueRatio;
    }

    res.label = dominantColor;
    // Chuẩn hóa confidence theo thang điểm 0.0 - 1.0 (ví dụ ratio 30% đạt confidence 0.95)
    res.confidence = min(1.0f, maxRatio / 0.30f);

    // ==============================================================
    // CƠ CHẾ CHỐNG KÍCH HOẠT LẶP (DEBOUNCE COOLDOWN & STATE MACHINE)
    // ==============================================================
    bool cooldownActive = isCooldownActive();

    if (dominantColor == "NONE") {
        if (!cooldownActive) {
            _isLocked = false;
        }
    } else {
        if (!_isLocked && !cooldownActive) {
            res.isTriggered = true;
            _lastDetectedColor = dominantColor;
            _lastTriggerTime = millis();
            _isLocked = true;
        }
    }

    res.latencyMs = millis() - startTime;
    return res;
}
