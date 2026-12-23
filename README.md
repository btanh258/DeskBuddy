# DeskBuddy

DeskBuddy là firmware cho màn hình cảm ứng để bàn **ESP32 CYD JC2432W328C**. Thiết bị hiển thị thời tiết, lịch âm và thông tin nhạc từ Nest Mini, theo dõi máy in 3D, điều khiển thiết bị Tuya và chạy bộ đếm cùng các lịch nhắc. Giao diện LVGL hiển thị ngang ở độ phân giải 320 × 240. Chọn **English** hoặc **Tiếng Việt** trong **Settings → System → Language**. Bản phát hành chính thức là **2.7.0**.

![Giao diện sáng của năm tab và màn hình Hẹn giờ với dữ liệu mẫu](docs/navigation-pages.png)

[Thanh điều hướng ở giao diện sáng và tối](docs/navigation-day-night.png) · [Bản phát hành 2.7.0](https://github.com/btanh258/DeskBuddy/releases/tag/v2.7.0)

## Sáu màn hình

Chạm tab hoặc vuốt ngang theo thứ tự **Thiết bị → Máy in 3D → Trang chủ → Làm việc → Cài đặt**. Chạm số giờ trên **Trang chủ** để mở **Hẹn giờ**. Khi Nest Mini đang phát qua Google Cast, tên bài hát hoặc video hiện phía trên số giờ. Khi tạm dừng, tên bài vẫn hiện cạnh biểu tượng ⏸. Chạm tên ở cả hai trạng thái để mở điều khiển loa. [Xem giao diện Nest Mini](docs/nest-mini-preview.png) Dùng **Back** để rời trang chi tiết. Dùng các nút có tên mục để chuyển phần trong **Bedroom options** và **Print details**.

| Màn hình | Chức năng |
| --- | --- |
| **Home** | Giờ NTP, ngày dương, ngày âm Việt Nam, nhiệt độ, thời tiết và AQI. Chạm thẻ thời tiết để mở **Weather**, xem số liệu hiện tại và dự báo **24 hours** hoặc **7 days**. |
| **Devices** | Chạm một thẻ để bật/tắt hoặc nhấn giữ để mở tùy chọn. **Bedroom** có độ sáng, tông trắng, chế độ cài sẵn và hẹn tắt. **Terrarium** và **Fish Tank** hiển thị trạng thái kết nối. **Plug i7** hiển thị công suất (W) và dòng điện (A). **Purifier** hiển thị PM2.5, chế độ, nhiệt độ, độ ẩm và tuổi thọ lõi lọc khi đã cấu hình máy lọc. |
| **3D Printer** | Trạng thái, tiến độ, lớp in, thời gian còn lại và **Pause/Resume**. **Details** có thông số máy, dữ liệu lệnh in và thông báo. Giao diện ẩn dữ liệu Moonraker hết hạn sau 15 giây và công suất ổ cắm hết hạn sau 20 giây. DeskBuddy nhắc tắt nguồn sau 30 phút rảnh khi máy đã nguội. |
| **Work** | Điều khiển phiên làm việc, theo dõi nhắc vận động và uống nước, ghi thêm cốc nước. **Reminders** có hướng dẫn nghỉ mắt 20-20-20. **Medicine** có lịch từ một đến bốn liều mỗi ngày. |
| **Timer** | Các chế độ **Timer**, **Stopwatch** và **Alarms**. **Stopwatch** hiển thị đến 1/100 giây. Chọn **+ Time** để cộng 10 giây, 1 phút, 5 phút hoặc 10 phút. **Pause / Resume** giữ thời gian còn lại. Sau **Cancel**, nút **Undo** khôi phục bộ đếm trong 5 giây. Báo thức và đếm ngược đến hạn đánh thức màn hình. Hai báo thức lưu trên thiết bị và có thể báo các mốc đã lỡ khi đồng bộ giờ muộn. |
| **Settings** | **Display & sound** có độ sáng, xoay 180°, âm lượng và thời gian tắt đèn nền. **Wi-Fi** có nút mở và hủy cấu hình. **System** có ngôn ngữ, công tắc ngủ sâu và giờ bắt đầu, kết thúc. **Update** cung cấp GitHub OTA và Web OTA. |

Trong **Settings → Sleep mode**, nút **Awake** chuyển giữa **5s**, **10s**, **15s**, **30s** và **Always**. Khi hết thời gian chờ, đèn nền tắt còn bộ đếm và lời nhắc tiếp tục chạy. Chạm một lần để bật lại đèn nền. Máy mới dùng 30 giây. Máy nâng cấp giữ lựa chọn trước đó, kể cả **Always**.

## GOFA HUD

Giữ biểu tượng **Home** để chuyển sang HUD. Máy khởi động lại một lần, tạm dừng Wi-Fi và quảng bá **HUD_DeskBuddy** qua Bluetooth. Đăng ký MAC Bluetooth của bo rồi kết nối từ ứng dụng GOFA khi xe đang đỗ. Bấm **Thoát** để trở về DeskBuddy và nối lại Wi-Fi. Không cần thẻ nhớ.

[Hướng dẫn kết nối và xử lý khi thiếu dữ liệu](docs/GOFA.md) · [Tải demo ngoại tuyến](https://github.com/btanh258/DeskBuddy/releases/download/v2.7.0/gofa-demo.html)

## Build và nạp lên CYD

Cấu hình mặc định dùng **JC2432W328C**, flash **4 MB**, màn hình **ST7789** và cảm ứng **CST816/CST820**. Dùng VS Code với PlatformIO hoặc PlatformIO Core từ thư mục chứa `platformio.ini`. Các biến thể dùng ILI9341 có hướng dẫn riêng. [Thiết lập phần cứng và sơ đồ chân](docs/SETUP.md)

```powershell
pio run -c platformio.gofa.ini -e desk-buddy-gofa-test
pio run -c platformio.gofa.ini -e desk-buddy-gofa-test -t upload
pio device monitor -b 115200
```

Môi trường `desk-buddy-gofa-test` là cấu hình CYD có GOFA dùng cho bản 2.7.0. Cấu hình `desk-buddy-cyd` trong `platformio.ini` vẫn dành cho bản không có HUD. Nạp lần đầu qua USB để PlatformIO ghi bootloader và bảng phân vùng. Khi **DeskBuddy-Setup** xuất hiện, dùng khóa đang hiện trên màn hình CYD để vào mạng. Web OTA và GitHub OTA cần bản firmware có khóa công khai và gói cập nhật cùng chữ ký. [Thiết lập Wi-Fi và cập nhật firmware](docs/SETUP.md)

## Cấu hình thiết bị và dịch vụ

Mở **Settings → Wi-Fi → Wi-Fi setup**, vào mạng **DeskBuddy-Setup** và chọn **DeskBuddy devices** để cấu hình Moonraker, Tuya, máy lọc Xiaomi hoặc múi giờ dự báo. Thiết bị lưu cài đặt và khởi động lại. Có thể dùng `include/config.h` để cài sẵn cấu hình lúc nạp USB. Giữ file riêng và binary tương ứng trên máy cá nhân vì chúng có thể chứa thông tin đăng nhập. [Cấu hình mẫu](include/config.h.example)

| Tích hợp | Cấu hình |
| --- | --- |
| **Thời tiết** | Điều chỉnh `WEATHER_LAT`, `WEATHER_LON` và `WEATHER_LOCATION` trong cấu hình build. Múi giờ dự báo nhận IANA hoặc `auto` theo tọa độ. Giá trị mặc định dùng vị trí Tân Phú, Đồng Nai. |
| **Tuya LAN** | Nhập IP và khóa cục bộ của từng thiết bị trong cổng cấu hình. [Hướng dẫn Tuya](docs/TUYA.md) |
| **Xiaomi Purifier 4** | Chọn Enable và nhập IP, token trong cổng cấu hình. Dùng Disable để tạm dừng hoặc Clear để bỏ cấu hình khỏi thiết bị. [Thiết lập máy lọc](docs/SETUP.md#máy-lọc-không-khí-xiaomi) |
| **Moonraker** | Đặt host và cổng. Dùng HTTPS nếu cần API key, hoặc HTTP trên mạng nội bộ tin cậy. Tắt điện cần hai lần chạm và một lượt kiểm tra mới xác nhận máy rảnh, hai bộ gia nhiệt đã tắt và đầu in cùng bàn đều ≤40°C. Máy in offline sẽ giữ điện. [Hướng dẫn máy in](docs/PRINTER.md) |
| **GitHub OTA** | **Settings → Update → Check update** mặc định kiểm tra `btanh258/DeskBuddy` để tìm gói mới hơn `firmware-config-v1-cyd.signed.bin`. [GitHub Releases](https://github.com/btanh258/DeskBuddy/releases) |

Nếu thiết bị đang chạy 1.5.0, hãy nâng cấp lần đầu qua USB hoặc Web OTA. Thiết bị 1.5.0 có cấu hình riêng cần nạp bản mới build với `include/config.h` của chính thiết bị để lưu cấu hình. [Hướng dẫn nâng cấp](docs/SETUP.md)

## Chạy trên Wokwi

```powershell
pio run -e desk-buddy-wokwi
```

Trong VS Code, chạy **Wokwi: Start Simulator**. Có thể bấm chạm hoặc kéo ngang trên LCD. Các phím **1–9** và **0** thử chuyển trang, đếm ngược 5 giây và các hộp thoại nhắc nhở hoặc máy in. Bản mô phỏng build cục bộ đọc cùng `include/config.h` với CYD. Kết nối với thiết bị thật trong LAN cần Private IoT Gateway. [Sơ đồ, phím tắt và kiểm thử Wokwi](docs/SIMULATOR.md)

## Đưa mã nguồn lên GitHub

- Đưa lên mã nguồn, `include/config.h.example`, `.gitignore`, tài liệu, ảnh xem trước, sơ đồ Wokwi và workflow trong `.github/workflows/`. Kiểm tra danh sách file đã stage trước khi commit. Giữ `include/config.h`, `.pio/`, binary build cục bộ và dữ liệu thiết bị riêng ngoài Git.
- Workflow **Build** biên dịch cả CYD và Wokwi khi push hoặc mở pull request. Workflow **Sim test** tự chạy khi push lên `main` hoặc mở pull request và cần `WOKWI_CLI_TOKEN` trong **GitHub Actions Secrets**.
- Để phát hành bản mới, dùng tag `vX.Y.Z` khớp với `include/version.h`. Workflow **Release** build CYD có GOFA từ cấu hình mẫu, ký gói OTA và đính kèm cả gói ký lẫn binary CYD. [Cấu hình khóa phát hành](docs/RUNNER.md)

[Chi tiết GitHub Actions](docs/RUNNER.md)

## Mã nguồn và tài liệu

- `src/main.cpp` điều phối firmware và các dịch vụ mạng. `src/ui.cpp` chứa giao diện LVGL. `src/panel.cpp` xử lý màn hình, cảm ứng và đèn nền.
- `src/data.cpp`, `src/printer.cpp` và `src/tuya.cpp` xử lý dữ liệu thời tiết, máy in và thiết bị Tuya. `src/lunar_calendar.cpp` đổi ngày âm Việt Nam.
- `src/reminders.cpp` và `src/sound.cpp` xử lý lịch nhắc, bộ đếm và âm thanh. `partitions.csv` bố trí hai phân vùng OTA cho flash 4 MB.
- [Kiểm tra trên board thật](docs/CHECKLIST.md) · [Đo hiệu năng](docs/PERFORMANCE.md) · [Giấy phép MIT](LICENSE)
