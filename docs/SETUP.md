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

## Biến thể C (JC2432W328C)

Bản C khác 2 chỗ: cảm ứng điện dung CST816 (I2C, SDA 33 / SCL 32, địa chỉ
0x15) thay cho XPT2046, và backlight GPIO 27 thay cho 21. v0.1.0 chưa
hỗ trợ bản C — cần thêm driver CST816 và đổi `PIN_BACKLIGHT` trước khi
build. Kiểm tra bản của bạn bằng chữ in trên mặt sau board / tên mua hàng:
`JC2432W328` (không có C) = bản thường, dùng code này luôn.

## Cảm ứng lệch

XPT2046 trả raw 0–4095, code map raw → pixel ở `touchCb()` trong
`src/ui.cpp` với 4 hằng `TOUCH_X_MIN/MAX`, `TOUCH_Y_MIN/MAX` (mặc định
200–3900). Nếu chạm bị ngược trục: đổi chiều map (ví dụ `map(..., 0, 319)`
thành `map(..., 319, 0)` cho trục đó), nạp lại và thử.

## Màn hình

- `TFT_eSPI` cấu hình hoàn toàn bằng `build_flags` trong `platformio.ini`
  (không sửa file trong thư viện): driver `ILI9341_2_DRIVER`, SPI 27 MHz.
- Một số lô panel bị ngược màu: đổi sang `ILI9341_DRIVER`, hoặc thêm
  `-DTFT_INVERSION_ON=1`, hoặc `-DTFT_RGB_ORDER=TFT_BGR`.
- LVGL 8.3, buffer 320×24 px, `LV_MEM_SIZE` 48 KB (board không có PSRAM).
  Đừng tăng buffer / font quá lớn — hết RAM là treo.
