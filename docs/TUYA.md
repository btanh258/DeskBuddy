# Tuya LAN — lấy local key, DPS map

Desk Buddy điều khiển đèn **trực tiếp qua LAN**, không qua cloud Tuya, bằng
thư viện [LynkTuyaLocal](https://github.com/F1chter/LynkTuyaLocal) (hỗ trợ
protocol v3.4 / v3.5, AES-GCM với v3.5). Tất cả thiết bị của bạn đều là v3.5.

## Lấy key (làm 1 lần trên máy tính, không đưa key lên GitHub)

1. Cài TinyTuya: `pip install tinytuya`
2. Lấy API key/secret trên Tuya IoT Platform (region `sg`), chạy wizard:
   `python -m tinytuya wizard` — nó tạo `devices.json`, `snapshot.json`,
   `tinytuya.json` **trên máy bạn**.
3. Tạo `include/config.h` từ các file đó:
   ```bash
   python tools/gen_config.py devices.json
   ```
   Script chỉ đọc file local và ghi `include/config.h` (đã gitignore).
   Nó hỏi luôn tên WiFi + mật khẩu (gõ mù, không hiện lên màn hình) nên
   không cần mở `config.h` sửa tay; Enter là giữ nguyên giá trị cũ.
   Muốn bỏ qua phần hỏi: thêm `--no-prompt`, hoặc truyền thẳng
   `--wifi-ssid TEN --wifi-pass MATKHAU`. Chạy lại script không làm mất
   WiFi đã nhập trước đó. Không commit `devices.json` / `snapshot.json` /
   `tuya-raw.json`.

## Thiết bị (tên trong app Tuya)

| Tên | Loại | IP LAN | DPS |
|---|---|---|---|
| Light Bedroom | Bóng E27 Smart-Bulb | 192.168.1.11 | 20 switch, 21 mode `white`/`colour`, 22 brightness 10–1000, 23 temp 0–1000, 24 colour hex `hhhhssssvvvv` (vd `000003e803e8` = h 0, s 1000, v 1000), 26 countdown |
| Switch Terrarium | Công tắc s63 | 192.168.1.15 | 1 switch, 9 countdown |
| Switch Fish Tank | Công tắc s63 | 192.168.1.17 | 1 switch, 9 countdown |
| Plug Sparkx i7 | Ổ cắm UP203, có đo điện | 192.168.1.20 | 1 switch, 17 add_ele = phần điện năng tăng thêm, 18 cur_current = mA, 19 cur_power /10 = W, 20 cur_voltage /10 = V |

Ghi chú từ snapshot thực tế: bóng đang ở mode `white`, brightness DPS 22 = 10
(tức 1%); ổ cắm lúc đo: 96.5 W, 230.9 V, 1.023 A — khớp với máy in đang
nguội dần (đầu in 118 °C, bàn 56 °C, target 0).

## Lưu ý

- Đặt DHCP reservation cho các thiết bị. Khi IP hoặc khóa thay đổi, mở **DeskBuddy devices** từ cổng Wi-Fi setup, cập nhật các mục tương ứng của Tuya rồi lưu và khởi động lại.
- LynkTuyaLocal mở TCP 6668, handshake lấy session key rồi mới gửi lệnh.
  Mỗi lần poll là 1 handshake (~1 s) nên code poll xoay vòng 1 thiết bị / 3 s
  để không đơ UI.
- LynkTuyaLocal dùng đồng hồ hệ thống cho timestamp. Nếu thiết bị chưa
  nhận lệnh sau khi vừa cấp nguồn, kiểm tra giờ trên Home và thử lại khi
  NTP đã đồng bộ.
- Bóng: công tắc là DPS **20**, không phải DPS 1 như công tắc/ổ cắm.
  Đổi màu phải set DPS 21 = `colour` trước, rồi DPS 24 = chuỗi hex 12 ký tự `hhhhssssvvvv` (không phải JSON — bóng này báo DPS 24 dạng hex trong snapshot thực tế).

## Hẹn tắt bóng Bedroom

Nhấn giữ thẻ **Bedroom** trong **Devices**, mở **Off timer** và chọn **5 s**, **10 s**, **30 s** hoặc **60 s** khi bóng đang bật. Chọn một mốc khác để đặt lại, hoặc **Cancel timer** để hủy. DeskBuddy đọc lại công tắc và bộ đếm DPS 26 để xác nhận. Nếu lần đọc đầu chưa khớp, thiết bị thử đọc thêm một lần. Khi màn hình hiện **Checking bulb...**, DeskBuddy đang chờ trạng thái thực tế ở cuối bộ đếm. Sau khi bóng nhận lệnh, bộ đếm chạy trên bóng và tiếp tục khi DeskBuddy mất Wi-Fi hoặc tắt màn hình.

## Công suất tức thời

Nhấn giữ thẻ **Plug i7** trong **Devices** để xem công suất (W, DPS 19) và dòng điện (A, DPS 18). Trang **Print details** hiển thị công suất của ổ cắm.
