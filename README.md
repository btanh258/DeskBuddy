# DeskBuddy

DeskBuddy là firmware cho màn hình cảm ứng để bàn **ESP32 CYD JC2432W328C**. Thiết bị hiển thị thời tiết, theo dõi máy in 3D, điều khiển thiết bị Tuya và chạy bộ đếm cùng các lịch nhắc. Giao diện LVGL dùng tiếng Anh và hiển thị ngang ở độ phân giải 320 × 240. Phiên bản mã nguồn hiện tại là **2.1.8**.

![Minh họa sáu trang DeskBuddy 2.0 với dữ liệu mẫu](docs/preview.png)

Ảnh trên minh họa bố cục sáu trang của bản 2.0. Các trạng thái ổ cắm máy in, Timer, sửa lịch, chờ thiết bị, Undo và báo thức của bản 2.1.2 được render trực tiếp từ LVGL. [Xem giao diện 2.1.2](docs/audit-lvgl-2.1.2.png)

## Sáu màn hình

Vuốt ngang trên trang chính hoặc chọn **Menu** để chuyển thẳng tới một trong sáu trang. Dùng **Back** để rời trang chi tiết. Dùng các nút có tên mục để chuyển phần trong **Bedroom options** và **Print details**.

| Màn hình | Chức năng |
| --- | --- |
| **Home** | Giờ NTP, nhiệt độ, thời tiết và mức AQI, ví dụ `AQI 44 • Good`. Chạm thẻ thời tiết để mở **Weather**, xem vị trí, nhiệt độ cảm nhận, khả năng mưa, độ ẩm, gió và tóm tắt dự báo. Chạm **24 hours** hoặc **7 days** để xem chi tiết. Chọn **Temp °C** hoặc **Rain mm** để đổi biểu đồ theo giờ. |
| **Devices** | Chạm một thẻ để bật/tắt hoặc nhấn giữ để mở tùy chọn. **Bedroom** có độ sáng, tông trắng, chế độ cài sẵn và hẹn tắt. **Terrarium** và **Fish Tank** hiển thị trạng thái kết nối. **Plug i7** hiển thị công suất (W) và dòng điện (A). **Purifier** hiển thị PM2.5, chế độ, nhiệt độ, độ ẩm và tuổi thọ lõi lọc khi đã cấu hình máy lọc. |
| **3D Printer** | Trạng thái, tiến độ, lớp in, thời gian còn lại (**Time left**) và **Pause/Resume**. Trong **Details**, chọn **Metrics** để xem nhiệt độ, quạt, trục Z, lượng nhựa và giờ hoàn tất dự kiến. Chọn **Job** để xem tên file, thời gian đã in và công suất. Chọn **Status** để xem trạng thái và thông báo của máy in. **Pause** và **Cancel print** cần chạm xác nhận trong 5 giây. |
| **Work** | Điều khiển phiên làm việc, theo dõi nhắc vận động và uống nước, ghi thêm cốc nước. **Reminders** có hướng dẫn nghỉ mắt 20-20-20. **Medicine** có lịch từ một đến bốn liều mỗi ngày. |
| **Timer** | Các chế độ **Timer**, **Stopwatch** và **Alarms**. Chọn **+ Time** để cộng 10 giây, 1 phút, 5 phút hoặc 10 phút. **Pause / Resume** giữ thời gian còn lại. Sau **Cancel**, nút **Undo** khôi phục bộ đếm trong 5 giây. Báo thức và đếm ngược đến hạn đánh thức màn hình. Hai báo thức lưu trên thiết bị và có thể báo các mốc đã lỡ khi đồng bộ giờ muộn. |
| **Settings** | **Display & sound** có độ sáng, xoay 180°, âm thanh và thời gian tắt đèn nền. **Wi-Fi** có tên mạng, IP và nút cấu hình. **Update** có phiên bản hiện tại, GitHub OTA và Web OTA. |

Trong **Settings → Display & sound**, nút **Awake** chuyển giữa **5s**, **10s**, **15s**, **30s** và **Always**. Khi hết thời gian chờ, đèn nền tắt còn bộ đếm và lời nhắc tiếp tục chạy. Chạm một lần để bật lại đèn nền. Lựa chọn được lưu trên thiết bị.

## Build và nạp lên CYD

Cấu hình mặc định dùng **JC2432W328C**, flash **4 MB**, màn hình **ST7789** và cảm ứng **CST816/CST820**. Dùng VS Code với PlatformIO hoặc PlatformIO Core từ thư mục chứa `platformio.ini`. Các biến thể dùng ILI9341 có hướng dẫn riêng. [Thiết lập phần cứng và sơ đồ chân](docs/SETUP.md)

```powershell
pio run -e desk-buddy-cyd
pio run -e desk-buddy-cyd -t upload
pio device monitor -b 115200
```

Nạp lần đầu qua USB để PlatformIO ghi bootloader và bảng phân vùng. Khi **DeskBuddy-Setup** xuất hiện, dùng khóa đang hiện trên màn hình CYD để vào mạng. Web OTA và GitHub OTA cần bản firmware có khóa công khai và gói cập nhật cùng chữ ký. [Thiết lập Wi-Fi và cập nhật firmware](docs/SETUP.md)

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
- Để phát hành bản mới, dùng tag `vX.Y.Z` khớp với `include/version.h`. Workflow **Release** build từ cấu hình mẫu, ký gói OTA và đính kèm cả gói ký lẫn binary CYD. [Cấu hình khóa phát hành](docs/RUNNER.md)

[Chi tiết GitHub Actions](docs/RUNNER.md)

## Mã nguồn và tài liệu

- `src/main.cpp` điều phối firmware và các dịch vụ mạng. `src/ui.cpp` chứa giao diện LVGL. `src/panel.cpp` xử lý màn hình, cảm ứng và đèn nền.
- `src/data.cpp`, `src/printer.cpp` và `src/tuya.cpp` xử lý dữ liệu thời tiết, máy in và thiết bị Tuya.
- `src/reminders.cpp` và `src/sound.cpp` xử lý lịch nhắc, bộ đếm và âm thanh. `partitions.csv` bố trí hai phân vùng OTA cho flash 4 MB.
- [Kiểm tra trên board thật](docs/CHECKLIST.md) · [Đo hiệu năng](docs/PERFORMANCE.md) · [Giấy phép MIT](LICENSE)
