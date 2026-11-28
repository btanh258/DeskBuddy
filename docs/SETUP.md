# Thiết lập DeskBuddy

## Phần cứng

Cấu hình mặc định là **JC2432W328C**, ESP32-WROOM-32, flash 4 MB, TFT ST7789, cảm ứng điện dung CST816/CST820 và loa trên GPIO 26.

| Phần cứng | Chân |
| --- | --- |
| TFT HSPI | MOSI 13, MISO 12, SCK 14, CS 15, DC 2 |
| Đèn nền ST7789 | GPIO 27 |
| Cảm ứng I2C | SDA 33, SCL 32, RST 25, địa chỉ 0x15 |
| Cảm ứng XPT2046 dự phòng | CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36 |
| Loa | GPIO 26 |

Nếu board thực tế dùng ILI9341, thay `-DST7789_2_DRIVER=1` bằng `-DILI9341_2_DRIVER=1` trong env `desk-buddy-cyd` và bỏ hai dòng `TFT_WIDTH` / `TFT_HEIGHT`. Firmware chọn đèn nền GPIO 21 cho driver này. Nạp qua USB lần đầu để PlatformIO ghi cả bootloader và bảng phân vùng.

## Mạng và dữ liệu

Ở lần cài đầu, kết nối mạng **DeskBuddy-Setup** và dùng trang cấu hình Wi-Fi của thiết bị. Wi-Fi đã lưu được dùng lại khi khởi động. Có thể thêm `WIFI_SSID` và `WIFI_PASS` vào cấu hình riêng trước khi build.

Sao chép `include/config.h.example` thành `include/config.h`. Đặt IP của máy in và thiết bị Tuya theo mạng nhà, thêm khóa Tuya 16 ký tự, rồi build và nạp lại. Giữ file cấu hình riêng và file firmware đã build từ nó trên máy của bạn vì chúng có thể chứa thông tin đăng nhập. Đồng hồ cần NTP để báo thức và lịch thuốc chạy đúng giờ sau khi cấp nguồn.

## Cập nhật

Bản phát hành đi kèm binary CYD dùng cấu hình mẫu. Dùng PlatformIO qua USB nếu nạp lần đầu hoặc cần thay bảng phân vùng. Bản Wokwi dành cho mô phỏng.

- **Web OTA**. Trên thiết bị chọn **Open web OTA** trong Settings. Trong 5 phút, mở `http://<IP>/update` từ cùng mạng LAN, điền người dùng `deskbuddy` và mã đang hiện trên thiết bị, sau đó tải `firmware.bin` của env `desk-buddy-cyd`. Dùng trên mạng LAN tin cậy vì địa chỉ này dùng HTTP.
- **GitHub OTA**. Bản 1.5.0 trở lên mặc định kiểm tra `btanh258/DeskBuddy` khi chọn **Settings → Check update**. Kho và bản phát hành phải công khai để thiết bị tải `firmware.bin` cho CYD. Thiết bị chỉ cài bản có phiên bản cao hơn bản đang chạy. Nếu bản cũ chưa bật GitHub OTA, nạp 1.5.0 qua USB hoặc Web OTA. Firmware được cài sẽ dùng cấu hình đã dùng khi build asset. Nếu cần giữ cấu hình Tuya riêng, build cục bộ và cập nhật qua USB hoặc Web OTA. [GitHub Releases](https://github.com/btanh258/DeskBuddy/releases)
- Có thể đặt `GITHUB_OWNER` và `GITHUB_REPO` trong `include/config.h` để dùng kho công khai khác. Để trống cả hai giá trị để tắt GitHub OTA.
