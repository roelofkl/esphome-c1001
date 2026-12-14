#pragma once
// DFRobot C1001 (SEN0623) 60 GHz mmWave sensor for ESPHome. Written by Claude for Roelof, Dec 2026.
#include <vector>
#include "esphome/core/component.h"
#include "esphome/components/uart/uart.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/select/select.h"
#include "esphome/components/button/button.h"

namespace esphome {
namespace c1001 {

class C1001Component;

class C1001ModeSelect : public select::Select, public Parented<C1001Component> {
 protected:
  void control(const std::string &value) override;
};

class C1001RestartButton : public button::Button, public Parented<C1001Component> {
 protected:
  void press_action() override;
};

class C1001Component : public PollingComponent, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void update() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void set_work_mode(uint8_t mode);  // 0x01 fall, 0x02 sleep
  void restart_sensor();

  void set_body_movement_sensor(sensor::Sensor *s) { body_movement_ = s; }
  void set_distance_sensor(sensor::Sensor *s) { distance_ = s; }
  void set_heart_rate_sensor(sensor::Sensor *s) { heart_rate_ = s; }
  void set_breathing_rate_sensor(sensor::Sensor *s) { breathing_rate_ = s; }
  void set_sleep_quality_score_sensor(sensor::Sensor *s) { sleep_score_ = s; }
  void set_sleep_duration_sensor(sensor::Sensor *s) { st_sleep_ = s; }
  void set_light_sleep_percent_sensor(sensor::Sensor *s) { st_light_ = s; }
  void set_deep_sleep_percent_sensor(sensor::Sensor *s) { st_deep_ = s; }
  void set_wake_duration_sensor(sensor::Sensor *s) { st_wake_ = s; }
  void set_out_of_bed_duration_sensor(sensor::Sensor *s) { st_oob_dur_ = s; }
  void set_out_of_bed_count_sensor(sensor::Sensor *s) { st_oob_cnt_ = s; }
  void set_turnovers_sensor(sensor::Sensor *s) { st_turn_ = s; }
  void set_night_average_heart_rate_sensor(sensor::Sensor *s) { st_hr_ = s; }
  void set_night_average_breathing_rate_sensor(sensor::Sensor *s) { st_br_ = s; }
  void set_apnea_events_sensor(sensor::Sensor *s) { st_apnea_ = s; }
  void set_presence_binary_sensor(binary_sensor::BinarySensor *s) { presence_ = s; }
  void set_motion_binary_sensor(binary_sensor::BinarySensor *s) { motion_ = s; }
  void set_in_bed_binary_sensor(binary_sensor::BinarySensor *s) { in_bed_ = s; }
  void set_fall_binary_sensor(binary_sensor::BinarySensor *s) { fall_ = s; }
  void set_static_residency_binary_sensor(binary_sensor::BinarySensor *s) { residency_ = s; }
  void set_movement_state_text_sensor(text_sensor::TextSensor *s) { movement_state_ = s; }
  void set_breathing_state_text_sensor(text_sensor::TextSensor *s) { breathing_state_ = s; }
  void set_sleep_state_text_sensor(text_sensor::TextSensor *s) { sleep_state_ = s; }
  void set_work_mode_reported_text_sensor(text_sensor::TextSensor *s) { work_mode_text_ = s; }
  void set_work_mode_select(C1001ModeSelect *s) { mode_select_ = s; }

 protected:
  void send_frame_(uint8_t ctrl, uint8_t cmd, const std::vector<uint8_t> &data);
  void query_(uint8_t ctrl, uint8_t cmd) { this->send_frame_(ctrl, cmd, {0x0F}); }
  void handle_frame_(uint8_t ctrl, uint8_t cmd, const uint8_t *d, uint16_t len);
  void publish_mode_(uint8_t mode);

  std::vector<uint8_t> rx_;
  uint8_t poll_step_{0};
  uint8_t mode_{0};
  uint32_t busy_until_{0};  // sensor restarts/mode switches take ~10 s

  sensor::Sensor *body_movement_{nullptr}, *distance_{nullptr}, *heart_rate_{nullptr}, *breathing_rate_{nullptr}, *sleep_score_{nullptr};
  binary_sensor::BinarySensor *presence_{nullptr}, *motion_{nullptr}, *in_bed_{nullptr}, *fall_{nullptr}, *residency_{nullptr};
  text_sensor::TextSensor *movement_state_{nullptr}, *breathing_state_{nullptr}, *sleep_state_{nullptr}, *work_mode_text_{nullptr};
  C1001ModeSelect *mode_select_{nullptr};
  sensor::Sensor *st_sleep_{nullptr}, *st_light_{nullptr}, *st_deep_{nullptr}, *st_wake_{nullptr}, *st_oob_dur_{nullptr},
      *st_oob_cnt_{nullptr}, *st_turn_{nullptr}, *st_hr_{nullptr}, *st_br_{nullptr}, *st_apnea_{nullptr};
  void handle_statistics_(const uint8_t *d, uint16_t len);
};

}  // namespace c1001
}  // namespace esphome
