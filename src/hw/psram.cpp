// 8MB APS6404 PSRAM on QMI chip-select 1 (GP47).
//
// The SDK (2.2) has no PSRAM bring-up, so this follows the approach used by
// MicroPython's rp2 port and SparkFun's RP2350 boards (both MIT): identify the
// chip in QMI direct mode, switch it to QPI, then program the M1 window timing
// and quad read/write commands and make it writable through the XIP cache.
//
// The SDK's flash_range_erase/program clean the XIP cache and save/restore the
// CS1 setup, so flash writes are safe once this has run.
#include "hw/psram.h"

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/structs/qmi.h"
#include "hardware/structs/xip_ctrl.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

namespace {

size_t psram_bytes = 0;
size_t psram_used = 0;

size_t __no_inline_not_in_flash_func(detect)() {
  // Direct mode at a slow clock, so it works whatever state the chip is in.
  qmi_hw->direct_csr = 30 << QMI_DIRECT_CSR_CLKDIV_LSB | QMI_DIRECT_CSR_EN_BITS;
  while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}

  // Leave QPI mode, in case we're re-initialising after a soft reset.
  qmi_hw->direct_csr |= QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
  qmi_hw->direct_tx = QMI_DIRECT_TX_OE_BITS | QMI_DIRECT_TX_IWIDTH_VALUE_Q << QMI_DIRECT_TX_IWIDTH_LSB | 0xF5;
  while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}
  (void)qmi_hw->direct_rx;
  qmi_hw->direct_csr &= ~QMI_DIRECT_CSR_ASSERT_CS1N_BITS;

  // Read ID (0x9F): 3 address bytes, then MFID (KGD) and EID.
  qmi_hw->direct_csr |= QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
  uint8_t kgd = 0, eid = 0;
  for (int i = 0; i < 7; i++) {
    qmi_hw->direct_tx = i == 0 ? 0x9F : 0xFF;
    while (!(qmi_hw->direct_csr & QMI_DIRECT_CSR_TXEMPTY_BITS)) {}
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}
    uint8_t v = (uint8_t)qmi_hw->direct_rx;
    if (i == 5) kgd = v;
    if (i == 6) eid = v;
  }
  qmi_hw->direct_csr &= ~(QMI_DIRECT_CSR_ASSERT_CS1N_BITS | QMI_DIRECT_CSR_EN_BITS);

  if (kgd != 0x5D) return 0;
  size_t size = 1024 * 1024;
  uint8_t size_id = eid >> 5;
  if (eid == 0x26 || size_id == 2) size *= 8;
  else if (size_id == 0) size *= 2;
  else if (size_id == 1) size *= 4;
  return size;
}

// Everything between enabling QMI direct mode and turning it off must run from
// SRAM with no calls into flash (not even libgcc helpers such as 64-bit divide):
// flash can't be read while direct mode is on, and the core just stalls. So the
// timing word is computed by the caller beforehand.
size_t __no_inline_not_in_flash_func(setup)(uint32_t timing) {
  size_t size = detect();
  if (!size) return 0;

  // Enter QPI mode.
  qmi_hw->direct_csr = 10 << QMI_DIRECT_CSR_CLKDIV_LSB | QMI_DIRECT_CSR_EN_BITS | QMI_DIRECT_CSR_AUTO_CS1N_BITS;
  while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}
  qmi_hw->direct_tx = QMI_DIRECT_TX_NOPUSH_BITS | 0x35;
  while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}

  qmi_hw->m[1].timing = timing;

  // Quad read 0xEB with 6 dummy clocks, quad write 0x38.
  qmi_hw->m[1].rfmt = QMI_M0_RFMT_PREFIX_WIDTH_VALUE_Q << QMI_M0_RFMT_PREFIX_WIDTH_LSB |
                      QMI_M0_RFMT_ADDR_WIDTH_VALUE_Q << QMI_M0_RFMT_ADDR_WIDTH_LSB |
                      QMI_M0_RFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M0_RFMT_SUFFIX_WIDTH_LSB |
                      QMI_M0_RFMT_DUMMY_WIDTH_VALUE_Q << QMI_M0_RFMT_DUMMY_WIDTH_LSB |
                      QMI_M0_RFMT_DATA_WIDTH_VALUE_Q << QMI_M0_RFMT_DATA_WIDTH_LSB |
                      QMI_M0_RFMT_PREFIX_LEN_VALUE_8 << QMI_M0_RFMT_PREFIX_LEN_LSB |
                      6 << QMI_M0_RFMT_DUMMY_LEN_LSB;
  qmi_hw->m[1].rcmd = 0xEB;
  qmi_hw->m[1].wfmt = QMI_M0_WFMT_PREFIX_WIDTH_VALUE_Q << QMI_M0_WFMT_PREFIX_WIDTH_LSB |
                      QMI_M0_WFMT_ADDR_WIDTH_VALUE_Q << QMI_M0_WFMT_ADDR_WIDTH_LSB |
                      QMI_M0_WFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M0_WFMT_SUFFIX_WIDTH_LSB |
                      QMI_M0_WFMT_DUMMY_WIDTH_VALUE_Q << QMI_M0_WFMT_DUMMY_WIDTH_LSB |
                      QMI_M0_WFMT_DATA_WIDTH_VALUE_Q << QMI_M0_WFMT_DATA_WIDTH_LSB |
                      QMI_M0_WFMT_PREFIX_LEN_VALUE_8 << QMI_M0_WFMT_PREFIX_LEN_LSB;
  qmi_hw->m[1].wcmd = 0x38;

  qmi_hw->direct_csr = 0;
  hw_set_bits(&xip_ctrl_hw->ctrl, XIP_CTRL_WRITABLE_M1_BITS);
  return size;
}

}  // namespace

namespace psram {

// Timing for the APS6404: max 133MHz, CS low for at most 8us, high for at least
// 18ns, and a 1024-byte page break.
static uint32_t timing_word() {
  const int max_hz = 133000000;
  const int sys_hz = (int)clock_get_hz(clk_sys);
  int div = (sys_hz + max_hz - 1) / max_hz;
  if (div == 1 && sys_hz > 100000000) div = 2;
  int rxdelay = div;
  if (sys_hz / div > 100000000) rxdelay += 1;
  const int period_fs = (int)(1000000000000000ll / sys_hz);
  const int max_select = (125 * 1000000) / period_fs;  // 8000ns / 64 cycles
  const int min_deselect = (18 * 1000000 + (period_fs - 1)) / period_fs - (div + 1) / 2;
  return 1u << QMI_M1_TIMING_COOLDOWN_LSB | QMI_M1_TIMING_PAGEBREAK_VALUE_1024 << QMI_M1_TIMING_PAGEBREAK_LSB |
         (uint32_t)max_select << QMI_M1_TIMING_MAX_SELECT_LSB |
         (uint32_t)min_deselect << QMI_M1_TIMING_MIN_DESELECT_LSB | (uint32_t)rxdelay << QMI_M1_TIMING_RXDELAY_LSB |
         (uint32_t)div << QMI_M1_TIMING_CLKDIV_LSB;
}

size_t init() {
  uint32_t timing = timing_word();
  gpio_set_function(PRESTO_PSRAM_CS, GPIO_FUNC_XIP_CS1);
  uint32_t irq = save_and_disable_interrupts();
  psram_bytes = setup(timing);
  restore_interrupts(irq);
  return psram_bytes;
}

size_t size() { return psram_bytes; }
size_t used() { return psram_used; }

void *alloc(size_t bytes) {
  bytes = (bytes + 31) & ~(size_t)31;  // cache-line aligned
  if (psram_used + bytes > psram_bytes) return nullptr;
  void *p = (void *)(BASE + psram_used);
  psram_used += bytes;
  return p;
}

// Writes a pattern over `bytes` (from the top of PSRAM, clear of allocations) and
// reads it back. Returns the number of mismatched words.
uint32_t self_test(size_t bytes) {
  if (!psram_bytes) return 0xFFFFFFFF;
  if (bytes > psram_bytes - psram_used) bytes = psram_bytes - psram_used;
  volatile uint32_t *p = (volatile uint32_t *)(BASE + psram_bytes - bytes);
  size_t n = bytes / 4;
  for (size_t i = 0; i < n; i++) p[i] = (uint32_t)i * 2654435761u ^ 0xA5A5A5A5u;
  uint32_t bad = 0;
  for (size_t i = 0; i < n; i++)
    if (p[i] != ((uint32_t)i * 2654435761u ^ 0xA5A5A5A5u)) bad++;
  return bad;
}

}  // namespace psram
