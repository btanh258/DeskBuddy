# GitHub Actions

- **Build** biên dịch env cho CYD và Wokwi.
- **Sim test** dùng `WOKWI_CLI_TOKEN` trong GitHub Actions Secrets để chạy Wokwi CLI, lưu log và chụp màn hình. Kiểm tra log để xác nhận đủ các khối hiển thị phủ 240 hàng.
- **Release** kiểm tra tag khớp với `include/version.h` rồi đính kèm `firmware-config-v1-cyd.bin` cho CYD. Tệp này dùng được cho cả GitHub OTA giữ cấu hình và Web OTA. Các bản phát hành dùng tên tệp này để firmware cũ yêu cầu `firmware.bin` không tự cài trước bước chuyển cấu hình.
- Gói Wokwi miễn phí giới hạn số phút CI mỗi tháng; khi hết, Sim test rớt ở bước Render first frame với lỗi `Wokwi CI quota exhausted`. Chạy lại khi phút được hồi (cửa sổ 30 ngày) hoặc nâng cấp gói Wokwi.

CI dùng cấu hình mẫu. Cấu hình riêng và firmware chứa khóa hoặc mật khẩu được build cục bộ.
