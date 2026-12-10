# Thiết lập DeskBuddy

## Phần cứng

Cấu hình mặc định là **JC2432W328C**, ESP32-WROOM-32, flash 4 MB, TFT ST7789, cảm ứng điện dung CST816/CST820 và loa trên GPIO 26.

| Phần cứng | Chân |
| --- | --- |
| TFT HSPI | MOSI 13, MISO 12, SCK 14, CS 15, DC 2 |
| Đèn nền ST7789 | GPIO 27 |
| LED RGB mặt trước | Đỏ GPIO 4, xanh lá GPIO 16, xanh dương GPIO 17 (sáng ở mức thấp) |
| Nút BOOT | GPIO 0, gọi dậy thủ công từ Deep Sleep |
| Cảm ứng I2C | SDA 33, SCL 32, RST 25, địa chỉ 0x15 |
| Cảm ứng XPT2046 dự phòng | CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36 |
| Loa | GPIO 26 |

Nếu board thực tế dùng ILI9341, thay `-DST7789_2_DRIVER=1` bằng `-DILI9341_2_DRIVER=1` trong env `desk-buddy-cyd` và bỏ hai dòng `TFT_WIDTH` / `TFT_HEIGHT`. Firmware chọn đèn nền GPIO 21 cho driver này. Nạp qua USB lần đầu để PlatformIO ghi cả bootloader và bảng phân vùng.

## Thông báo và thời gian sáng màn hình

Khi màn sáng, DeskBuddy đọc cảm ứng mỗi 15 ms. Khi đèn nền tắt nhưng máy còn thức, chu kỳ thử nghiệm là 20 ms. Lần chạm đầu chỉ bật sáng màn hình và khôi phục chu kỳ 15 ms. Trong giấc ngủ sâu, máy dừng đọc cảm ứng.

Khi máy thức, LED mặt trước sáng xanh lá dịu. LED chuyển sang **xanh dương sáng đều** khi có tác vụ chặn ngủ sâu, kể cả ban ngày. Ví dụ, đếm ngược đang chạy, bấm giờ đang chạy, cổng cấu hình Wi-Fi hoặc Web OTA đang mở, firmware đang kiểm tra, cài đặt hay chờ xác nhận, hoặc dịch vụ mạng đang bận xử lý yêu cầu. Cả hai màu dùng PWM 0,5%. Khi có hộp thoại hoặc thông báo ngắn, LED ưu tiên nháy xanh lá (sáng 0,5 giây, tắt 0,5 giây), kể cả khi đèn nền tắt. Đóng thông báo cuối cùng, LED trở về xanh dương nếu vẫn còn tác vụ chặn, hoặc xanh lá nếu đã hết. Trong giấc ngủ sâu, LED đỏ sáng mờ.

Khi DeskBuddy đang chạy, mỗi lời nhắc mới bật đèn nền trong 30 giây, sau đó áp dụng thời gian **Awake**. Với **Awake 10 giây**, nếu không chạm, màn hình tắt ở giây thứ 40. Với **Awake Always**, màn hình tiếp tục sáng. Báo thức và đếm ngược kết thúc dùng trực tiếp thời gian **Awake** như trước.

Tắt đèn nền vẫn giữ thông báo. Nếu có thông báo khác đến, DeskBuddy đưa nó lên trước và tính lại thời gian sáng. Xử lý thông báo trên cùng để trở lại thông báo trước còn hiệu lực. Lời nhắc tắt nguồn máy in tự rút khi điều kiện tắt nguồn không còn thỏa mãn.

Khi màn tối, báo mất Wi-Fi và thông điệp trạng thái thường của máy in không bật đèn nền. Kết quả lệnh im lặng gần nhất sẽ hiện khi màn sáng và các lời nhắc đã đóng. Lỗi in, in xong và lời nhắc tắt nguồn vẫn dùng quy tắc riêng.

## Ngủ sâu

Trên bản CYD ST7789, mở **Settings → Sleep mode** để bật hoặc tắt **Deep sleep** và đặt giờ bắt đầu, kết thúc. Mặc định là 23:00–07:00 theo giờ địa phương. Trong khung giờ đã đặt, DeskBuddy có thể ngủ sâu khi đã hết 30 phút không thao tác, kể cả khi chọn **Awake Always**. Báo thức hoặc đếm ngược vừa reo cũng bắt đầu lại khoảng chờ này. Đồng hồ cần có giờ hợp lệ. DeskBuddy hoãn lần vào ngủ khi có bộ đếm ngược đang chạy hoặc vừa hết giờ chờ báo, stopwatch đang chạy, đang đếm giờ nghỉ mắt/vận động, đang chờ xử lý thuốc hoặc báo thức hoặc khi cổng cấu hình hay cập nhật đang hoạt động. Lời nhắc sinh hoạt đang chờ được lưu lại khi ngủ sâu theo lịch và hiển thị lại khi thức. Các hộp thoại nhắc tắt nguồn máy in, báo lỗi và báo in xong cho phép DeskBuddy ngủ theo lịch khi đủ điều kiện. Đếm ngược chưa bắt đầu hoặc đang tạm dừng giữ số giây còn lại qua giấc ngủ sâu. Lịch ngủ áp dụng cả khi máy in đang in, tạm dừng hoặc mất kết nối.

- Trong phút chuẩn bị trước lời nhắc, màn giữ tối và các lượt tải Trang chủ chờ. Đến giờ nhắc, máy bật màn. Chạm hoặc bấm BOOT trong lúc chuẩn bị để sử dụng ngay. Khi tự thức với cấu hình mạng có sẵn và router chưa sẵn sàng, máy thử nối lại trong nền. Vẫn có thể bấm **Thiết lập Wi-Fi** để mở cổng.
- ESP32 thức trước mốc sớm nhất 60 giây, gồm báo thức Timer, lịch thuốc và giờ nhắc lại liều đã hoãn còn hiệu lực trong ngày. Sau khi bạn tắt báo thức và đèn nền tự tắt, DeskBuddy có thể ngủ tiếp ngay đến báo thức kế tiếp hoặc đến giờ kết thúc đã đặt.
- Nếu không có mốc cần nhắc trong khung giờ, ESP32 thức ở giờ kết thúc. Nhấn **BOOT** khi đang ngủ theo lịch sẽ đánh thức máy để sử dụng. Nếu vẫn trong khung giờ ngủ, máy chờ đủ 30 phút kể từ thao tác cuối trước khi ngủ lại. Quy tắc này cũng áp dụng nếu máy tự thức để báo giờ và bạn tiếp tục sử dụng sau khi đóng lời nhắc.
- Khi màn chỉ tắt đèn nền, bảng âm thanh, tùy chọn ngủ và các bản nháp giờ ngủ, báo thức hoặc uống thuốc vẫn giữ nguyên. Khi đủ 30 phút không thao tác và máy vào được giấc ngủ theo lịch, các bảng đóng và giờ chưa bấm **Lưu** được bỏ.
- Thông báo ngắn vẫn được hiện đủ thời gian sáng và không tính lại 30 phút không thao tác.

Trong Deep Sleep, DeskBuddy tạm dừng Wi‑Fi, các lời nhắc uống nước, vận động, nghỉ mắt và việc theo dõi máy in. Nhấn **BOOT** để gọi dậy thủ công. Cảm ứng vẫn gọi dậy đèn nền trong trạng thái tắt màn hình thông thường. Thời gian thức thực tế phụ thuộc sai số đồng hồ RTC trên board.

Trong **Settings → Sleep mode**, mở **Sleep options** để xem hai lựa chọn. Cả hai dùng được khi đã tắt lịch ngủ sâu.

- **Deep sleep now** (**Ngủ sâu ngay**) dùng được ngoài khung giờ tự động và bỏ qua khoảng chờ 30 phút. Khi đồng hồ đã đồng bộ, thiết bị thức vào giờ kết thúc đã đặt kế tiếp hoặc trước báo thức hay lời nhắc thuốc kế tiếp 60 giây, tùy mốc nào đến trước. Khi chưa đồng bộ, nhấn **BOOT** để thức. Nhấn **BOOT** sau khi ngủ thủ công sẽ bắt đầu một khoảng hoạt động mới ngay cả khi vẫn trong giờ ngủ.
- **Test deep sleep** thử ngủ trong khoảng 60 giây. Nhấn **BOOT** để thức sớm. Sau khi thức, DeskBuddy hiện thông báo **Đã thức sau khi thử ngủ sâu**.

Dừng bộ đếm hoặc stopwatch đang chạy trước khi chọn. Cả **Deep sleep now** và **Test deep sleep** đều chờ tối đa 5 giây để dịch vụ mạng rảnh. Đóng cổng cấu hình Wi‑Fi và hoàn tất cập nhật firmware trước khi thử lại nếu máy báo chưa thể ngủ.

## Ngôn ngữ

Trong **Settings → System → Language**, chọn **English** hoặc **Tiếng Việt** cho màn hình DeskBuddy. Thiết bị lưu lựa chọn để dùng lại sau khi khởi động.

## Mạng và dữ liệu

Ở lần cài đầu, mở **Settings → Wi-Fi** để xem **Setup key**. Kết nối mạng WPA **DeskBuddy-Setup** bằng khóa đó. Khóa được tạo riêng cho mỗi phiên, cổng tự đóng sau 3 phút. Chọn **Cancel setup** trên màn hình DeskBuddy để đóng cổng ngay và thử kết nối lại mạng đã lưu. Dùng mục Wi-Fi của cổng cấu hình để chọn mạng của bạn. Wi-Fi đã lưu được dùng lại khi khởi động.

Để thay đổi tích hợp, chọn **Wi-Fi setup** trên CYD, vào mạng setup rồi chọn **DeskBuddy devices** tại `http://192.168.4.1`. Ô trống giữ giá trị đã lưu. Dùng **Disable** để tạm dừng và giữ cấu hình, hoặc **Clear** để xóa giá trị đang dùng. Nhập IP và khóa cục bộ 16 byte cho Tuya. Chọn **Save and restart** để áp dụng.

Nếu muốn cài sẵn lúc build, sao chép `include/config.h.example` thành `include/config.h`. Khi nội dung cấu hình build không đổi, cài đặt qua portal được giữ sau reboot. Bản tải công khai đọc NVS, gồm dữ liệu chuyển từ bản ghi v1 cũ. Giữ file cấu hình và binary riêng trên máy của bạn. **Home** và **Settings → Wi-Fi** hiện trạng thái khi đang chờ giờ NTP.

## Cập nhật

Từ 2.1.3, Release có `firmware.bin` dùng chung cho USB và Web OTA. Bản cục bộ cũng tạo file này khi đã cấu hình khóa ký. Nạp firmware qua USB một lần nếu mạch đang dùng định dạng cũ hoặc khóa công khai khác. Dùng PlatformIO qua USB để nạp lần đầu, thay bootloader hoặc bảng phân vùng. Bản Wokwi dành cho mô phỏng.

- **Web OTA**. Mở **Settings → Update → Open web OTA**. Trong 5 phút, vào `http://<IP>/update` từ cùng subnet. Đăng nhập Digest bằng tên `deskbuddy` và mã hiện trên CYD, rồi tải `firmware.bin` đã ký bằng khóa mà mạch đang tin cậy và có phiên bản mới hơn. Có thể bấm **Đóng Web OTA** trước khi gửi tệp. Lượt gửi đã được xác thực trong 5 phút được phép hoàn tất sau mốc đó. Trong lúc nhận tệp, nút đóng tạm khóa và thời gian chờ byte kế tiếp là 15 giây. Dùng Web OTA trong mạng quản trị tin cậy vì trình duyệt kết nối qua HTTP.
- **GitHub OTA**. Chọn **Settings → Update → Check update** rồi **Install update**. Firmware kiểm tra chữ ký ECDSA P-256, board, phiên bản, độ dài và SHA-256 trước khi kích hoạt slot mới. Bootloader giữ bản cũ trong lúc bản mới kiểm tra NVS, giao diện và tác vụ nền. [GitHub Releases](https://github.com/btanh258/DeskBuddy/releases)
- Từ **2.2.7**, nếu mất kết nối khi tải, máy thử lại tối đa hai lần. Khi GitHub hỗ trợ tải tiếp, máy yêu cầu phần còn thiếu. Nếu máy chủ gửi lại toàn bộ file, máy ghi lại từ đầu. Trên bản cũ gặp lỗi “Không tải được firmware”, có thể dùng **Mở Web OTA** ở cùng màn hình để cài `firmware.bin` từ bản phát hành.
- Từ **2.2.8**, DeskBuddy ưu tiên tải file đã ký trực tiếp qua `api.github.com`. Đường này dùng cùng máy chủ với bước kiểm tra phiên bản và tránh lỗi xác minh chứng chỉ trên máy chủ chứa release asset. Liên kết tải trên trang Release vẫn dùng được cho Web OTA.
- **Chuyển từ firmware cũ**. Với 1.5.2–2.0.1 đã dùng bảng phân vùng tương thích, trình cập nhật cũ có thể cài binary thô của bản phát hành mới một lần để nhận khóa công khai. Nạp qua USB nếu bootloader cũ thiếu rollback hoặc khi cần đường phục hồi. Bản 1.5.0 cần USB hoặc Web OTA cũ. Khi 1.5.0 có cấu hình riêng chưa lưu lên NVS, hãy build bản mới từ `include/config.h` riêng của board. Xóa toàn bộ flash sẽ xóa cấu hình đã lưu.
- Bản build từ source cần khóa công khai để mở OTA. [Chuẩn bị khóa và ký gói](RUNNER.md)
- Có thể đặt `GITHUB_OWNER` và `GITHUB_REPO` trong `include/config.h` để dùng kho công khai khác. Để trống cả hai giá trị để tắt GitHub OTA.

## Máy lọc không khí Xiaomi

Trong **Devices**, chạm thẻ máy lọc để bật hoặc tắt nguồn, hoặc nhấn giữ để xem dữ liệu của Xiaomi Smart Air Purifier 4 (model `zhimi.airp.mb5`). **On · Auto** nghĩa là máy đang bật ở chế độ tự động. DeskBuddy đọc lại cả trạng thái nguồn lẫn chế độ sau khi gửi lệnh.

Trong **DeskBuddy devices**, chọn **Enable**, nhập IP và token gồm 32 chữ số hex. **Disable** giữ thông tin để bật lại. **Clear** xóa cấu hình máy lọc đang dùng, kể cả khi bản ghi v1 được giữ để phục hồi firmware cũ. Có thể đặt `PURIFIER_NAME` và `PURIFIER_DEVICE_ID` trong cấu hình build riêng, với ID bằng 0 nếu chưa biết. PM2.5 cảm biến trong nhà hiển thị riêng với AQI ngoài trời.

## Google Nest Mini

Đặt DeskBuddy và loa trên cùng mạng LAN có hỗ trợ mDNS. DeskBuddy tự tìm thiết bị có model **Google Nest Mini** qua dịch vụ Google Cast và đọc trạng thái phát trên mạng nội bộ. Nếu tìm thấy nhiều loa cùng model, DeskBuddy chờ đến khi xác định được một loa duy nhất. Ứng dụng phát cần cung cấp trạng thái media qua Cast. Tên bài, nghệ sĩ và lệnh chuyển bài phụ thuộc vào dữ liệu ứng dụng gửi.

Khi màn hình sáng và có phiên nhạc, DeskBuddy nhận sự kiện phát và tạm dừng trực tiếp từ loa. Thiết bị cũng đọc lại trạng thái định kỳ và kết nối lại nếu kênh Cast bị ngắt.
