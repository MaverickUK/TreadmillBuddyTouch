// hal.h on the Presto: time, clock, 433MHz transmitter, flash store, LEDs, piezo.
#include <string.h>
#include <time.h>

#include "hal.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/flash.h"
#include "hardware/pio.h"
#include "hardware/pwm.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "hw/board.h"
#include "hw/rf_codes.h"
#include "pico/aon_timer.h"
#include "pico/stdlib.h"
#include "rf_tx.pio.h"
#include "ws2812.pio.h"

// Both PIO programs drive pins in the upper bank (GP33 LEDs, GP40 RF), so they
// share pio0 with its GPIO base moved to 16. The display owns pio1.
static PIO const io_pio = pio0;

// --- time ----------------------------------------------------------------------------

namespace hal {
uint32_t millis() { return to_ms_since_boot(get_absolute_time()); }
uint64_t micros() { return time_us_64(); }
}  // namespace hal

// --- clock (always-on timer, keeps running across soft resets) --------------------------

static bool clock_ok = false;

void board::clock_init() {
  // If the AON timer survived a reset (e.g. a firmware update) it still has the time
  clock_ok = aon_timer_is_running();
  if (clock_ok) {
    struct timespec ts;
    aon_timer_get_time(&ts);
    if (ts.tv_sec < 1700000000) clock_ok = false;  // never set
  }
}

namespace hal {
bool clock_valid() { return clock_ok; }

int64_t clock_utc() {
  struct timespec ts;
  if (!aon_timer_is_running() || !aon_timer_get_time(&ts)) return 0;
  return ts.tv_sec;
}

void clock_set_utc(int64_t e) {
  struct timespec ts = {(time_t)e, 0};
  if (aon_timer_is_running()) aon_timer_set_time(&ts);
  else aon_timer_start(&ts);
  clock_ok = true;
}
}  // namespace hal

// --- 433MHz transmitter on the Qw/ST SDA pin ---------------------------------------------

namespace {
constexpr int RF_PIN = PRESTO_QWST_SDA;
uint rf_sm;
int rf_dma = -1;
uint32_t rf_words[2 + 50 * 20 + 2];
uint64_t rf_done_at = 0;

int append(uint32_t *out, int n, const uint16_t *t, int count) {
  for (int i = 0; i < count; i++) {
    uint32_t level = (i & 1) ? 0 : 1;  // marks then spaces
    uint32_t dur = t[i] > 3 ? t[i] - 3 : 0;
    out[n++] = (dur << 1) | level;
  }
  return n;
}

void rf_init() {
  gpio_init(RF_PIN);
  gpio_set_dir(RF_PIN, GPIO_OUT);
  gpio_put(RF_PIN, 0);  // idle low so the transmitter stays silent

  uint offset = pio_add_program(io_pio, &rf_tx_program);
  rf_sm = pio_claim_unused_sm(io_pio, true);
  pio_sm_config c = rf_tx_program_get_default_config(offset);
  sm_config_set_out_pins(&c, RF_PIN, 1);
  sm_config_set_out_shift(&c, true, true, 32);
  sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
  sm_config_set_clkdiv(&c, clock_get_hz(clk_sys) / 1000000.0f);
  pio_gpio_init(io_pio, RF_PIN);
  pio_sm_set_pins_with_mask64(io_pio, rf_sm, 0, 1ull << RF_PIN);
  pio_sm_set_consecutive_pindirs(io_pio, rf_sm, RF_PIN, 1, true);
  pio_sm_init(io_pio, rf_sm, offset, &c);
  pio_sm_set_enabled(io_pio, rf_sm, true);

  rf_dma = dma_claim_unused_channel(true);
  dma_channel_config d = dma_channel_get_default_config(rf_dma);
  channel_config_set_transfer_data_size(&d, DMA_SIZE_32);
  channel_config_set_read_increment(&d, true);
  channel_config_set_write_increment(&d, false);
  channel_config_set_dreq(&d, pio_get_dreq(io_pio, rf_sm, true));
  dma_channel_configure(rf_dma, &d, &io_pio->txf[rf_sm], rf_words, 0, false);
}
}  // namespace

namespace hal {

bool rf_busy() {
  return dma_channel_is_busy(rf_dma) || time_us_64() < rf_done_at;
}

bool rf_send(RfCode code, uint8_t repeats) {
  if (rf_busy()) return false;
  const uint16_t *t;
  int count;
  switch (code) {
    case RfCode::Start: t = rf_codes::START; count = sizeof rf_codes::START / 2; break;
    case RfCode::Stop: t = rf_codes::STOP; count = sizeof rf_codes::STOP / 2; break;
    case RfCode::SpeedUp: t = rf_codes::SPEED_UP; count = sizeof rf_codes::SPEED_UP / 2; break;
    default: t = rf_codes::SPEED_DOWN; count = sizeof rf_codes::SPEED_DOWN / 2; break;
  }
  if (repeats < 1) repeats = 1;
  if (repeats > 20) repeats = 20;
  int n = append(rf_words, 0, rf_codes::LEAD_SYNC, 2);
  for (int r = 0; r < repeats; r++) n = append(rf_words, n, t, count);
  uint64_t total_us = 0;
  for (int i = 0; i < n; i++) total_us += (rf_words[i] >> 1) + 3;
  rf_done_at = time_us_64() + total_us + 1000;
  dma_channel_transfer_from_buffer_now(rf_dma, rf_words, n);
  return true;
}

}  // namespace hal

// --- flash store: the top 512KB of the 16MB flash ----------------------------------------

namespace {
constexpr uint32_t STORE_BASE = PICO_FLASH_SIZE_BYTES - hal::STORE_SIZE;
}

namespace hal {

void store_read(uint32_t off, void *dst, size_t len) {
  memcpy(dst, (const void *)(XIP_BASE + STORE_BASE + off), len);
}

// Core 1 only runs RAM code (see display.cpp), so disabling interrupts on this
// core is all that's needed to keep XIP quiet while the flash is busy.
void store_erase(uint32_t off, size_t len) {
  // One sector per critical section, so a large erase (clearing the log) never holds
  // interrupts off on core 0 for more than ~50 ms at a time.
  for (size_t done = 0; done < len; done += STORE_SECTOR) {
    uint32_t s = save_and_disable_interrupts();
    flash_range_erase(STORE_BASE + off + done, STORE_SECTOR);
    restore_interrupts(s);
    watchdog_update();  // wiping the whole store takes several seconds
  }
}

void store_program(uint32_t off, const void *src, size_t len) {
  uint32_t s = save_and_disable_interrupts();
  flash_range_program(STORE_BASE + off, (const uint8_t *)src, len);
  restore_interrupts(s);
}

}  // namespace hal

// --- rear LEDs (7x WS2812 on GP33) -------------------------------------------------------

namespace {
uint led_sm;
uint32_t led_last = 0xFFFFFFFF;

void leds_init() {
  uint offset = pio_add_program(io_pio, &ws2812_program);
  led_sm = pio_claim_unused_sm(io_pio, true);
  pio_gpio_init(io_pio, PRESTO_LED_DATA);
  pio_sm_set_consecutive_pindirs(io_pio, led_sm, PRESTO_LED_DATA, 1, true);
  pio_sm_config c = ws2812_program_get_default_config(offset);
  sm_config_set_sideset_pins(&c, PRESTO_LED_DATA);
  sm_config_set_out_shift(&c, false, true, 24);
  sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
  int cycles = ws2812_T1 + ws2812_T2 + ws2812_T3;
  sm_config_set_clkdiv(&c, clock_get_hz(clk_sys) / (800000.0f * cycles));
  pio_sm_init(io_pio, led_sm, offset, &c);
  pio_sm_set_enabled(io_pio, led_sm, true);
}
}  // namespace

namespace hal {
void leds(uint8_t r, uint8_t g, uint8_t b) {
  uint32_t grb = ((uint32_t)g << 16) | ((uint32_t)r << 8) | b;
  if (grb == led_last) return;
  led_last = grb;
  for (int i = 0; i < PRESTO_LED_COUNT; i++) pio_sm_put_blocking(io_pio, led_sm, grb << 8);
}

void leds_each(const uint32_t *rgb, int n) {
  led_last = 0xFFFFFFFF;  // force the next leds() call to send
  for (int i = 0; i < PRESTO_LED_COUNT; i++) {
    uint32_t c = i < n ? rgb[i] : 0;
    uint32_t grb = ((c >> 8) & 0xFF) << 16 | ((c >> 16) & 0xFF) << 8 | (c & 0xFF);
    pio_sm_put_blocking(io_pio, led_sm, grb << 8);
  }
}

void backlight(uint8_t percent) {
  if (percent > 100) percent = 100;
  board::set_backlight_raw((uint8_t)(percent * 255 / 100));
}
}  // namespace hal

// --- piezo ----------------------------------------------------------------------------------

namespace {
struct Note { uint16_t hz, ms; };
Note notes[16];
int note_head = 0, note_len = 0;
uint32_t note_end = 0;
bool note_playing = false;
volatile bool clicking = false;
uint buzz_slice;

// duty: percent of each cycle the piezo is driven; 50 is loudest, lower is quieter
void buzz(uint16_t hz, uint8_t duty = 50) {
  if (!hz) {
    pwm_set_gpio_level(PRESTO_BUZZER, 0);
    return;
  }
  uint32_t sys = clock_get_hz(clk_sys);
  float div = sys / (hz * 4096.0f);
  if (div < 1) div = 1;
  pwm_set_clkdiv(buzz_slice, div);
  uint32_t wrap = (uint32_t)(sys / (div * hz)) - 1;
  if (wrap > 65535) wrap = 65535;
  pwm_set_wrap(buzz_slice, wrap);
  pwm_set_gpio_level(PRESTO_BUZZER, wrap * duty / 100);
}

int64_t click_end(alarm_id_t, void *) {
  if (clicking) {  // a note may have taken the buzzer over meanwhile
    clicking = false;
    pwm_set_gpio_level(PRESTO_BUZZER, 0);
  }
  return 0;
}

void buzzer_init() {
  gpio_set_function(PRESTO_BUZZER, GPIO_FUNC_PWM);
  buzz_slice = pwm_gpio_to_slice_num(PRESTO_BUZZER);
  pwm_config c = pwm_get_default_config();
  pwm_init(buzz_slice, &c, true);
  pwm_set_gpio_level(PRESTO_BUZZER, 0);
}
}  // namespace

namespace hal {
void tone(uint16_t hz, uint16_t ms) {
  if (note_len >= 16) return;
  notes[(note_head + note_len) % 16] = {hz, ms};
  note_len++;
}

void click(uint16_t hz, uint16_t us, uint8_t duty) {
  if (note_playing || note_len || clicking) return;  // never cut into a chime
  clicking = true;
  buzz(hz, duty);
  if (add_alarm_in_us(us, click_end, nullptr, true) <= 0) click_end(0, nullptr);
}

void tone_update() {
  uint32_t now = millis();
  if (note_playing && (int32_t)(now - note_end) < 0) return;
  if (note_len == 0) {
    if (note_playing) { buzz(0); note_playing = false; }
    return;
  }
  Note n = notes[note_head];
  note_head = (note_head + 1) % 16;
  note_len--;
  clicking = false;
  buzz(n.hz);
  note_end = now + n.ms;
  note_playing = true;
}
}  // namespace hal

void board::outputs_init() {
  pio_set_gpio_base(io_pio, 16);
  rf_init();
  leds_init();
  buzzer_init();
  hal::leds(0, 0, 0);
}
