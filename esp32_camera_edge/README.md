# 📷 ESP32-CAM Edge Vision Node (Level 4 IoT Architecture)
*(Module Thị Giác Tầng Biên Tự Chủ trên Vi Điều Khiển ESP32-CAM)*

---

## 📑 Mục lục
1. [Giới thiệu & Tổng quan](#1-giới-thiệu--tổng-quan)
2. [Sơ đồ Chân & Hướng dẫn Đấu Nối Mạch Nạp](#2-sơ-đồ-chân--hướng-dẫn-đấu-nối-mạch-nạp)
3. [Cấu hình Phần mềm & Thư viện Arduino IDE](#3-cấu-hình-phần-mềm--thư-viện-arduino-ide)
4. [Quy trình Nạp Firmware (Từng bước chi tiết)](#4-quy-trình-nạp-firmware)
5. [Tính năng Nổi bật & Giao diện Web Stream (Port 80)](#5-tính-năng-nổi-bật--giao-diện-web-stream)
6. [Tập Lệnh Điều Khiển Qua Serial Console](#6-tập-lệnh-điều-khiển-qua-serial-console)
7. [Khắc phục Sự cố Thường gặp (Troubleshooting)](#7-khắc-phục-sự-cố-thường-gặp)

---

## 1. Giới thiệu & Tổng quan

Module **`esp32_camera_edge`** là giải pháp nâng cấp toàn diện cho tầng biên của hệ thống IoT Phân loại Sản phẩm cấp độ 4. Module này thay thế hoàn toàn mô hình cũ (webcam cắm máy tính chạy Python), đưa toàn bộ tác vụ tính toán thị giác về trực tiếp con chip vi điều khiển **AI-Thinker ESP32-CAM (OV2640)**.

### Nguyên lý hoạt động:
1. **Thu thập hình ảnh:** Camera OV2640 chụp ảnh ở độ phân giải **QVGA (320x240)** hoặc **QQVGA (160x120)** dạng màu raw 16-bit **RGB565**.
2. **Xử lý trên chip (Fast HSV):** Cắt lát vùng quan tâm **ROI (Region of Interest)** trung tâm băng chuyền, chuyển đổi sang không gian màu **HSV** bằng thuật toán số nguyên siêu nhanh, phát hiện màu **ĐỎ (RED)**, **VÀNG (YELLOW)**, **XANH (BLUE)**.
3. **Chống kích hoạt lặp:** Thuật toán **Debounce Cooldown (2.5 giây)** tự động khóa nhận diện cho cùng một hộp.
4. **Bắn bản tin Message Queue:** Tự động phát bản tin MQTT qua Wi-Fi tới **Mosquitto Broker**:
   - `factory/servo/control`: Kích hoạt cơ cấu chấp hành trên **ESP32 Actuator** gạt servo đúng trạm.
   - `factory/sorting/logs`: Đồng bộ nhật ký số lượng về **Cloud Backend FastAPI** và lưu cơ sở dữ liệu.

---

## 2. Sơ đồ Chân & Hướng dẫn Đấu Nối Mạch Nạp

Có 2 phương thức để nạp firmware vào ESP32-CAM:

### Cách 1: Sử dụng đế nạp chuyên dụng ESP32-CAM-MB (Khuyên dùng)
- Cắm board ESP32-CAM trực tiếp vào đế nạp micro-USB **ESP32-CAM-MB**.
- Cắm cáp Micro-USB từ đế nạp vào máy tính.
- Mạch tự động kích hoạt chế độ nạp (Auto-flash), bạn chỉ việc bấm nút **Upload** trên Arduino IDE!

---

### Cách 2: Sử dụng mạch nạp USB-to-TTL (FT232RL / CH340 / CP2102)

| Chân ESP32-CAM | Chân Mạch Nạp USB-TTL | Ghi chú quan trọng |
| :--- | :--- | :--- |
| **5V** | **5V** (hoặc VCC) | Cần cấp nguồn 5V ổn định $\ge 1\text{A}$ |
| **GND** | **GND** | Nối chung mass |
| **U0R (GPIO 3)** | **TX (Transmit)** | Chân nhận dữ liệu nối với chân phát của mạch nạp |
| **U0T (GPIO 1)** | **RX (Receive)** | Chân phát dữ liệu nối với chân nhận của mạch nạp |
| **GPIO 0 (IO0)** | **GND** | ⚠️ **BẮT BUỘC:** Nối IO0 vào GND khi nạp code! |

> [!CAUTION]
> **Quy tắc vàng khi nạp bằng mạch USB-to-TTL:**
> 1. Nối dây `IO0` vào `GND`.
> 2. Nhấn nút **RST (Reset)** trên ESP32-CAM 1 lần để chip vào chế độ nạp Bootloader.
> 3. Nhấn **Upload** trên phần mềm.
> 4. Khi nạp xong (`Done uploading`), **RÚT DÂY `IO0` KHỎI `GND`**, rồi nhấn nút **RST** một lần nữa để ESP32-CAM bắt đầu chạy chương trình!

---

## 3. Cấu hình Phần mềm & Thư viện Arduino IDE

### 3.1. Cài đặt Board ESP32
1. Mở Arduino IDE $\to$ **File** $\to$ **Preferences**.
2. Thêm đường dẫn sau vào ô *Additional Boards Manager URLs*:
   ```text
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   ```
3. Mở **Tools** $\to$ **Board** $\to$ **Boards Manager...**, tìm kiếm `esp32` (by Espressif Systems) và cài đặt phiên bản mới nhất.

### 3.2. Cài đặt Thư viện Phụ thuộc (Xem file `libraries.txt`)
Mở **Tools** $\to$ **Manage Libraries...**, tìm và cài đặt:
1. **PubSubClient** (bởi *Nick O'Leary*)
2. **ArduinoJson** (bởi *Benoit Blanchon* - Phiên bản v6 hoặc v7 đều tương thích)

### 3.3. Cấu hình Thông số Nạp Board trong Tools (Rất quan trọng)
Chọn đúng các mục sau trong menu **Tools**:
- **Board:** `AI Thinker ESP32-CAM`
- **CPU Frequency:** `240MHz (WiFi/BT)`
- **Flash Frequency:** `80MHz`
- **Flash Mode:** `QIO`
- **Partition Scheme:** `Huge APP (3MB No OTA/1MB SPIFFS)` ⚠️ *(Bắt buộc để đủ dung lượng)*
- **Core Debug Level:** `None`
- **PSRAM:** `Enabled` ⚠️ *(Bắt buộc bật để hỗ trợ bộ đệm ảnh của Camera)*
- **Port:** Chọn đúng cổng COM của mạch nạp.

---

## 4. Quy trình Nạp Firmware

1. Mở file [main/main.ino](file:///D:/IOT-System/esp32_camera_edge/main/main.ino) trong Arduino IDE.
2. Kiểm tra và chỉnh sửa file [main/secrets.h](file:///D:/IOT-System/esp32_camera_edge/main/secrets.h):
   ```cpp
   const char* WIFI_SSID     = "Tên_WiFi_Của_Bạn";
   const char* WIFI_PASSWORD = "Mật_Khẩu_WiFi";
   const char* MQTT_BROKER   = "192.168.1.100"; // IP máy tính chạy Mosquitto Broker
   ```
3. Nối `IO0` xuống `GND` (nếu dùng FTDI), cắm cáp USB và nhấn nút **Upload**.
4. Chờ biên dịch và nạp code xong (`100% - Done uploading`).
5. Tháo `IO0` khỏi `GND`, nhấn nút **Reset** trên board.
6. Mở **Serial Monitor** (tốc độ baud **115200**), bạn sẽ thấy log khởi động:
   ```text
   🏭 HỆ THỐNG IoT PHÂN LOẠI CẤP ĐỘ 4 - NÚT BIÊN THỊ GIÁC ESP32-CAM
   [Setup 1/4] Đang khởi động cảm biến Camera OV2640...
   ✅ [Camera] Khởi tạo cảm biến OV2640 thành công!
   [Setup 3/4] Khởi động giao tiếp Wi-Fi & MQTT Client...
   ✅ [WiFi] Đã kết nối Wi-Fi thành công! IP: 172.20.10.15
   ✅ [MQTT] KẾT NỐI BROKER THÀNH CÔNG!
   🌐 [Web Server] Máy chủ Web Stream khởi động thành công trên cổng 80!
   ```

---

## 5. Tính năng Nổi bật & Giao diện Web Stream

ESP32-CAM tích hợp sẵn **Web Server SCADA** trực tiếp trên chip:
- Mở trình duyệt Web (trên điện thoại hoặc laptop cùng mạng Wi-Fi), gõ:
  ```text
  http://<ĐỊA_CHỈ_IP_ESP32_CAM>/
  ```
  *(Ví dụ: `http://172.20.10.15`)*
- **Giao diện hiển thị thời gian thực:**
  - Khung hình Camera thời gian thực.
  - Vùng nhận diện ROI (được khoanh viền vàng nét đứt).
  - Huy hiệu (Badge) màu nhận diện: **RED**, **YELLOW**, **BLUE**, hoặc **NONE**.
  - Tỷ lệ tin cậy (Confidence %) và tốc độ xử lý FPS (18 - 22 FPS).
  - Nút bấm bật/tắt đèn Flash LED tích hợp (GPIO 4) để trợ sáng ban đêm.

---

## 6. Tập Lệnh Điều Khiển Qua Serial Console

Khi mở **Serial Monitor (115200 baud)**, bạn có thể gõ các phím tắt để tương tác trực tiếp với ESP32-CAM:

| Phím tắt | Chức năng thực thi |
| :---: | :--- |
| **`f`** | Bật hoặc Tắt đèn LED Flashlight trợ sáng (GPIO 4) |
| **`r`** | Bắn thủ công bản tin giả lập phát hiện **HỘP ĐỎ (RED)** qua MQTT |
| **`y`** | Bắn thủ công bản tin giả lập phát hiện **HỘP VÀNG (YELLOW)** qua MQTT |
| **`b`** | Bắn thủ công bản tin giả lập phát hiện **HỘP XANH (BLUE)** qua MQTT |
| **`s`** | In báo cáo chẩn đoán trạng thái: IP, FPS, Dung lượng Heap/PSRAM còn trống |

---

## 7. Khắc phục Sự cố Thường gặp (Troubleshooting)

### Lỗi 1: `Brownout detector was triggered` hoặc ESP32 khởi động lại liên tục
- **Nguyên nhân:** Nguồn cấp 5V bị sụt áp đột ngột khi chip bật Wi-Fi và Camera cùng lúc. Cổng USB máy tính cấp dòng yếu (< 500mA).
- **Cách khắc phục:** 
  - Cắm sang cổng USB 3.0 (màu xanh dương) trên máy tính.
  - Dùng củ sạc điện thoại 5V/2A để cấp nguồn riêng cho ESP32-CAM.
  - Hàn thêm 1 tụ hóa $100\mu\text{F} - 470\mu\text{F}$ (16V) giữa chân `5V` và `GND` của ESP32-CAM.

### Lỗi 2: `Failed to connect to ESP32: Timed out waiting for packet header`
- **Nguyên nhân:** Chưa nối chân `IO0` vào `GND`, hoặc chưa nhấn nút Reset trước khi bấm Upload.
- **Cách khắc phục:** Kiểm tra lại dây `IO0` nối chắc chắn vào `GND`, nhấn nút Reset trên board 1 lần rồi bấm Upload lại.

### Lỗi 3: `camera_fb_get failed`
- **Nguyên nhân:** Cáp dẹt ribbon của cảm biến OV2640 bị lỏng hoặc cắm ngược chiều.
- **Cách khắc phục:** Mở chốt đen của khe cắm camera trên ESP32, ấn thẳng cáp dẹt vào hết cỡ rồi đóng chốt chặt lại.
