# Phiên làm việc, nhắc nghỉ và lịch uống thuốc

[DeskBuddy](../README.md) · [Cấu hình thiết bị](SETUP.md#mạng-và-dữ-liệu) · [Kiểm tra trên CYD](CHECKLIST.md)

Chạm nút trong thẻ **Work session** để bắt đầu hoặc kết thúc phiên. Nút **+1 cup** ghi thêm một cốc nước. Ghi nước trong phiên sẽ bắt đầu lại chu kỳ nhắc sau 60 phút làm việc. Ghi nước ngoài phiên chỉ cập nhật nhật ký trong ngày. Bảng nhắc nước và vận động cho phép hoãn 10 phút. DeskBuddy lưu phiên khi bắt đầu, tạm dừng, tiếp tục hoặc kết thúc. Khi đang chạy, các bộ đếm dùng chung một bản ghi cập nhật mỗi 30 giây. Mất nguồn giữa hai lần lưu có thể làm mất phần thời gian kể từ lần lưu gần nhất.

Khi bật âm thanh, lời nhắc uống nước, vận động, nghỉ mắt và thuốc đến giờ nghỉ 5 giây giữa các lượt chuông. Chạm nút xác nhận hoặc hoãn để dừng. Với nghỉ mắt và vận động, **Start** dừng chuông trong lúc nghỉ. Trong đúng 20 giây nghỉ mắt hoặc 5 phút vận động, thời gian phiên và ba bộ đếm nhắc sinh hoạt tạm ngừng. Chọn **Hoãn 10 phút** giữa giờ nghỉ để tiếp tục tính thời gian làm việc và dời lời nhắc. Phiên đang chạy tự tiếp tục ngay khi hết giờ, kể cả khi chưa bấm **Done**. Lúc hết giờ nghỉ, chuông cách nhau 2,5 giây. Mỗi đợt chuông lặp kéo dài tối đa 2 phút. Thông báo thuốc đã lỡ phát một lượt.

Máy mới để các mốc thuốc ở trạng thái tắt. **Save** áp dụng giờ đang sửa, **Cancel** bỏ bản nháp. Liều đã ghi nhận hoặc đang hoãn hôm nay dùng giờ mới từ ngày sau. Giờ hẹn lại hôm nay vẫn có hiệu lực.

Trong thẻ **Medicine**, chạm số lần mỗi ngày để đổi số mốc nhắc, chạm giờ để chỉnh từng mốc và dùng công tắc để bật lịch. Lịch dùng giờ địa phương và chạy cả khi phiên làm việc đang dừng. Khi đến giờ, chọn **Taken** hoặc **Snooze 10m**.

Sau khởi động, lịch theo giờ chờ NTP. Trong cùng ngày, báo thức trễ vẫn hiển thị **Missed alarm**. Với lịch thuốc, nếu máy phát hiện trễ từ 30 phút trở lên so với giờ hẹn gần nhất, thiết bị hiện **Missed reminder**. Sau khi hoãn, giờ hẹn gần nhất là mốc hoãn mới. **Dismiss** xác nhận đã xem và giữ trạng thái chưa ghi nhận uống. Các liều hoãn qua nửa đêm giữ ngày gốc, kể cả khi nhiều ngày liên tiếp còn liều chưa xử lý. Liều hôm nay có lịch riêng. Khi đang hiện lời nhắc thuốc, thông báo máy in sẽ đợi đến khi bạn xử lý lời nhắc. Ví dụ, hoãn lúc 23:55 ngày 01/04 sẽ được nhắc lúc 00:05 ngày 02/04 với ngày 01/04 trên popup.

Khi màn tắt, các bộ đếm và lịch thuốc vẫn hoạt động. Nếu đến giờ ngủ sâu theo lịch, các lời nhắc nước, nghỉ mắt và vận động còn chờ được lưu trong RAM RTC và hiển thị lại khi thức. Một lần nghỉ đang đếm ngược sẽ chờ hết giờ. Thuốc và báo thức giữ quyền nhắc riêng.

Liều đã hiện mà người dùng chưa bấm nút nào cũng giữ ngày gốc khi qua nửa đêm. Ví dụ, lời nhắc 23:55 còn có thể xử lý sau 00:00 và chuyển sang **Đã lỡ** từ 00:25 nếu vẫn chưa xử lý. Liều của ngày mới có lịch riêng.
