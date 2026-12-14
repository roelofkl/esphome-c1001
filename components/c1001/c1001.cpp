// DFRobot C1001 (SEN0623) 60 GHz mmWave sensor for ESPHome. Written by Claude for Roelof, Dec 2026.
// Command codes from DFRobot_HumanDetection (MIT licence).
#include "c1001.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include <cstdio>
#include <cmath>
#include <string>

namespace esphome {
namespace c1001 {

static const char *const TAG = "c1001";
static const size_t MAX_FRAME = 64;

static std::string hex_(const std::vector<uint8_t> &v) {
  std::string out;
  char b[4];
  for (auto x : v) { snprintf(b, sizeof(b), "%02X ", x); out += b; }
  return out;
}

void C1001ModeSelect::control(const std::string &value) {
  this->parent_->set_work_mode(value == "Fall" ? 0x01 : 0x02);
}
void C1001RestartButton::press_action() { this->parent_->restart_sensor(); }

void C1001Component::setup() {
  // The sensor needs ~10 s after power-up before it answers.
  this->busy_until_ = millis() + 10000;
}

void C1001Component::dump_config() {
  ESP_LOGCONFIG(TAG, "C1001 60 GHz mmWave sensor");
  LOG_UPDATE_INTERVAL(this);
}

void C1001Component::send_frame_(uint8_t ctrl, uint8_t cmd, const std::vector<uint8_t> &data) {
  std::vector<uint8_t> f = {0x53, 0x59, ctrl, cmd, (uint8_t) (data.size() >> 8), (uint8_t) (data.size() & 0xFF)};
  f.insert(f.end(), data.begin(), data.end());
  uint8_t sum = 0;
  for (auto b : f) sum += b;
  f.push_back(sum);
  f.push_back(0x54);
  f.push_back(0x43);
  this->write_array(f);
  ESP_LOGV(TAG, "TX %s", hex_(f).c_str());
}

void C1001Component::set_work_mode(uint8_t mode) {
  ESP_LOGI(TAG, "Switching to %s mode (sensor restarts, ~10 s)", mode == 0x01 ? "fall" : "sleep");
  this->send_frame_(0x02, 0x08, {mode});
  this->busy_until_ = millis() + 12000;
}

void C1001Component::restart_sensor() {
  ESP_LOGI(TAG, "Restarting sensor");
  this->send_frame_(0x01, 0x02, {0x0F});
  this->busy_until_ = millis() + 12000;
}

void C1001Component::update() {
  if ((int32_t) (millis() - this->busy_until_) < 0) return;
  // Most values arrive as unsolicited reports; poll the rest in rotation, one query per update.
  if (this->mode_ == 0) { this->query_(0x02, 0xA8); return; }
  const bool sleep = this->mode_ == 0x02;
  switch (this->poll_step_++ % 9) {
    case 0: this->query_(0x02, 0xA8); break;                       // work mode
    case 1: this->query_(0x80, 0x81); break;                       // presence
    case 2: this->query_(0x80, 0x82); break;                       // movement
    case 3: sleep ? this->query_(0x85, 0x82) : this->query_(0x83, 0x81); break;  // heart rate / fall state
    case 4: sleep ? this->query_(0x81, 0x82) : this->query_(0x83, 0x85); break;  // breathing / static residency
    case 5: sleep ? this->query_(0x84, 0x81) : this->query_(0x80, 0x83); break;  // in bed / body movement
    case 6: sleep ? this->query_(0x84, 0x82) : this->query_(0x80, 0x84); break;  // sleep state / distance
    case 7: sleep ? this->query_(0x84, 0x86) : this->query_(0x80, 0x83); break;  // sleep quality / body movement
    case 8: sleep ? this->query_(0x84, 0x8F) : this->query_(0x83, 0x81); break;  // sleep statistics / fall state
  }
}

void C1001Component::loop() {
  while (this->available()) {
    uint8_t b;
    this->read_byte(&b);
    if (this->rx_.empty() && b != 0x53) continue;
    if (this->rx_.size() == 1 && b != 0x59) { this->rx_.clear(); if (b == 0x53) this->rx_.push_back(b); continue; }
    this->rx_.push_back(b);
    if (this->rx_.size() < 6) continue;
    uint16_t len = (this->rx_[4] << 8) | this->rx_[5];
    if (len > MAX_FRAME - 9) { this->rx_.clear(); continue; }
    if (this->rx_.size() < (size_t) len + 9) continue;
    uint8_t sum = 0;
    for (size_t i = 0; i < (size_t) len + 6; i++) sum += this->rx_[i];
    if (sum == this->rx_[len + 6] && this->rx_[len + 7] == 0x54 && this->rx_[len + 8] == 0x43) {
      ESP_LOGV(TAG, "RX %s", hex_(this->rx_).c_str());
      this->handle_frame_(this->rx_[2], this->rx_[3], &this->rx_[6], len);
    } else {
      ESP_LOGD(TAG, "Bad frame %s", hex_(this->rx_).c_str());
    }
    this->rx_.clear();
  }
}

void C1001Component::publish_mode_(uint8_t mode) {
  if (mode != 0x01 && mode != 0x02) return;
  if (mode == 0x01 && this->mode_ != 0x01) {
    // Fall mode measures no vital signs: show them as unknown rather than stale values.
    if (this->heart_rate_) this->heart_rate_->publish_state(NAN);
    if (this->breathing_rate_) this->breathing_rate_->publish_state(NAN);
    if (this->breathing_state_) this->breathing_state_->publish_state("Not measured in Fall mode");
    if (this->sleep_state_) this->sleep_state_->publish_state("Not measured in Fall mode");
    if (this->in_bed_) this->in_bed_->invalidate_state();
  }
  this->mode_ = mode;
  const char *name = mode == 0x01 ? "Fall" : "Sleep";
  if (this->work_mode_text_ != nullptr && this->work_mode_text_->state != name) this->work_mode_text_->publish_state(name);
  if (this->mode_select_ != nullptr && (!this->mode_select_->has_state() || this->mode_select_->current_option() != name))
    this->mode_select_->publish_state(name);
}

void C1001Component::handle_frame_(uint8_t ctrl, uint8_t cmd, const uint8_t *d, uint16_t len) {
  if (len == 0) return;
  const uint8_t c = cmd & 0x7F;  // reports and query replies share the low 7 bits
  const uint16_t v16 = len >= 2 ? (d[0] << 8) | d[1] : d[0];
  switch (ctrl) {
    case 0x02:
      if (c == 0x28) this->publish_mode_(d[0]);
      break;
    case 0x80:  // human presence
      if (c == 0x01 && this->presence_) this->presence_->publish_state(d[0] == 1);
      else if (c == 0x02) {
        if (this->motion_) this->motion_->publish_state(d[0] == 2);
        if (this->movement_state_) this->movement_state_->publish_state(d[0] == 0 ? "None" : d[0] == 1 ? "Still" : "Active");
      } else if (c == 0x03 && this->body_movement_) this->body_movement_->publish_state(d[0]);
      else if (c == 0x04 && this->distance_ && len >= 2) this->distance_->publish_state(v16);
      break;
    case 0x81:  // breathing
      if (this->mode_ == 0x01) break;  // not measured in Fall mode
      if (c == 0x02 && this->breathing_rate_ && this->mode_ != 0x01) this->breathing_rate_->publish_state(d[0] ? d[0] : NAN);
      else if (c == 0x01 && this->breathing_state_) {
        static const char *const S[] = {"Unknown", "Normal", "Too fast", "Too slow", "None"};
        this->breathing_state_->publish_state(d[0] <= 4 ? S[d[0]] : "Unknown");
      }
      break;
    case 0x83:  // fall mode
      if (c == 0x01 && this->fall_) this->fall_->publish_state(d[0] == 1);
      else if (c == 0x05 && this->residency_) this->residency_->publish_state(d[0] == 1);
      break;
    case 0x84:  // sleep mode
      if (this->mode_ == 0x01) break;  // not measured in Fall mode
      if (c == 0x01 && this->in_bed_) this->in_bed_->publish_state(d[0] == 1);
      else if (c == 0x02 && this->sleep_state_) {
        static const char *const S[] = {"Deep sleep", "Light sleep", "Awake", "None"};
        this->sleep_state_->publish_state(d[0] <= 3 ? S[d[0]] : "Unknown");
      } else if (c == 0x06 && this->sleep_score_) this->sleep_score_->publish_state(d[0]);
      else if (c == 0x0F) this->handle_statistics_(d, len);
      else if (c == 0x0D && len >= 8) {  // composite report
        if (this->in_bed_) this->in_bed_->publish_state(d[0] == 1);
        if (this->breathing_rate_ && d[2]) this->breathing_rate_->publish_state(d[2]);
        if (this->heart_rate_ && d[3]) this->heart_rate_->publish_state(d[3]);
      }
      break;
    case 0x85:  // heart rate
      if (c == 0x02 && this->heart_rate_ && this->mode_ != 0x01) this->heart_rate_->publish_state(d[0] ? d[0] : NAN);
      break;
    default:
      ESP_LOGV(TAG, "Unhandled %02X %02X (%u bytes)", ctrl, cmd, len);
  }
}

// End-of-night summary. Layout per DFRobot's sSleepStatistics (bytes, big-endian):
// score, sleep time (2, min), wake duration, light %, deep %, time out of bed, exits,
// turnovers, avg breathing, avg heart rate, apnoea events. Logged raw so the layout can be checked.
void C1001Component::handle_statistics_(const uint8_t *d, uint16_t len) {
  std::vector<uint8_t> raw(d, d + len);
  ESP_LOGI(TAG, "Sleep statistics (%u bytes): %s", len, hex_(raw).c_str());
  if (len < 12) return;
  // The radar answers the query with zeros until a sleep session has been summarised.
  bool any = false;
  for (uint16_t i = 0; i < 12; i++) any |= d[i] != 0;
  if (!any) return;
  if (this->sleep_score_) this->sleep_score_->publish_state(d[0]);
  if (this->st_sleep_) this->st_sleep_->publish_state((d[1] << 8) | d[2]);
  if (this->st_wake_) this->st_wake_->publish_state(d[3]);
  if (this->st_light_) this->st_light_->publish_state(d[4]);
  if (this->st_deep_) this->st_deep_->publish_state(d[5]);
  if (this->st_oob_dur_) this->st_oob_dur_->publish_state(d[6]);
  if (this->st_oob_cnt_) this->st_oob_cnt_->publish_state(d[7]);
  if (this->st_turn_) this->st_turn_->publish_state(d[8]);
  if (this->st_br_) this->st_br_->publish_state(d[9]);
  if (this->st_hr_) this->st_hr_->publish_state(d[10]);
  if (this->st_apnea_) this->st_apnea_->publish_state(d[11]);
}

}  // namespace c1001
}  // namespace esphome
