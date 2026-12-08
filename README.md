# EnviroGuard – Smart Environmental Data Logger

**Project report website:** https://aqifirfan07.github.io/EnviroGuard/

**Demo video:** https://youtu.be/0HgtxOrCD98

**EGB 4143 Real-Time Embedded Systems – Project (Sept 2026)**
ESP32-C3 · ESP-IDF · FreeRTOS · ESP RainMaker · ESP Insights · Google Assistant / Alexa · OTA

EnviroGuard monitors the temperature and humidity of a room (a server cabinet, a
store room, a bedroom) and lets you see and control it from anywhere:

* live readings and comfort status in the **ESP RainMaker app**
* **push notifications** when the room gets too hot or too humid, e.g.
  *“Warning! High Temperature Detected: 33.0°C”*
* remote control of a **fan**, a **light** and an **alarm** from the app, schedules
  or **voice** (“Hey Google, turn on the fan”, “Alexa, turn off the alarm”)
* **ESP Insights** dashboard for device health (heap, Wi-Fi RSSI, warnings, reboots)
* **OTA firmware updates** from the RainMaker dashboard
* automatic **Wi-Fi/cloud recovery** after an outage, plus a physical
  **reset / re-handshake button**
* a **FreeRTOS** design with nine tasks that talk through queues, event groups,
  task notifications, a mutex and a software timer – no blocking delay loops

---

## 1. Hardware

| Part | XIAO pin | GPIO | Notes |
|---|---|---|---|
| DHT11 temperature & humidity | D0 | GPIO2 | 10 kΩ pull-up to 3V3 (also keeps strapping pin GPIO2 HIGH at boot) |
| Green LED – **Fan** | D1 | GPIO3 | D1 → 330 Ω → LED → GND |
| Yellow LED – **Light** | D2 | GPIO4 | D2 → 330 Ω → LED → GND |
| Red LED – **Alarm** indicator | D3 | GPIO5 | D3 → 330 Ω → LED → GND |
| OLED SDA (0.91" SSD1306 128×32) | D4 | GPIO6 | VCC → 3V3, GND → GND |
| OLED SCL | D5 | GPIO7 | |
| **SW2** local control button | D6 | GPIO21 | to GND, internal pull-up |
| Passive buzzer | D7 | GPIO20 | (+) → D7, (−) → GND, 2.7 kHz PWM tone |
| **SW1** Wi-Fi reset / re-handshake button | D10 | GPIO10 | to GND, internal pull-up |

The green and yellow LEDs stand in for a real fan and lamp; a relay module can be
connected to the same pins without changing the code.

### Buttons

| Button | Press | Action |
|---|---|---|
| SW1 | short (< 3 s) | **Re-handshake**: disconnect and reconnect Wi-Fi and the RainMaker cloud |
| SW1 | hold 3–10 s | **Wi-Fi reset**: forget the hotspot and start provisioning again |
| SW1 | hold ≥ 10 s | **Factory reset** |
| SW2 | short | toggle the Fan (state is synced to the app) |
| SW2 | hold ≥ 1.5 s | mute the automatic alarm |

The OLED shows what will happen when you release the button.

---

## 2. Software architecture (FreeRTOS)

| Task | Prio | Brief task | Woken by | Job |
|---|---|---|---|---|
| `button_task` | 7 | reset button | GPIO ISR → task notification | debounce, measure hold time, raise requests |
| `alert_task` | 6 | **Task 3 – Push Notification** | alert queue | thresholds + hysteresis, `esp_rmaker_raise_alert()`, alarm bits |
| `control_task` | 6 | **Task 4 – Voice Assistant Control** | control queue | executes app/voice/schedule/button commands, reports state back |
| `sensor_task` | 5 | **Task 1 – Sensor Reading** | software timer (2 s) → notification | reads the DHT11, publishes samples |
| `connectivity_task` | 5 | Wi-Fi recovery | `g_net_events` event group | event-driven recovery with exponential back-off, SW1 actions |
| `cloud_task` | 4 | **Task 2 – Cloud Communication** | mailbox queue | reports changes to RainMaker (only when online) |
| `ota_task` | 4 | **Task 5 – OTA Update** | OTA event queue | follows RainMaker OTA progress |
| `buzzer_task` | 3 | – | `SYS_SIREN_BIT` | siren pattern |
| `display_task` | 2 | – | notification / 1 s | the only task that drives the OLED |

**Inter-task communication**

```
 DHT11 ──► sensor_task ──xQueueOverwrite──► [mailbox, 1] ──► cloud_task ──► RainMaker (MQTT)
               │
               └──xQueueSend──► [alert queue, 5] ──► alert_task ──► push notification
                                                         │
                                                         └─► g_sys_events: ALARM / SIREN ──► buzzer_task, red LED

 RainMaker app / Google / Alexa / schedules ──► write callback ──► [control queue, 8] ──► control_task ──► LEDs
 SW2 ─────────────────────────────────────────────────────────────────────────────────┘
 Wi-Fi, IP, MQTT events + SW1 ──► g_net_events ──► connectivity_task
 RainMaker OTA events ──► [OTA queue] ──► ota_task
 g_state (protected by g_state_mutex) ──► display_task ──► OLED
```

Design rules followed:
* ISRs and event handlers only post (`…FromISR`, `xQueueSend(…, 0)`, event bits) – never block.
* The RainMaker write callback never touches hardware; it queues a command.
* Recovery is event driven, so sensing, alerts and control keep running while Wi-Fi is down.
* Named constants for every pin, threshold and priority: see [`main/app_config.h`](main/app_config.h).

---

## 3. RainMaker model

| Device | Type | Parameters |
|---|---|---|
| Climate Sensor | `esp.device.temperature-sensor` | Temperature, Humidity, Status, High Temp Limit (slider), High Humidity Limit (slider), Alerts (toggle) |
| Fan | `esp.device.fan` | Power |
| Light | `esp.device.lightbulb` | Power |
| Alarm | `esp.device.switch` | Power |

Extra services: OTA, schedules, scenes, time zone, system service (reboot / Wi-Fi reset
/ factory reset from the app) and ESP Insights.

---

## 4. Repository structure

```
EnviroGuard/
├── CMakeLists.txt          project + PROJECT_VER (firmware version for OTA)
├── sdkconfig.defaults      ESP32-C3, BLE provisioning, Insights, OTA rollback
├── partitions.csv          4 MB: nvs, two OTA slots, fctry
├── main/
│   ├── idf_component.yml   esp_rainmaker, rmaker_app_network, rmaker_app_insights
│   ├── app_config.h        pins, thresholds, priorities, stack sizes
│   ├── app_shared.h        RTOS objects, data types, task prototypes
│   ├── app_main.c          creates objects/tasks, RainMaker node, services
│   ├── rmaker_model.c      devices, parameters, write callback
│   ├── sensor_task.c       Task 1
│   ├── cloud_task.c        Task 2
│   ├── alert_task.c        Task 3
│   ├── control_task.c      Task 4 + buzzer task
│   ├── ota_task.c          Task 5
│   ├── connectivity.c      Wi-Fi / cloud recovery supervisor
│   ├── buttons.c           SW1 / SW2 (ISR + task)
│   ├── display_task.c      OLED
│   └── actuators.c         LEDs + PWM buzzer
├── components/
│   ├── dht/                DHT11/DHT22 driver
│   └── ssd1306/            SSD1306 OLED driver
└── docs/SETUP.md           step-by-step setup, voice linking, OTA, Insights
```

---

## 5. Build and flash

Requirements: ESP-IDF **v5.3 or newer** (tested setup: v6.1) with the VS Code
ESP-IDF extension, and an internet connection for the first build (the Component
Manager downloads RainMaker and Insights).

```bash
idf.py set-target esp32c3
idf.py build
idf.py -p COMx flash monitor
```

or **Build, Flash and Monitor** (flame icon) in VS Code.

Then follow [`docs/SETUP.md`](docs/SETUP.md) to provision the board with the
ESP RainMaker app, link Google Assistant or Alexa, enable Insights and run an OTA update.

---

## 6. Test checklist (used for the video)

1. Provision with the RainMaker app (QR code in the serial monitor) → OLED shows `WiFi OK  Cloud OK`.
2. App shows temperature, humidity and status, updating as the room changes.
3. Warm the sensor (hand / breath) or lower **High Temp Limit** below room temperature →
   push notification, red LED and buzzer; raise it again → “back to normal” notification.
4. App: Fan / Light / Alarm switches → LEDs and buzzer follow.
5. Voice: “Hey Google, turn on the fan” / “Alexa, turn off the light”.
6. SW2 → fan toggles and the app updates.
7. Switch the hotspot off → OLED `WiFi --`; switch it on → reconnects by itself.
   Unplug the board and plug it back in → reconnects automatically.
8. SW1 short press → re-handshake; hold 3 s → re-provisioning.
9. OTA: build version 1.0.1, upload in the RainMaker dashboard → device updates,
   OLED splash shows `FW 1.0.1`.
10. ESP Insights dashboard shows the node, metrics and the alert warnings.

---

*Author: Muhammad Aqif Irfan bin Yusaini (22007696), Universiti Teknologi PETRONAS.*
