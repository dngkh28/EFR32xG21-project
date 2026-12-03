# AI_finalproject: ghi chú phiên làm việc, đồ án câu 1

Cập nhật lần cuối: 02/12/2026. File này để quay lại làm tiếp, không phải báo cáo nộp.

## 1. Mục tiêu hiện tại
Thực hiện **Câu 1** của đồ án (Đồ án 2026.pdf): hệ thống đo nhiệt độ và độ ẩm trên EFR32xG21 (BRD4180B + BRD4001A).

Đã chốt với người dùng:
- Hai cảm biến, hai giao thức khác nhau: **TinyRTC DS1307 (I2C, đọc giờ)** và **DHT11 (một dây, nhiệt độ và độ ẩm)**.
- Firmware sửa trực tiếp trong `v5_workspace/AttendanceCard`.
- Ứng dụng PC: **C trên Linux (gcc)**, giao diện dòng lệnh, lưu **SQLite**, đặt ở thư mục mới `v5_workspace/AttendanceCard_PC`.
- Hai điểm cộng (phân tích dữ liệu bằng đồ thị, app điện thoại bắt dữ liệu quảng bá) **làm sau**.
- Phần phone của người dùng: dùng Simplicity Connect trên Android.

Nối chân (header EXP của BRD4001A), đã được người dùng đồng ý:

| Tín hiệu | Chân | EXP |
|---|---|---|
| TinyRTC SCL | PD02 | 11 |
| TinyRTC SDA | PD03 | 13 |
| DHT11 DATA | PB00 | 7 |
| Nguồn | 3V3 | 20 |
| Mass | GND | 1 |

## 2. Tình trạng công việc (cập nhật 02/12/2026, sau khi tiếp tục làm)

### Firmware (`AttendanceCard/`), đã viết và biên dịch sạch, **chưa thử trên board**
| File | Nội dung |
|---|---|
| `att_proto.h/.c` | Giao thức UART dùng chung firmware và PC (khung có CRC-16, bộ phân tích tự đồng bộ) |
| `att_hw.h` | Chân nối và hằng số phần cứng |
| `i2c_bb.h/.c` | I2C master bit-bang, có phục hồi bus |
| `rtc_ds1307.h/.c` | Driver TinyRTC DS1307 (BCD, bit CH, 12h/24h, kiểm tra phạm vi, thử lại) |
| `dht11.h/.c` | Driver DHT11 một dây tự xây, đo xung bằng DWT |
| `att_filter.h/.c` | Bộ lọc trung bình trượt (tắt, 3, 5 mẫu) |
| `att_lcd.h/.c` | LCD bằng GLIB (hàm rỗng nếu chưa cài component LCD) |
| `custom_adv.h/.c` | Gói quảng bá nhiệt độ, độ ẩm, giờ (BCD) |
| `app.c` | Timer 100 ms, lấy mẫu, lệnh UART, LCD, quảng bá, LED |

Đã sửa cấu hình: `SL_IOSTREAM_USART_VCOM_RX_BUFFER_SIZE` = 128, `SL_BOARD_ENABLE_DISPLAY` = 1.
Đã cập nhật `AttendanceCard.slcp` (nguồn mới, và khai báo component LCD `dmd_memlcd`, `glib`, `ls013b7dh03`).

Biên dịch kiểm tra cú pháp bằng ARM GCC của Studio (`-Wall -Wextra`): 8 file `.c` không lỗi, không cảnh báo, kể cả nhánh LCD.
**Chưa build đầy đủ trong Studio** (cần Refresh và có thể cần cài component bằng giao diện).

### Ứng dụng PC (`AttendanceCard_PC/`), đã viết và kiểm thử
- `att_pc.c`: ping, get-config, set-config, set-time, read-now, monitor, query, stats, export, menu; thử lại, mở lại cổng, xử lý CRC sai, bản ghi trùng.
- SQLite: `readings`, `events`, `config_history`; `sqlite3_min.h` thay cho `sqlite3.h` (máy không có gói dev).
- `README.md`, `Makefile`, `.gitignore`.

### Kiểm thử (`make test` trong `AttendanceCard_PC`), 109 kiểm tra đơn vị + 63 kiểm tra đầu cuối, tất cả đạt
- `tests/test_firmware.c`: giao thức, bộ lọc, giải mã DHT11, DS1307 với I2C giả, gói quảng bá.
- `tests/fw_host.c`: biên dịch **chính `app.c`** với phần cứng giả rồi chạy `att_pc` nói chuyện qua cổng ảo.
- `tests/fake_device.py`: thiết bị giả viết độc lập bằng Python (CRC, khung nhiễu, trùng lặp).
- Thử đột biến (cố ý chèn lỗi): 5/5 lỗi firmware và PC bị phát hiện; thêm 5/5 ở bộ kiểm thử đơn vị.

### Chưa làm
1. Build đầy đủ và nạp board trong Studio; cài component LCD (`GLIB Graphics Library`, `GLIB driver for Memory LCD`, `Monochrome Sharp Memory LCD`) nếu Studio không nhận từ `.slcp`.
2. Thử với **cảm biến thật** (đọc DS1307 qua I2C bit-bang và định thời DHT11 chưa được kiểm tra trên phần cứng).
3. Báo cáo đồ án phần Câu 1 theo phiếu chấm.
4. Hai điểm cộng (phân tích dữ liệu bằng đồ thị, app điện thoại), để sau theo yêu cầu.
5. Commit và push (các file mới chưa commit).

## 3. Thiết kế đã chốt

### Gói quảng bá BLE (27 byte, tên `ATT-01`)
`Flags(3) + Manufacturer Data (company 0x02FF): temp(2) hum(2) hh mm ss dd mm yy status seq + Name`
- Mọi số dạng **BCD** để Simplicity Connect hiện hex đọc như số thập phân. Ví dụ 27,3 °C là `02 73`, 60,5 % là `06 05`.
- Trường không hợp lệ hoặc không được chọn (`info_mask`) là `0xFF`.
- Tên tối đa 10 ký tự.

### Giao thức UART (nhiều byte ghi big-endian)
- PC gửi: `PING 0x01`, `GET_CONFIG 0x02`, `SET_CONFIG 0x03` (7 byte: chu kỳ lấy mẫu s, bộ lọc, info_mask, chu kỳ quảng bá ms, stream), `SET_TIME 0x04` (6 byte), `READ_NOW 0x05`.
- MCU trả: `ACK 0x81`, `CONFIG 0x82`, `REPORT 0x83` (13 byte: ngày giờ, nhiệt độ x10, độ ẩm x10, status, seq), `NAK 0x8F` (mã lỗi 1 độ dài, 2 tham số, 3 lệnh lạ, 4 RTC).
- Giới hạn: chu kỳ lấy mẫu 2 đến 3600 s; chu kỳ quảng bá 100 đến 10000 ms; bộ lọc 0, 1 (MA3), 2 (MA5); info_mask 1 đến 7.
- Giá trị mặc định: 2 s, MA3, mask 7, quảng bá 1000 ms, stream bật.
- Cổng UART là VCOM (PA05/PA06, 115200). Firmware **không in log chữ** để khỏi lẫn vào khung nhị phân.

### Khác
- DHT11: mỗi lần lấy mẫu chỉ đọc một lần; lỗi thì dùng lại giá trị cũ và đặt cờ `STALE`. Không tắt ngắt khi đọc để không làm hỏng radio BLE; sai bit được bắt bằng tổng kiểm tra.
- LED0 sáng khi quảng bá bắt đầu và nháy mỗi lần lấy mẫu (để biết chương trình đang chạy).
- Cấu hình PC gửi xuống **không lưu bền** (mất khi reset).

## 4. Rủi ro và điều chưa biết
- **Chưa có bằng chứng firmware chạy trên board.** Tôi không có cảm biến hay kết nối phần cứng; chỉ biên dịch và kiểm tra trên PC.
- Các board lab từng có vấn đề: một board stack Bluetooth không tạo sự kiện boot (kể cả firmware Lab 5), nghi do bootloader hoặc phần cứng. Nếu board không phát thì thử board khác.
- Thời gian DHT11 (đo bằng DWT) có thể bị ngắt BLE làm sai, được che bằng tổng kiểm tra và thử lại lần lấy mẫu sau.
- LED0, LED1 (PD02, PD03) và BTN0 (PB00) dùng chung chân với cảm biến, không bấm nút lúc đo.

## 5. Ghi chú Git và bảo mật
- Repo `v5_workspace`: nhánh `main` và `BLE_code` đã đẩy lên `hngngynt2005-byte/-AttendanceCard` (**repo công khai**). Mã cũ trong `AttendanceCard/app.c` có MSSV `23207069`; phiên bản mới dùng dữ liệu cảm biến, không còn MSSV.
- Các file mới viết trong phiên này **chưa commit**.
- Nhật ký phiên có một token GitHub bị in ra nhầm; người dùng đã được khuyên thu hồi. Không lưu token ở đây.

## 6. Việc kế tiếp (thứ tự đề xuất)
1. Trong Studio: Refresh project `AttendanceCard`, cài component LCD nếu cần, Build, sửa lỗi nếu có.
2. Nối cảm biến theo mục 1, nạp board, chạy `./att_pc ping` và `./att_pc monitor` (cần `usermod -aG dialout` nếu không mở được `/dev/ttyACM0`).
3. Kiểm tra gói quảng bá bằng Simplicity Connect (đọc BCD như số thập phân).
4. Viết báo cáo phần Câu 1.
5. Khi cần: hai điểm cộng.

## 7. Nhật ký bổ sung (02/12/2026)

### Cách chạy lại các kiểm thử
```bash
cd /home/thu/SimplicityStudio/v5_workspace/AttendanceCard_PC
make test        # dịch att_pc, test_firmware, fw_host rồi chạy 109 kiểm tra đơn vị + 63 kiểm tra đầu cuối
./tests/e2e.sh   # chỉ chạy phần đầu cuối (cần đã make att_pc tests/fw_host)
make clean
```
Mất khoảng 1 đến 2 phút. Cần `gcc`, `make`, `python3`; không cần board hay cảm biến.

### Lỗi tìm được và đã sửa trong lúc kiểm thử
- `att_pc.c`: `read_frame` bỏ mất các byte còn lại khi hai khung đến cùng lúc; đã chuyển sang bộ đệm nhận cố định `g_rx`.
- `att_pc.c`: cảnh báo "thiết bị áp dụng cấu hình khác yêu cầu" xuất hiện oan do `memcmp` cả byte đệm của struct; đã so sánh theo dạng đóng gói (`att_cfg_pack`).
- `dht11.c`: ngưỡng hợp lệ ban đầu quá chặt (độ ẩm 20 đến 90 %); đã nới thành độ ẩm 0 đến 100 %, nhiệt độ 0 đến 60 °C.

### Quyết định thiết kế cần nhớ
- Firmware **không in log chữ** qua UART để không lẫn vào khung nhị phân; muốn gỡ lỗi thì dùng LED hoặc tạm thêm log có chủ đích.
- DHT11 đọc **không tắt ngắt** để không làm hỏng radio BLE; bit sai được bắt bằng tổng kiểm tra và dùng lại giá trị cũ ở lần lấy mẫu sau.
- Mỗi lần lấy mẫu chỉ đọc DHT11 một lần (cảm biến cần cách nhau ít nhất 1 giây, chu kỳ tối thiểu 2 giây).
- Cấu hình PC gửi xuống không lưu bền; reset board về mặc định.
- Ứng dụng PC dùng `sqlite3_min.h` và liên kết `libsqlite3.so.0` vì máy không có `sqlite3.h`.
- Thử đột biến: 5/5 lỗi cố ý ở firmware và PC bị bộ kiểm thử phát hiện; 5/5 ở bộ kiểm thử đơn vị.

### Đang chờ người dùng
1. Build trong Studio và kết quả (Console) để xử lý lỗi nếu có; cài component LCD bằng giao diện nếu Studio không nhận.
2. Kết quả nạp board và nối cảm biến thật (log `./att_pc monitor`, ảnh Simplicity Connect).
3. Có commit các file mới không (hiện chưa commit; repo công khai).
4. Có viết báo cáo phần Câu 1 không (theo phiếu chấm: mục A đến H).

## 8. Đổi cảm biến: DHT11 -> quang trở (02/12/2026)

Theo yêu cầu: bỏ phần đo nhiệt độ/độ ẩm, thay bằng **quang trở (LDR) đọc bằng IADC**. Độ ẩm bỏ hẳn.
- Nối chân: PB00 (EXP 7) là ngõ ADC. Mạch 3V3 - LDR - nút PB00 - R 10k - GND (hoặc ngõ AO của module LDR; module đảo chiều thì đặt `ATT_LDR_INVERT 1`).
- Giá trị: phần trăm ánh sáng x10 (0..1000), tính theo `ATT_LDR_RAW_DARK` / `ATT_LDR_RAW_BRIGHT` trong `att_hw.h` (mặc định 0 và 4095, **cần hiệu chuẩn trên board**).
- Firmware: thêm `ldr.h/.c` (IADC, 8 mẫu lấy trung bình, tham chiếu VDD, gain 0.5x theo ví dụ của SDK); `.slcp` thêm component `emlib_iadc`, bỏ `dht11.c/.h` khỏi danh sách nguồn (hai file vẫn còn trong thư mục, chưa xoá).
- Giao thức: REPORT còn **11 byte** (bỏ độ ẩm); `ATT_INFO_LIGHT` = bit0, `ATT_INFO_TIME` = bit1, mask hợp lệ 1..3 (mặc định 3); cờ bit0 là `ATT_ST_LDR_OK`.
- Gói quảng bá: Manufacturer Data còn 10 byte dữ liệu (`light(2) hh mm ss dd mm yy status seq`), `len_manuf` = 13. Ví dụ 62,5 % là `06 25`, 100,0 % là `10 00`.
- PC: bảng `readings` dùng cột `light_pct` (CSDL cũ tự thêm cột); lệnh in "Sang=..", `stats` in "Anh sang (%)".
- Kiểm thử: `make test` đạt 119 kiểm tra đơn vị + 62 kiểm tra đầu cuối. Firmware đã biên dịch sạch bằng ARM GCC (`-Wall -Wextra`).
- **Chưa kiểm chứng trên board**: thang đo IADC (gain 0.5x với tham chiếu VDD: nếu giá trị ADC không chạm 4095 khi sáng hết cỡ thì chỉnh `ATT_LDR_RAW_BRIGHT`), việc cấp bus analog `GPIO->ABUSALLOC` cho PB00.

## 9. Đổi quang trở -> RFID RC522 (02/12/2026)

Theo yêu cầu: bỏ quang trở, dùng **RC522 (MFRC522, 13,56 MHz, SPI)**. Đã xóa `ldr.c/.h` (và `dht11.c/.h` trước đó); bỏ `emlib_iadc` khỏi `.slcp`.
- Dữ liệu: mỗi **lần quẹt thẻ** là một bản ghi (UID + giờ TinyRTC); không quẹt thì không có bản ghi. (Câu hỏi về dạng dữ liệu chưa được trả lời, tôi chọn mặc định này; đổi được nếu muốn đọc UID liên tục.)
- Nối chân (RC522 chỉ 3V3): SCK PB01, MOSI PB00, MISO PC01, SDA(CS) PA04, RST nối 3V3. **Không dùng PC00..PC03** vì LCD mainboard dùng chung PC00, PC02, PC03. Số EXP của PA04 chưa xác nhận, cần xem sơ đồ BRD4001A. Chân sửa trong `att_hw.h`.
- Firmware: `rc522.h/.c` (SPI bit-bang, WUPA, chống va chạm, chọn thẻ cascade 1 và 2, HLTA, CRC_A phần mềm); UID 4 và 7 byte, 10 byte không hỗ trợ. Dò mỗi 100 ms.
- Quy tắc sự kiện: thẻ khác lần trước, hoặc cùng thẻ đặt lại sau khi đã rút ra và quá khoảng chống lặp (`--period`, mặc định 2 s). Thẻ giữ nguyên trên đầu đọc chỉ tính một lần. Mất chip thì thử khởi tạo lại mỗi 2 s.
- Giao thức: CONFIG còn 6 byte (**bỏ trường bộ lọc**), REPORT 17 byte (`uid_len`, `uid[7]`); status: bit0 RC522 OK, bit1 RTC OK, bit2 có thẻ. `att_filter.c/.h` vẫn còn trong project (không dùng trong app, vẫn có test).
- Quảng bá BLE: `uid_len(1) uid(7) hh mm ss dd mm yy status seq`, `len_manuf` = 19, tên tối đa **6 ký tự** (gói đầy 31 byte). UID là byte thô, giờ ngày là BCD.
- PC: cột `uid` (hex) thay cho `light_pct`; `stats` thêm thống kê theo từng thẻ; `monitor` chỉ ping sau 30 s im lặng.
- Kiểm thử: `make test` đạt 116 đơn vị (có vector CRC_A của chuẩn) + 71 đầu cuối. Thử đột biến: bỏ khoảng chống lặp, hoặc cho thẻ giữ lâu báo lặp, đều bị phát hiện. Firmware biên dịch sạch bằng ARM GCC.
- **Chưa kiểm chứng trên board**: toàn bộ chuỗi thanh ghi/định thời của RC522 và SPI bit-bang (mô hình thử là hàm giả `rc522_read_uid`), chân PA04 và PC01, việc LCD vẫn chạy bình thường khi RC522 hoạt động.

### 9b. Đối chiếu chân với UG427 (02/12/2026, file `anh_chanboard.pdf` trong thư mục project)
- Xác nhận: EXP 7 PB00, 9 PB01, 11 PD02, 13 PD03, 6 PC01, 20 3V3, 1 GND. EXP 3, 5, 15, 16 là NC. **PA04 không có trên EXP**, chỉ có ở pad P22 (mép dưới BRD4001A, cần cắm/hàn chân).
- Phát hiện: PA04 và PC01 là CTS/RTS của VCOM (config cũ bật CTS+RTS). Đã đổi `SL_IOSTREAM_USART_VCOM_FLOW_CONTROL_TYPE` sang `usartHwFlowControlNone` để dùng hai chân này cho RC522.
- Chưa build lại trong Studio sau thay đổi này; chưa thử UART VCOM khi tắt điều khiển luồng trên board.
- `anh_chanboard.pdf` là tài liệu của Silicon Labs, không nên commit lên repo công khai.
