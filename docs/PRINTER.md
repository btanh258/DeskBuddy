# Máy in SPARKX i7 — Moonraker

Máy Creality SPARKX i7 chạy Klipper, Moonraker mở sẵn trên LAN, không cần
máy tính hay Raspberry Pi chạy kèm.

## Endpoint đã test

```
GET http://192.168.1.167:7125/printer/objects/query?print_stats&extruder&heater_bed
```

Trả về (mẫu thực tế của user, lúc in xong):

- `print_stats.state = "complete"`, `filename = "Support_Google.stl_PLA_1h31m10s.gcode"`
- `print_stats.total_duration = 5570.9 s`, `print_duration = 5538.3 s`
- `print_stats.filament_used = 8969.8 mm`
- `print_stats.info.total_layer = null`, `current_layer = null`
- `extruder.temperature = 117.94`, `target = 0`
- `heater_bed.temperature = 56.14`, `target = 0`

## Query mở rộng trong Desk Buddy

Một GET duy nhất, 5 giây/lần:

```
GET /printer/objects/query?print_stats&virtual_sdcard&display_status
    &gcode_move&toolhead&extruder&heater_bed&fan&motion_report&idle_timeout
```

| Object | Dùng để hiển thị |
|---|---|
| `print_stats` | state, filename, total/print duration, filament_used, layer (info, có thể null) |
| `display_status` | progress (M73, fallback = virtual_sdcard.progress) |
| `virtual_sdcard` | file progress |
| `toolhead` | print_time, estimated_print_time → thời gian còn lại |
| `gcode_move` | gcode_position[2] = Z |
| `extruder` / `heater_bed` | temperature / target / power |
| `fan` | speed 0–1 |
| `motion_report` | (dự phòng) |

## Điều khiển

```
POST /printer/print/pause
POST /printer/print/resume
POST /printer/print/cancel
```

Không cần body, không cần auth trên LAN mặc định. Nút Cancel trên CYD
phải chạm 2 lần (lần 1 đổi thành "Sure?", lần 2 mới gửi) vì cancel không
hoàn tác được.

## Lưu ý

- Layer null là bình thường với file gcode không nhúng thông tin layer
  trong `print_stats.info`. Muốn có layer, xem `/server/files/metadata`
  của file đang in (Moonraker trả `layer_count` nếu slicer ghi) — để dành
  cho bản sau, không chặn v0.1.0.
- Đặt IP tĩnh cho máy in trên router; IP đổi thì sửa `PRINTER_HOST`
  trong `config.h` rồi nạp lại (hoặc OTA).
- Công suất máy in lấy từ ổ cắm Tuya Plug Sparkx i7 (DPS 19/10 = W),
  hiển thị chung trên trang Printer.
