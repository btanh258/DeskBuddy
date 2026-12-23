# Test DeskBuddy trên Wokwi

Mở thư mục dự án bằng VS Code. Build bằng `pio run -e desk-buddy-wokwi`, sau đó chạy **Wokwi: Start Simulator**. Sau khi thay đổi cấu hình hoặc mã, dừng mô phỏng, build rồi khởi động lại.

Mạch mô phỏng dùng ESP32 DevKit, màn hình ILI9341 có cảm ứng FT6206 qua I2C và còi trên GPIO 26. Bấm trên màn hình để chạm, kéo ngang để vuốt. Trong Settings, nút xoay 180° đổi cả hình và tọa độ chạm. Bản CYD vẫn sử dụng trình điều khiển phần cứng của board.

**Awake** làm tối màn hình mô phỏng khi hết thời gian chờ. Chạm màn hình để hiện lại giao diện. [Wokwi ILI9341](https://docs.wokwi.com/parts/wokwi-ili9341)

| Nút trên sơ đồ | Phím | Hành vi |
| --- | --- | --- |
| Next page | 1 | Chuyển đến trang tiếp theo |
| 5s timer | 2 | Bắt đầu đếm ngược 5 giây và phát chuông khi hết |
| Eye alert | 3 | Xem và nghe thử nhắc nghỉ mắt |
| Alarm, Water, Move | 4–6 | Mở báo thức, nhắc uống nước hoặc nhắc vận động |
| Print done, Print error | 7–8 | Thử hộp thoại máy in bằng dữ liệu mẫu |
| Dialog action | 9 | Bấm nút chính trong hộp thoại |
| Dialog snooze | 0 | Hoãn lời nhắc đang mở nếu có nút Snooze |

Cụm nút test nằm dưới màn hình. Bấm vào sơ đồ để phím tắt nhận focus. Nếu thao tác chuột trên LCD không phản hồi, xem dòng `Touch presses=... swipes=... read_errors=...` trong Wokwi Terminal. Khi `presses` vẫn bằng 0 sau thao tác, phiên mô phỏng chưa đưa điểm chạm tới firmware. Nếu thấy `Touch path dx=0 dy=0` sau một cú kéo ngang, firmware đã nhận chạm nhưng không nhận dịch chuyển. Trong cả hai trường hợp, có thể dùng **Next page** để chuyển trang, **Dialog tap** để bấm nút chính và **Dialog snooze** để hoãn lời nhắc.

## Kết nối thiết bị thật

Bản build cục bộ đọc `include/config.h` cho IP, khóa Tuya, máy in và vị trí thời tiết. Khi file này vắng mặt, firmware dùng cấu hình mẫu. ESP32 mô phỏng kết nối SSID ảo `Wokwi-GUEST`. Để tới địa chỉ LAN, dùng Private IoT Gateway của Wokwi trên máy có đường mạng tới thiết bị. Các lệnh nhấn từ giao diện sẽ tác động đến thiết bị thật tương ứng. [Tài liệu Wokwi về mạng ESP32](https://docs.wokwi.com/guides/esp32-wifi)

Bản ZIP dùng cấu hình mẫu. Build lại trên máy cá nhân để sử dụng khóa riêng. Firmware được build từ cấu hình riêng cũng chứa các khóa ấy.

Trong Wokwi, **Settings → Wi-Fi → Connect Wi-Fi** kết nối lại `Wokwi-GUEST`. Tại **Settings → Update**, **Check update** kiểm tra phiên bản phát hành trên GitHub, còn **Web OTA info** giải thích cập nhật trên CYD. Để cài phiên bản khác trong Wokwi, build lại `desk-buddy-wokwi` rồi khởi động lại mô phỏng.

Đồng hồ vẫn thử đồng bộ NTP. Nếu chưa nhận được giờ, bản Wokwi có thể lấy giờ từ phản hồi Open-Meteo hoặc Moonraker. **Waiting for time** xuất hiện khi cả hai đường lấy giờ đều chưa trả dữ liệu. Trang **Settings → Wi-Fi** hiển thị mạng của mô phỏng và trạng thái đồng hồ.

## Kiểm tra tự động

[Sim test trên GitHub](https://github.com/btanh258/DeskBuddy/actions/workflows/sim-test.yml) dùng `diagram-ci.json`. Bước đầu yêu cầu vẽ đến hàng 239, ít nhất 20 lần gửi dữ liệu màn hình và một ảnh LCD. Bước sau kiểm tra kịch bản hộp thoại đến dòng `Dialog closed 7`. Mỗi log serial phải có đúng một lần khởi động và không có watchdog.

Khi API báo hết phút CI miễn phí, xem **Summary** để biết phần đã bỏ qua và **Artifacts** để tải log. Lần chạy sau sẽ thử lại bình thường. [Cách xử lý hạn mức và chạy lại](RUNNER.md#khi-wokwi-hết-phút-miễn-phí)

Mô phỏng dùng giao diện cơ bản. Kiểm tra BLE, kết nối với điện thoại, loa và OTA của bản GOFA trên [CYD thật](CHECKLIST.md).

Với Wokwi CLI đã thiết lập `WOKWI_CLI_TOKEN`, chạy `wokwi-cli . --diagram-file diagram-ci.json --scenario tools/buttons.test.yaml --timeout 180000`. Kịch bản kiểm tra đổi trang, trạng thái mở và đóng của từng hộp thoại, thời điểm bắt đầu và hoàn tất nhắc nghỉ mắt, cùng hành vi Snooze khi đang đếm giờ vận động. Tín hiệu đọc từ log do UI phát sau khi thực hiện thao tác. [Tài liệu kịch bản Wokwi](https://docs.wokwi.com/wokwi-ci/automation-scenarios)
