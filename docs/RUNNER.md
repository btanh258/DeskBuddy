# GitHub Actions

- **Build** chạy bài kiểm thử chính sách ổ cắm, lịch nhắc, chuyển cấu hình NVS và gói OTA, rồi biên dịch CYD và Wokwi với khóa công khai thử nghiệm.
- **Sim test** dùng `WOKWI_CLI_TOKEN` trong GitHub Actions Secrets để chạy Wokwi CLI, lưu log và chụp màn hình. Kiểm tra log để xác nhận đủ các khối hiển thị phủ 240 hàng.
- **Release** kiểm tra tag khớp với `include/version.h`, nhúng khóa công khai, build CYD và ký gói OTA. Bản phát hành có `firmware.bin` dùng chung cho USB và Web OTA từ 2.1.3. Asset `firmware-config-v1-cyd.signed.bin` duy trì tương thích với trình cập nhật GitHub.
- Gói Wokwi miễn phí giới hạn số phút CI mỗi tháng; khi hết, Sim test rớt ở bước Render first frame với lỗi `Wokwi CI quota exhausted`. Chạy lại khi phút được hồi (cửa sổ 30 ngày) hoặc nâng cấp gói Wokwi.

CI dùng cấu hình mẫu. Cấu hình riêng và firmware chứa khóa hoặc mật khẩu được build cục bộ.

## Khóa ký OTA

Tạo khóa ECDSA P-256 bằng OpenSSL, giữ ngoài kho và sao lưu ở nơi hạn chế truy cập. Trước khi đẩy tag phát hành, đặt secret **DESKBUDDY_OTA_SIGNING_KEY** bằng nội dung PEM của khóa riêng. Dùng cùng khóa cho các bản phát hành liên tiếp để firmware đang chạy xác thực được gói mới. Khi đổi khóa, nạp firmware chứa khóa công khai mới qua USB.

```bash
openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out /path/to/private/deskbuddy-ota-key.pem
export DESKBUDDY_OTA_KEY_FILE=/path/to/private/deskbuddy-ota-key.pem
python tools/firmware_package.py key-header "$DESKBUDDY_OTA_KEY_FILE" include/ota_public_key.local.h
pio run -e desk-buddy-cyd
```

Build CYD tự ký `.pio/build/desk-buddy-cyd/firmware.bin` khi tìm thấy khóa tại `DESKBUDDY_OTA_KEY_FILE`, hoặc `%LOCALAPPDATA%/DeskBuddy/ota-signing.pem` trên Windows và `~/.config/DeskBuddy/ota-signing.pem` trên Linux. Tăng phiên bản trong `include/version.h` trước mỗi lần phát hành OTA. Giữ khóa riêng và bản firmware có cấu hình riêng ngoài bản phát hành công khai. Với GitHub Actions, workflow tạo header khóa công khai từ secret trước khi build, rồi tự xác minh gói trước khi tải lên Releases.
