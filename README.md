# Smart Personal Workspace Desk

HCMUT IoT course project, Semester 261. Two YoloUNO boards monitor sitting posture and room conditions, control a fan and lamp, and publish readings to local dashboards and CoreIOT.

| Guide | What it covers |
|---|---|
| [DEMO.md](DEMO.md) | Wiring, flashing, real and mock run commands, and what to show for each task |
| [REFERENCE.md](REFERENCE.md) | CoreIOT setup, TinyML training, troubleshooting, and protocol and API links |

## Project layout

| Folder | Role |
|---|---|
| [firmware/](firmware/) | **Sensor Node** reads ultrasonic, PIR, DHT20, and light sensors. It sends readings over BLE and handles virtual relays. |
| [firmware2/](firmware2/) | **Desk Node** receives BLE data, runs TinyML, serves the local web page, publishes to CoreIOT, and receives OTA firmware updates. |
| [gateway/](gateway/) | **PC Gateway and Gateway dashboard** on port 8080. The Gateway receives local MQTT, reads the Desk Node over HTTP, and forwards actuator data and commands to CoreIOT. |
| [coreiot/](coreiot/) | Rule Chain scripts and a simulator for the Desk Node. |
| [dashboard/dashboard/](dashboard/dashboard/) | **N06 event dashboard** records events in SQLite and provides charts, filters, and CSV export. |
| [tinyml/](tinyml/) | Collection and training tools for posture classification. |

**Demo scope** covers BLE (T03), TinyML (T04), sensor assembly and local web (T07), the PC Gateway (T08), CoreIOT (T11–T13), and the event dashboard (N06). The Desk Node also includes OTA (T14). See the demo guide for first-time provisioning and the OTA verification sequence.

## Team roles

| Member | Responsibilities |
|---|---|
| **A · Firmware** | Sensor assembly, on-device web monitoring and control (T07), OTA updates (T14), and BLE integration support (T03). |
| **B · BLE, TinyML, and Gateway** | Sensor data over BLE (T03), on-device posture inference (T04), and the PC Gateway (T08). |
| **C · Cloud and Dashboard** | CoreIOT dashboard (T11), Rule Chains (T12), threshold alerts (T13), and the custom event dashboard (N06). |

The **Smart Desk - IoT Gateway** dashboard on port 8080 is the interface shown in the Gateway demo footage. The separate N06 event dashboard on port 8090 adds charts, SQLite event history, filters, and CSV export. Use the interface visible in each recording when citing demo evidence.
