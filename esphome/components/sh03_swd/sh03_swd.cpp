// SH03 dryer SWD updater (backup, flash, reset) for ESPHome
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.

#include "sh03_swd.h"

#include <algorithm>
#include <cstring>
#include <utility>

#include "esp_http_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_rom_sys.h"
#include "driver/gpio.h"
#include "esphome/components/sha256/sha256.h"
#include "esphome/core/application.h"
#include "esphome/core/log.h"

namespace esphome::sh03_swd {


static const char *const TAG = "sh03_swd";

// ---- target constants -------------------------------------------------------
static constexpr uint32_t FLASH_BASE = 0x08000000;
static constexpr uint32_t FLASH_SIZE = 0x40000;  // GD32F303CC: 256 KiB
static constexpr uint32_t PAGE = 0x800;          // 2 KiB pages (bank 0)

static constexpr uint32_t FMC = 0x40022000;
static constexpr uint32_t FMC_KEY0 = FMC + 0x04;
static constexpr uint32_t FMC_STAT0 = FMC + 0x0C;
static constexpr uint32_t FMC_CTL0 = FMC + 0x10;
static constexpr uint32_t FMC_ADDR0 = FMC + 0x14;
static constexpr uint32_t STAT_BUSY = 0x01, STAT_PGERR = 0x04, STAT_WPERR = 0x10, STAT_ENDF = 0x20;
static constexpr uint32_t CTL_PG = 0x01, CTL_PER = 0x02, CTL_START = 0x40, CTL_LK = 0x80;

static constexpr uint32_t CPUID = 0xE000ED00;
static constexpr uint32_t AIRCR = 0xE000ED0C;
static constexpr uint32_t DHCSR = 0xE000EDF0;
static constexpr uint32_t DBG_ID = 0xE0042000;
static constexpr uint32_t DBG_CTL0 = 0xE0042004;  // bit8 FWDGT_HOLD, bit9 WWDGT_HOLD
static constexpr uint32_t FLASH_DENSITY = 0x1FFFF7E0;

static constexpr uint8_t DP_IDCODE = 0x0, DP_ABORT = 0x0, DP_CTRLSTAT = 0x4, DP_SELECT = 0x8, DP_RDBUFF = 0xC;
static constexpr uint8_t AP_CSW = 0x00, AP_TAR = 0x04, AP_DRW = 0x0C;
static constexpr uint32_t CSW_32 = 0x23000002, CSW_32_INC = 0x23000012;

// ---- component --------------------------------------------------------------
void Sh03Swd::setup() {
  this->clk_->setup();
  this->dio_->setup();
  // Weakest drive (~5 mA): slower edges, less ringing / double-clocking on
  // the unterminated SWD wires.
  gpio_set_drive_capability((gpio_num_t) this->clk_->get_pin(), GPIO_DRIVE_CAP_0);
  gpio_set_drive_capability((gpio_num_t) this->dio_->get_pin(), GPIO_DRIVE_CAP_0);
  this->idle_pins_();
  auto *base = web_server_base::global_web_server_base;
  if (base == nullptr) {
    ESP_LOGE(TAG, "web_server_base not found");
    this->mark_failed();
    return;
  }
  base->add_handler(this);
  // Worker for long SWD jobs; same priority as the main loop, so FreeRTOS
  // time-slices the two and neither starves.
  this->dump_full_ = xQueueCreate(2, sizeof(DumpMsg));
  this->dump_free_ = xQueueCreate(2, sizeof(int8_t));
  xTaskCreate(Sh03Swd::worker_entry_, "sh03_swd", 6144, this, 1, &this->worker_);
  // Check the SWD link once, without halting anything.
  this->set_timeout(5000, [this]() { this->probe(); });
}

void Sh03Swd::dump_config() {
  ESP_LOGCONFIG(TAG, "SH03 SWD updater");
  LOG_PIN("  SWCLK: ", this->clk_);
  LOG_PIN("  SWDIO: ", this->dio_);
  ESP_LOGCONFIG(TAG, "  Clock delay: %u us\n  Backup: GET /sh03/dump.bin", (unsigned) this->delay_us_);
}

// ---- SWD bit level ----------------------------------------------------------
// Clock idles high. Host changes SWDIO while SWCLK is low; the target samples
// on the rising edge and changes its output after it.
void Sh03Swd::drive_() {
  if (!this->driving_) {
    this->dio_->digital_write(true);
    this->dio_->pin_mode(gpio::FLAG_OUTPUT);
    this->driving_ = true;
  }
}

void Sh03Swd::release_() {
  if (this->driving_) {
    this->dio_->pin_mode(gpio::FLAG_INPUT | gpio::FLAG_PULLUP);
    this->driving_ = false;
  }
}

void Sh03Swd::idle_pins_() {
  // Leave both lines high-impedance while not in use.
  this->clk_->pin_mode(gpio::FLAG_INPUT);
  this->dio_->pin_mode(gpio::FLAG_INPUT);
  this->driving_ = false;
}

void Sh03Swd::write_bits_(uint32_t v, int n) {
  for (int i = 0; i < n; i++) {
    this->dio_->digital_write(v & 1);
    v >>= 1;
    this->clk_->digital_write(false);
    esp_rom_delay_us(this->delay_us_);
    this->clk_->digital_write(true);
    esp_rom_delay_us(this->delay_us_);
  }
}

uint32_t Sh03Swd::read_bits_(int n) {
  uint32_t v = 0;
  for (int i = 0; i < n; i++) {
    this->clk_->digital_write(false);
    esp_rom_delay_us(this->delay_us_);
    if (this->dio_->digital_read())
      v |= 1u << i;
    this->clk_->digital_write(true);
    esp_rom_delay_us(this->delay_us_);
  }
  return v;
}

// ---- SWD transactions -------------------------------------------------------
bool Sh03Swd::xfer_once_(bool ap, bool rnw, uint8_t a, uint32_t *data) {
  uint32_t req = 1u | (ap << 1) | (rnw << 2) | (((a >> 2) & 3u) << 3);
  req |= (__builtin_popcount((req >> 1) & 0xF) & 1u) << 5;
  req |= 1u << 7;  // park
  for (int tries = 0; tries < 500; tries++) {
    this->drive_();
    this->write_bits_(req, 8);
    this->release_();
    this->read_bits_(1);  // turnaround
    uint32_t ack = this->read_bits_(3);
    if (ack == 1) {
      if (rnw) {
        uint32_t v = this->read_bits_(32);
        uint32_t p = this->read_bits_(1);
        this->read_bits_(1);  // turnaround
        this->drive_();
        this->write_bits_(0, 2);
        if ((uint32_t) (__builtin_popcount(v) & 1) != p) {
          this->last_ack_ = 1;
          this->last_error_ = "SWD read parity error (signal integrity?)";
          return false;
        }
        if (data != nullptr)
          *data = v;
        return true;
      }
      this->read_bits_(1);  // turnaround
      this->drive_();
      this->write_bits_(*data, 32);
      this->write_bits_(__builtin_popcount(*data) & 1, 1);
      this->write_bits_(0, 2);
      return true;
    }
    this->read_bits_(1);  // turnaround back to host
    this->drive_();
    this->write_bits_(0, 2);
    if (ack == 2) {  // WAIT
      esp_rom_delay_us(20);
      continue;
    }
    if (ack == 4) {
      this->last_ack_ = 4;
      this->last_error_ = "SWD FAULT response";
      uint32_t clr = 0x1E;
      this->xfer_once_(false, false, DP_ABORT, &clr);
      return false;
    }
    this->last_ack_ = ack;
    this->last_error_ = ack == 7 ? "no SWD response, SWDIO stays high (wiring? SWD disabled?)"
                                 : (ack == 0 ? "SWDIO held low (shorted? pins swapped?)" : "garbled SWD ack (signal integrity?)");
    return false;
  }
  this->last_ack_ = 2;
  this->last_error_ = "SWD WAIT timeout";
  return false;
}

// Line reset + JTAG->SWD + IDCODE, without touching the AP. Retries for a
// while: after a desync the target may need a moment.
bool Sh03Swd::line_reset_and_id_(uint32_t *idcode) {
  this->drive_();
  this->write_bits_(0xFFFFFFFF, 32);  // line reset (>= 50 ones)
  this->write_bits_(0xFFFFFFFF, 32);
  this->write_bits_(0xE79E, 16);  // JTAG -> SWD
  this->write_bits_(0xFFFFFFFF, 32);
  this->write_bits_(0xFFFFFFFF, 32);
  this->write_bits_(0, 8);
  uint32_t id = 0;
  if (!this->xfer_once_(false, true, DP_IDCODE, &id))
    return false;
  if (idcode != nullptr)
    *idcode = id;
  return true;
}

bool Sh03Swd::resync_() {
  for (int i = 0; i < 50; i++) {
    uint32_t clr = 0x1E, sel = 0, pwr = 0x50000000;
    if (this->line_reset_and_id_() && this->xfer_once_(false, false, DP_ABORT, &clr) &&
        this->xfer_once_(false, false, DP_SELECT, &sel) && this->xfer_once_(false, false, DP_CTRLSTAT, &pwr)) {
      this->resyncs_++;
      if (i > 0)
        ESP_LOGV(TAG, "SWD resync needed %d attempts", i + 1);
      return true;
    }
    vTaskDelay(2);  // a real yield (delay(1) can busy-wait): keep the task watchdog fed
  }
  return false;
}

// Transfer with recovery: on a missing/garbled response, resync and retry.
// AP registers (CSW/TAR) survive a line reset; posted AP read data does not,
// so block reads compare resyncs_ and redo the block.
bool Sh03Swd::xfer_(bool ap, bool rnw, uint8_t a, uint32_t *data) {
  for (int attempt = 0; attempt < 4; attempt++) {
    if (this->xfer_once_(ap, rnw, a, data))
      return true;
    if (this->last_ack_ == 4 || this->last_ack_ == 2)  // FAULT / WAIT timeout: real errors
      return false;
    ESP_LOGV(TAG, "SWD %s %s 0x%x failed (%s), resyncing", ap ? "AP" : "DP", rnw ? "read" : "write", a,
             this->last_error_);
    if (!this->resync_())
      return false;
  }
  return false;
}

bool Sh03Swd::connect_(uint32_t *idcode) {
  this->clk_->digital_write(true);
  this->clk_->pin_mode(gpio::FLAG_OUTPUT);
  this->driving_ = false;
  this->drive_();
  this->write_bits_(0xFFFFFFFF, 32);  // line reset (>= 50 ones)
  this->write_bits_(0xFFFFFFFF, 32);
  this->write_bits_(0xE79E, 16);  // JTAG -> SWD
  this->write_bits_(0xFFFFFFFF, 32);
  this->write_bits_(0xFFFFFFFF, 32);
  this->write_bits_(0, 8);
  uint32_t id = 0, st = 0;
  if (!this->dp_read_(DP_IDCODE, &id))
    return false;
  if (idcode != nullptr)
    *idcode = id;
  if (!this->dp_write_(DP_ABORT, 0x1E) || !this->dp_write_(DP_SELECT, 0) ||
      !this->dp_write_(DP_CTRLSTAT, 0x50000000))  // CSYSPWRUPREQ | CDBGPWRUPREQ
    return false;
  for (int i = 0; i < 100; i++) {
    if (!this->dp_read_(DP_CTRLSTAT, &st))
      return false;
    if ((st & 0xA0000000) == 0xA0000000) {
      this->csw_ = 0;
      return true;
    }
  }
  this->last_error_ = "debug power-up not acknowledged";
  return false;
}

bool Sh03Swd::set_csw_(uint32_t csw) {
  if (this->csw_ == csw)
    return true;
  if (!this->ap_write_(AP_CSW, csw))
    return false;
  this->csw_ = csw;
  return true;
}

bool Sh03Swd::read32_(uint32_t addr, uint32_t *v) {
  return this->set_csw_(CSW_32) && this->ap_write_(AP_TAR, addr) && this->xfer_(true, true, AP_DRW, nullptr) &&
         this->dp_read_(DP_RDBUFF, v);
}

bool Sh03Swd::write32_(uint32_t addr, uint32_t v) {
  return this->set_csw_(CSW_32) && this->ap_write_(AP_TAR, addr) && this->ap_write_(AP_DRW, v);
}

bool Sh03Swd::read_chunk_(uint32_t addr, uint32_t *out, size_t chunk) {
  if (!this->set_csw_(CSW_32_INC) || !this->ap_write_(AP_TAR, addr) ||
      !this->xfer_(true, true, AP_DRW, nullptr))  // prime the pipeline
    return false;
  for (size_t i = 0; i + 1 < chunk; i++) {
    if (!this->xfer_(true, true, AP_DRW, &out[i]))
      return false;
  }
  return this->dp_read_(DP_RDBUFF, &out[chunk - 1]);
}

bool Sh03Swd::read_block_(uint32_t addr, uint32_t *out, size_t nwords) {
  while (nwords > 0) {
    // TAR auto-increment only wraps inside 1 KiB: reload it per chunk.
    // Small chunks: one glitch only costs a short re-read.
    size_t chunk = std::min<size_t>({nwords, (size_t) 32, (size_t) ((0x400 - (addr & 0x3FF)) >> 2)});
    int tries = 0;
    uint32_t again[32];
    for (;;) {
      uint32_t before = this->resyncs_;
      // Read twice and require identical copies: a bit slip on SWCLK can
      // pass the parity check (seen with the XIAO powered by the dryer only).
      if (this->read_chunk_(addr, out, chunk) && this->read_chunk_(addr, again, chunk) &&
          this->resyncs_ == before) {
        if (memcmp(out, again, chunk * 4) == 0)
          break;
        this->last_error_ = "two reads disagree (bit slip)";
      }
      // Lost sync (e.g. a glitch on SWCLK): line reset + reconnect, retry.
      if (++tries > 20)
        return false;
      this->resyncs_++;
      ESP_LOGW(TAG, "read @%08x failed (%s), retry %d", (unsigned) addr, this->last_error_, tries);
      vTaskDelay(2);
      if (!this->connect_())
        continue;
    }
    out += chunk;
    addr += chunk * 4;
    nwords -= chunk;
    // Bit-banging busy-waits; give the (single) core back every 1 KiB so the
    // idle task and Wi-Fi run and the task watchdog stays quiet.
    vTaskDelay(2);
  }
  return true;
}

// ---- GD32 -------------------------------------------------------------------
bool Sh03Swd::is_halted_() {
  uint32_t v = 0;
  return this->read32_(DHCSR, &v) && (v & (1u << 17));
}

bool Sh03Swd::halt_() {
  // Halt WITHOUT reset: outputs stay exactly as the firmware left them.
  uint32_t dbg = 0;
  if (!this->write32_(DHCSR, 0xA05F0003) || !this->read32_(DBG_CTL0, &dbg) ||
      !this->write32_(DBG_CTL0, dbg | 0x300))  // hold the watchdogs while halted
    return false;
  for (int i = 0; i < 100; i++) {
    if (this->is_halted_())
      return this->heaters_off_();
    delay(1);
  }
  this->last_error_ = "core did not halt";
  return false;
}

// With the core halted, pins keep their last level and timers keep running
// (a firmware may drive the heaters from timer PWM). Make the heater pins PB6/PB7
// plain push-pull outputs driven low, so nothing can heat while we hold the
// MCU halted (or leave it halted after a failure). The reset that follows a
// successful job restores whatever the firmware sets up.
bool Sh03Swd::heaters_off_() {
  static constexpr uint32_t GPIOB_CTL0 = 0x40010C00, GPIOB_BC = 0x40010C14;
  uint32_t ctl = 0;
  if (!this->write32_(GPIOB_BC, (1u << 6) | (1u << 7)) || !this->read32_(GPIOB_CTL0, &ctl) ||
      !this->write32_(GPIOB_CTL0, (ctl & 0x00FFFFFFu) | 0x22000000u) || !this->write32_(GPIOB_BC, (1u << 6) | (1u << 7))) {
    this->last_error_ = "could not force the heater pins low";
    return false;
  }
  ESP_LOGI(TAG, "heater pins PB6/PB7 forced low while halted");
  return true;
}

void Sh03Swd::reset_target() {
  if (!this->take_())
    return;
  uint32_t dbg = 0;
  if (this->connect_() && this->read32_(DBG_CTL0, &dbg)) {
    this->write32_(DBG_CTL0, dbg & ~0x300u);
    this->write32_(DHCSR, 0xA05F0000);  // clear HALT and DEBUGEN
    this->write32_(AIRCR, 0x05FA0004);  // SYSRESETREQ (the ack may be lost)
    ESP_LOGI(TAG, "Dryer MCU reset");
  } else {
    ESP_LOGE(TAG, "Reset failed: %s", this->last_error_);
  }
  this->idle_pins_();
  this->give_();
}

bool Sh03Swd::fmc_wait_() {
  uint32_t st = 0;
  uint32_t start = millis();
  do {
    if (!this->read32_(FMC_STAT0, &st))
      return false;
    if (!(st & STAT_BUSY)) {
      this->write32_(FMC_STAT0, STAT_PGERR | STAT_WPERR | STAT_ENDF);
      if (st & (STAT_PGERR | STAT_WPERR)) {
        ESP_LOGE(TAG, "FMC STAT0 = %08x", (unsigned) st);
        this->last_error_ = "flash program/erase error";
        return false;
      }
      return true;
    }
    vTaskDelay(2);
  } while (millis() - start < 2000);
  this->last_error_ = "flash busy timeout";
  return false;
}

bool Sh03Swd::fmc_unlock_() {
  uint32_t ctl = 0;
  if (!this->read32_(FMC_CTL0, &ctl))
    return false;
  if (ctl & CTL_LK) {
    if (!this->write32_(FMC_KEY0, 0x45670123) || !this->write32_(FMC_KEY0, 0xCDEF89AB) ||
        !this->read32_(FMC_CTL0, &ctl))
      return false;
  }
  if (ctl & CTL_LK) {
    this->last_error_ = "flash controller did not unlock";
    return false;
  }
  return this->write32_(FMC_STAT0, STAT_PGERR | STAT_WPERR | STAT_ENDF);
}

// Make [addr, addr+len) equal to data, touching only its 2 KiB page. Erases the
// page (and rewrites the rest of it from a fresh read) only when a word that
// must change is not blank.
bool Sh03Swd::write_region_(uint32_t addr, const uint8_t *data, size_t len) {
  const uint32_t page = addr & ~(PAGE - 1);
  if (addr + len > page + PAGE) {
    this->last_error_ = "region crosses a page";
    return false;
  }
  std::vector<uint32_t> cur(PAGE / 4), want(PAGE / 4);
  if (!this->read_block_(page, cur.data(), cur.size()))
    return false;
  want = cur;
  memcpy(reinterpret_cast<uint8_t *>(want.data()) + (addr - page), data, len);
  if (want == cur) {
    ESP_LOGI(TAG, "page %08x already as wanted", (unsigned) page);
    return true;
  }
  bool erase = false;
  for (size_t i = 0; i < cur.size(); i++)
    if (want[i] != cur[i] && cur[i] != 0xFFFFFFFF)
      erase = true;

  if (!this->fmc_unlock_())
    return false;
  if (erase) {
    ESP_LOGW(TAG, "erasing page %08x", (unsigned) page);
    if (!this->write32_(FMC_CTL0, CTL_PER) || !this->write32_(FMC_ADDR0, page) ||
        !this->write32_(FMC_CTL0, CTL_PER | CTL_START) || !this->fmc_wait_() || !this->write32_(FMC_CTL0, 0))
      return false;
    std::fill(cur.begin(), cur.end(), 0xFFFFFFFF);
  }
  if (!this->write32_(FMC_CTL0, CTL_PG))
    return false;
  int n = 0;
  for (size_t i = 0; i < cur.size(); i++) {
    if (want[i] == cur[i] || want[i] == 0xFFFFFFFF)
      continue;
    if (!this->write32_(page + i * 4, want[i]) || !this->fmc_wait_()) {
      uint32_t back = 0;
      this->write32_(FMC_CTL0, 0);
      if (!this->read32_(page + i * 4, &back) || back != want[i])
        return false;
      ESP_LOGW(TAG, "word @%08x: error reported but value is correct, continuing", (unsigned) (page + i * 4));
      if (!this->write32_(FMC_CTL0, CTL_PG))
        return false;
    }
    n++;
    if ((n & 15) == 0) {
      App.feed_wdt();
      vTaskDelay(2);
    }
  }
  if (!this->write32_(FMC_CTL0, 0) || !this->write32_(FMC_CTL0, CTL_LK))
    return false;

  std::vector<uint32_t> check(PAGE / 4);
  if (!this->read_block_(page, check.data(), check.size()))
    return false;
  if (check != want) {
    this->last_error_ = "verify failed";
    return false;
  }
  ESP_LOGI(TAG, "page %08x: %s, %d words programmed, verify OK", (unsigned) page, erase ? "erased" : "no erase", n);
  return true;
}

void Sh03Swd::publish_link_(bool ok) {
  char txt[96];
  if (ok)
    snprintf(txt, sizeof(txt), "SWD OK: Cortex-M4, %u KiB flash", (unsigned) this->flash_kib_);
  else
    snprintf(txt, sizeof(txt), "no SWD: %s", this->last_error_);
  ESP_LOGI(TAG, "Dryer MCU: %s", txt);
  this->set_status_(txt);
}

void Sh03Swd::set_status_(const std::string &s) {
  std::lock_guard<std::mutex> lock(this->status_mu_);
  this->status_pending_ = s;
  this->status_dirty_ = true;
}

bool Sh03Swd::take_() {
  bool expected = false;
  if (!this->busy_.compare_exchange_strong(expected, true)) {
    ESP_LOGW(TAG, "SWD busy (dump in progress?)");
    return false;
  }
  return true;
}

bool Sh03Swd::check_target_() {
  uint32_t idcode = 0, cpuid = 0, dbgid = 0, density = 0, dhcsr = 0;
  if (!this->connect_(&idcode) || !this->read32_(CPUID, &cpuid) || !this->read32_(DBG_ID, &dbgid) ||
      !this->read32_(FLASH_DENSITY, &density) || !this->read32_(DHCSR, &dhcsr)) {
    ESP_LOGE(TAG, "SWD: %s", this->last_error_);
    return false;
  }
  this->flash_kib_ = density & 0xFFFF;
  ESP_LOGI(TAG, "IDCODE %08x  CPUID %08x  DBGID %08x  flash %u KiB  DHCSR %08x", (unsigned) idcode, (unsigned) cpuid,
           (unsigned) dbgid, (unsigned) (density & 0xFFFF), (unsigned) dhcsr);
  if ((cpuid & 0xFF00FFF0) != 0x4100C240) {
    ESP_LOGE(TAG, "not a Cortex-M4 - refusing");
    this->last_error_ = "unexpected CPU";
    return false;
  }
  return true;
}

void Sh03Swd::probe() {
  if (!this->take_())
    return;
  bool ok = this->check_target_();
  if (!ok) {
    // Diagnose: try both pin orders, at the configured and at a slow clock.
    const uint32_t base_delay = this->delay_us_;
    for (int attempt = 0; attempt < 4 && !ok; attempt++) {
      if (attempt == 1 || attempt == 3) {
        std::swap(this->clk_, this->dio_);
        this->idle_pins_();
      }
      this->delay_us_ = attempt < 2 ? base_delay : 20;
      ESP_LOGI(TAG, "try %d: SWCLK=GPIO%d SWDIO=GPIO%d delay=%u us", attempt, this->clk_->get_pin(),
               this->dio_->get_pin(), (unsigned) this->delay_us_);
      ok = this->check_target_();
      if (!ok)
        ESP_LOGW(TAG, "  -> %s (ack %u)", this->last_error_, (unsigned) this->last_ack_);
    }
    if (ok) {
      ESP_LOGW(TAG, "SWD works with SWCLK=GPIO%d SWDIO=GPIO%d delay=%u us - using that until reboot",
               this->clk_->get_pin(), this->dio_->get_pin(), (unsigned) this->delay_us_);
    } else {
      this->delay_us_ = base_delay;  // two swaps above: pin order is back to configured
    }
  }
  if (!ok)
    ESP_LOGE(TAG, "probe failed: %s", this->last_error_);
  this->publish_link_(ok);
  this->idle_pins_();
  this->give_();
}

// Poll IDCODE as fast as possible for `seconds` and log every change between
// "answers" and "silent". Read-only: never halts or writes the target. Used to
// see whether SWD answers briefly after a dryer power-up and then goes away.
void Sh03Swd::watch(uint32_t seconds) {
  if (!this->take_())
    return;
  ESP_LOGW(TAG, "Watching SWD for %u s - power-cycle the dryer now (XIAO must stay powered via USB)",
           (unsigned) seconds);
  struct Ev {
    uint32_t ms;
    uint32_t idcode;
    uint32_t polls;
  };
  Ev evs[24];
  int n = 0;
  bool last = false;
  uint32_t polls = 0, answers = 0;
  const uint32_t start = millis();
  this->clk_->digital_write(true);
  this->clk_->pin_mode(gpio::FLAG_OUTPUT);
  this->driving_ = false;
  while (millis() - start < seconds * 1000) {
    this->drive_();
    this->write_bits_(0xFFFFFFFF, 32);
    this->write_bits_(0xFFFFFFFF, 32);
    this->write_bits_(0xE79E, 16);
    this->write_bits_(0xFFFFFFFF, 32);
    this->write_bits_(0xFFFFFFFF, 32);
    this->write_bits_(0, 8);
    uint32_t id = 0;
    bool ok = this->xfer_once_(false, true, DP_IDCODE, &id);
    polls++;
    if (ok)
      answers++;
    if (ok != last && n < 24)
      evs[n++] = {millis() - start, ok ? id : 0, polls};
    last = ok;
    if ((polls & 15) == 0) {
      App.feed_wdt();
      yield();
    }
  }
  this->idle_pins_();
  this->give_();
  ESP_LOGI(TAG, "watch done: %u polls, %u answered", (unsigned) polls, (unsigned) answers);
  for (int i = 0; i < n; i++)
    ESP_LOGI(TAG, "  t=%6u ms (poll %u): %s %08x", (unsigned) evs[i].ms, (unsigned) evs[i].polls,
             evs[i].idcode ? "ANSWERS, IDCODE" : "silent", (unsigned) evs[i].idcode);
  if (n == 0)
    ESP_LOGI(TAG, "  no change seen: %s the whole time", last ? "answered" : "silent");
}

void Sh03Swd::peek(uint32_t addr, uint32_t count, bool fresh) {
  if (!this->take_())
    return;
  bool ok = !fresh || this->connect_();
  for (uint32_t i = 0; ok && i < count; i++) {
    uint32_t v = 0;
    uint32_t t = micros();
    if (this->peek_csw_ != 0) {
      ok = this->set_csw_(this->peek_csw_) && this->ap_write_(AP_TAR, addr + 4 * i) &&
           this->xfer_(true, true, AP_DRW, nullptr) && this->dp_read_(DP_RDBUFF, &v);
    } else {
      ok = this->read32_(addr + 4 * i, &v);
    }
    t = micros() - t;
    if (ok)
      ESP_LOGI(TAG, "peek %08x = %08x (%u us)", (unsigned) (addr + 4 * i), (unsigned) v, (unsigned) t);
    else
      ESP_LOGE(TAG, "peek %08x failed: %s (ack %u)", (unsigned) (addr + 4 * i), this->last_error_,
               (unsigned) this->last_ack_);
  }
  if (!ok && fresh)
    ESP_LOGE(TAG, "peek: %s", this->last_error_);
  this->idle_pins_();
  this->give_();
}

void Sh03Swd::peek_block(uint32_t addr, uint32_t count) {
  if (!this->take_())
    return;
  std::vector<uint32_t> buf(count);
  uint32_t r0 = this->resyncs_, t = micros();
  bool ok = this->connect_() && this->read_block_(addr, buf.data(), count);
  t = micros() - t;
  if (ok)
    ESP_LOGI(TAG, "block %08x x%u OK in %u us, resyncs %u: %08x %08x .. %08x", (unsigned) addr, (unsigned) count,
             (unsigned) t, (unsigned) (this->resyncs_ - r0), (unsigned) buf[0], (unsigned) buf[1],
             (unsigned) buf[count - 1]);
  else
    ESP_LOGE(TAG, "block %08x x%u FAILED: %s (ack %u)", (unsigned) addr, (unsigned) count, this->last_error_,
             (unsigned) this->last_ack_);
  this->idle_pins_();
  this->give_();
}

void Sh03Swd::arm(uint32_t seconds) {
  this->armed_until_ = millis() + seconds * 1000;
  ESP_LOGW(TAG, "Firmware flashing ARMED for %u s - dryer must be plugged in and idle", (unsigned) seconds);
}

bool Sh03Swd::armed_() const { return this->armed_until_ != 0 && (int32_t) (this->armed_until_ - millis()) > 0; }

// ---- backup (GET /sh03/dump.bin) and full flash (POST /sh03/flash) --------
bool Sh03Swd::canHandle(AsyncWebServerRequest *request) const {
  char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
  auto url = request->url_to(url_buf);
  if (request->method() == HTTP_GET)
    return url == "/sh03/dump.bin";
  if (request->method() == HTTP_POST)
    return url == "/sh03/flash";
  return false;
}

void Sh03Swd::worker_entry_(void *arg) {
  auto *self = static_cast<Sh03Swd *>(arg);
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    uint32_t job = self->job_.exchange(0);
    if (job == JOB_FLASH)
      self->run_flash_();
    else if (job == JOB_DUMP)
      self->run_dump_();
  }
}

// Worker side of a dump: read 4 KiB at a time into a free buffer, hand it to
// the web handler, which streams it and gives the buffer back.
void Sh03Swd::run_dump_() {
  static constexpr size_t CHUNK = 4096;
  bool ok = this->check_target_();
  for (uint32_t off = 0; ok && off < FLASH_SIZE; off += CHUNK) {
    int8_t b;
    if (xQueueReceive(this->dump_free_, &b, pdMS_TO_TICKS(60000)) != pdTRUE || this->dump_abort_) {
      ok = false;
      break;
    }
    if (!this->read_block_(FLASH_BASE + off, this->dump_buf_[b], CHUNK / 4)) {
      ESP_LOGE(TAG, "dump failed at %05x: %s", (unsigned) off, this->last_error_);
      xQueueSend(this->dump_free_, &b, 0);
      ok = false;
      break;
    }
    DumpMsg m{b, true};
    xQueueSend(this->dump_full_, &m, portMAX_DELAY);
  }
  this->idle_pins_();
  this->give_();
  DumpMsg end{-1, ok};
  xQueueSend(this->dump_full_, &end, portMAX_DELAY);
}

void Sh03Swd::handleRequest(AsyncWebServerRequest *request) {
  if (request->method() == HTTP_POST) {  // /sh03/flash, after handleUpload
    // ESPHome's IDF web server only maps 200/204/400/401/403/404/409/422;
    // anything else goes out as 500.
    request->send(this->fl_busy_ ? 200 : 409, "text/plain", this->fl_msg_.c_str());
    return;
  }
  if (this->fl_busy_ || !this->take_()) {
    request->send(409, "text/plain", "SWD busy");
    return;
  }
  static constexpr size_t CHUNK = 4096;
  for (auto &b : this->dump_buf_)
    if (b == nullptr)
      b = new uint32_t[CHUNK / 4];
  xQueueReset(this->dump_full_);
  xQueueReset(this->dump_free_);
  for (int8_t i = 0; i < 2; i++)
    xQueueSend(this->dump_free_, &i, 0);
  this->dump_abort_ = false;
  this->job_ = JOB_DUMP;
  xTaskNotifyGive(this->worker_);

  httpd_req_t *req = *request;
  httpd_resp_set_type(req, "application/octet-stream");
  httpd_resp_set_hdr(req, "Content-Disposition", "attachment; filename=\"sh03_dump.bin\"");
  sha256::SHA256 hasher;
  hasher.init();
  uint32_t t0 = millis(), sent = 0;
  bool ok = false, client_ok = true;
  for (;;) {
    DumpMsg m;
    // Blocked here (not busy): the main loop and other requests keep running.
    if (xQueueReceive(this->dump_full_, &m, pdMS_TO_TICKS(120000)) != pdTRUE) {
      ESP_LOGE(TAG, "dump: worker stopped responding");
      this->dump_abort_ = true;
      break;
    }
    if (m.buf < 0) {
      ok = m.ok && client_ok && sent == FLASH_SIZE;
      break;
    }
    if (client_ok) {
      hasher.add(reinterpret_cast<uint8_t *>(this->dump_buf_[m.buf]), CHUNK);
      if (httpd_resp_send_chunk(req, reinterpret_cast<const char *>(this->dump_buf_[m.buf]), CHUNK) != ESP_OK) {
        ESP_LOGE(TAG, "client went away at %05x", (unsigned) sent);
        client_ok = false;
        this->dump_abort_ = true;
      }
      sent += CHUNK;
    }
    xQueueSend(this->dump_free_, &m.buf, 0);
  }
  if (!ok) {
    // Drop the connection so the client sees a truncated download at once.
    httpd_sess_trigger_close(req->handle, httpd_req_to_sockfd(req));
    return;
  }
  httpd_resp_send_chunk(req, nullptr, 0);
  hasher.calculate();
  char hex[65];
  hasher.get_hex(hex);
  ESP_LOGI(TAG, "dumped %u bytes in %u ms, sha256 %s (%u resyncs so far)", (unsigned) FLASH_SIZE,
           (unsigned) (millis() - t0), hex, (unsigned) this->resyncs_);
  if (strcmp(hex, this->last_dump_sha_) == 0) {
    if (!this->backup_verified_)
      ESP_LOGI(TAG, "two identical dumps - backup verified, flashing allowed");
    this->backup_verified_ = true;
  } else {
    if (this->last_dump_sha_[0] != 0)
      ESP_LOGW(TAG, "dump differs from the previous one (%s) - download again", this->last_dump_sha_);
    this->backup_verified_ = false;
    memcpy(this->last_dump_sha_, hex, sizeof(hex));
  }
}

// ---- full image flashing --------------------------------------------------
// Requirements: armed (one shot), two identical backups since boot. The
// upload is only collected and checked here; the worker then halts the core
// without reset (heater pins forced low), writes the image page by page (only
// pages that differ are erased/programmed, every page is verified) and resets
// the MCU. Pages beyond the image are left as they were. On failure the core
// stays halted with the heater pins low. Progress: the "Dryer Firmware" sensor.
static constexpr size_t MAX_IMAGE = 128 * 1024;

void Sh03Swd::handleUpload(AsyncWebServerRequest *request, const PlatformString &filename, size_t index,
                           uint8_t *data, size_t len, bool final) {
  // ESPHome's IDF server announces each part with an empty index-0 call, then
  // delivers the first data at index 0 too: only the data call starts.
  if (len == 0 && !final)
    return;
  if (index == 0) {
    this->fl_accepting_ = false;
    this->fl_img_.clear();
    if (this->fl_busy_) {
      this->fl_msg_ = "refused: a flash is already running";
      return;
    }
    if (!this->armed_()) {
      this->fl_msg_ = "refused: press 'Arm firmware flash' first";
      ESP_LOGE(TAG, "flash %s", this->fl_msg_.c_str());
      return;
    }
    this->armed_until_ = 0;  // one shot
    if (!this->backup_verified_) {
      this->fl_msg_ = "refused: download /sh03/dump.bin twice (identical) first";
      ESP_LOGE(TAG, "flash %s", this->fl_msg_.c_str());
      return;
    }
    this->fl_accepting_ = true;
    this->fl_msg_ = "no data";
  }
  if (!this->fl_accepting_)
    return;
  if (this->fl_img_.size() + len > MAX_IMAGE) {
    this->fl_accepting_ = false;
    this->fl_img_.clear();
    this->fl_img_.shrink_to_fit();
    this->fl_msg_ = "refused: image larger than 128 KiB";
    return;
  }
  this->fl_img_.insert(this->fl_img_.end(), data, data + len);
  if (!final)
    return;
  this->fl_accepting_ = false;
  uint32_t sp = 0, rv = 0;
  if (this->fl_img_.size() >= 8) {
    memcpy(&sp, this->fl_img_.data(), 4);
    memcpy(&rv, this->fl_img_.data() + 4, 4);
  }
  if (sp < 0x20000000u || sp > 0x2000C000u || rv < FLASH_BASE + 8 || rv >= FLASH_BASE + FLASH_SIZE || !(rv & 1)) {
    this->fl_img_.clear();
    this->fl_img_.shrink_to_fit();
    this->fl_msg_ = "refused: image does not start with a GD32 vector table";
    return;
  }
  char buf[128];
  snprintf(buf, sizeof(buf), "accepted %u bytes ('%s'); flashing in the background - watch 'Dryer Firmware'",
           (unsigned) this->fl_img_.size(), filename.c_str());
  this->fl_msg_ = buf;
  ESP_LOGW(TAG, "%s", buf);
  this->fl_busy_ = true;
  this->set_status_("flash queued");
  this->job_ = JOB_FLASH;
  xTaskNotifyGive(this->worker_);
}

void Sh03Swd::run_flash_() {
  const size_t total = this->fl_img_.size();
  auto fail = [&](uint32_t addr, const char *why) {
    char buf[160];
    snprintf(buf, sizeof(buf), "flash FAILED at %08x: %s - dryer MCU left halted, heaters forced off",
             (unsigned) addr, why);
    ESP_LOGE(TAG, "%s", buf);
    this->set_status_(buf);
    this->idle_pins_();
    this->give_();
  };
  bool got = false;
  for (int i = 0; i < 300 && !(got = this->take_()); i++)
    vTaskDelay(pdMS_TO_TICKS(100));
  if (!got) {
    this->set_status_("flash FAILED: SWD busy for 30 s (dryer untouched)");
  } else if (!this->check_target_() || !this->halt_() || !this->fmc_unlock_()) {
    fail(FLASH_BASE, this->last_error_);
  } else {
    bool ok = true;
    for (size_t off = 0; off < total; off += PAGE) {
      size_t n = std::min((size_t) PAGE, total - off);
      memcpy(this->fl_page_, this->fl_img_.data() + off, n);
      if (n < PAGE)
        memset(this->fl_page_ + n, 0xFF, PAGE - n);
      char st[64];
      snprintf(st, sizeof(st), "flashing: %u / %u KiB", (unsigned) (off / 1024), (unsigned) ((total + 1023) / 1024));
      this->set_status_(st);
      if (!this->write_region_(FLASH_BASE + off, this->fl_page_, PAGE)) {
        fail(FLASH_BASE + off, this->last_error_);
        ok = false;
        break;
      }
    }
    if (ok) {
      this->idle_pins_();
      this->give_();
      this->reset_target();
      char buf[96];
      snprintf(buf, sizeof(buf), "flashed %u bytes, every page verified; dryer MCU reset", (unsigned) total);
      ESP_LOGI(TAG, "%s", buf);
      this->set_status_(buf);
    }
  }
  this->fl_img_.clear();
  this->fl_img_.shrink_to_fit();
  this->fl_busy_ = false;
}

void Sh03Swd::loop() {
  // Status text from the worker / web tasks is published here: ESPHome
  // entities may only be updated from the main loop.
  std::string s;
  {
    std::lock_guard<std::mutex> lock(this->status_mu_);
    if (!this->status_dirty_)
      return;
    s = this->status_pending_;
    this->status_dirty_ = false;
  }
  if (this->status_ != nullptr)
    this->status_->publish_state(s);
}

}  // namespace esphome::sh03_swd
