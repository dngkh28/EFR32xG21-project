/***************************************************************************//**
 * @file rc522.h
 * @brief Driver đầu đọc RFID/NFC 13,56 MHz RC522 (IC MFRC522), giao tiếp SPI bit-bang.
 *
 * Đọc UID thẻ ISO 14443-A (Mifare 1K/4K, Ultralight, NTAG...): UID 4 byte (cascade 1)
 * hoặc 7 byte (cascade 2). Thẻ có UID 10 byte không được hỗ trợ.
 *
 * Trình tự mỗi lần đọc: WUPA -> chống va chạm + chọn thẻ theo từng cấp cascade -> HLTA.
 * CRC_A tính bằng phần mềm. Phần tính toán (CRC_A, BCC, ghép UID) tách khỏi phần phần cứng
 * để kiểm thử trên PC.
 ******************************************************************************/
#ifndef RC522_H
#define RC522_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RC522_UID_MAX  7

typedef struct {
  uint8_t len;                   // 4 hoặc 7
  uint8_t bytes[RC522_UID_MAX];
} rc522_uid_t;

typedef enum {
  RC522_OK = 0,
  RC522_ERR_NO_CARD,             // không có thẻ trả lời WUPA
  RC522_ERR_CHIP,                // không giao tiếp được với chip RC522
  RC522_ERR_PROTO                // va chạm, sai BCC/CRC, hoặc UID 10 byte
} rc522_result_t;

// ---- phần tính toán thuần tuý (kiểm thử trên PC) ----

// CRC_A của ISO 14443-3 (khởi tạo 0x6363). Gửi byte thấp trước.
uint16_t rc522_crc_a(const uint8_t *data, size_t len);

// BCC: byte thứ 5 phải bằng XOR của 4 byte đầu.
bool rc522_bcc_ok(const uint8_t b[5]);

// Ghép UID từ phản hồi chống va chạm. cl1 là 5 byte (4 UID/CT + BCC) của cấp 1.
// Nếu cl1[0] == 0x88 (cascade tag) thì UID 7 byte và cần cl2 (5 byte của cấp 2), ngược lại cl2 có thể NULL.
// Trả false nếu BCC sai hoặc thiếu cl2.
bool rc522_assemble_uid(const uint8_t cl1[5], const uint8_t cl2[5], rc522_uid_t *u);

#ifndef RC522_HOST_TEST
// Cấu hình chân, reset mềm chip, bật anten. Trả true nếu chip trả lời VersionReg hợp lệ.
bool rc522_init(void);

// Chip có đang trả lời không (đọc VersionReg: 0x91, 0x92 hoặc 0x88 là hợp lệ).
bool rc522_present(void);

// Một lần dò thẻ (khoảng vài ms, chặn). Thẻ được cho về trạng thái HALT sau khi đọc.
rc522_result_t rc522_read_uid(rc522_uid_t *u);
#endif

#ifdef __cplusplus
}
#endif

#endif // RC522_H
