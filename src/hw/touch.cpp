// FT6236-class capacitive touch controller (I2C1, address 0x48), ported from
// Pimoroni's touch.py.
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "hw/board.h"
#include "pico/stdlib.h"

namespace {
bool down = false;
int last_x = 0, last_y = 0;
int errors = 0;
uint32_t backoff_until = 0;

void recover_bus() {
  // A controller interrupted mid-transfer can hold SDA low; clock it free.
  gpio_set_function(PRESTO_TOUCH_SCL, GPIO_FUNC_SIO);
  gpio_set_function(PRESTO_TOUCH_SDA, GPIO_FUNC_SIO);
  gpio_set_dir(PRESTO_TOUCH_SDA, GPIO_IN);
  gpio_set_dir(PRESTO_TOUCH_SCL, GPIO_OUT);
  for (int i = 0; i < 9 && !gpio_get(PRESTO_TOUCH_SDA); i++) {
    gpio_put(PRESTO_TOUCH_SCL, 0);
    sleep_us(5);
    gpio_put(PRESTO_TOUCH_SCL, 1);
    sleep_us(5);
  }
  gpio_set_function(PRESTO_TOUCH_SDA, GPIO_FUNC_I2C);
  gpio_set_function(PRESTO_TOUCH_SCL, GPIO_FUNC_I2C);
}
}  // namespace

namespace board {

void touch_init() {
  i2c_init(i2c1, 400 * 1000);
  gpio_set_function(PRESTO_TOUCH_SDA, GPIO_FUNC_I2C);
  gpio_set_function(PRESTO_TOUCH_SCL, GPIO_FUNC_I2C);
  gpio_pull_up(PRESTO_TOUCH_SDA);
  gpio_pull_up(PRESTO_TOUCH_SCL);
  gpio_init(PRESTO_TOUCH_INT);
  gpio_set_dir(PRESTO_TOUCH_INT, GPIO_IN);
  gpio_pull_up(PRESTO_TOUCH_INT);
}

bool touch_read(int &x, int &y) {
  uint32_t now = to_ms_since_boot(get_absolute_time());
  if ((int32_t)(backoff_until - now) > 0) {
    x = last_x; y = last_y;
    return false;
  }
  // INT is low while there's a touch; keep polling until we've seen the lift.
  if (gpio_get(PRESTO_TOUCH_INT) && !down) return false;

  uint8_t reg = 0, buf[15];
  int r = i2c_write_timeout_us(i2c1, PRESTO_TOUCH_ADDR, &reg, 1, true, 2000);
  if (r == 1) r = i2c_read_timeout_us(i2c1, PRESTO_TOUCH_ADDR, buf, sizeof buf, false, 4000);
  if (r != (int)sizeof buf) {
    if (++errors > 1) recover_bus();
    backoff_until = now + 100;
    down = false;
    return false;
  }
  errors = 0;

  int touches = buf[2] & 0x0F;
  bool d = false;
  if (touches > 0) {
    const uint8_t *p = buf + 3;
    int event = p[0] >> 6;
    int tx = ((p[0] & 0x0F) << 8) | p[1];
    int ty = ((p[2] & 0x0F) << 8) | p[3];
    d = event != 0b11 && event != 0b01;
    if (tx > 479) tx = 479;
    if (ty > 479) ty = 479;
    last_x = tx;
    last_y = ty;
  }
  down = d;
  x = last_x;
  y = last_y;
  return d;
}

}  // namespace board
