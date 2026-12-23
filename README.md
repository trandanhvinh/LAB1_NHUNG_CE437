# CE437 – Lab 1: Lập trình GPIO, UART và Timer cho STM32F4

Project STM32CubeIDE cho bài thực hành Lab 1 – Môn CE437 (Chuyên đề Thiết kế Hệ thống Nhúng 1) trên bo mạch Waveshare Open405R-C (STM32F405RGT6).

## 1. Tính năng đã hiện thực
- **Định thời Non-blocking:** Sử dụng ngắt TIM3 tạo tick hệ thống 1 ms, không dùng HAL_Delay() trong vòng lặp chính.
- **Chống rung phím & phân biệt thao tác:** Lấy mẫu mỗi 1 ms, phân biệt short press, double click và long press ≥ 500 ms cho cả 2 nút BTN_USER (PA1) và BTN_WAKEUP (PA0).
- **4 hiệu ứng LED bằng máy trạng thái (FSM):**
  - Mode 0: Chớp đồng loạt.
  - Mode 1: Sáng đuổi
  - Mode 2: Sáng xen kẽ
  - Mode 3: Sáng dội qua lại
- **Điều chỉnh độ sáng PWM:** Xuất xung PWM 1 kHz trên PB3 (TIM2_CH2) với các mức Duty 0% → 25% → 50% → 75% → 100% và quay vòng.
- **Ghi log trạng thái qua UART1:** Truyền sự kiện, chế độ LED, chu kỳ chớp 100–2000 ms và duty PWM qua USART1.

## 2. Bảng ánh xạ chân (Pin Mapping)

| Tín hiệu | Chân MCU | Cấu hình CubeMX | Ghi chú |
| :--- | :--- | :--- | :--- |
| BTN1 / User key (BTN_USER) | PA1 | GPIO_Input (Pull-up) | Active-LOW|
| BTN2 / Wake-Up (BTN_WAKEUP) | PA0 | GPIO_Input (Pull-up) | Kiểm tra mức nhấn thực tế trên board |
| LED0 – LED2 | PB0, PB1, PB2 | GPIO_Output (Push-Pull) | Active-HIGH|
| LED dùng PWM (LED3) | PB3 | TIM2_CH2 (AF1) | PWM 1 kHz|
| UART1 TX / RX | PA9 / PA10 | USART1_TX / USART1_RX | Nối RX / TX với USB-UART, chung GND |
| SWD Debug | PA13 / PA14 | SYS_JTMS / SYS_JTCK | Serial Wire Debug |

## 3. Thao tác điều khiển

| Nút nhấn | Thao tác | Chức năng |
| :--- | :--- | :--- |
| **BTN1 (PA1)** | Nhấn ngắn | Chuyển tuần tự 4 hiệu ứng LED (Mode 0 → 1 → 2 → 3 → 0) |
| **BTN1 (PA1)** | Nhấn giữ (≥ 500 ms) | Tăng Duty PWM của LED3 thêm 25%|
| **BTN1 (PA1)** | Nhấn đúp (Double click) | Khôi phục cấu hình mặc định|
| **BTN2 (PA0)** | Nhấn ngắn | Tăng chu kỳ chớp LED thêm 100 ms |
| **BTN2 (PA0)** | Nhấn giữ (≥ 500 ms) | Giảm chu kỳ chớp LED mỗi 200 ms|
| **BTN2 (PA0)** | Nhấn đúp (Double click) | Tạm dừng / tiếp tục hiệu ứng LED |

## 4. Cấu hình STM32CubeMX

- **Clock Tree:** HSE = 8 MHz → SYSCLK = HCLK = 168 MHz, APB1 Prescaler = /4 → **APB1 Timer Clock (f_TIM) = 84 MHz**.
- **TIM3 (Tick 1 ms):** PSC = 8399, ARR = 9 → f_update = 1000 Hz, bật TIM3 global interrupt.
- **TIM2_CH2 (PWM 1 kHz):** PSC = 83, ARR = 999 → f_PWM = 1000 Hz.
- **USART1:** Asynchronous, 115200 bps, 8 bit, no parity, 1 stop bit.

| Pinout View | Clock Tree |
| :---: | :---: |
| ![Pinout View](docs/pinout.png) | ![Clock Tree](docs/clock_tree.png) |

| TIM3 (1 ms Tick) | TIM2_CH2 (PWM 1 kHz) | USART1 (115200 8N1) |
| :---: | :---: | :---: |
| ![TIM3 Config](docs/tim3_config.png) | ![TIM2 PWM Config](docs/tim2_pwm_config.png) | ![USART1 Config](docs/usart1_config.png) |

## 5. Cấu trúc thư mục

```text
LAB1_Nhung/
├── Core/
│   ├── Inc/                # .h
│   ├── Src/                # .c
│   └── Startup/            # file startup STM32F405RGTx
├── Drivers/                # thư viện CMSIS & STM32F4xx HAL Driver
├── docs/                   # ảnh chụp cấu hình CubeMX và file log từ uart
├── LAB1_Nhung.ioc          # File cấu hình STM32CubeMX
├── .gitignore              
└── README.md
```
