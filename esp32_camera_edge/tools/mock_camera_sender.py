#!/usr/bin/env python3
"""
MOCK CAMERA SENDER - Giả lập Nút Biên ESP32-CAM bắn bản tin MQTT
IoT Smart Sorting System - Level 4 Architecture

Mục đích:
- Kiểm thử nhanh chóng sự phối hợp giữa Tầng Biên và Tầng Chấp Hành (ESP32 Actuator)
  khi chưa kịp cắm/nạp code cho board ESP32-CAM phần cứng thật.
- Bắn đúng cấu trúc bản tin JSON vào Topic:
  1. 'factory/servo/control' (kích hoạt trạm servo gạt hộp)
  2. 'factory/sorting/logs'  (lưu lịch sử vào Cloud Backend FastAPI & Database)
"""

import sys
import time
import json
import os
from pathlib import Path

# Đảm bảo in tiếng Việt mượt mà trên Windows terminal
if hasattr(sys.stdout, "reconfigure"):
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except Exception:
        pass

try:
    import paho.mqtt.client as mqtt
except ImportError:
    print("❌ Lỗi: Chưa cài đặt thư viện 'paho-mqtt'!")
    print("👉 Hãy chạy: pip install paho-mqtt")
    sys.exit(1)

# Nạp cấu hình từ .env nếu có
DEFAULT_BROKER = os.getenv("MQTT_BROKER", "localhost")
DEFAULT_PORT = int(os.getenv("MQTT_PORT", "1883"))
TOPIC_SERVO = os.getenv("MQTT_SERVO_TOPIC", "factory/servo/control")
TOPIC_LOGS = os.getenv("MQTT_TOPIC", "factory/sorting/logs")
TOPIC_STATUS = os.getenv("MQTT_STATUS_TOPIC", "factory/system/status")

def send_event(client, color: str, confidence: float = 0.95):
    color = color.upper()
    payload = {
        "color": color,
        "confidence": confidence,
        "source": "esp32_cam",
        "timestamp": int(time.time() * 1000)
    }
    json_str = json.dumps(payload)
    
    # 1. Bắn cho Actuator ESP32
    client.publish(TOPIC_SERVO, json_str, qos=1)
    # 2. Bắn cho Cloud Backend
    client.publish(TOPIC_LOGS, json_str, qos=1)

    emoji = "🔴" if color == "RED" else ("🟡" if color == "YELLOW" else "🔵")
    print(f"\n{emoji} [BẮN THÀNH CÔNG] >>> Sự kiện: HỘP {color} (Độ tin cậy: {confidence:.2f})")
    print(f"   📡 Đã gửi tới Topic: '{TOPIC_SERVO}' và '{TOPIC_LOGS}'")
    print(f"   📦 Nội dung JSON: {json_str}")

def main():
    broker = input(f"Nhập IP MQTT Broker [Mặc định: {DEFAULT_BROKER}]: ").strip() or DEFAULT_BROKER
    port_str = input(f"Nhập Port MQTT [Mặc định: {DEFAULT_PORT}]: ").strip()
    port = int(port_str) if port_str.isdigit() else DEFAULT_PORT

    print(f"\n🔌 Đang kết nối tới Mosquitto Broker: {broker}:{port}...")
    client = mqtt.Client(client_id=f"Mock_ESP32_CAM_{int(time.time())}")

    try:
        client.connect(broker, port, keepalive=60)
        client.loop_start()
        print("✅ Kết nối Broker thành công!\n")
    except Exception as e:
        print(f"❌ Không thể kết nối tới Broker: {e}")
        return

    print("==================================================================")
    print("🎮 BẢNG ĐIỀU KHIỂN GIẢ LẬP ESP32-CAM BẮN MQTT")
    print("==================================================================")
    print("  [ 1 ] hoặc [ r ] : Bắn nhận diện HỘP ĐỎ (RED)     -> Trạm 1 Servo")
    print("  [ 2 ] hoặc [ x ] : Bắn nhận diện HỘP XANH (BLUE)   -> Trạm 2 Servo")
    print("  [ 3 ] hoặc [ v ] : Bắn nhận diện HỘP VÀNG (YELLOW) -> Trạm 3 Servo")
    print("  [ a ]            : Chế độ tự động bắn lần lượt mỗi 4 giây")
    print("  [ q ]            : Thoát chương trình")
    print("==================================================================")

    try:
        while True:
            choice = input("\n👉 Nhập lựa chọn: ").strip().lower()
            if choice in ['1', 'r', 'red', 'do']:
                send_event(client, "RED", 0.96)
            elif choice in ['2', 'x', 'blue', 'green', 'xanh']:
                send_event(client, "BLUE", 0.94)
            elif choice in ['3', 'v', 'yellow', 'vang']:
                send_event(client, "YELLOW", 0.95)
            elif choice == 'a':
                print("\n🚀 Bắt đầu chế độ tự động bắn chu kỳ (Nhấn Ctrl+C để dừng)...")
                colors = ["RED", "BLUE", "YELLOW"]
                idx = 0
                while True:
                    send_event(client, colors[idx], 0.95)
                    idx = (idx + 1) % len(colors)
                    time.sleep(4.0)
            elif choice == 'q':
                print("Đang dừng...")
                break
            else:
                print("⚠️ Lựa chọn không hợp lệ, vui lòng nhập 1, 2, 3 hoặc a!")
    except KeyboardInterrupt:
        print("\nĐã ngắt chương trình.")
    finally:
        client.loop_stop()
        client.disconnect()
        print("Đã ngắt kết nối MQTT.")

if __name__ == "__main__":
    main()
