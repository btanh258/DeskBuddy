# DeskBuddy

DeskBuddy là firmware cho màn hình cảm ứng để bàn **ESP32 CYD JC2432W328C**. Thiết bị hiển thị thời tiết, theo dõi máy in 3D, điều khiển thiết bị Tuya và chạy bộ đếm cùng các lịch nhắc. Giao diện LVGL dùng tiếng Anh và hiển thị ngang ở độ phân giải 320 × 240. Phiên bản mã nguồn hiện tại là **1.5.2**.

![Sáu màn hình DeskBuddy với dữ liệu mẫu](docs/preview.png)

## Sáu màn hình

Vuốt ngang để chuyển trang theo thứ tự dưới đây.

| Màn hình | Chức năng |
| --- | --- |
| **Home** | Giờ NTP, thời tiết Open-Meteo, ô màu `AQI 44`, dự báo 24 giờ và 7 ngày. Chạm **Temp °C** hoặc **Rain mm** để đổi dữ liệu biểu đồ. |
| **Lights** | Điều khiển đèn Bedroom, công tắc Terrarium và Fish Tank, cùng ổ cắm **Plug i7** qua LAN. Ổ cắm hiển thị công suất và điện năng ước tính trong ngày. |
| **Printer** | Theo dõi trạng thái, tiến độ, lớp in, nhiệt độ, quạt, nhựa và giờ hoàn tất dự kiến qua Moonraker. **Pause** và **Cancel** cần chạm xác nhận trong 5 giây. |
| **Work** | Theo dõi phiên làm việc, nhắc nghỉ mắt, vận động, uống nước và lịch thuốc từ 1 đến 4 lần mỗi ngày. |
| **Timer** | Đếm ngược, bấm giờ và hai báo thức lưu trên thiết bị. Nếu đồng bộ giờ muộn, thiết bị báo các mốc đã lỡ trong ngày. |
| **Settings** | Cấu hình Wi-Fi, độ sáng, xoay màn hình 180°, bật/tắt âm thanh và cập nhật firmware. |

Trong **Settings**, nút **Awake** chuyển giữa **5s**, **10s**, **15s**, **30s** và **Always**. Khi hết thời gian chờ, đèn nền tắt còn bộ đếm và lời nhắc tiếp tục chạy. Chạm một lần để bật lại đèn nền. Lựa chọn được lưu trên thiết bị.

## Build và nạp lên CYD

Cấu hình mặc định dùng **JC2432W328C**, flash **4 MB**, màn hình **ST7789** và cảm ứng **CST816/CST820**. Dùng VS Code với PlatformIO hoặc PlatformIO Core từ thư mục chứa `platformio.ini`. Các biến thể dùng ILI9341 có hướng dẫn riêng. [Thiết lập phần cứng và sơ đồ chân](docs/SETUP.md)

```powershell
pio run -e desk-buddy-cyd
pio run -e desk-buddy-cyd -t upload
pio device monitor -b 115200
```

Nạp lần đầu qua USB để PlatformIO ghi bootloader và bảng phân vùng. Kết nối mạng **DeskBuddy-Setup** khi thiết bị mở trang cấu hình Wi-Fi. Sau lần nạp đầu, có thể cập nhật qua Web OTA hoặc GitHub OTA. [Thiết lập Wi-Fi và cập nhật firmware](docs/SETUP.md)

## Cấu hình thiết bị và dịch vụ

Sao chép `include/config.h.example` thành `include/config.h` khi cần cấu hình riêng. Bản build có file riêng lưu các thiết lập lên ESP32 khi khởi động. Bản GitHub tương thích đọc cấu hình đã lưu và dùng cấu hình mẫu khi thiết bị chưa có bản lưu. Giữ `include/config.h` và firmware tạo từ file đó trên máy cá nhân vì binary có thể chứa thông tin đăng nhập. [Cấu hình mẫu](include/config.h.example)

| Tích hợp | Cấu hình |
| --- | --- |
| **Thời tiết** | Điều chỉnh `WEATHER_LAT`, `WEATHER_LON`, `WEATHER_LOCATION` và `WEATHER_TZ`. Giá trị mặc định dùng vị trí Tân Phú, Đồng Nai. |
| **Tuya LAN** | Đặt địa chỉ IP và khóa cục bộ của từng thiết bị. [Hướng dẫn Tuya](docs/TUYA.md) |
| **Moonraker** | Đặt `PRINTER_HOST` và `PRINTER_PORT`. DeskBuddy cần truy cập được API máy in qua LAN. [Hướng dẫn máy in](docs/PRINTER.md) |
| **GitHub OTA** | **Settings → Check update** mặc định kiểm tra bản phát hành mới nhất tại `btanh258/DeskBuddy`. Thiết bị cần truy cập được kho và bản phát hành công khai có tệp `firmware-config-v1-cyd.bin` cho CYD. [GitHub Releases](https://github.com/btanh258/DeskBuddy/releases) |

Nếu thiết bị đang chạy 1.5.0, hãy nâng cấp lần đầu qua USB hoặc Web OTA. Thiết bị có cấu hình riêng cần nạp bản 1.5.2 build với `include/config.h` của chính thiết bị. [Hướng dẫn nâng cấp](docs/SETUP.md)

## Chạy trên Wokwi

```powershell
pio run -e desk-buddy-wokwi
```

Trong VS Code, chạy **Wokwi: Start Simulator**. Có thể bấm chạm hoặc kéo ngang trên LCD. Các phím **1–9** và **0** thử chuyển trang, đếm ngược 5 giây và các hộp thoại nhắc nhở hoặc máy in. Bản mô phỏng build cục bộ đọc cùng `include/config.h` với CYD. Kết nối với thiết bị thật trong LAN cần Private IoT Gateway. [Sơ đồ, phím tắt và kiểm thử Wokwi](docs/SIMULATOR.md)

## Đưa mã nguồn lên GitHub

- Đưa lên mã nguồn, `include/config.h.example`, `.gitignore`, tài liệu, ảnh xem trước, sơ đồ Wokwi và workflow trong `.github/workflows/`. Kiểm tra danh sách file đã stage trước khi commit. Giữ `include/config.h`, `.pio/`, binary build cục bộ và dữ liệu thiết bị riêng ngoài Git.
- Workflow **Build** biên dịch cả CYD và Wokwi khi push hoặc mở pull request. Workflow **Sim test** tự chạy khi push lên `main` hoặc mở pull request và cần `WOKWI_CLI_TOKEN` trong **GitHub Actions Secrets**.
- Để phát hành bản mới, dùng tag `vX.Y.Z` khớp với `include/version.h` (ví dụ `v1.5.2`). Workflow **Release** build từ cấu hình mẫu và đính kèm `firmware-config-v1-cyd.bin` cho GitHub OTA và Web OTA.

[Chi tiết GitHub Actions](docs/RUNNER.md)

## Mã nguồn và tài liệu

- `src/main.cpp` điều phối firmware và các dịch vụ mạng. `src/ui.cpp` chứa giao diện LVGL. `src/panel.cpp` xử lý màn hình, cảm ứng và đèn nền.
- `src/data.cpp`, `src/printer.cpp`, `src/tuya.cpp` và `src/energy.cpp` xử lý dữ liệu thời tiết, máy in, thiết bị Tuya và điện năng.
- `src/reminders.cpp` và `src/sound.cpp` xử lý lịch nhắc, bộ đếm và âm thanh. `partitions.csv` bố trí hai phân vùng OTA cho flash 4 MB.
- [Kiểm tra trên board thật](docs/CHECKLIST.md) · [Đo hiệu năng](docs/PERFORMANCE.md) · [Giấy phép MIT](LICENSE)
