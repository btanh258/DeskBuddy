# GitHub Actions và phát hành OTA

[DeskBuddy](../README.md) · [Theo dõi các lần chạy](https://github.com/btanh258/DeskBuddy/actions) · [Bản phát hành mới nhất](https://github.com/btanh258/DeskBuddy/releases/latest)

| Workflow | Khi chạy | Kết quả |
| --- | --- | --- |
| [Build](../.github/workflows/build.yml) | Push hoặc pull request | Kiểm thử Python và C++ trên máy chủ, build CYD cơ bản và Wokwi với khóa thử nghiệm. Báo dung lượng OTA của CYD cơ bản và mức thay đổi khi có bản để so sánh. |
| [Sim test](../.github/workflows/sim-test.yml) | Push lên `main`, pull request hoặc chạy thủ công | Build Wokwi, kiểm tra logic xử lý kết quả, chạy mô phỏng LCD và hộp thoại, lưu log và ảnh nếu có. |
| [GOFA preview](../.github/workflows/gofa-preview.yml) | Tag `gofa-vX.Y.Z` | Kiểm thử, build và ký bản dùng thử. Gói `gofa-cyd` được lưu trong Actions 7 ngày. Kênh Latest giữ nguyên. |
| [Release](../.github/workflows/release.yml) | Tag `vX.Y.Z` | Xác nhận phiên bản, kiểm tra âm báo HUD và OTA, build CYD với GOFA, ký, xác minh và công bố bản Latest. |

## Khi Wokwi hết phút miễn phí

Đặt `WOKWI_CLI_TOKEN` trong **Settings → Secrets and variables → Actions**. Mỗi lần chạy mới đều thử Wokwi. Khi API từ chối vì hết phút CI miễn phí trong tháng trước khi có dữ liệu serial, [script chạy mô phỏng](../tools/wokwi_ci.sh) ghi **Skipped** vào **Summary** và giữ log CLI trong **Artifacts**.

- Nếu bị từ chối ngay từ đầu, workflow bỏ qua mô phỏng hộp thoại và bước kiểm tra reset.
- Nếu hết phút ở bước hộp thoại, workflow vẫn kiểm tra reset trong log hiển thị đã thu được.
- Trạng thái xanh khi hết phút chỉ xác nhận các bước thực sự đã chạy. Lỗi build, token không hợp lệ, thiếu ảnh, thiếu xác nhận cuối của kịch bản hoặc watchdog vẫn làm workflow thất bại.

Khi có phút trở lại, chờ lần push tiếp theo hoặc mở [Sim test → Run workflow](https://github.com/btanh258/DeskBuddy/actions/workflows/sim-test.yml) và chọn `main`. Chạy `bash tests/wokwi_ci.sh` để thử cách xử lý kết quả bằng dữ liệu giả lập, không cần token. [Kiểm thử trên Wokwi](SIMULATOR.md)

## Khóa ký OTA

Dùng khóa ECDSA P-256 riêng cho từng kênh phát hành. Khi tạo kênh mới, lưu khóa ngoài kho, sao lưu ở nơi hạn chế truy cập và đặt nội dung PEM của khóa riêng vào secret `DESKBUDDY_OTA_SIGNING_KEY`. Giữ cùng khóa giữa các phiên bản để máy đã cài xác minh được bản tiếp theo. Đổi khóa cần nạp lại firmware chứa khóa công khai mới qua USB.

Ví dụ tạo khóa **một lần cho kho riêng** và chuẩn bị header cho build cục bộ trong Bash. Dùng đường dẫn mới, tránh ghi đè khóa đang sử dụng.

```bash
export DESKBUDDY_OTA_KEY_FILE=/path/to/private/deskbuddy-ota-key.pem
openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out "$DESKBUDDY_OTA_KEY_FILE"
python tools/firmware_package.py key-header "$DESKBUDDY_OTA_KEY_FILE" include/ota_public_key.local.h
```

Môi trường `desk-buddy-cyd` tự ký khi tìm thấy khóa ở `DESKBUDDY_OTA_KEY_FILE`, `%LOCALAPPDATA%/DeskBuddy/ota-signing.pem` trên Windows hoặc `~/.config/DeskBuddy/ota-signing.pem` trên Linux. Môi trường `desk-buddy-gofa-test` tách bước ký khỏi bước build. Xem lệnh `sign --universal` và `verify` trong workflow Release. Chỉ dùng cấu hình mẫu để phát hành công khai.

## Phát hành

1. Cập nhật [version.h](../include/version.h), kiểm tra [trên CYD](CHECKLIST.md) và tạo tag trùng phiên bản. Ví dụ `v2.7.0` tương ứng `2.7.0`.
2. Release build bằng `pio run -c platformio.gofa.ini -e desk-buddy-gofa-test`. Xem kết quả `tools/gofa_check.py` để biết dung lượng thực còn lại sau khi ký.
3. Workflow xác minh gói tải qua GitHub API ở tag `ota-vX.Y.Z` rồi đính kèm hai bản sao cùng nội dung. `firmware.bin` dùng cho Web OTA, `firmware-config-v1-cyd.signed.bin` dành cho trình cập nhật GitHub. `gofa-demo.html` là demo ngoại tuyến.
4. Kiểm tra mô tả, file tải về và phiên bản trên [Latest](https://github.com/btanh258/DeskBuddy/releases/latest). Thử **Tìm bản mới** từ máy dùng phiên bản cũ hơn cùng khóa.
