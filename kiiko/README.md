# kiikoread cho Xteink X4

Bản fork của [CrossPoint Reader 2.1.0](https://github.com/crosspoint-reader/crosspoint-reader) (MIT), dành cho Xteink X4
(ESP32-C3, 480×800, chỉ có nút bấm). Phần lõi của CrossPoint được giữ nguyên; chỉ ba màn hình được làm lại:
Trang chủ, Giá sách và Cài đặt. Repo này độc lập với firmware LilyGo T5.

**Trạng thái:** bản 0.1.0 đã cài qua thẻ nhớ và chạy tốt trên một máy X4 thật (12/2026).

## Nút bấm trên ba màn hình chính

| Nút | Việc |
| --- | --- |
| Trái / Phải (mặt trước) | Chuyển giữa Trang chủ, Giá sách, Cài đặt |
| Lên / Xuống (cạnh bên) | Chọn mục; ở Giá sách, giữ nút để lật cả trang |
| Xác nhận | Mở mục đang chọn; ở Giá sách, giữ nút để mở menu sắp xếp, tìm kiếm, làm mới, xoá |
| Quay lại | Trang chủ: đọc tiếp cuốn đang dở. Giá sách, Cài đặt: về Trang chủ |

Giao diện gốc của CrossPoint vẫn còn trong Cài đặt → Hiển thị → Giao diện.

## Build

```sh
git submodule update --init --recursive
kiiko/build.sh              # firmware: .pio/build/kiiko/firmware.bin
kiiko/build.sh -t upload    # build rồi nạp qua USB
```

Xem trước giao diện trên Mac: `python3 kiiko/preview/build.py && .artifacts/preview/preview .artifacts/preview`.

Script build dùng thư mục PlatformIO riêng (`~/.platformio-x4`), không đụng tới toolchain của dự án khác.

## Cài qua thẻ nhớ (khuyên dùng khi máy đang chạy CrossPoint)

Cách này không cần USB, nên dùng được cả khi chưa rõ máy có bị khoá USB hay không.

1. Tải sẵn `crosspoint-2.1.0-x3-x4.bin` của [CrossPoint 2.1.0](https://github.com/crosspoint-reader/crosspoint-reader/releases/tag/2.1.0)
   cho X4, chép vào thẻ với tên `crosspoint-goc.bin`. Đây là file để quay lại.
2. Chép `.pio/build/kiiko/firmware.bin` vào thẻ với tên `kiiko-x4.bin`.
3. Sao lưu thư mục `.crosspoint` trên thẻ (cài đặt, tiến độ đọc).
4. Sạc pin trên 50%. Trên máy: Cài đặt → Hệ thống → Cập nhật firmware từ thẻ SD, chọn `kiiko-x4.bin`.
   Không tắt máy khi đang ghi.

**Quay lại CrossPoint:** làm lại bước 4 với `crosspoint-goc.bin`. Nếu giao diện lỗi, tắt máy rồi giữ nút Lên cạnh bên
trong lúc bật nguồn để vào thẳng màn hình chọn firmware. Đường này nằm trong chính firmware, nên không cứu được trường hợp
firmware hoàn toàn không khởi động; khi đó phải nạp qua USB.

## Nạp qua USB

Chỉ dùng khi biết chắc máy không bị khoá USB. Theo README của CrossPoint, nạp firmware ngoài CrossPoint và CrossInk lên
máy bị khoá có thể làm hỏng máy vĩnh viễn. Sao lưu toàn bộ flash 16 MB trước:

```sh
esptool.py --chip esp32c3 --port <cổng> read_flash 0x0 0x1000000 x4-backup.bin
```

## Khác với CrossPoint

- Mã giao diện mới nằm trong `src/kiiko/`; các file gốc chỉ được sửa ở chỗ gắn vào.
- Mục "Kiểm tra cập nhật" qua mạng đã được ẩn, vì nó tải bản CrossPoint gốc và sẽ ghi đè fork này. Cập nhật bằng file
  trên thẻ nhớ vẫn dùng được.

## Bản quyền

Mã gốc theo giấy phép MIT của CrossPoint, xem [LICENSE](../LICENSE) và [licenses/](../licenses).
