# 📋 Kế Hoạch Chuyển Đổi Tầng Biên Sang ESP32-CAM (Edge Vision & MQTT)
*(Branch: `feat/local_edge_camera` — IoT Sorting System Level 4)*

---

## 📑 Mục lục
1. [Bối cảnh & Chỉ đạo từ Giảng viên](#1-bối-cảnh--chỉ-đạo-từ-giảng-viên)
2. [Kiến trúc Toàn hệ thống Sau Nâng Cấp (Level 4 System Architecture)](#2-kiến-trúc-toàn-hệ-thống-sau-nâng-cấp)
3. [So sánh Hai Phương Án Tầng Biên: Cũ vs Mới](#3-so-sánh-hai-phương-án-tầng-biên-cũ-vs-mới)
4. [Thiết kế Kỹ thuật Firmware ESP32-CAM](#4-thiết-kế-kỹ-thuật-firmware-esp32-cam)
   - [4.1. Cơ chế Xử lý Thị giác Máy tính trên Chip (Edge Color Detection)](#41-cơ-chế-xử-lý-thị-giác-máy-tính-trên-chip)
   - [4.2. Tối ưu Đa nhân FreeRTOS (Dual-Core Task Scheduling)](#42-tối-ưu-đa-nhân-freertos)
   - [4.3. Tính năng Web Live Stream MJPEG phục vụ Giám sát & Báo cáo](#43-tính-năng-web-live-stream-mjpeg)
5. [Cấu trúc Thư mục Mới `esp32_camera_edge/`](#5-cấu-trúc-thư-mục-mới-esp32_camera_edge)
6. [Đặc tả Bản tin Message Queue (MQTT Contracts)](#6-đặc-tả-bản-tin-message-queue-mqtt-contracts)
7. [Lộ trình Triển khai Chi tiết (Phased Implementation Roadmap)](#7-lộ-trình-triển-khai-chi-tiết)
8. [Quản trị Rủi ro Kỹ thuật & Phương án Khắc phục (Risk Matrix)](#8-quản-trị-rủi-ro-kỹ-thuật--phương-án-khắc-phục)
9. [Đề xuất Hành động Tiếp theo (Next Steps)](#9-đề-xuất-hành-động-tiếp-theo)

---

## 1. Bối cảnh & Chỉ đạo từ Giảng viên

### 1.1. Vấn đề của mô hình cũ (`local_edge/`)
- **Phụ thuộc máy tính (PC-bound):** Mô hình ban đầu dùng webcam cắm vào máy tính, chạy script Python (`cv_detector.py` hoặc YOLO ONNX).
- **Nhược điểm theo đánh giá của Giảng viên:** 
  - Trong thực tế công nghiệp và mô hình IoT chuẩn, việc duy trì một dàn PC/Laptop chỉ để đọc 1 camera và gạt phôi là lãng phí tài nguyên và chi phí quá lớn.
  - Vi phạm nguyên lý **"Self-contained Edge Node"** (Nút biên độc lập tiêu thụ điện năng thấp).
  - Tầng biên cần phải là một thiết bị nhúng nhỏ gọn gắn trực tiếp trên khung băng chuyền.

### 1.2. Yêu cầu mới của Giảng viên
1. **Loại bỏ hoàn toàn việc dùng PC xử lý ảnh:** Chuyển toàn bộ tác vụ chụp ảnh và nhận diện màu sắc về vi điều khiển **ESP32-CAM**.
2. **Xử lý tại biên (Edge Computing on Microcontroller):** ESP32-CAM thu nhận ảnh, tự tính toán phát hiện màu sắc vật thể (Đỏ - RED, Vàng - YELLOW, Xanh - BLUE/GREEN) trực tiếp trên chip.
3. **Truyền thông không dây qua Message Queue (MQTT):** Khi nhận diện được màu sắc (ví dụ: hộp Đỏ), ESP32-CAM sẽ xuất bản (publish) bản tin vào MQTT Message Queue qua Wi-Fi.
4. **Điều khiển cơ cấu chấp hành:** Board **ESP32 Actuator** (đang điều khiển 3 Servo và 6 cảm biến IR) nhận lệnh từ Message Queue để thực thi gạt hộp vào đúng thùng chứa.
5. **Tách biệt mã nguồn:** Tạo thư mục riêng biệt cho tầng biên mới (dự kiến: `esp32_camera_edge/`), giữ nguyên thư mục `local_edge/` làm tài liệu tham chiếu/dự phòng.

---

## 2. Kiến trúc Toàn hệ thống Sau Nâng Cấp

Hệ thống sau khi chuyển đổi sẽ vận hành theo mô hình phân tán hoàn toàn bằng phần cứng nhúng kết nối qua Message Broker:

```mermaid
flowchart TD
    subgraph Edge_Vision ["📷 TẦNG BIÊN THỊ GIÁC (ESP32-CAM Node)"]
        Sensor["📸 Cảm biến OV2640<br/>(Framesize QVGA / QQVGA)"] --> FrameBuffer["🖼️ Frame Buffer (PSRAM)"]
        FrameBuffer --> Core1["🧠 Core 1: Image Processing<br/>• ROI Extraction (Vùng quan sát)<br/>• RGB/HSV Color Thresholding<br/>• Pixel Count & Ratio Filter<br/>• Debounce Cooldown Timer"]
        Core1 --> Core0["📡 Core 0: Network & Web Stream<br/>• WiFi Station Manager<br/>• PubSubClient (MQTT Producer)<br/>• MJPEG Web Server (Port 80)"]
    end

    subgraph Message_Broker ["🏠 TẦNG TRUYỀN THÔNG (Message Broker)"]
        Broker[("Eclipse Mosquitto Broker<br/>Port 1883<br/>Topic: factory/servo/control<br/>Topic: factory/sorting/logs")]
    end

    subgraph Hardware_Actuator ["⚙️ TẦNG CHẤP HÀNH (ESP32 Actuator)"]
        ESP_Main["⚡ ESP32 Firmware (main.ino)<br/>MQTT Subscriber"]
        IR_Sensors["🎯 6 Cảm biến IR Đón & Miệng Thùng"]
        Servos["🦾 3 Động cơ Servo SG90 (45° / 0°)<br/>• Trạm 1: Đỏ<br/>• Trạm 2: Xanh<br/>• Trạm 3: Vàng"]
        
        ESP_Main <--> IR_Sensors
        ESP_Main --> Servos
    end

    subgraph Cloud_SCADA ["☁️ TẦNG QUẢN TRỊ & SCADA (Cloud Server)"]
        FastAPI["🚀 FastAPI Backend<br/>MQTT Consumer (Background)"]
        DB[("🗄️ SQLite / PostgreSQL Database")]
        Dashboard["🖥️ Streamlit SCADA Dashboard"]
        
        FastAPI --> DB
        Dashboard <--> FastAPI
    end

    Core0 -->|"1. Publish Lệnh Phân Loại<br/>(factory/servo/control)"| Broker
    Core0 -->|"2. Publish Nhật Ký Vận Hành<br/>(factory/sorting/logs)"| Broker
    Core0 -.->|"3. MJPEG Video Stream (HTTP :80)<br/>Xem trực tiếp qua Web Browser"| Dashboard
    
    Broker -->|"Consume Lệnh Điều Khiển"| ESP_Main
    Broker -->|"Consume Log Lưu Database"| FastAPI
```

---

## 3. So sánh Hai Phương Án Tầng Biên: Cũ vs Mới

| Tiêu chí | `local_edge/` (Cũ: Python PC) | `esp32_camera_edge/` (Mới: ESP32-CAM) |
| :--- | :--- | :--- |
| **Phần cứng thực thi** | Laptop / PC x86_64, Webcam USB | Vi điều khiển ESP32-CAM AI-Thinker (SoC Xtensa Dual-Core 240MHz, 4MB PSRAM) |
| **Tiêu thụ điện năng** | 45W - 100W (Laptop) | ~1.5W - 2.5W (5V @ 300mA - 500mA) |
| **Chi phí lắp đặt** | Cao (cần máy tính riêng gần băng chuyền) | Rất thấp (~150.000 VNĐ / module) |
| **Độ độc lập công nghiệp** | Kém (phụ thuộc OS Windows/Linux, cổng USB) | Tuyệt đối (độc lập, cấp nguồn 5V là chạy) |
| **Thuật toán xử lý** | OpenCV Python / YOLO ONNX | Thuật toán C++ tối ưu hóa bộ nhớ: ROI Masking, RGB to HSV, Debounce Cooldown |
| **Tốc độ xử lý (FPS)** | 30 - 60 FPS | 15 - 25 FPS (QVGA 320x240, hoàn toàn đủ cho tốc độ băng chuyền) |
| **Giao thức điều khiển** | MQTT qua thư viện `paho-mqtt` | MQTT qua thư viện nhúng `PubSubClient` |
| **Giám sát trực quan** | Cửa sổ `cv2.imshow` trên máy tính | Tích hợp sẵn Web Server MJPEG Stream trên IP của ESP32-CAM (xem qua điện thoại / trình duyệt) |
| **Khả năng đạt điểm tối đa** | Bị giảng viên nhắc nhở | Đúng chuẩn đồ án Hệ thống Nhúng & IoT Cấp độ 4 |

---

## 4. Thiết kế Kỹ thuật Firmware ESP32-CAM

### 4.1. Cơ chế Xử lý Thị giác Máy tính trên Chip (Edge Color Detection)

ESP32-CAM sở hữu cảm biến **OV2640** hỗ trợ nhiều định dạng ảnh. Để vừa đảm bảo tốc độ cao, vừa không làm tràn RAM, giải pháp thiết kế như sau:

1. **Thiết lập Camera:**
   - Định dạng ảnh: `PIXFORMAT_RGB565` (hoặc `PIXFORMAT_JPEG` giải nén).
   - Độ phân giải: `FRAMESIZE_QVGA` (320x240) hoặc `FRAMESIZE_QQVGA` (160x120).
2. **Xác định Vùng Quan Tâm ROI (Region of Interest):**
   - Không xử lý toàn bộ $320 \times 240 = 76.800$ điểm ảnh để tránh lãng phí xung nhịp.
   - Chỉ quét một vùng chữ nhật trung tâm cố định (ROI) nơi sản phẩm băng chuyền bắt buộc phải đi qua (ví dụ: kích thước $100 \times 100 = 10.000$ pixel).
3. **Thuật toán Phân loại Màu sắc (Color Classification Algorithm):**
   - Với mỗi điểm ảnh trong ROI, giải mã giá trị R, G, B:
     $$\text{Red Ratio} = \frac{R}{R + G + B + \epsilon}, \quad \text{Green Ratio} = \frac{G}{R + G + B + \epsilon}, \quad \text{Blue Ratio} = \frac{B}{R + G + B + \epsilon}$$
     hoặc chuyển đổi nhanh sang không gian màu **HSV** (Hue, Saturation, Value).
   - Đếm số lượng pixel thỏa mãn dải màu:
     - **RED (Đỏ):** $H \in [0^\circ, 15^\circ] \cup [165^\circ, 180^\circ]$, $S > 0.4$, $V > 0.3$.
     - **YELLOW (Vàng):** $H \in [20^\circ, 40^\circ]$, $S > 0.5$, $V > 0.4$.
     - **BLUE / GREEN (Xanh):** $H \in [80^\circ, 135^\circ]$ (hoặc $180^\circ - 240^\circ$ cho Blue).
4. **Cơ chế Ra Quyết Định & Chống Kích Hoạt Lặp (Debounce & State Lock):**
   - Tỷ lệ màu vượt ngưỡng kích hoạt: Ví dụ $\frac{\text{Pixel}_{\text{RED}}}{\text{Tổng Pixel ROI}} \ge 25\%$.
   - **Cooldown Timer:** Khi đã gửi lệnh phát hiện hộp Đỏ, hệ thống khóa nhận diện (Lock) trong thời gian $T_{\text{cooldown}} = 2.5\text{s}$ (hoặc chỉ mở khóa khi ROI trở về trạng thái "trống" - không có hộp).

### 4.2. Tối ưu Đa nhân FreeRTOS (Dual-Core Task Scheduling)

ESP32 có 2 nhân CPU 240MHz:
- **Core 1 (Thị giác máy tính - Task `visionTask`):**
  - Chạy vòng lặp vô tận: `esp_camera_fb_get()` $\to$ Xử lý ROI $\to$ Xác định nhãn màu $\to$ Đưa cờ kích hoạt vào hàng đợi (Queue).
  - Tần suất: ~15 - 20 lần/giây.
- **Core 0 (Giao tiếp mạng & Truyền thông - Task `networkTask`):**
  - Quản lý kết nối Wi-Fi, tự động Reconnect khi rớt mạng.
  - Lắng nghe hàng đợi từ Core 1 $\to$ Đóng gói JSON $\to$ Xuất bản bản tin MQTT lên Mosquitto Broker.
  - Phục vụ Web Server Live Stream (MJPEG) khi người dùng truy cập IP.

### 4.3. Tính năng Web Live Stream MJPEG

Để phục vụ trình diễn cho giảng viên và kiểm tra trực tiếp camera mà không cần máy tính:
- ESP32-CAM khởi chạy Web Server trên port 80.
- Đường dẫn `http://<IP_ESP32_CAM>/` hiển thị giao diện Web:
  - Khung hình Camera thời gian thực.
  - Vùng nhận diện ROI (vẽ khung đỏ/xanh lên video).
  - Kết quả nhận diện hiện tại (ví dụ: `DETECTED: RED (92%)`).
  - Nút bấm bật/tắt đèn Flash LED (GPIO 4) hỗ trợ soi sáng khi trời tối.

---

## 5. Cấu trúc Thư mục Mới `esp32_camera_edge/`

Tạo thư mục mới độc lập với cấu trúc module hóa chuẩn C++ Arduino:

```text
D:\IOT-System\esp32_camera_edge/
├── README.md                      # Hướng dẫn chi tiết: sơ đồ nối chân, nạp firmware, cân chỉnh màu
├── libraries.txt                  # Danh mục thư viện cần cài (PubSubClient, ArduinoJson)
├── diagram.json                   # Sơ đồ mạch nếu giả lập Wokwi / Breadboard pinout
├── main/
│   ├── main.ino                   # File chính: Quản lý FreeRTOS tasks, Setup và Loop
│   ├── camera_pins.h              # Định nghĩa chân OV2640 cho module AI-Thinker ESP32-CAM
│   ├── camera_config.h            # Cấu hình Camera (Framesize, PixelFormat, Brightness, Contrast)
│   ├── color_detector.h           # Header: Định nghĩa cấu trúc ROI, ngưỡng HSV, hàm xử lý ảnh
│   ├── color_detector.cpp         # Xử lý ảnh: RGB-to-HSV, quét ROI, đếm pixel, tính Confidence
│   ├── mqtt_manager.h             # Header: Khai báo các hàm kết nối WiFi và MQTT Publisher
│   ├── mqtt_manager.cpp           # Triển khai gửi bản tin factory/servo/control & factory/sorting/logs
│   ├── web_stream.h               # Header: Quản lý máy chủ Web Live Stream
│   ├── web_stream.cpp             # Triển khai HTTP Streaming MJPEG và giao diện debug trực quan
│   ├── secrets.example.h          # File mẫu thông tin mạng WiFi và MQTT Broker
│   └── secrets.h                  # File cấu hình thật: SSID, Pass WiFi, IP Mosquitto (git-ignored)
└── tools/
    └── mock_camera_sender.py      # Script Python giả lập bắn MQTT test thử hệ thống khi chưa có CAM
```

---

## 6. Đặc tả Bản tin Message Queue (MQTT Contracts)

Các bản tin do **ESP32-CAM** phát đi tuân thủ cấu trúc chuẩn đã được quy định trong toàn hệ sinh thái IoT:

### 6.1. Topic Điều khiển Cơ cấu Chấp hành: `factory/servo/control`
- **Người gửi (Publisher):** ESP32-CAM.
- **Người nhận (Subscriber):** ESP32 Actuator (3 Servos + 6 Cảm biến IR).
- **QoS:** 1 (Đảm bảo bản tin không bị thất lạc).
- **Định dạng JSON:**
```json
{
  "color": "RED",
  "confidence": 0.94,
  "source": "esp32_cam",
  "timestamp": 1732723000
}
```

### 6.2. Topic Lưu trữ Nhật ký Vận hành: `factory/sorting/logs`
- **Người gửi (Publisher):** ESP32-CAM.
- **Người nhận (Subscriber):** Cloud Backend (FastAPI Background MQTT Consumer).
- **QoS:** 1.
- **Định dạng JSON:**
```json
{
  "color": "RED",
  "confidence": 0.94,
  "source": "esp32_cam"
}
```

### 6.3. Topic Báo cáo Trạng thái Thiết bị: `factory/system/status`
- **Nội dung:** Thông báo nhịp tim (Heartbeat) và Last Will and Testament (LWT) khi thiết bị mất nguồn.
```json
{
  "device": "ESP32_CAM_Edge",
  "status": "ONLINE",
  "ip": "172.20.10.15",
  "fps": 18
}
```

---

## 7. Lộ trình Triển khai Chi tiết

```mermaid
flowchart LR
    P1["Giai đoạn 1<br/>Khởi tạo Thư mục &<br/>Cấu hình Chân Phần Cứng"] --> P2["Giai đoạn 2<br/>Lập trình Driver Camera &<br/>Thuật toán Nhận diện Màu"]
    P2 --> P3["Giai đoạn 3<br/>Tích hợp WiFi, MQTT &<br/>Web Stream MJPEG"]
    P3 --> P4["Giai đoạn 4<br/>Kiểm thử Tích hợp Toàn chuỗi<br/>(CAM -> Broker -> Actuator -> SCADA)"]
    P4 --> P5["Giai đoạn 5<br/>Cân chỉnh Ánh sáng, Tối ưu &<br/>Hoàn thiện Tài liệu Báo cáo"]
```

---

## 8. Quản trị Rủi ro Kỹ thuật & Phương án Khắc phục

| Rủi ro Kỹ thuật | Nguyên nhân | Hậu quả | Phương án Phòng ngừa & Khắc phục |
| :--- | :--- | :--- | :--- |
| **Sụt áp & Tự khởi động lại (Brownout Reset)** | ESP32-CAM tiêu thụ đỉnh lên tới 400-500mA khi phát Wi-Fi + bật Camera | Mạch reset liên tục, không nạp được code | Dùng nguồn 5V ngoài tối thiểu 2A, hàn thêm tụ lọc $100\mu\text{F} - 470\mu\text{F}$ giữa chân 5V và GND. Tránh cấp nguồn từ cổng USB laptop yếu. |
| **Lỗi nạp code (Failed to connect to ESP32)** | Quên nối chân IO0 xuống GND hoặc cổng COM sai | Không nạp được chương trình | Luôn nối chân `IO0` vào `GND` trước khi nhấn nút Reset để vào chế độ Flash Mode. Khi nạp xong, ngắt chân `IO0` khỏi `GND` và nhấn Reset một lần nữa. Khuyến khích dùng đế nạp **ESP32-CAM-MB** có sẵn nút nạp tự động. |
| **Nhiễu màu do ánh sáng phòng thay đổi** | Đèn huỳnh quang chớp nháy hoặc ánh sáng mặt trời chiếu xiên | Nhận diện sai màu hoặc bỏ sót hộp | Khóa tính năng Auto White Balance (AWB) sau khi khởi động, hoặc kích hoạt đèn LED Flash tích hợp (GPIO 4) để cố định độ sáng bề mặt hộp. |
| **Độ trễ truyền nhận MQTT (Network Latency)** | Wi-Fi chập chờn hoặc khoảng cách router xa | Hộp trôi qua khỏi vị trí gạt trước khi Servo kịp kích hoạt | ESP32-CAM và Broker cùng nằm trên mạng LAN nội bộ (ping < 10ms); đặt vị trí Camera cách trạm gạt đầu tiên một khoảng cự ly an toàn (khoảng 10 - 20cm). |
| **Tràn bộ nhớ Heap/PSRAM** | Chưa bật PSRAM trong Arduino IDE | Lỗi `camera_fb_get failed` | Trong Arduino IDE, chọn đúng Board: **AI Thinker ESP32-CAM**, bật **PSRAM: "Enabled"**, chọn **Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)"**. |

---

## 9. Đề xuất Hành động Tiếp theo (Next Steps)

1. **Bước 1:** Khởi tạo cấu trúc thư mục `esp32_camera_edge/`.
2. **Bước 2:** Viết mã nguồn hoàn chỉnh cho toàn bộ các file (`main.ino`, `camera_pins.h`, `color_detector.h/.cpp`, `mqtt_manager.h/.cpp`, `web_stream.h/.cpp`, `secrets.h`).
3. **Bước 3:** Viết hướng dẫn nạp code chi tiết trong `esp32_camera_edge/README.md`.
4. **Bước 4:** Tạo script giả lập `tools/mock_camera_sender.py` để test ngay hệ thống với Actuator và Cloud.
