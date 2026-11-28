# GitHub Actions

- **Build** biên dịch env cho CYD và Wokwi.
- **Sim test** dùng `WOKWI_CLI_TOKEN` trong GitHub Actions Secrets để chạy Wokwi CLI, lưu log và chụp màn hình. Kiểm tra log để xác nhận đủ các khối hiển thị phủ 240 hàng.
- **Release** kiểm tra tag khớp với `include/version.h` rồi đính kèm `firmware-config-v1-cyd.bin` cho CYD. Tệp này dùng được cho cả GitHub OTA giữ cấu hình và Web OTA. Bản phát hành 1.5.2 dùng tên tệp này để firmware cũ yêu cầu `firmware.bin` không tự cài trước bước chuyển cấu hình.

CI dùng cấu hình mẫu. Cấu hình riêng và firmware chứa khóa hoặc mật khẩu được build cục bộ.
