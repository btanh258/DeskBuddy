# DeskBuddy

**Màn hình thông minh cho bàn làm việc, kiêm HUD Bluetooth cho ứng dụng GOFA.** DeskBuddy chạy trên ESP32 CYD JC2432W328C, dùng màn hình cảm ứng 320 × 240 và giao diện LVGL bằng tiếng Việt hoặc tiếng Anh. Không cần thẻ nhớ.

[**Tải DeskBuddy 2.8.3**](https://github.com/btanh258/DeskBuddy/releases/latest) · [Cài đặt lần đầu](docs/SETUP.md#nạp-lần-đầu-qua-usb) · [Cập nhật OTA](docs/SETUP.md#cập-nhật) · [Kết nối GOFA](docs/GOFA.md) · [Giấy phép MIT](LICENSE)

![Năm tab của DeskBuddy và màn hình Hẹn giờ với dữ liệu minh họa](docs/navigation-pages.png)

## Bắt đầu

| Thiết bị của bạn | Cách thực hiện |
| --- | --- |
| Đang dùng bản chính thức có OTA | Mở **Cài đặt → Cập nhật → Tìm bản mới → Cài bản mới**. Giữ nguồn ổn định cho đến khi máy khởi động lại. |
| Không đọc được bản phát hành, nhất là trên 2.6.5 | Tải [firmware.bin](https://github.com/btanh258/DeskBuddy/releases/latest/download/firmware.bin), chọn **Mở Web OTA** và truy cập địa chỉ trên CYD từ cùng mạng. Dùng tên `deskbuddy` và mã trên màn hình trong 5 phút. |
| Bo mới hoặc tự build | Kiểm tra đúng **ESP32 4 MB, ST7789, CST816/CST820**. [Nạp lần đầu bằng PlatformIO qua USB](docs/SETUP.md#nạp-lần-đầu-qua-usb) để ghi cả bootloader và bảng phân vùng. File OTA chỉ chứa ứng dụng đã ký. |

Khi máy mở mạng **DeskBuddy-Setup**, dùng khóa trên màn hình để kết nối. Chọn mạng Wi-Fi trong cổng cấu hình. Đổi ngôn ngữ tại **Settings → Language → Tiếng Việt**. Để thêm thiết bị sau này, mở **Cài đặt → Wi-Fi**, bật cấu hình Wi-Fi rồi chọn **DeskBuddy devices** trong cổng kết nối. [Chi tiết mạng và dữ liệu](docs/SETUP.md#mạng-và-dữ-liệu)

## Màn hình chờ AOD

Trong **Cài đặt → Chế độ ngủ → Màn hình chờ**, chọn thời lượng và độ sáng riêng. Khi rảnh, DeskBuddy hiển thị đồng hồ lớn, thời tiết và âm lịch. Trong lúc sử dụng, màn hình có thể hiện tiến độ in, giờ làm việc, thời gian đếm ngược hoặc bài nhạc đang phát. Chạm một lần để trở lại trang trước. [Cách cài đặt và thứ tự ưu tiên](docs/SETUP.md#màn-hình-chờ-aod)

![Cài đặt ngủ và AOD trên màn hình 320 × 240 với dữ liệu mẫu](docs/aod.png)

## Dùng tại bàn

Vuốt ngang hoặc chạm một trong năm biểu tượng ở cạnh dưới. **Chạm số giờ** để mở Hẹn giờ. **Giữ biểu tượng Trang chủ** để chuyển sang GOFA.

| Tab | Thao tác thường dùng |
| --- | --- |
| **Thiết bị** | Chạm để bật/tắt, giữ để xem tùy chọn. Điều chỉnh độ sáng, tông trắng và hẹn tắt đèn. Xem công suất ổ cắm, PM2.5 trong nhà và tuổi thọ lõi lọc. [Tuya LAN](docs/TUYA.md) · [Xiaomi Purifier 4](docs/SETUP.md#máy-lọc-không-khí-xiaomi) |
| **Máy in 3D** | Theo dõi tiến độ, lớp in, nhiệt độ và thời gian còn lại qua Klipper/Moonraker. Tạm dừng hoặc tiếp tục in. DeskBuddy kiểm tra lại trạng thái và nhiệt độ trước khi cho tắt ổ cắm i7. [Điều khiển máy in](docs/PRINTER.md) |
| **Trang chủ** | Xem giờ NTP, ngày dương, âm lịch Việt Nam, thời tiết và AQI ngoài trời. Chạm thẻ thời tiết để xem dự báo 24 giờ hoặc 7 ngày. Chạm tên bài phía trên đồng hồ để [điều khiển Nest Mini](docs/SETUP.md#google-nest-mini). |
| **Làm việc** | Bắt đầu phiên làm việc, ghi số cốc nước, đặt nhắc vận động, nghỉ mắt 20-20-20 và lịch uống thuốc từ một đến bốn liều mỗi ngày. [Lịch nhắc](docs/WORK.md) |
| **Cài đặt** | Cá nhân hóa độ sáng, âm thanh, chiều màn hình và giao diện. Chọn ngôn ngữ, mô hình dự báo, lịch ngủ sâu, Wi-Fi và cập nhật. [Chế độ ngủ](docs/SETUP.md#ngủ-sâu) |

**Hẹn giờ** có đếm ngược, bấm giờ đến 1/100 giây và hai báo thức. Có thể cộng nhanh 10 giây, 1, 5 hoặc 10 phút, tạm dừng hoặc hoàn tác trong 5 giây sau khi hủy. Khi đèn nền tắt, bộ đếm vẫn chạy. Chạm một lần để bật sáng màn hình.

[Trang chủ sáng và tối](docs/navigation-day-night.png) · [Điều khiển nhạc](docs/nest-mini-preview.png) · [Chi tiết máy in](docs/printer-details-preview.png) · [Cách giao diện hoạt động](docs/HOME_STYLE.md)

## GOFA HUD

![GOFA chờ kết nối và dẫn đường với hai giao diện sáng và tối, dữ liệu minh họa](docs/gofa-themes.png)

GOFA dùng chung giao diện với Trang chủ. Tại **Cài đặt → Cá nhân hóa**, chọn **Giao diện sáng**, **Giao diện tối** hoặc **Giao diện tự động**. Bản 2.7.2 tăng cỡ chữ phụ và tự chia chiều rộng giữa biển báo và khoảng cách. Khi máy khởi động lại để vào HUD, màn hình có thể đảo màu thoáng qua.

1. Khi xe đang đỗ, giữ **Trang chủ**. Máy khởi động lại một lần, tạm dừng Wi-Fi và bật Bluetooth LE.
2. Đăng ký **Bluetooth MAC** hiện trên HUD với GOFA. Sau khi được duyệt, chọn **HUD_DeskBuddy** trong ứng dụng trên điện thoại.
3. Khi có dữ liệu, HUD hiện tốc độ, giới hạn, chỉ đường và tối đa hai cảnh báo phía trước. Nếu bật âm thanh, mẫu B lặp mỗi 400 ms ở mức tối đa khi vượt giới hạn và dừng khi tốc độ trở về mức cho phép.
4. Bấm **Thoát** để về Trang chủ và kết nối lại Wi-Fi.

**Chờ tốc độ** nghĩa là Bluetooth vẫn kết nối nhưng chưa có tốc độ mới. HUD tự hiện lại khi dữ liệu trở về. Khi mất Bluetooth, HUD tự phát tín hiệu để điện thoại tìm lại. Việc nối lại do ứng dụng quyết định. HUD còn thử nghiệm, hãy đối chiếu với đồng hồ xe và biển báo thực tế.

[Ghép nối và xử lý sự cố](docs/GOFA.md) · [Tải demo HTML ngoại tuyến](https://github.com/btanh258/DeskBuddy/releases/download/v2.8.3/gofa-demo.html) · [Nghe mẫu cảnh báo](docs/gofa-alert-B-rapid.wav)

## Phát triển và kiểm thử

Dùng PlatformIO Core hoặc VS Code với PlatformIO. Chạy lệnh từ thư mục gốc của dự án.

| Mục tiêu | Lệnh build |
| --- | --- |
| CYD với GOFA, cấu hình dùng cho bản 2.8.3 | `pio run -c platformio.gofa.ini -e desk-buddy-gofa-test` |
| CYD cơ bản, không kèm HUD | `pio run -e desk-buddy-cyd` |
| Mô phỏng giao diện trong Wokwi | `pio run -e desk-buddy-wokwi` |

Bản build cục bộ cần khóa công khai tương ứng để xác thực OTA. Dùng [cấu hình mẫu](include/config.h.example) nếu cần đặt vị trí thời tiết hoặc thông tin tích hợp khi build. Giữ `include/config.h`, khóa riêng và firmware chứa dữ liệu cá nhân ngoài Git.

**Build** kiểm tra mã và biên dịch CYD cơ bản cùng Wokwi. **Sim test** kiểm tra hiển thị, hộp thoại và khởi động lại. Nếu Wokwi báo hết phút CI miễn phí, phần tổng kết ghi rõ những bước đã bỏ qua. **Release** build riêng bản CYD có GOFA, kiểm tra dung lượng, ký và xác minh gói OTA.

[Hướng dẫn Wokwi](docs/SIMULATOR.md) · [GitHub Actions và ký OTA](docs/RUNNER.md) · [Kiểm tra trên bo thật](docs/CHECKLIST.md) · [Đo hiệu năng](docs/PERFORMANCE.md) · [Lịch sử phát hành](https://github.com/btanh258/DeskBuddy/releases)
