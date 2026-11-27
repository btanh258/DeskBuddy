# Desk Buddy — ESP32 CYD JC2432W328

Màn hình để bàn chạy độc lập (không cần máy tính chạy kèm): đồng hồ + thời tiết làm trang chính decor, hẹn giờ, đèn Tuya qua LAN, máy in 3D Creality SPARKX i7 qua LAN. Cập nhật qua OTA từ GitHub Releases.

## Trang (vuốt trái / phải)

| Trang | Nội dung |
|---|---|
| 0 — Home | Nhiệt độ lớn, điều kiện tiếng Anh, thẻ AQI, cảm giác như / % mưa / ẩm / gió, thẻ dự báo 24h (cột nhiệt độ hổ phách–xanh lá hoặc lượng mưa mm, bấm pill để đổi), dải 7 ngày. Kiểu giao diện "warm weather" theo ảnh mẫu (xem `docs/HOME_STYLE.md`). |
| 1 — Timer | Đếm ngược (preset 5/10/15/30/60 phút, vòng arc), đồng hồ bấm giờ, 2 báo thức (chạm giờ +10 phút, gạt công tắc bật/tắt, lưu NVS, kêu loa khi tới giờ). |
| 2 — Lights | Bóng Light Bedroom: bật/tắt, độ sáng, ấm–lạnh, màu preset. Công tắc Terrarium, Fish Tank. Ổ cắm Plug Sparkx i7 + công suất / điện áp tức thời. |
| 3 — Printer | SPARKX i7 qua Moonraker: trạng thái, tên file, % tiến độ, layer, thời gian đã in / còn lại, nhiệt độ đầu in + bàn, quạt, Z, filament đã dùng, công suất ổ cắm. Nút Pause/Resume, Cancel (chạm 2 lần để xác nhận). Kêu loa khi in xong. |
| 4 — Settings | WiFi/IP, phiên bản, độ sáng màn hình, test loa, Check OTA, Reboot. |
| 5 — Work | Phiên làm việc (Start/Stop/Pause), nhắc uống nước 1 cốc/giờ, vận động 5 phút mỗi 30 phút ngồi, nhắc mắt 20-20-20, menu nhắc uống thuốc 1–4 lần/ngày. Xem `docs/WORK.md`. |

## Phần cứng

- JC2432W328**C** (mặc định từ v0.1.1): màn ST7789 240×320, cảm ứng điện dung CST816/CST820 (I2C SDA 33 / SCL 32 / RST 25, địa chỉ 0x15), backlight GPIO 27, loa GPIO 26. Firmware tự nhận diện cảm ứng lúc khởi động — bản thường (XPT2046 điện trở) vẫn chạy nhờ fallback. Xem mục "Biến thể" dưới.
- ESP32-WROOM-32, màn 2.8" 240×320, xoay ngang 320×240.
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

## Test không cần board thật (Wokwi)

Chưa có board vẫn xem được giao diện: `docs/SIMULATOR.md`.
Build bản mô phỏng rồi chạy trong Wokwi (màn ILI9341, WiFi ảo
`Wokwi-GUEST`). **Lưu ý: cảm ứng không hoạt động trong mô phỏng**
(part Wokwi không mô phỏng chip cảm ứng — chỉ xem giao diện, không
bấm/vuốt được; cảm ứng chỉ test được trên board thật).

```bash
pio run -e desk-buddy-wokwi
```

rồi F1 → `Wokwi: Start Simulator`.

## Bảo mật — đọc kỹ

- `include/config.h` chứa WiFi password + **Tuya local key** (16 ký tự) — file này đã có trong `.gitignore`, **không bao giờ** `git add` nó, không chụp màn hình key, không gửi kèm file zip public.
- Repo private chỉ chứa `config.h.example` (toàn placeholder `YOUR_...`), code, docs.
- Tuya local key lấy bằng TinyTuya trên máy bạn, xem `docs/TUYA.md`. Key đổi khi unpair / reset thiết bị thì cập nhật lại `config.h` rồi nạp lại.
- Thời tiết dùng Open-Meteo, không cần API key. Máy in + đèn đều gọi LAN nội bộ, không qua cloud.

## OTA

- **GitHub OTA (khuyên dùng):** tạo tag `vX.Y.Z` → GitHub Actions build ra `firmware.bin` → vào Settings > Check OTA trên CYD, hoặc CYD tự kiểm tra khi khởi động. Xem `.github/workflows/release.yml`.
- **Web OTA dự phòng:** mở `http://<ip-cua-cyd>/update` trên cùng mạng, chọn file `firmware.bin` rồi upload.
- Phân vùng flash: 2 slot OTA ~1.9 MB mỗi slot (`partitions.csv`), nên firmware phải build đúng partition này thì OTA mới chạy.

## Biến thể (bản thường / bản C)

Từ v0.1.1 mặc định là bản **C**: màn ST7789, cảm ứng điện dung CST816 (I2C SDA 33 / SCL 32 / RST 25, địa chỉ 0x15), backlight GPIO 27. Lúc khởi động firmware dò chip CST816 trước; nếu không có chip trả lời thì tự dùng XPT2046 điện trở, nên bản thường vẫn chạy được mà không cần đổi gì. Nếu màn hiện màu ngược (như phim âm bản) thì panel của bạn là ILI9341: đổi `ST7789_2_DRIVER` → `ILI9341_2_DRIVER` trong `platformio.ini` và `PIN_BACKLIGHT` 27 → 21 trong `config.h`.

## Khắc phục nhanh

| Triệu chứng | Nguyên nhân thường gặp |
|---|---|
| Màn trắng / màu ngược | Sai driver panel theo lô: v0.1.1 mặc định `ST7789_2_DRIVER`; nếu panel là ILI9341 thì đổi sang `ILI9341_2_DRIVER` trong `platformio.ini` (kèm `PIN_BACKLIGHT` 27 → 21), hoặc thử thêm `-DTFT_INVERSION_ON=1` |
| Chạm lệch / ngược | Bản điện dung không cần calibration: nếu chạm ngược trục, đổi 2 dòng map trong `cst816Read()` ở `src/ui.cpp` (`sx = y` / `sy = 239 - x`). Bản điện trở: chỉnh 4 số `TOUCH_X_MIN/MAX`, `TOUCH_Y_MIN/MAX` ở đầu `src/ui.cpp` (xem `docs/SETUP.md`) |
| Đèn không đổi trạng thái | Sai local key, sai IP (IP đổi sau khi router reboot — nên đặt IP tĩnh cho 4 thiết bị Tuya trên router), hoặc thiết bị đang ở protocol khác 3.5 |
| Máy in hiện `offline` | Kiểm tra `http://192.168.1.167:7125/printer/info` trên trình duyệt cùng mạng; máy in đổi IP thì sửa `PRINTER_HOST` |
| Layer hiện `-- / --` | Bình thường: file gcode của bạn không có thông tin layer trong `print_stats.info` (mẫu user gửi cũng null) — % tiến độ, thời gian, nhiệt độ vẫn đúng |
| OTA báo `API 404` | Repo chưa có release nào, hoặc `GITHUB_OWNER/REPO` trong `config.h` sai |

## Giấy phép

MIT — xem `LICENSE`.
