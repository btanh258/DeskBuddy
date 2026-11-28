# GitHub Actions

- **Build** biên dịch env cho CYD và Wokwi.
- **Sim test** dùng `WOKWI_CLI_TOKEN` trong GitHub Actions Secrets để chạy Wokwi CLI, lưu log và chụp màn hình. Kiểm tra log để xác nhận đủ các khối hiển thị phủ 240 hàng.
- **Release** kiểm tra tag khớp với `include/version.h` và tạo hai tệp CYD giống nhau. `firmware.bin` dùng cho nạp thủ công và các bản cũ. `firmware-config-v1-cyd.bin` dành cho GitHub OTA hỗ trợ đọc cấu hình v1 đã lưu trên thiết bị.

CI dùng cấu hình mẫu. Cấu hình riêng và firmware chứa khóa hoặc mật khẩu được build cục bộ.
