// SH03 dryer SWD updater (backup, full flash, reset) for ESPHome.
//
// Copyright (C) 2026  Hunter Laux
//
// This file may be distributed under the terms of the GNU GPLv3 license.

#pragma once

#include <atomic>
#include <mutex>
#include <cstdint>
#include <string>
#include <vector>

#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/web_server_base/web_server_base.h"
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

namespace esphome::sh03_swd {

class Sh03Swd : public Component, public AsyncWebHandler {
 public:
  void set_swclk_pin(InternalGPIOPin *p) { this->clk_ = p; }
  void set_swdio_pin(InternalGPIOPin *p) { this->dio_ = p; }
  void set_clock_delay_us(uint32_t d) { this->delay_us_ = d; }
  void set_status_sensor(text_sensor::TextSensor *s) { this->status_ = s; }

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;
  // NOLINTNEXTLINE(readability-identifier-naming)
  bool isRequestHandlerTrivial() const override { return false; }
  void handleUpload(AsyncWebServerRequest *request, const PlatformString &filename, size_t index, uint8_t *data,
                    size_t len, bool final) override;
  void loop() override;

  /// Connect and print IDs. Does not halt the dryer.
  void probe();
  /// Read-only: poll IDCODE for `seconds`, log answer/silent transitions.
  void watch(uint32_t seconds);
  /// Debug: read `count` words from `addr` one at a time.
  void peek(uint32_t addr, uint32_t count, bool fresh = true);
  void set_peek_csw(uint32_t v) { this->peek_csw_ = v; }
  void peek_block(uint32_t addr, uint32_t count);
  /// Allow one POST /sh03/flash within the next `seconds`.
  void arm(uint32_t seconds = 60);
  /// Release a halted core and reset the dryer MCU.
  void reset_target();

 protected:
  // SWD bit level
  void drive_();
  void release_();
  void idle_pins_();
  void write_bits_(uint32_t v, int n);
  uint32_t read_bits_(int n);
  // SWD transaction level; return false on error (last_error_ set)
  bool xfer_(bool ap, bool rnw, uint8_t a, uint32_t *data);
  bool xfer_once_(bool ap, bool rnw, uint8_t a, uint32_t *data);
  bool line_reset_and_id_(uint32_t *idcode = nullptr);
  bool resync_();
  bool dp_read_(uint8_t a, uint32_t *v) { return this->xfer_(false, true, a, v); }
  bool dp_write_(uint8_t a, uint32_t v) { return this->xfer_(false, false, a, &v); }
  bool ap_write_(uint8_t a, uint32_t v) { return this->xfer_(true, false, a, &v); }
  bool connect_(uint32_t *idcode = nullptr);
  bool set_csw_(uint32_t csw);
  bool read32_(uint32_t addr, uint32_t *v);
  bool write32_(uint32_t addr, uint32_t v);
  bool read_chunk_(uint32_t addr, uint32_t *out, size_t chunk);
  bool read_block_(uint32_t addr, uint32_t *out, size_t nwords);

  // GD32
  bool halt_();
  bool heaters_off_();
  bool is_halted_();
  bool fmc_wait_();
  bool fmc_unlock_();
  bool write_region_(uint32_t addr, const uint8_t *data, size_t len);
  void publish_link_(bool ok);
  bool check_target_();
  bool take_();
  void give_() { this->busy_.store(false); }
  bool armed_() const;

  InternalGPIOPin *clk_{nullptr};
  InternalGPIOPin *dio_{nullptr};
  uint32_t delay_us_{2};
  text_sensor::TextSensor *status_{nullptr};
  bool driving_{true};
  uint32_t csw_{0};
  uint32_t armed_until_{0};
  std::atomic<bool> busy_{false};
  const char *last_error_{""};
  uint32_t last_ack_{0};
  char last_dump_sha_[65]{};
  bool backup_verified_{false};
  uint32_t resyncs_{0};
  uint32_t peek_csw_{0};
  uint32_t flash_kib_{0};
  // Long SWD jobs (full flash, dump) run in a worker task, not in the web
  // server task: ESPHome's web server expects handlers to return quickly.
  enum Job : uint32_t { JOB_FLASH = 1, JOB_DUMP = 2 };
  static void worker_entry_(void *arg);
  void run_flash_();
  void run_dump_();
  void set_status_(const std::string &s);  // any task; published from loop()
  TaskHandle_t worker_{nullptr};
  std::atomic<uint32_t> job_{0};
  // flash
  std::atomic<bool> fl_busy_{false};  // upload accepted, worker flashing
  bool fl_accepting_{false};          // upload in progress and accepted so far
  std::vector<uint8_t> fl_img_;
  std::string fl_msg_;
  uint8_t fl_page_[2048];
  // dump: two 4 KiB buffers passed between the worker and the web handler
  struct DumpMsg {
    int8_t buf;   // buffer index, or -1 = end
    bool ok;      // for the end message
  };
  QueueHandle_t dump_full_{nullptr};
  QueueHandle_t dump_free_{nullptr};
  uint32_t *dump_buf_[2]{};
  std::atomic<bool> dump_abort_{false};
  // status text handed from other tasks to loop()
  std::mutex status_mu_;
  std::string status_pending_;
  bool status_dirty_{false};
};

}  // namespace esphome::sh03_swd
