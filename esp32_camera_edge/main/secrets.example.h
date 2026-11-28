#pragma once

// ==============================================================
// FILE MẪU CẤU HÌNH THÔNG TIN BẢO MẬT WI-FI & MQTT BROKER
// ==============================================================
// Hãy sao chép nội dung file này vào secrets.h và điền thông tin mạng của bạn.

const char* WIFI_SSID         = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD     = "YOUR_WIFI_PASSWORD";

// Địa chỉ IP của máy tính chạy Eclipse Mosquitto MQTT Broker
const char* MQTT_BROKER       = "192.168.1.100";
const int   MQTT_PORT         = 1883;

// Topic MQTT
const char* MQTT_TOPIC_SERVO  = "factory/servo/control";
const char* MQTT_TOPIC_LOGS   = "factory/sorting/logs";
const char* MQTT_TOPIC_STATUS = "factory/system/status";
