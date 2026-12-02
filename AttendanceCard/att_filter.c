/***************************************************************************//**
 * @file att_filter.c
 ******************************************************************************/
#include <string.h>
#include "att_filter.h"
#include "att_proto.h"

void att_filter_init(att_filter_t *f, uint8_t mode)
{
  memset(f, 0, sizeof(*f));
  switch (mode) {
    case ATT_FILTER_MA3:
      f->window = 3;
      break;
    case ATT_FILTER_MA5:
      f->window = 5;
      break;
    default:
      f->window = 1;
      break;
  }
}

int32_t att_filter_update(att_filter_t *f, int32_t sample)
{
  f->buf[f->head] = sample;
  f->head = (uint8_t)((f->head + 1) % f->window);
  if (f->count < f->window) {
    f->count++;
  }

  int32_t sum = 0;
  for (uint8_t i = 0; i < f->count; i++) {
    sum += f->buf[i];
  }
  // Làm tròn tới số nguyên gần nhất (đúng cả với số âm)
  int32_t n = f->count;
  return (sum >= 0) ? (sum + n / 2) / n : -((-sum + n / 2) / n);
}
