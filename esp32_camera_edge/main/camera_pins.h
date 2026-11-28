#pragma once

// ==============================================================
// ĐỊNH NGHĨA CHÂN CAMERA CHO MODULE AI-THINKER ESP32-CAM (OV2640)
// ==============================================================

#define CAMERA_MODEL_AI_THINKER

#if defined(CAMERA_MODEL_AI_THINKER)
  #define PWDN_GPIO_NUM     32
  #define RESET_GPIO_NUM    -1
  #define XCLK_GPIO_NUM      0
  #define SIOD_GPIO_NUM     26
  #define SIOC_GPIO_NUM     27

  #define Y9_GPIO_NUM       35
  #define Y8_GPIO_NUM       34
  #define Y7_GPIO_NUM       39
  #define Y6_GPIO_NUM       36
  #define Y5_GPIO_NUM       21
  #define Y4_GPIO_NUM       19
  #define Y3_GPIO_NUM       18
  #define Y2_GPIO_NUM        5
  #define VSYNC_GPIO_NUM    25
  #define HREF_GPIO_NUM     23
  #define PCLK_GPIO_NUM     22

  // Chân điều khiển đèn chiếu sáng (Flashlight LED siêu sáng)
  #define FLASH_LED_PIN      4
  
  // Đèn LED báo trạng thái nhỏ phía sau board (Kích hoạt LOW = sáng)
  #define STATUS_LED_PIN    33
#else
  #error "Vui lòng chọn model Camera tương thích trong camera_pins.h"
#endif
