# Phong cách thiết kế trang Home — "Warm weather" (v0.2.1)

Theo ảnh app thời tiết Bạch gửi (2026-11-27): nền kem ấm, thẻ bo tròn
mềm, số lớn mảnh, màu hổ phách + xanh lá làm điểm nhấn, chữ nâu đậm.
Toàn bộ giao diện Desk Buddy đổi sang bảng màu này, trang Home làm lại
theo đúng bố cục ảnh mẫu.

## Phân tích ảnh mẫu

| Điểm | Trong ảnh | Áp dụng trên Desk Buddy |
|---|---|---|
| Nền | Kem ấm `#F7F1E6`, gần như trắng ngà | `colBg` — nền toàn bộ 6 tile |
| Thẻ | Be kem `#EFE4CE`, bo tròn lớn, không viền đậm | `colCard` — thẻ 24h, thẻ đèn/máy in |
| Thẻ nổi | Trắng ngà `#FDFAF3`, viền mảnh | `colWhite` — nút bấm, pill đang chọn, thẻ ngày |
| Chữ chính | Nâu đậm `#2E2620`, số lớn mảnh (không đậm) | `colText`, số nhiệt độ font 48 |
| Chữ phụ | Nâu xám ấm `#8A7B6A`, chữ in hoa nhỏ | `colMuted`, tiêu đề `THỜI TIẾT & KHÍ HẬU` |
| Điểm nhấn nóng | Hổ phách `#C07A1A` — cột nhiệt độ giờ nóng | `colAccent` — cột ≥27°, slider/arc/progress, theme primary |
| Điểm nhấn mát | Xanh lá `#2E7D5B` — cột giờ mát, viền "Nay", thẻ AQI | `colGreen` — cột <27°, viền ngày hôm nay, theme secondary, công tắc |
| Thẻ AQI | Xanh bạc hà `#D9EFE2`, đổi màu theo mức | `colMint` — tốt: bạc hà, trung bình: `#FDEBC8`, xấu: `#FADBD8` |
| Bố cục | Số lớn trái + thẻ phụ phải; thẻ dự báo; dải ngày; 1 dòng chú thích | Xem "Bố cục trang Home" dưới đây |
| Khoảng trắng | Rộng, không nhồi | Tile 320×240 giữ lề 8px, khoảng cách thẻ ≥4px |

## Bố cục trang Home (320×240)

```
┌──────────────────────────────────────────────┐
│ ● THỜI TIẾT & KHÍ HẬU        [Tân Phú · 11:51]│  y 4..22
│ 33°                       ┌──────────────┐   │
│                           │ 38 AQI       │   │  y 26..80
│                           │ Không khí Tốt│   │
│ Mưa dông rải rác                            │  y 78
│ Cảm giác 34° · Mưa 45% · Ẩm 86% · Gió 3 km/h│  y 96
│ ┌─ DỰ BÁO 24H ── [Nhiệt độ °C][Lượng mưa mm]┐│
│ │ 31° 30° 28° ...  (cột hổ phách/xanh)      ││  y 112..176
│ │  ▇   ▇   ▇  ...  09h 12h 15h ...          ││
│ └───────────────────────────────────────────┘│
│ [Nay][CN][T2][T3][T4][T5][T6]  (thẻ ngày)    │  y 180..222
│ Dự báo 24h & 7 ngày · Vuốt để đổi trang     │  y 226
└──────────────────────────────────────────────┘
```

- **Nhiệt độ lớn** là số hiện tại (33°), giờ nằm trong pill phải trên
  cùng (`Tân Phú · HH:MM`, cập nhật mỗi giây) — giống ảnh mẫu (giờ ở
  chip `Hà Nội · 18:42`).
- **Thẻ AQI**: lấy từ API chất lượng không khí Open-Meteo (không cần
  key, `us_aqi` + `pm2_5`), gọi kèm lần lấy thời tiết; lỗi thì hiện
  `-- AQI` / `Chưa có dữ liệu`, không làm hỏng thời tiết.
- **Cột 24h**: 8 cột (giờ hiện tại + 7 giờ sau). Chế độ Nhiệt độ: cao
  cột theo nhiệt độ trong 8 giờ, ≥27° hổ phách, <27° xanh lá (như ảnh:
  27–31° hổ phách, 24–26° xanh). Chế độ Lượng mưa: cột xanh dương theo
  mm mưa/giờ. Bấm pill để đổi chế độ.
- **Dải 7 ngày**: thẻ trắng ngà, ngày hôm nay viền xanh lá 2px; mỗi thẻ
  tên ngày (`Nay`/`CN`/`T2`…`T7`), 1 từ thời tiết (`Nắng`/`Mây`/`Mưa`/
  `Sương`/`Dông` — font LVGL không có ký tự emoji nên dùng chữ), nhiệt
  độ cao nhất. Chỉ hiện 7 ngày (ảnh mẫu cũng 7 thẻ).
- **Tiếng Việt**: trạng thái thời tiết (`Trời quang`, `Mưa dông`…),
  tên ngày, chú thích — đều tiếng Việt như ảnh mẫu.
- **Các tile khác** giữ bố cục cũ, chỉ đổi bảng màu + theme LVGL
  (primary hổ phách, secondary xanh lá, light mode) nên nút/slider/
  công tắc/arc/bar tự theo tông ấm.

## Đổi màu khi cần

Tất cả màu ở đầu `src/ui.cpp` (`colBg`, `colCard`, `colWhite`,
`colText`, `colMuted`, `colAccent`, `colGreen`, `colBlue`,
`colMint`, `colBorder`). Đổi ở đó là đổi cả 6 tile. Ngưỡng cột nóng/
mát (27°) ở `refreshHourBars()` trong `src/ui.cpp`.
