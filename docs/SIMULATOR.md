# Test giao diện không cần board thật — Wokwi Simulator

Board thật đang trên đường về thì test bằng **Wokwi** (mô phỏng ESP32
chạy ngay trên trình duyệt / trong VS Code): chạy **đúng firmware thật**,
xem được giao diện đầy đủ. **Cảm ứng không hoạt động trong mô phỏng**
(part Wokwi không mô phỏng chip cảm ứng — chỉ xem, không bấm/vuốt được;
cảm ứng và loa chỉ test được trên board thật). Không cần mua thêm gì.

## Chuẩn bị (làm 1 lần)

1. Cài extension **Wokwi Simulator** trong VS Code (tìm "Wokwi" ở mục
   Extensions). Mở VS Code, F1 → `Wokwi: Request a New License` rồi làm
   theo hướng dẫn (có bản dùng thử miễn phí 7 ngày; sau đó gói trả phí
   mới chạy được trong VS Code — còn chạy trên web **wokwi.com** thì
   miễn phí, xem mục "Chạy trên web" dưới đây).
2. Mở thư mục `DeskBuddy/` trong VS Code.
3. Tạo `include/config.h` từ mẫu (bản mô phỏng không cần key Tuya thật):
   ```bash
   cp include/config.h.example include/config.h
   ```
   Để nguyên placeholder là được — đèn Tuya trong mô phỏng sẽ hiện
   offline, không ảnh hưởng việc xem giao diện.

## Chạy mô phỏng

```bash
pio run -e desk-buddy-wokwi
```

rồi F1 → `Wokwi: Start Simulator`. Cửa sổ mô phỏng hiện nguyên board
CYD ESP32-2432S028R (màn hình tích hợp sẵn trong part). **Cảm ứng không
hoạt động trong mô phỏng** (part không mô phỏng chip cảm ứng — bấm/vuốt
không có phản hồi, log chỉ ra giá trị rác trôi nổi); chỉ xem giao diện,
đồng hồ, thời tiết. (Từ v0.3.2 sim dùng part `board-esp32-2432s028r` —
trước đó dùng board ESP32 rời + part màn hình `wokwi-ili9341`.)

> **Màn hình hiện ngang (xoay 90°) trong mô phỏng là bình thường:**
> part board CYD của Wokwi chỉ có dạng dọc 240×320, còn firmware vẽ
> ngang 320×240 theo màn hình thật. Bố cục, màu sắc, chữ, nút vẫn kiểm
> tra được như thường; trên board thật màn hình ngang nên hiển thị đúng
> chiều. Chạm trong mô phỏng vẫn ăn theo tọa độ đã xoay, không cần chỉnh
> gì.
>
> **Quan trọng: nút Start Simulator KHÔNG build lại firmware.** Sau khi
> giải nén zip mới (hoặc sửa code), phải chạy lại
> `pio run -e desk-buddy-wokwi` rồi mới Start Simulator — nếu không sim
> vẫn chạy bản firmware cũ trong `.pio/` (màn hình đen của bản cũ sẽ
> không hết dù đã tải zip mới).
>
> **Màn hình đen thui:** mở Serial Monitor của Wokwi (tab `Wokwi
> Terminal` trong VS Code) xem log boot. Từ v0.2.3 firmware in ra:
>
> ```
> DeskBuddy v0.2.3 starting...
> UI ready
> WiFi: Wokwi-GUEST  IP 10.0.0.x
> Time: NTP ok
> Setup done — entering loop
> ```
>
> - Không thấy dòng `DeskBuddy v...` → sim đang chạy bản firmware cũ:
>   build lại như trên.
> - Thấy đủ các dòng trên mà màn vẫn đen → kiểm tra `diagram.json`
>   đang dùng part `board-esp32-2432s028r` (từ v0.3.2, màn + cảm ứng
>   nối sẵn trong part, không còn dây màn hình rời). Bản trước v0.3.2
>   dùng part màn hình `wokwi-ili9341` rời — Wokwi lặng lẽ bỏ qua dây
>   nối tới chân không tồn tại, không báo lỗi, nên hai lần màn đen là
>   do sai tên chân trong sơ đồ (lần 1: tên chân phía màn hình `DC`/
>   `RESET`/`SDI`/`SDO`; lần 2: tên chân phía ESP32 `esp:D13`… thay vì
>   `esp:13`…).
> - Từ v0.3.1, log in thêm từng lần LVGL đẩy pixel (`flush #N
>   (x1,y1)-(x2,y2)`) và `LVGL flush count @3s/@10s`. Màn hình đầy đủ
>   = 10 lần flush, mỗi lần 320x24. Nếu log chỉ có `flush #1
>   (0,0)-(319,23)` (chỉ hàng đầu tiên của trang Home) thì lệnh vẽ
>   toàn màn hình lúc khởi động đã bị mất trước khi LVGL vẽ lần đầu
>   — từ v0.3.2 firmware tự vẽ lại toàn màn hình (tối đa 5 lần, mỗi
>   giây 1 lần, log `WOKWI force redraw #N`) cho tới khi có flush
>   chạm tới hàng dưới cùng.
> - Từ v0.2.4, lúc boot sim màn hình **đỏ lên 2 giây** rồi mới hiện
>   giao diện — đó là bài test tự kiểm tra màn hình (chỉ có trong bản
>   mô phỏng): đỏ lên nghĩa là dây SPI + đèn nền + part màn hình đều
>   tốt, lỗi còn lại nằm phía LVGL; vẫn đen nghĩa là đường hiển thị
>   (dây/CS/DC/đèn nền) có vấn đề. Từ v0.3.0 thêm hình chữ nhật xanh
>   lá (ghi ngang rotation 1, cùng đường vẽ LVGL dùng) và từ v0.3.1
>   thêm 10 ô vuông xanh dương vẽ liên tiếp (kiểm tra ghi liên tiếp).
> - Wokwi chặn NTP (UDP 123) nên đồng hồ trong sim không lấy giờ thật
>   được — từ v0.2.4 firmware tự dùng giờ demo 27/11/2026 12:00 để
>   tile đồng hồ hiện giờ hợp lý khi xem giao diện.
> - Dòng `E ... esp_core_dump_flash: No core dump partition found!`
>   (bản trước v0.2.3) là vô hại — chỉ là thiếu phân vùng coredump,
>   không phải lỗi crash; từ v0.2.3 phân vùng này đã có sẵn.
> - (Từ v0.2.2: `uiTick()` đã gọi `lv_tick_inc()` — trước đó LVGL
>   không có nguồn tick nên timer vẽ màn hình không bao giờ chạy,
>   màn hình đen cả trên mô phỏng lẫn board thật.)

> **Lỗi `firmware.merged.bin not found`:** file này chỉ xuất hiện sau
> khi build xong env wokwi (nó nằm trong thư mục `.pio/`, không có sẵn
> trong zip). Chạy `pio run -e desk-buddy-wokwi` trước, đợi báo
> `SUCCESS`, kiểm tra file đã có chưa rồi mới Start Simulator:
>
> ```bash
> # Windows PowerShell:
> Test-Path .pio\build\desk-buddy-wokwi\firmware.merged.bin
> # phải trả về True; nếu là False thì build chưa chạy hoặc đã lỗi
> ```
>
> Nếu build báo lỗi ở bước `merge_firmware` thì copy đoạn log đó gửi
> lại — script gộp firmware giờ đã báo lỗi rõ ràng thay vì bỏ qua lặng
> lẽ. Lưu ý: bấm nút Build trên thanh công cụ PlatformIO chỉ build env
> mặc định; muốn chắc thì gõ lệnh trên trong terminal.

## Chạy trên web (miễn phí, không cần license)

1. Vào [wokwi.com](https://wokwi.com), tạo project ESP32 mới.
2. Copy nội dung file `diagram.json` trong repo này vào tab
   `diagram.json` của project web.
3. Build trên máy mình (`pio run -e desk-buddy-wokwi`), rồi upload file
   `.pio/build/desk-buddy-wokwi/firmware.merged.bin` vào project web
   (mục firmware) và bấm chạy.

## Bản mô phỏng khác gì board thật?

| | Mô phỏng (Wokwi) | Board thật (JC2432W328C) |
|---|---|---|
| Màn hình | CYD 240×320 (xem giao diện; **cảm ứng không hoạt động** — part không mô phỏng chip cảm ứng) | ST7789 + chạm điện dung CST816 |
| WiFi | Tự nối mạng ảo `Wokwi-GUEST` (không cần portal) | WiFiManager, portal `DeskBuddy-Setup` |
| Đồng hồ + thời tiết | Có, qua NTP + Open-Meteo (mạng ảo ra được Internet) | Có |
| Đèn Tuya, máy in | Hiện offline (không có thiết bị LAN thật) | Chạy thật |
| Loa | Không kêu (còi đã bỏ khỏi sơ đồ sim từ v0.3.16 — part không có chân GPIO 26) | Loa 2W GPIO 26 |
| Tốc độ | Chạy đúng giờ thật, nhưng vẽ màn hình có thể chậm hơn thật một chút | Chuẩn |

Lưu ý khi soi giao diện trên mô phỏng:

- **Bố cục, chữ, nút là thật** — đây là code firmware chạy
  luôn, không phải ảnh vẽ lại. Thấy chỗ nào chật/chữ tràn thì báo lại.
  Vuốt đổi trang / bấm nút chỉ test được trên board thật (cảm ứng sim
  không hoạt động).
- **Màu sắc chỉ tương đối:** panel mô phỏng là ILI9341, board thật là
  ST7789 — tông màu có thể lệch nhẹ. Trên board thật nếu màu như phim
  âm bản thì panel là ILI9341 (xem README mục "Biến thể").

## Cơ chế kỹ thuật (để sửa khi cần)

- `platformio.ini` có thêm `[env:desk-buddy-wokwi]` (kế thừa env chính):
  đổi driver màn `ST7789_2_DRIVER` → `ILI9341_2_DRIVER`, thêm
  `-DDESKBUDDY_WOKWI=1`. Màn hình chạy trên HSPI như board thật (part
  CYD nối sẵn màn vào chân HSPI 13/14/15/2); chạm XPT2046 chạy trên
  VSPI riêng.
- `src/main.cpp`: khi có `DESKBUDDY_WOKWI` thì bỏ WiFiManager, nối thẳng
  `WiFi.begin("Wokwi-GUEST", "")` — vì portal không mở được trong mô phỏng.
- `tools/merge_firmware.py`: sau khi build, gộp bootloader + partition
  table + boot_app0 + app thành `firmware.merged.bin` (Wokwi cần cả
  flash image vì project dùng partition dual-OTA riêng). `wokwi.toml`
  trỏ tới file merged này.
- `diagram.json`: chỉ còn part `board-esp32-2432s028r` (màn nối sẵn
  bên trong) + serial monitor. Còi đã bỏ khỏi sơ đồ sim từ v0.3.16
  (part không có chân GPIO 26). Đèn nền trong sim bật cả GPIO 21
  (đèn nền của bản điện trở) lẫn 27.
- `src/ui.cpp` (sim): tự test màn hình lúc boot (đỏ → xanh lá →
  10 ô xanh dương), log từng lần LVGL flush, và vẽ lại toàn màn hình
  nếu sau 1 giây vẫn chưa có flush nào chạm tới hàng dưới cùng.
