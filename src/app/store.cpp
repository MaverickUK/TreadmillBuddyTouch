#include "app/store.h"

#include <stddef.h>
#include <string.h>

#include "hal.h"

Settings g_settings;

namespace {

constexpr uint32_t HEADER = 0x00000;
constexpr uint32_t SETTINGS_A = 0x01000;
constexpr uint32_t SETTINGS_B = 0x02000;
constexpr uint32_t CKPT = 0x03000;
constexpr uint32_t CKPT_SECTORS = 2;
constexpr uint32_t LOG = 0x08000;
constexpr uint32_t LOG_SECTORS = (hal::STORE_SIZE - LOG) / hal::STORE_SECTOR;
constexpr uint32_t LOG_PER_SECTOR = hal::STORE_SECTOR / sizeof(SessionRecord);
constexpr uint32_t LOG_SLOTS = LOG_SECTORS * LOG_PER_SECTOR;
constexpr uint32_t CKPT_PER_SECTOR = hal::STORE_SECTOR / sizeof(Checkpoint);
constexpr uint32_t CKPT_SLOTS = CKPT_SECTORS * CKPT_PER_SECTOR;

constexpr uint32_t FORMAT_MAGIC = 0x31504254;  // "TBP1"
constexpr uint32_t SETTINGS_MAGIC = 0x54455354;
constexpr uint16_t RECORD_MAGIC = 0x5E55;
constexpr uint32_t CKPT_MAGIC = 0xC4EC4901;

struct Header {
  uint32_t magic;
  uint32_t version;
};

struct SettingsBlob {
  uint32_t magic;
  uint32_t seq;
  uint32_t size;
  Settings s;
  uint32_t crc;
};
constexpr size_t BLOB_BYTES = (sizeof(SettingsBlob) + hal::STORE_PAGE - 1) / hal::STORE_PAGE * hal::STORE_PAGE;
static_assert(BLOB_BYTES <= hal::STORE_SECTOR, "settings too big");

uint32_t settings_seq = 0;
bool settings_in_b = false;
bool dirty = false;
uint32_t dirty_since = 0;

uint32_t log_head = 0;      // next free slot
uint16_t log_seq = 0;
uint32_t ckpt_head = 0;
uint32_t ckpt_seq = 0;

uint8_t page[hal::STORE_PAGE];

uint32_t crc32(const void *data, size_t n) {
  const uint8_t *p = (const uint8_t *)data;
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; i++) {
    c ^= p[i];
    for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
  }
  return ~c;
}

// Writes a small record into already-erased flash: read the page, merge, re-program.
// Programming only clears bits, so rewriting existing bytes with the same value is safe.
void write_small(uint32_t offset, const void *data, size_t len) {
  uint32_t base = offset & ~(hal::STORE_PAGE - 1);
  hal::store_read(base, page, sizeof page);
  memcpy(page + (offset - base), data, len);
  hal::store_program(base, page, sizeof page);
}

bool is_erased(uint32_t offset, size_t len) {
  uint8_t buf[64];
  while (len) {
    size_t n = len < sizeof buf ? len : sizeof buf;
    hal::store_read(offset, buf, n);
    for (size_t i = 0; i < n; i++) if (buf[i] != 0xFF) return false;
    offset += n;
    len -= n;
  }
  return true;
}

// A blob written by an older firmware has a smaller Settings (fields are only
// ever appended): load what it has over the defaults. Its CRC follows its data.
static_assert(offsetof(Settings, off_min) == SETTINGS_SIZE_2_1, "2.2 fields must follow the 2.1 layout");

bool read_blob(uint32_t at, SettingsBlob &b) {
  hal::store_read(at, &b, 12);
  if (b.magic != SETTINGS_MAGIC || b.size < 64 || b.size > sizeof(Settings)) return false;
  b.s = Settings();
  hal::store_read(at + 12, &b.s, b.size);
  uint32_t crc;
  hal::store_read(at + 12 + b.size, &crc, 4);
  return crc32(&b.s, b.size) == crc;
}

uint32_t log_offset(uint32_t slot) { return LOG + slot * sizeof(SessionRecord); }
uint32_t ckpt_offset(uint32_t slot) { return CKPT + slot * sizeof(Checkpoint); }

void find_log_head() {
  // The head is the first empty slot that follows a used slot (the ring always
  // keeps the sector ahead of the head erased).
  bool any = false;
  uint32_t best = 0;
  uint16_t best_seq = 0;
  SessionRecord r;
  for (uint32_t i = 0; i < LOG_SLOTS; i++) {
    hal::store_read(log_offset(i), &r, sizeof r);
    if (r.magic != RECORD_MAGIC) continue;
    if (!any || (int16_t)(r.seq - best_seq) > 0) {
      best = i;
      best_seq = r.seq;
      any = true;
    }
  }
  log_head = any ? (best + 1) % LOG_SLOTS : 0;
  log_seq = any ? best_seq + 1 : 1;
}

void find_ckpt_head() {
  Checkpoint c;
  bool any = false;
  uint32_t best = 0;
  for (uint32_t i = 0; i < CKPT_SLOTS; i++) {
    hal::store_read(ckpt_offset(i), &c, sizeof c);
    if (c.magic != CKPT_MAGIC) continue;
    if (!any || (int32_t)(c.seq - ckpt_seq) > 0) {
      ckpt_seq = c.seq;
      best = i;
      any = true;
    }
  }
  ckpt_head = any ? (best + 1) % CKPT_SLOTS : 0;
  if (!any) ckpt_seq = 0;
}

}  // namespace

void store_init() {
  Header h;
  hal::store_read(HEADER, &h, sizeof h);
  if (h.magic != FORMAT_MAGIC || h.version != 1) {
    // First boot (or a different firmware used this flash): wipe our region
    hal::store_erase(0, hal::STORE_SIZE);
    h.magic = FORMAT_MAGIC;
    h.version = 1;
    write_small(HEADER, &h, sizeof h);
  }
  find_log_head();
  find_ckpt_head();
}

// One buffer for loading and saving: SRAM is tight.
alignas(4) static uint8_t blob_buf[BLOB_BYTES];

// Settings saved by an older firmware get this release's changed defaults.
static void migrate(uint32_t loaded_size) {
  if (loaded_size <= SETTINGS_SIZE_2_1) {
    g_settings.goal_m = Settings().goal_m;  // 2.2: daily goal 3 km -> 8 km (about 5 miles)
    settings_touch();
  }
}

void settings_load() {
  SettingsBlob &blob = *(SettingsBlob *)blob_buf;
  bool va = read_blob(SETTINGS_A, blob);
  uint32_t seq_a = blob.seq, size_a = blob.size;
  if (va) g_settings = blob.s;
  bool vb = read_blob(SETTINGS_B, blob);
  if (va && (!vb || (int32_t)(seq_a - blob.seq) > 0)) {
    settings_seq = seq_a;
    settings_in_b = false;
    migrate(size_a);
  } else if (vb) {
    g_settings = blob.s;
    settings_seq = blob.seq;
    settings_in_b = true;
    migrate(blob.size);
  } else {
    g_settings = Settings();
    settings_seq = 0;
    settings_in_b = true;  // first save goes to A
  }
}

void settings_save() {
  uint8_t *buf = blob_buf;
  memset(buf, 0xFF, BLOB_BYTES);
  SettingsBlob *b = (SettingsBlob *)buf;
  b->magic = SETTINGS_MAGIC;
  b->seq = ++settings_seq;
  b->size = sizeof(Settings);
  b->s = g_settings;
  b->crc = crc32(&b->s, sizeof b->s);
  uint32_t at = settings_in_b ? SETTINGS_A : SETTINGS_B;
  hal::store_erase(at, hal::STORE_SECTOR);
  hal::store_program(at, buf, BLOB_BYTES);
  settings_in_b = !settings_in_b;
  dirty = false;
}

void settings_touch() {
  dirty = true;
  dirty_since = hal::millis();
}

void settings_tick(uint32_t now) {
  if (dirty && now - dirty_since > 2000) settings_save();
}

void log_scan(RecordVisitor v, void *ctx) {
  // Oldest first: walk the ring starting at the head
  SessionRecord r;
  for (uint32_t k = 0; k < LOG_SLOTS; k++) {
    uint32_t i = (log_head + k) % LOG_SLOTS;
    if ((i % LOG_PER_SECTOR) == 0 && k != 0) {
      // quick skip of empty sectors
      hal::store_read(log_offset(i), &r, sizeof r);
      if (r.magic != RECORD_MAGIC) {
        k += LOG_PER_SECTOR - 1;
        continue;
      }
    }
    hal::store_read(log_offset(i), &r, sizeof r);
    if (r.magic == RECORD_MAGIC) v(r, ctx);
  }
}

void log_append(SessionRecord &r) {
  r.magic = RECORD_MAGIC;
  r.seq = log_seq++;
  uint32_t off = log_offset(log_head);
  if (!is_erased(off, sizeof r)) hal::store_erase(off & ~(hal::STORE_SECTOR - 1), hal::STORE_SECTOR);
  write_small(off, &r, sizeof r);
  log_head = (log_head + 1) % LOG_SLOTS;
  // keep the next sector clear so the head can always be found
  if (log_head % LOG_PER_SECTOR == 0) {
    uint32_t next = log_offset(log_head);
    if (!is_erased(next, hal::STORE_SECTOR)) hal::store_erase(next, hal::STORE_SECTOR);
  }
}

void log_clear() {
  hal::store_erase(LOG, LOG_SECTORS * hal::STORE_SECTOR);
  log_head = 0;
  log_seq = 1;
}

void checkpoint_write(const Checkpoint &src) {
  Checkpoint c = src;
  c.magic = CKPT_MAGIC;
  c.seq = ++ckpt_seq;
  uint32_t off = ckpt_offset(ckpt_head);
  if (!is_erased(off, sizeof c)) hal::store_erase(off & ~(hal::STORE_SECTOR - 1), hal::STORE_SECTOR);
  write_small(off, &c, sizeof c);
  ckpt_head = (ckpt_head + 1) % CKPT_SLOTS;
}

bool checkpoint_latest(Checkpoint &out) {
  if (ckpt_seq == 0) return false;
  uint32_t slot = (ckpt_head + CKPT_SLOTS - 1) % CKPT_SLOTS;
  hal::store_read(ckpt_offset(slot), &out, sizeof out);
  return out.magic == CKPT_MAGIC;
}
