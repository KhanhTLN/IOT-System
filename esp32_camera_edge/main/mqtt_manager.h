#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// ==============================================================
// KHAI BÁO MODULE QUẢN LÝ WI-FI & MQTT BROKER CHO ESP32-CAM
// ==============================================================

class MQTTManager {
public:
    MQTTManager();

    // Khởi tạo thông tin kết nối Wi-Fi và MQTT
    void begin(const char* ssid, const char* password, const char* broker, int port,
               const char* topicServo, const char* topicLogs, const char* topicStatus);

    // Duy trì kết nối Wi-Fi & MQTT (Non-blocking, gọi trong loop)
    void loop();

    // Kiểm tra trạng thái kết nối
    bool isWiFiConnected();
    bool isMQTTConnected();

    // Gửi sự kiện phân loại (bắn đồng thời tới Actuator và Cloud Logs)
    bool publishSortingEvent(const String& color, float confidence);

    // Báo cáo nhịp tim định kỳ lên Cloud SCADA
    bool publishHeartbeat(float fps, int freeHeapKb);

private:
    void _connectWiFi();
    void _reconnectMQTT();

    const char* _ssid;
    const char* _password;
    const char* _broker;
    int _port;
    const char* _topicServo;
    const char* _topicLogs;
    const char* _topicStatus;

    WiFiClient _wifiClient;
    PubSubClient _mqttClient;

    unsigned long _lastWiFiRetry;
    unsigned long _lastMQTTRetry;
    unsigned long _lastHeartbeat;
};

extern MQTTManager mqttManager;
