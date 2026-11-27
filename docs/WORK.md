# Ngồi làm việc + nhắc uống thuốc

Tile **Work** (vuốt sang phải từ Settings). Không cần cảm biến: Bạch
bấm **Start** khi ngồi xuống làm việc, **Stop** khi xong; **Pause** để
tạm nghỉ (đồng hồ ngồi dừng lại, nhắc nhở cũng dừng). Phiên đang chạy
được lưu NVS nên reboot vẫn tiếp tục đếm từ chỗ cũ.

## Các mốc nhắc — căn cứ nghiên cứu

| Nhắc | Mốc trong code | Căn cứ |
|---|---|---|
| Vận động | Ngồi 30 phút → đi lại nhẹ **5 phút** | Diaz et al. 2023, Columbia University, *Medicine & Science in Sports & Exercise*: thử 5 kiểu nghỉ (1 hoặc 5 phút sau mỗi 30 hoặc 60 phút ngồi) trên 11 người lớn trong ngày làm việc 8 giờ. Chỉ kiểu **5 phút sau mỗi 30 phút** giảm có ý nghĩa cả đường huyết lẫn huyết áp; đỉnh đường huyết sau ăn giảm **58%** so với ngồi cả ngày. Mọi kiểu nghỉ đều giảm huyết áp tâm thu 4–5 mmHg. Nghỉ 1 phút/30 phút cũng giúp đường huyết chút ít; nghỉ mỗi giờ thì không giúp đường huyết. |
| Mắt | Màn hình 20 phút → nhìn xa 6 m trong **20 giây** | Quy tắc **20-20-20** của American Optometric Association (AOA): mỗi 20 phút nhìn vật cách 20 feet (~6 m) trong 20 giây. AOA cũng khuyên nghỉ mắt 15 phút sau mỗi 2 giờ dùng màn hình. Lưu ý trung thực: các con số 20-20-20 là cách nhớ cho dễ, bằng chứng cho đúng các con số đó còn mỏng (thử nghiệm đối chứng 2023: triệu chứng giảm khi dùng, quay lại sau 1 tuần ngừng) — nhưng nghỉ ngơi thường xuyên thì có ích. Nhắc mắt chỉ hiện chữ nhỏ, không kêu. |
| Nước | Ngồi 60 phút → **1 cốc 250 ml**, mục tiêu **8 cốc/ngày** | EFSA (2010) lượng nước tổng cộng vừa đủ: **2,5 L nam / 2,0 L nữ** mỗi ngày; US National Academies (2004): **3,7 L nam / 2,7 L nữ** tổng cộng, khoảng 80% từ đồ uống (~3,0 L nam / ~2,2 L nữ). 1 cốc/giờ trong ngày làm việc 8 giờ = 8 cốc ≈ 2,0 L, nằm trong khoảng đó. Đây là mốc trung bình cho người lớn khỏe mạnh, không phải chỉ định y tế — trời nóng, vận động nhiều thì cần hơn. |

## Dùng tile Work

- **Start / Stop / Pause:** bấm Start khi ngồi làm việc. Đồng hồ lớn
  hiện thời gian đã ngồi `HH:MM:SS`. Stop thì reset về 0.
- **Nước:** dòng `Water n/8` đếm cốc hôm nay (tự reset sang ngày mới).
  Nút **+1 glass** để ghi khi uống ngoài giờ nhắc. Nhắc tới giờ thì
  màn hình hiện bảng "Drink water — 1 glass · 250 ml", bấm **Drank it**
  là ghi 1 cốc, **Snooze 10m** thì nhắc lại sau 10 phút.
- **Vận động:** dòng `Move in MM:SS` đếm ngược tới lần nghỉ tiếp theo.
  Tới giờ hiện bảng "Move break — Walk 5 min", bấm **Done** sau khi đi
  lại, **Snooze 10m** nếu đang dở việc.
- **Mắt:** dòng `Eye in MM:SS`. Tới giờ chỉ hiện chữ nhỏ
  "Rest eyes: look far 20s" vài giây, không kêu, không che màn hình.
- Nếu 2 nhắc trùng giờ thì vận động hiện trước, nước sau (thuốc luôn
  ưu tiên cao nhất).

## Nhắc uống thuốc (menu tùy chỉnh)

- Mục **Medicine** trên tile Work: bấm **− / +** để chọn số lần uống
  mỗi ngày (**1–4 lần**). Mỗi lần có 1 dòng: chạm vào giờ để **+10 phút**
  (chạm nhiều lần tới giờ cần), gạt công tắc để bật/tắt lần đó.
- Tới giờ: chuông riêng (2 nốt trầm–cao, khác chuông báo thức) + bảng
  "Take medicine — Dose N · HH:MM" hiện tới khi Bạch bấm **Took it**
  (đánh dấu đã uống, dòng đó hiện chữ `done`) hoặc **Snooze 10m**
  (nhắc lại sau 10 phút, tới khi uống mới thôi).
- Nhắc thuốc chạy **hàng ngày, không phụ thuộc phiên làm việc** (kể cả
  khi không bấm Start). Nếu tới giờ mà đang có bảng nhắc khác hiện thì
  thuốc sẽ hiện ngay sau khi bảng kia tắt (trong vòng 30 phút sau giờ
  hẹn). Giờ thuốc + số lần lưu NVS, đổi giờ thì nhắc lại từ đầu.
- Lưu ý: đây là nhắc giờ uống thuốc, không thay thế chỉ định của bác sĩ.
  Đổi liều / giờ uống thì sửa trên tile Work là xong, không cần nạp lại.
