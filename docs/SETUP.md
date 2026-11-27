# Setup chi tiết

## Thời tiết — Tân Phú, Đồng Nai

- API: Open-Meteo, không cần key.
- Tọa độ: **11.272, 107.437** (huyện Tân Phú, Đồng Nai — GeoHack).
  Nếu bạn ở thị trấn Tân Phú cụ thể khác, sửa `WEATHER_LAT/LON` trong
  `config.h` cho đúng vị trí nhà.
- URL gọi (code tự build):
  `https://api.open-meteo.com/v1/forecast?latitude=11.272&longitude=107.437&current=temperature_2m,relative_humidity_2m,apparent_temperature,precipitation_probability,weather_code,wind_speed_10m&hourly=temperature_2m,weather_code,precipitation_probability&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset&timezone=Asia/Ho_Chi_Minh&forecast_days=8`
- Cập nhật 15 phút/lần. WMO code → chữ: 0 Clear sky, 2 Partly cloudy,
  3 Overcast, 61–67 Rain, 95 Thunderstorm… (xem `wmoText()` trong `src/data.cpp`).
- Giao diện tham khảo ảnh Google Weather user gửi: nền tối, nhiệt độ lớn,
  đường cong vàng cho 8 giờ tới, dải 8 ngày bên dưới.

## Đồng hồ / hẹn giờ

- NTP `pool.ntp.org`, múi giờ `ICT-7` (`configTime` + `TZ_INFO`).
- Báo thức lưu NVS (`deskbuddy` namespace): `al0h/al0m/al0en`, `al1h/...`.
  Đổi giờ báo thức trên màn Timer: chạm nút `A1`/`A2` để +10 phút.
- Loa GPIO 26, dùng LEDC tone. Đếm ngược xong / báo thức / in xong đều
  kêu pattern 3 nhịp (1320 Hz → 1760 Hz).

## Biến thể C (JC2432W328C) — mặc định từ v0.1.1

Bản C: màn ST7789 240×320, cảm ứng điện dung CST816/CST820 (I2C, SDA 33 / SCL 32 / RST 25, địa chỉ 0x15), backlight GPIO 27. `src/ui.cpp` dò chip CST816 lúc khởi động (xung reset chân 25, ghi 3 thanh ghi giữ chip thức: `0xFE=0x01`, `0xEC=0x01`, `0xFA=0x70`, rồi đọc 7 byte từ thanh ghi 0x00); nếu không có chip trả lời thì tự dùng XPT2046 điện trở, nên bản thường vẫn chạy được. Cảm ứng điện dung không cần calibration — tọa độ trả về đã là pixel, chỉ map trục theo hướng xoay màn (`cst816Read()`). Kiểm tra bản của bạn bằng chữ in trên mặt sau board / tên mua hàng: `JC2432W328C` = bản C.

## Cảm ứng lệch

- Bản điện dung (mặc định): không cần calibration. Nếu chạm ngược trục,
  đổi 2 dòng map trong `cst816Read()` ở `src/ui.cpp` (`sx = y`,
  `sy = 239 - x`).
- Bản điện trở (fallback): XPT2046 trả raw 0–4095, code map raw → pixel ở `touchCb()` trong
`src/ui.cpp` với 4 hằng `TOUCH_X_MIN/MAX`, `TOUCH_Y_MIN/MAX` (mặc định
200–3900). Nếu chạm bị ngược trục: đổi chiều map (ví dụ `map(..., 0, 319)`
thành `map(..., 319, 0)` cho trục đó), nạp lại và thử.

## Màn hình

- `TFT_eSPI` cấu hình hoàn toàn bằng `build_flags` trong `platformio.ini`
  (không sửa file trong thư viện): driver `ST7789_2_DRIVER` (240×320),
  SPI 27 MHz, backlight GPIO 27.
- Một số lô panel là ILI9341 (màu hiện như phim âm bản với driver ST7789):
  đổi sang `ILI9341_2_DRIVER` và `PIN_BACKLIGHT` 27 → 21, hoặc thử thêm
  `-DTFT_INVERSION_ON=1`, hoặc `-DTFT_RGB_ORDER=TFT_BGR`.
- LVGL 8.3, buffer 320×12 px, `LV_MEM_SIZE` 56 KB (board không có PSRAM).
  Đừng tăng buffer / font quá lớn — hết RAM là treo.
