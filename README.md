# Desk Buddy — ESP32 CYD JC2432W328

Màn hình để bàn chạy độc lập (không cần máy tính chạy kèm): đồng hồ + thời tiết làm trang chính decor, hẹn giờ, đèn Tuya qua LAN, máy in 3D Creality SPARKX i7 qua LAN. Cập nhật qua OTA từ GitHub Releases.

## Trang (vuốt trái / phải)

| Trang | Nội dung |
|---|---|
| 0 — Home | Đồng hồ lớn (NTP, `Asia/Ho_Chi_Minh`), ngày, giờ mặt trời mọc/lặn, nhiệt độ hiện tại, điều kiện, % mưa / độ ẩm / gió, biểu đồ nhiệt độ 8 giờ tới, dự báo 8 ngày. Kiểu giao diện theo ảnh Google Weather. |
| 1 — Timer | Đếm ngược (preset 5/10/15/30/60 phút, vòng arc), đồng hồ bấm giờ, 2 báo thức (chạm giờ +10 phút, gạt công tắc bật/tắt, lưu NVS, kêu loa khi tới giờ). |
| 2 — Lights | Bóng Light Bedroom: bật/tắt, độ sáng, ấm–lạnh, màu preset. Công tắc Terrarium, Fish Tank. Ổ cắm Plug Sparkx i7 + công suất / điện áp tức thời. |
| 3 — Printer | SPARKX i7 qua Moonraker: trạng thái, tên file, % tiến độ, layer, thời gian đã in / còn lại, nhiệt độ đầu in + bàn, quạt, Z, filament đã dùng, công suất ổ cắm. Nút Pause/Resume, Cancel (chạm 2 lần để xác nhận). Kêu loa khi in xong. |
| 4 — Settings | WiFi/IP, phiên bản, độ sáng màn hình, test loa, Check OTA, Reboot. |

## Phần cứng

- JC2432W328 (bản thường, cảm ứng điện trở XPT2046, backlight GPIO 21, loa GPIO 26). Nếu là JC2432W328**C** (cảm ứng điện dung) xem mục "Biến thể C" dưới.
- ESP32-WROOM-32, màn 2.8" 240×320 ILI9341, xoay ngang 320×240.
- Loa 2W 8Ω cắm vào cổng SPEAK trên board.
- Nguồn USB-C 5V.

## Cài đặt nhanh

```bash
# 1. Cài PlatformIO (VS Code extension, hoặc: pip install platformio)
# 2. Lấy code
git clone https://github.com/btanh258/DeskBuddy.git
cd DeskBuddy
# 3. Tạo config riêng (KHÔNG commit file này)
cp include/config.h.example include/config.h
#    Mở include/config.h, điền: WiFi, Tuya local key của 4 thiết bị.
#    Cách lấy key nhanh nhất: python tools/gen_config.py devices.json
#    (devices.json là file TinyTuya xuất ra trên máy bạn, không có trong repo)
# 4. Build + nạp lần đầu qua USB
pio run -t upload
pio device monitor   # log 115200
```

Lần đầu bật: CYD phát WiFi `DeskBuddy-Setup`, mở trình duyệt điện thoại, chọn WiFi nhà rồi nhập mật khẩu. Từ lần sau tự nối.

## Bảo mật — đọc kỹ

- `include/config.h` chứa WiFi password + **Tuya local key** (16 ký tự) — file này đã có trong `.gitignore`, **không bao giờ** `git add` nó, không chụp màn hình key, không gửi kèm file zip public.
- Repo public chỉ chứa `config.h.example` (toàn placeholder `YOUR_...`), code, docs.
- Tuya local key lấy bằng TinyTuya trên máy bạn, xem `docs/TUYA.md`. Key đổi khi unpair / reset thiết bị thì cập nhật lại `config.h` rồi nạp lại.
- Thời tiết dùng Open-Meteo, không cần API key. Máy in + đèn đều gọi LAN nội bộ, không qua cloud.

## OTA

- **GitHub OTA (khuyên dùng):** tạo tag `v0.2.0` → GitHub Actions build ra `firmware.bin` → vào Settings > Check OTA trên CYD, hoặc CYD tự kiểm tra khi khởi động. Xem `.github/workflows/release.yml`.
- **Web OTA dự phòng:** mở `http://<ip-cua-cyd>/update` trên cùng mạng, chọn file `firmware.bin` rồi upload.
- Phân vùng flash: 2 slot OTA ~1.9 MB mỗi slot (`partitions.csv`), nên firmware phải build đúng partition này thì OTA mới chạy.

## Biến thể C (JC2432W328C)

Bản C dùng cảm ứng điện dung CST816 (I2C SDA 33 / SCL 32) và backlight GPIO 27, khác bản thường. v0.1.0 mặc định bản thường. Nếu màn của bạn là bản C, mở issue / đổi `platformio.ini` theo hướng dẫn trong `docs/SETUP.md` trước khi build.

## Khắc phục nhanh

| Triệu chứng | Nguyên nhân thường gặp |
|---|---|
| Màn trắng / màu ngược | Sai driver panel theo lô: thử đổi `ILI9341_2_DRIVER` → `ILI9341_DRIVER` trong `platformio.ini`, hoặc thêm `-DTFT_INVERSION_ON=1` |
| Chạm lệch / ngược | Chỉnh 4 số `TOUCH_X_MIN/MAX`, `TOUCH_Y_MIN/MAX` ở đầu `src/ui.cpp` (xem `docs/SETUP.md`) |
| Đèn không đổi trạng thái | Sai local key, sai IP (IP đổi sau khi router reboot — nên đặt IP tĩnh cho 4 thiết bị Tuya trên router), hoặc thiết bị đang ở protocol khác 3.5 |
| Máy in hiện `offline` | Kiểm tra `http://192.168.1.167:7125/printer/info` trên trình duyệt cùng mạng; máy in đổi IP thì sửa `PRINTER_HOST` |
| Layer hiện `-- / --` | Bình thường: file gcode của bạn không có thông tin layer trong `print_stats.info` (mẫu user gửi cũng null) — % tiến độ, thời gian, nhiệt độ vẫn đúng |
| OTA báo `API 404` | Repo chưa có release nào, hoặc `GITHUB_OWNER/REPO` trong `config.h` sai |

## Giấy phép

MIT — xem `LICENSE`.
