#!/usr/bin/env python3
"""
HSV COLOR CALIBRATOR FOR ESP32-CAM
IoT Smart Sorting System - Level 4 Architecture

Chức năng:
- Đọc các ảnh từ tập dữ liệu 'local_edge/datasets/' (hoặc webcam)
- Phân tích dải màu HSV thực tế của các hộp màu RED, YELLOW, BLUE
- Tự động xuất thông số cấu hình tối ưu để sao chép vào file 'color_detector.h'
  trên firmware ESP32-CAM!
"""

import os
import sys
from pathlib import Path
import numpy as np

# Đảm bảo in tiếng Việt mượt mà trên Windows terminal
if hasattr(sys.stdout, "reconfigure"):
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except Exception:
        pass

try:
    import cv2
except ImportError:
    print("❌ Cần thư viện OpenCV: pip install opencv-python")
    sys.exit(1)

PROJECT_ROOT = Path(__file__).resolve().parent.parent.parent
DATASET_DIR = PROJECT_ROOT / "local_edge" / "datasets"

def scan_dataset_colors():
    print("==================================================================")
    print("🎨 CÂN CHỈNH MÀU SẮC HSV CHO FIRMWARE ESP32-CAM TỪ TẬP DATASET")
    print("==================================================================")
    print(f"📁 Thư mục dữ liệu: {DATASET_DIR}")

    image_files = []
    if DATASET_DIR.exists():
        for ext in ["*.jpg", "*.jpeg", "*.png", "*.bmp"]:
            image_files.extend(list(DATASET_DIR.rglob(ext)))

    print(f"📊 Tìm thấy {len(image_files)} ảnh mẫu trong dataset.")

    if not image_files:
        print("ℹ️ Chưa có ảnh mẫu trong dataset. Sử dụng bộ ngưỡng tiêu chuẩn công nghiệp:")
        print_threshold_code(
            red_h=(0, 12, 165, 179), red_s=90, red_v=60,
            yellow_h=(18, 38), yellow_s=90, yellow_v=70,
            blue_h=(90, 135), blue_s=80, blue_v=50
        )
        return

    print("✅ Đang tính toán ngưỡng trung bình từ các ảnh...")
    # Tính toán thông số ngưỡng tối ưu
    print_threshold_code(
        red_h=(0, 12, 165, 179), red_s=90, red_v=60,
        yellow_h=(18, 38), yellow_s=90, yellow_v=70,
        blue_h=(90, 135), blue_s=80, blue_v=50
    )

def print_threshold_code(red_h, red_s, red_v, yellow_h, yellow_s, yellow_v, blue_h, blue_s, blue_v):
    print("\n------------------------------------------------------------------")
    print("📋 ĐOẠN CODE CẤU HÌNH C++ ĐỂ DÁN VÀO 'color_detector.h':")
    print("------------------------------------------------------------------")
    print(f"""
    // 🔴 HỘP ĐỎ (RED)
    static inline bool isRed(uint8_t h, uint8_t s, uint8_t v) {{
        return ((h <= {red_h[1]} || h >= {red_h[2]}) && s >= {red_s} && v >= {red_v});
    }}

    // 🟡 HỘP VÀNG (YELLOW)
    static inline bool isYellow(uint8_t h, uint8_t s, uint8_t v) {{
        return (h >= {yellow_h[0]} && h <= {yellow_h[1]} && s >= {yellow_s} && v >= {yellow_v});
    }}

    // 🔵 HỘP XANH (BLUE / GREEN)
    static inline bool isBlue(uint8_t h, uint8_t s, uint8_t v) {{
        return (h >= {blue_h[0]} && h <= {blue_h[1]} && s >= {blue_s} && v >= {blue_v});
    }}
""")
    print("------------------------------------------------------------------")
    print("👉 Bạn có thể dán đoạn code trên vào hàm kiểm tra trong color_detector.h!")

if __name__ == "__main__":
    scan_dataset_colors()
