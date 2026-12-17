# ESPHome component for the DFRobot C1001 60 GHz mmWave radar

An [ESPHome](https://esphome.io) external component for the **DFRobot C1001 (SEN0623)** 60 GHz mmWave human-detection sensor. It was written to run the C1001 in an **Everything Presence Pro**, in the socket normally used by the DFRobot SEN0609. It also works on any ESP32 with a spare UART.

It covers both of the radar's modes:

- **Sleep mode:** presence, in-bed detection, heart rate, breathing rate, sleep state, sleep quality score and the end-of-night sleep summary.
- **Fall mode:** presence, fall detection, "stationary too long", body movement and distance.

You can switch modes from Home Assistant.

It has been running in one EP Pro (board revision 1.8) since 8 December 2026: EP Pro firmware v1.3.3 at first, v1.3.4 since 17 December 2026.

## Contents

| Path | What it is |
|---|---|
| `components/c1001/` | The external component: `__init__.py` (config schema), `c1001.h` and `c1001.cpp` (UART protocol) |
| `examples/everything-presence-pro-c1001.yaml` | Full EP Pro config. The stock EP Pro packages are used, with the C1001 in place of the SEN0609 |
| `examples/esp32-s3-test-rig.yaml` | Minimal bench config for an ESP32-S3 dev board |

## Hardware

**In an Everything Presence Pro:** the C1001 fits the SEN0609 socket. No wiring changes are needed. The component uses the same UART as the SEN0609: TX on GPIO5, RX on GPIO15, 115200 baud.

**On a bare ESP32:** connect C1001 5V to 5V and GND to GND. C1001 TX goes to an RX pin and C1001 RX to a TX pin. The test-rig example uses GPIO18 (RX) and GPIO17 (TX) on an ESP32-S3-DevKitC-1.

## Installation

Add the component to your ESPHome config:

```yaml
external_components:
  - source: github://roelofkl/esphome-c1001@main
    components: [c1001]

uart:
  - id: uart_bus_c1001
    tx_pin: GPIO5      # EP Pro radar socket
    rx_pin: GPIO15
    rx_buffer_size: 512
    baud_rate: 115200

c1001:
  uart_id: uart_bus_c1001
  update_interval: 3s
  presence:
    name: Presence
  heart_rate:
    name: Heart Rate
  work_mode:
    name: Radar Mode
  # ...any of the entities listed below
```

Every entity is optional; leave out what you don't need.

### Everything Presence Pro

`examples/everything-presence-pro-c1001.yaml` pulls in the stock EP Pro packages (`everything-presence-pro-base`, `ld2450-base`, `bluetooth-base`, `co2-base`). It leaves out `sen0609-base` and adds the C1001 in its place.

Two details keep the EP Pro's own logic working:

- The C1001 presence sensor uses the same **name and id as the SEN0609's** (`Static Presence`, `id: dfrobot_presence`). Home Assistant keeps the same entity, and the EP Pro's occupancy and assumed-presence logic use the C1001 without changes.
- A template switch `Static Presence Sensor Enable` (`id: dfrobot_sensor`) is kept, because the EP Pro tracking logic checks it.

The EP Pro's `Firmware Update` entity is kept but marked `internal`. "Apply Update" can still roll the device back to stock firmware, and Home Assistant won't put the stock firmware back by itself.

## Configuration

| Key | Type | Mode | Notes |
|---|---|---|---|
| `work_mode` | select | both | `Sleep` / `Fall`. Switching restarts the radar, taking about 10 s |
| `work_mode_reported` | text | both | Mode the radar says it is in |
| `restart` | button | both | Restarts the radar |
| `presence` | binary | both | Someone in range |
| `motion` | binary | both | Active movement |
| `movement_state` | text | both | `None` / `Still` / `Active` |
| `body_movement` | sensor % | both | Movement intensity, 0–100 |
| `distance` | sensor cm | both | Distance to the person |
| `heart_rate` | sensor bpm | Sleep | Shown as unknown in Fall mode |
| `breathing_rate` | sensor br/min | Sleep | Shown as unknown in Fall mode |
| `breathing_state` | text | Sleep | `Normal` / `Too fast` / `Too slow` / `None` |
| `in_bed` | binary | Sleep | |
| `sleep_state` | text | Sleep | `Deep sleep` / `Light sleep` / `Awake` / `None` (see Limitations) |
| `sleep_quality_score` | sensor | Sleep | 0–100 |
| `fall` | binary | Fall | Fall detected |
| `static_residency` | binary | Fall | Stationary for too long |

**End-of-night summary (Sleep mode).** These sensors update once per night:

`sleep_duration` (min), `wake_duration` (min), `light_sleep_percent`, `deep_sleep_percent`, `out_of_bed_duration` (min), `out_of_bed_count`, `turnovers`, `night_average_heart_rate`, `night_average_breathing_rate`, `apnea_events`.

`update_interval` (default `5s`) sets how often the component polls. Most values arrive as unsolicited reports from the radar. The poll asks for one remaining value per interval, in rotation.

## How it works

The C1001 speaks a framed binary protocol at 115200 baud:

```
53 59 | ctrl | cmd | len_hi len_lo | data… | checksum | 54 43
```

- The checksum is the low byte of the sum of every byte before it.
- The radar sends reports on its own when values change. It also answers queries, which carry the same `cmd` with bit 7 set. Both are handled the same way.
- Control words: `0x80` presence, `0x81` breathing, `0x83` fall, `0x84` sleep, `0x85` heart rate, `0x02` work mode.
- The command codes come from DFRobot's MIT-licensed [DFRobot_HumanDetection](https://github.com/DFRobot/DFRobot_HumanDetection) Arduino library.

### Timing

- The radar needs about 10 s after power-up before it answers.
- Switching mode restarts it, and the component waits about 12 s before polling again.
- Bad frames (wrong checksum or terminator) are logged at DEBUG level and dropped.

### Sleep summary (`84 0F` / `84 8F`)

The radar answers a summary query with zeros until it has finished a sleep session. Zeros are ignored, so the summary sensors keep last night's values.

Payload (bytes):

| Byte | Field |
|---|---|
| 0 | score |
| 1–2 | sleep time (min, big-endian) |
| 3 | wake duration |
| 4 | light % |
| 5 | deep % |
| 6 | time out of bed |
| 7 | times out of bed |
| 8 | turnovers |
| 9 | average breathing |
| 10 | average heart rate |
| 11 | apnoea events |

The raw frame is logged at INFO level so the layout can be checked.

## Using it with Home Assistant

### Switching modes automatically

The radar can only be in one mode at a time. The setup this was developed on uses one Home Assistant automation:

- **Sleep:** when the bedside light is switched off between 22:00 and 04:30.
- **Fall:** when `In Bed` has been off for 10 minutes between 04:30 and 12:00, with a fallback switch to Fall at 10:00.

**Don't switch to Fall as soon as the person gets up.** The sleep summary only arrives about 5 minutes after leaving bed, and only while the radar is still in Sleep mode. Switching to Fall straight away means the summary is never sent.

### Display precision

Home Assistant only offers a display-precision setting for sensors that have a unit, a device class or a state class. The count and score sensors (`sleep_quality_score`, `out_of_bed_count`, `turnovers`, `apnea_events`) therefore declare `state_class: measurement`.

## Limitations and findings

Observations from about a week of nightly use:

- **Presence and in-bed detection are reliable.** Occupancy was held 100% of the night.
- **Heart rate, breathing rate and the sleep score look plausible.** They have only been sanity-checked against a CPAP machine's sleep times, not against medical equipment.
- **The light/deep sleep stages are not real measurements.** On firmware supplied in late 2026, `sleep_state` and the summary's light/deep percentages follow a fixed cycle: exactly 50 minutes light, then 30 minutes deep, repeating all night regardless of the sleeper. This has been reported to DFRobot. Until it's fixed in the radar firmware, treat those values as decorative.
- **The summary is only sent once per night,** about 5 minutes after getting up, and only in Sleep mode (see above).
- **Fall mode reports no vital signs.** The component sets heart rate, breathing rate and in-bed to unknown rather than leaving stale values.

## Licence

MIT; see [LICENSE](LICENSE). The protocol details are based on DFRobot's MIT-licensed DFRobot_HumanDetection library.

## Credits

- Written with Claude (Anthropic) for Roelof, December 2026.
- Everything Presence Pro hardware and firmware by [Everything Smart Home](https://github.com/everythingsmarthome/everything-presence-pro).
- C1001 protocol by DFRobot.
