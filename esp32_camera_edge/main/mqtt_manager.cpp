#include "mqtt_manager.h"

MQTTManager mqttManager;

MQTTManager::MQTTManager() 
    : _ssid(nullptr), _password(nullptr), _broker(nullptr), _port(1883),
      _topicServo(nullptr), _topicLogs(nullptr), _topicStatus(nullptr),
      _mqttClient(_wifiClient),
      _lastWiFiRetry(0), _lastMQTTRetry(0), _lastHeartbeat(0) {}

void MQTTManager::begin(const char* ssid, const char* password, const char* broker, int port,
                        const char* topicServo, const char* topicLogs, const char* topicStatus) {
    _ssid = ssid;
    _password = password;
    _broker = broker;
    _port = port;
    _topicServo = topicServo;
    _topicLogs = topicLogs;
    _topicStatus = topicStatus;

    _mqttClient.setServer(_broker, _port);
    _connectWiFi();
}

void MQTTManager::_connectWiFi() {
    Serial.println("\n----------------------------------------");
    Serial.printf("[WiFi] Đang kết nối tới SSID: \"%s\"...\n", _ssid);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(100);
    WiFi.begin(_ssid, _password);

    int retries = 0;
    while (WiFi.status() != WL_CONNECTED && retries < 20) {
        delay(500);
        Serial.print(".");
        retries++;
    }

    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("\n[WiFi] ✅ ĐÃ KẾT NỐI WI-FI THÀNH CÔNG!");
        Serial.print("[WiFi] Địa chỉ IP ESP32-CAM: ");
        Serial.println(WiFi.localIP());
    } else {
        Serial.println("\n[WiFi] ⚠️ Chưa kết nối được Wi-Fi trong 10s đầu, sẽ tiếp tục kết nối nền trong loop...");
    }
    _lastWiFiRetry = millis();
}

bool MQTTManager::isWiFiConnected() {
    return (WiFi.status() == WL_CONNECTED);
}

bool MQTTManager::isMQTTConnected() {
    return _mqttClient.connected();
}

void MQTTManager::_reconnectMQTT() {
    if (!isWiFiConnected()) return;

    Serial.print("[MQTT] Đang kết nối Mosquitto Broker...");
    String clientId = "ESP32_CAM_Edge_" + String(random(0xffff), HEX);

    if (_mqttClient.connect(clientId.c_str())) {
        Serial.println(" ✅ KẾT NỐI BROKER THÀNH CÔNG!");
        publishHeartbeat(0.0f, ESP.getFreeHeap() / 1024);
    } else {
        Serial.printf(" ❌ Thất bại (rc=%d). Sẽ thử lại sau...\n", _mqttClient.state());
    }
}

void MQTTManager::loop() {
    // 1. Quản lý phục hồi kết nối Wi-Fi (Non-blocking mỗi 5s)
    if (!isWiFiConnected()) {
        if (millis() - _lastWiFiRetry >= 5000) {
            _lastWiFiRetry = millis();
            Serial.println("⚠️ [WiFi] Mất sóng Wi-Fi, đang thử kết nối lại...");
            WiFi.reconnect();
        }
        return;
    }

    // 2. Quản lý phục hồi kết nối MQTT (Non-blocking mỗi 4s)
    if (!_mqttClient.connected()) {
        if (millis() - _lastMQTTRetry >= 4000) {
            _lastMQTTRetry = millis();
            _reconnectMQTT();
        }
    } else {
        _mqttClient.loop();
    }
}

bool MQTTManager::publishSortingEvent(const String& color, float confidence) {
    if (!_mqttClient.connected()) {
        Serial.println("⚠️ [MQTT Error] Broker chưa kết nối, không thể phát bản tin!");
        return false;
    }

    // Tạo bản tin JSON
    #if ARDUINOJSON_VERSION_MAJOR >= 7
        JsonDocument doc;
    #else
        StaticJsonDocument<256> doc;
    #endif

    doc["color"]      = color;
    doc["confidence"] = round(confidence * 100.0) / 100.0;
    doc["source"]     = "esp32_cam";
    doc["timestamp"]  = millis();

    char buffer[256];
    serializeJson(doc, buffer);

    // 1. Gửi lệnh điều khiển tới ESP32 Actuator (Topic: factory/servo/control)
    bool pub1 = _mqttClient.publish(_topicServo, buffer, false);

    // 2. Gửi log vận hành tới Cloud Backend (Topic: factory/sorting/logs)
    bool pub2 = _mqttClient.publish(_topicLogs, buffer, false);

    if (pub1 && pub2) {
        Serial.printf("📡 [MQTT TX] >>> ĐÃ BẮN BẢN TIN: %s (Tin cậy: %.2f)\n", color.c_str(), confidence);
        return true;
    } else {
        Serial.println("❌ [MQTT Error] Gửi bản tin thất bại!");
        return false;
    }
}

bool MQTTManager::publishHeartbeat(float fps, int freeHeapKb) {
    if (!_mqttClient.connected()) return false;

    #if ARDUINOJSON_VERSION_MAJOR >= 7
        JsonDocument doc;
    #else
        StaticJsonDocument<192> doc;
    #endif

    doc["device"]    = "ESP32_CAM_Edge";
    doc["status"]    = "ONLINE";
    doc["ip"]        = WiFi.localIP().toString();
    doc["fps"]       = round(fps * 10.0) / 10.0;
    doc["heap_kb"]   = freeHeapKb;

    char buffer[192];
    serializeJson(doc, buffer);
    return _mqttClient.publish(_topicStatus, buffer, false);
}
