# Thiết lập DeskBuddy

[DeskBuddy](../README.md) · [Cập nhật bản đang dùng](#cập-nhật) · [Kết nối GOFA](GOFA.md) · [Điều khiển Nest Mini](#google-nest-mini)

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

## Nạp lần đầu qua USB

Dùng cáp dữ liệu và PlatformIO. Mở thư mục gốc của dự án, kiểm tra đúng loại màn hình rồi chạy các lệnh sau cho CYD có GOFA.

```powershell
pio run -c platformio.gofa.ini -e desk-buddy-gofa-test
pio run -c platformio.gofa.ini -e desk-buddy-gofa-test -t upload
pio device monitor -b 115200
```

PlatformIO nạp bootloader, bảng phân vùng và ứng dụng. `firmware.bin` trong Release chỉ là ứng dụng đã ký. Bản tự biên dịch cần [khóa công khai](RUNNER.md#khóa-ký-ota) tương ứng để nhận OTA. Nếu dùng khóa riêng, các bản cập nhật tiếp theo cần được ký bằng khóa đó.

Kết nối [Wi-Fi](#mạng-và-dữ-liệu), chọn **Settings → Language → Tiếng Việt** và đợi Trang chủ đồng bộ giờ. Bản có GOFA cho phép giữ biểu tượng Trang chủ để vào [HUD](GOFA.md).

## Thông báo và thời gian sáng màn hình

**Cài đặt → Cá nhân hóa** điều chỉnh độ sáng, âm lượng và xoay 180°. Trong **Chế độ ngủ → Giữ sáng**, chọn 5, 10, 15, 30 giây hoặc luôn sáng. Máy mới dùng 30 giây. Máy nâng cấp giữ lựa chọn đã lưu.

Khi dùng giao diện chính, DeskBuddy đọc cảm ứng mỗi 15 ms. Khi hiển thị AOD hoặc khi đèn nền tắt mà máy còn thức, chu kỳ là 20 ms. Lần chạm đầu chỉ bật sáng màn hình và khôi phục chu kỳ 15 ms. Trong giấc ngủ sâu, máy dừng đọc cảm ứng.

Khi máy thức, LED mặt trước sáng xanh lá dịu. LED chuyển sang **xanh dương sáng đều** khi có tác vụ chặn ngủ sâu, kể cả ban ngày. Ví dụ, đếm ngược đang chạy, bấm giờ đang chạy, cổng cấu hình Wi-Fi hoặc Web OTA đang mở, firmware đang kiểm tra, cài đặt hay chờ xác nhận, hoặc dịch vụ mạng đang bận xử lý yêu cầu. Cả hai màu dùng PWM 0,5%. Khi có hộp thoại hoặc thông báo ngắn, LED ưu tiên nháy xanh lá (sáng 0,5 giây, tắt 0,5 giây), kể cả khi đèn nền tắt. Đóng thông báo cuối cùng, LED trở về xanh dương nếu vẫn còn tác vụ chặn, hoặc xanh lá nếu đã hết. Trong giấc ngủ sâu, LED đỏ sáng mờ.

Khi DeskBuddy đang chạy, mỗi lời nhắc mới bật đèn nền trong 30 giây, sau đó áp dụng thời gian **Awake**. Nếu chọn **Giữ sáng 10 giây**, màn hình chuyển sang AOD hoặc tắt ở giây thứ 40 khi không có thao tác. Với **Awake Always**, màn hình tiếp tục sáng. Báo thức và đếm ngược kết thúc dùng trực tiếp thời gian **Awake** như trước.

Tắt đèn nền vẫn giữ thông báo. Nếu có thông báo khác đến, DeskBuddy đưa nó lên trước và tính lại thời gian sáng. Xử lý thông báo trên cùng để trở lại thông báo trước còn hiệu lực. Lời nhắc tắt nguồn máy in tự rút khi điều kiện tắt nguồn không còn thỏa mãn.

Khi màn tối, báo mất Wi-Fi và thông điệp trạng thái thường của máy in không bật đèn nền. Kết quả lệnh im lặng gần nhất sẽ hiện khi màn sáng và các lời nhắc đã đóng. Lỗi in, in xong và lời nhắc tắt nguồn vẫn dùng quy tắc riêng.

## Màn hình chờ AOD

Mở **Cài đặt → Chế độ ngủ → Màn hình chờ**. AOD mặc định **Tắt**. Chọn **1 phút**, **5 phút**, **15 phút** hoặc **Luôn**. Độ sáng AOD điều chỉnh riêng từ 5% đến 100%, mặc định 10%. Thanh trượt ưu tiên các mốc 5% và vẫn cho chọn từng 1%. **Xem thử** dùng dữ liệu hiện có và tự đóng sau 15 giây. Chạm để quay lại sớm.

![Menu ngủ và năm chế độ AOD trên LVGL với dữ liệu mẫu](aod.png)

* Với **Giữ sáng 30 giây** và **AOD 5 phút**, sau 30 giây không thao tác DeskBuddy chuyển sang AOD. Sau 5 phút nữa máy tắt đèn nền và cho ST7789 ngủ. Chạm lần đầu để trở lại đúng trang đang mở. Lời nhắc mới có thể đánh thức màn hình như trước.
* **Giữ sáng → Luôn sáng** bỏ qua AOD. **AOD → Luôn** giữ màn hình chờ cho tới khi có thao tác, thông báo đánh thức hoặc máy vào ngủ sâu. AOD không trì hoãn lịch ngủ và không thay thế HUD khi đang dùng GOFA.
* Trong **Nội dung**, bật hoặc tắt từng loại. Khi nhiều hoạt động trùng nhau, máy ưu tiên đếm ngược đang chạy, phiên in, phiên làm việc rồi nhạc đang phát. Thời gian đếm ngược từ một giờ trở lên hiển thị giờ và phút, dưới một giờ hiển thị phút và giây. Khi rảnh máy hiện giờ, ngày, thời tiết và âm lịch.
* Khi đang in mà mất liên lạc, AOD ẩn tiến độ cũ và báo **Đang kết nối lại**. Sau 15 giây kể từ lần cập nhật hợp lệ cuối cùng, AOD báo **Máy in mất kết nối** cho đến khi có trạng thái mới hoặc xác nhận ổ cắm đã tắt.
* Ngày tháng và số lớn đổi màu theo hoạt động. Đồng hồ dùng màu kem cam, máy in xanh lá, làm việc xanh dương, đếm ngược đỏ và nhạc tím hồng. Dòng hẹn giờ và tên bài hát có màu kem cam. Giờ nhỏ ở góc phải và tên kênh hoặc nghệ sĩ có màu trắng kem.
* Đồng hồ dùng bộ số lớn theo dáng chữ Trang chủ. Dấu hai chấm và vạch ngăn giữa nhiệt độ với âm lịch cùng nằm trên trục giữa màn hình. Thời gian làm việc và lượng nước chỉ cập nhật khi giá trị hiển thị thay đổi. Tiến độ in cập nhật theo dữ liệu máy in, mốc đổi phút còn lại và thời hạn dữ liệu.
* Màn đồng hồ giãn các lần lấy thời tiết thành **30 → 45 → 60 phút** khi đọc thành công. Nếu chưa lấy được dữ liệu mới sau 65 phút, AOD hiện `--`. Trang chủ vẫn kiểm tra mỗi 15 phút và ẩn mẫu từ 45 phút trở lên. AOD không lấy AQI và tạm ngừng lấy thời tiết khi hiện nhạc.
* Nếu bật **Nhạc**, khi Nest Mini rảnh hoặc tạm dừng, khoảng cách giữa các lần kiểm tra trên màn đồng hồ tăng từ **2 → 5 → 30 → 60 phút**. Bài mở từ thiết bị khác có thể xuất hiện chậm gần một giờ hoặc bị bỏ lỡ nếu phát xong giữa hai lần kiểm tra. Khi đã phát hiện nhạc, máy nhận sự kiện từ loa và kiểm tra mỗi 10 giây.
* Khi màn hình trở lại giao diện chính, cả hai lịch giãn được đặt lại. Để kiểm tra nhạc ngay, mở Trang chủ hoặc trang Nhạc.
* Các màn đếm ngược, in và làm việc không yêu cầu dữ liệu Trang chủ. AOD giữ đèn nền và ST7789 hoạt động nên sẽ tốn pin hơn tắt hẳn màn.

## Ngủ sâu

Trên CYD ST7789, mở **Cài đặt → Chế độ ngủ** và dùng công tắc bên phải **Lịch ngủ sâu**. Chạm vào khung giờ bên trái, chọn **Giờ ngủ** hoặc **Giờ thức**, điều chỉnh rồi nhấn **Lưu**. Hai mốc phải khác nhau. Mặc định là 23:00–07:00 theo giờ địa phương. Trong khung giờ đã đặt, DeskBuddy có thể ngủ sâu khi đã hết 30 phút không thao tác, kể cả khi chọn **Awake Always**. Báo thức hoặc đếm ngược vừa reo cũng bắt đầu lại khoảng chờ này. Đồng hồ cần có giờ hợp lệ. DeskBuddy hoãn lần vào ngủ khi có phiên làm việc đang chạy hoặc tạm dừng, bộ đếm ngược đang chạy hoặc vừa hết giờ chờ báo, stopwatch đang chạy, đang đếm giờ nghỉ mắt/vận động, đang chờ xử lý thuốc hoặc báo thức hoặc khi cổng cấu hình hay cập nhật đang hoạt động. Lời nhắc sinh hoạt đang chờ được lưu lại khi ngủ sâu theo lịch và hiển thị lại khi thức. Các hộp thoại nhắc tắt nguồn máy in, báo lỗi và báo in xong cho phép DeskBuddy ngủ theo lịch khi đủ điều kiện. Đếm ngược chưa bắt đầu hoặc đang tạm dừng giữ số giây còn lại qua giấc ngủ sâu. Lịch ngủ áp dụng cả khi máy in đang in, tạm dừng hoặc mất kết nối.

- Trong phút chuẩn bị trước lời nhắc, màn giữ tối và các lượt tải Trang chủ chờ. Đến giờ nhắc, máy bật màn. Chạm hoặc bấm BOOT trong lúc chuẩn bị để sử dụng ngay. Khi tự thức với cấu hình mạng có sẵn và router chưa sẵn sàng, máy thử nối lại trong nền. Vẫn có thể bấm **Thiết lập Wi-Fi** để mở cổng.
- ESP32 thức trước mốc sớm nhất 60 giây, gồm báo thức Timer, lịch thuốc và giờ nhắc lại liều đã hoãn còn hiệu lực trong ngày. Sau khi bạn tắt báo thức và đèn nền tự tắt, DeskBuddy có thể ngủ tiếp ngay đến báo thức kế tiếp hoặc đến giờ kết thúc đã đặt.
- Nếu không có mốc cần nhắc trong khung giờ, ESP32 thức ở giờ kết thúc. Nhấn **BOOT** khi đang ngủ theo lịch sẽ đánh thức máy để sử dụng. Nếu vẫn trong khung giờ ngủ, máy chờ đủ 30 phút kể từ thao tác cuối trước khi ngủ lại. Quy tắc này cũng áp dụng nếu máy tự thức để báo giờ và bạn tiếp tục sử dụng sau khi đóng lời nhắc.
- Khi màn chỉ tắt đèn nền, bảng âm thanh, tùy chọn ngủ và các bản nháp giờ ngủ, báo thức hoặc uống thuốc vẫn giữ nguyên. Khi đủ 30 phút không thao tác và máy vào được giấc ngủ theo lịch, các bảng đóng và giờ chưa bấm **Lưu** được bỏ.
- Thông báo ngắn vẫn được hiện đủ thời gian sáng và không tính lại 30 phút không thao tác.

Trong Deep Sleep, DeskBuddy tạm dừng Wi‑Fi, các lời nhắc uống nước, vận động, nghỉ mắt và việc theo dõi máy in. Nhấn **BOOT** để gọi dậy thủ công. Cảm ứng vẫn gọi dậy đèn nền trong trạng thái tắt màn hình thông thường. Thời gian thức thực tế phụ thuộc sai số đồng hồ RTC trên board.

Hai nút ở cuối **Cài đặt → Chế độ ngủ** yêu cầu xác nhận trước khi cho máy ngủ. Cả hai dùng được khi đã tắt lịch ngủ sâu.

- **Deep sleep now** (**Ngủ sâu ngay**) dùng được ngoài khung giờ tự động và bỏ qua khoảng chờ 30 phút. Khi đồng hồ đã đồng bộ, thiết bị thức vào giờ kết thúc đã đặt kế tiếp hoặc trước báo thức hay lời nhắc thuốc kế tiếp 60 giây, tùy mốc nào đến trước. Khi chưa đồng bộ, nhấn **BOOT** để thức. Nhấn **BOOT** sau khi ngủ thủ công sẽ bắt đầu một khoảng hoạt động mới ngay cả khi vẫn trong giờ ngủ.
- **Test deep sleep** thử ngủ trong khoảng 60 giây. Nhấn **BOOT** để thức sớm. Sau khi thức, DeskBuddy hiện thông báo **Đã thức sau khi thử ngủ sâu**.

Dừng bộ đếm hoặc stopwatch đang chạy trước khi chọn. Cả **Deep sleep now** và **Test deep sleep** đều chờ tối đa 5 giây để dịch vụ mạng rảnh. Đóng cổng cấu hình Wi‑Fi và hoàn tất cập nhật firmware trước khi thử lại nếu máy báo chưa thể ngủ.

## Ngôn ngữ

Trong **Settings → Language**, chọn **English** hoặc **Tiếng Việt** cho màn hình DeskBuddy. Thiết bị lưu lựa chọn để dùng lại sau khi khởi động.

## Mạng và dữ liệu

Ở lần cài đầu, mở **Settings → Wi-Fi** để xem **Setup key**. Kết nối mạng WPA **DeskBuddy-Setup** bằng khóa đó. Khóa được tạo riêng cho mỗi phiên, cổng tự đóng sau 3 phút. Chọn **Cancel setup** trên màn hình DeskBuddy để đóng cổng ngay và thử kết nối lại mạng đã lưu. Dùng mục Wi-Fi của cổng cấu hình để chọn mạng của bạn. Wi-Fi đã lưu được dùng lại khi khởi động.

Để thay đổi tích hợp, chọn **Wi-Fi setup** trên CYD, vào mạng setup rồi chọn **DeskBuddy devices** tại `http://192.168.4.1`. Ô trống giữ giá trị đã lưu. Dùng **Disable** để tạm dừng và giữ cấu hình, hoặc **Clear** để xóa giá trị đang dùng. Nhập IP và khóa cục bộ 16 byte cho Tuya. Chọn **Save and restart** để áp dụng.

Nếu muốn cài sẵn lúc build, sao chép `include/config.h.example` thành `include/config.h`. Khi nội dung cấu hình build không đổi, cài đặt qua portal được giữ sau reboot. Bản tải công khai đọc NVS, gồm dữ liệu chuyển từ bản ghi v1 cũ. Giữ file cấu hình và binary riêng trên máy của bạn. **Home** và **Settings → Wi-Fi** hiện trạng thái khi đang chờ giờ NTP.

## Thời tiết và AQI

Trang chủ dùng Open-Meteo cho dự báo và AQI ngoài trời. Chạm thẻ để xem 24 giờ hoặc 7 ngày. Chọn mô hình dự báo tại **Cài đặt → Thời tiết**. Cấu hình mẫu dùng Tân Phú, Đồng Nai. Để đặt vị trí khi build, sao chép [config.h.example](../include/config.h.example) thành `include/config.h` và chỉnh `WEATHER_LAT`, `WEATHER_LON` và `WEATHER_LOCATION`. Múi giờ dự báo trong **DeskBuddy devices** nhận tên IANA hoặc `auto` theo tọa độ.

Nếu chưa có dữ liệu, thoát HUD, đóng Web OTA và để Trang chủ sáng trong lúc máy tải. Kiểm tra Wi-Fi và giờ hệ thống. Giờ đã đúng chưa đủ để xác nhận tải HTTPS thành công. [Cách đọc kết quả từng kết nối](GOFA.md#chẩn-đoán-qua-wi-fi)

## Cập nhật

Trên bản chính thức, ưu tiên **Cài đặt → Cập nhật → Tìm bản mới → Cài bản mới**. Nếu máy cũ báo không đọc được thông tin phát hành, dùng [firmware.bin từ Latest](https://github.com/btanh258/DeskBuddy/releases/latest/download/firmware.bin) và **Mở Web OTA**. Duy trì nguồn đến khi máy khởi động lại. Phiên bản 2.7.0 xử lý phản hồi GitHub đến thành nhiều đợt.

Từ 2.1.3, Release có `firmware.bin` dùng chung cho USB và Web OTA. Bản cục bộ cũng tạo file này khi đã cấu hình khóa ký. Nạp firmware qua USB một lần nếu mạch đang dùng định dạng cũ hoặc khóa công khai khác. Dùng PlatformIO qua USB để nạp lần đầu, thay bootloader hoặc bảng phân vùng. Bản Wokwi dành cho mô phỏng.

- **Web OTA**. Mở **Settings → Update → Open web OTA**. Trong 5 phút, vào `http://<IP>/update` từ cùng subnet. Đăng nhập Digest bằng tên `deskbuddy` và mã 5 ký tự hiện trên CYD, rồi tải `firmware.bin` đã ký bằng khóa mà mạch đang tin cậy và có phiên bản mới hơn. Có thể bấm **Đóng Web OTA** trước khi gửi tệp. Lượt gửi đã được xác thực trong 5 phút được phép hoàn tất sau mốc đó. Trong lúc nhận tệp, nút đóng tạm khóa và thời gian chờ byte kế tiếp là 15 giây. Dùng Web OTA trong mạng quản trị tin cậy vì trình duyệt kết nối qua HTTP.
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

Khi Trang chủ sáng và có phiên nhạc, DeskBuddy nhận sự kiện phát và tạm dừng trực tiếp từ loa. Thiết bị cũng đọc lại trạng thái định kỳ và kết nối lại nếu kênh Cast bị ngắt.

Chạm tên bài phía trên giờ để phát, tạm dừng, chuyển bài hoặc chỉnh âm lượng. Khi Web OTA mở, DeskBuddy tạm dừng kết nối loa. Chọn **Đóng Web OTA**, trở lại Trang chủ và giữ màn hình sáng để máy tìm lại loa. Nếu tiêu đề vẫn trống, kiểm tra loa đang phát hoặc tạm dừng một phiên Cast và điện thoại không chỉ truyền nhạc qua Bluetooth. [Xem giao diện Nest Mini](nest-mini-preview.png)
