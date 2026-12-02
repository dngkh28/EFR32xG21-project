/***************************************************************************//**
 * @file att_filter.h
 * @brief Bộ lọc trung bình trượt (moving average) cho giá trị ánh sáng.
 ******************************************************************************/
#ifndef ATT_FILTER_H
#define ATT_FILTER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ATT_FILTER_MAX_WINDOW 5

typedef struct {
  int32_t  buf[ATT_FILTER_MAX_WINDOW];
  uint8_t  window;    // 1 (không lọc), 3 hoặc 5
  uint8_t  count;     // số mẫu hiện có (<= window)
  uint8_t  head;      // vị trí ghi kế tiếp
} att_filter_t;

// mode: ATT_FILTER_NONE / MA3 / MA5 (xem att_proto.h). Gọi lại để đổi chế độ, sẽ xoá lịch sử.
void att_filter_init(att_filter_t *f, uint8_t mode);

// Thêm mẫu mới, trả về giá trị đã lọc (làm tròn). Khi chưa đủ mẫu thì lấy trung bình số mẫu đang có.
int32_t att_filter_update(att_filter_t *f, int32_t sample);

#ifdef __cplusplus
}
#endif

#endif // ATT_FILTER_H
