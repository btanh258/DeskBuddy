# GitHub Actions

- **Build** biên dịch env cho CYD và Wokwi.
- **Sim test** dùng `WOKWI_CLI_TOKEN` trong GitHub Actions Secrets để chạy Wokwi CLI, lưu log và chụp màn hình. Kiểm tra log để xác nhận đủ các khối hiển thị phủ 240 hàng.
- **Release** tạo asset `firmware.bin` cho CYD khi repo có tag phiên bản `v*`. Đồng bộ tag với phiên bản trong `include/version.h`.

CI dùng cấu hình mẫu. Cấu hình riêng và firmware chứa khóa hoặc mật khẩu được build cục bộ.
