# T04 on-device posture classification

YoloUNO 1 (`firmware/`) reads the ultrasonic and PIR sensors and sends the readings over BLE. YoloUNO 2 (`firmware2/`) queues one sample per complete BLE message. Its AI task runs Edge Impulse on the ESP32-S3 and publishes stabilized posture, confidence, and presence through the existing state and telemetry.

The sensor task schedules acquisition every 200 ms using `vTaskDelayUntil` and sends one BLE message per iteration. Each message may span several notifications. Sensor latency and BLE delivery can vary, so verify both rates on the boards. The collector reports the acquisition rate from Board 1 timestamps. In TinyML mode, Board 2 restarts its window after a sequence gap or a BLE interval outside 100–300 ms. No samples are inserted to fill gaps.

## Collect real data

From the repository root, plug Board 1 into USB and replace `COM5` with its serial port. Disconnect any serial monitor before collecting.

```powershell
pio run -d firmware -e yolo1_sensor -t upload --upload-port COM5
python -m pip install pyserial
python tinyml/collect_csv.py COM5 good 30
python tinyml/collect_csv.py COM5 too_close 30
python tinyml/collect_csv.py COM5 absent 30
```

Use an acceptable seated distance for `good`, sit closer for `too_close`, and leave the desk area for `absent`. Repeat the 30-second clips for about 3–5 minutes per class. Collect independent sessions for testing. The collector accepts tagged Board 1 sensor rows and writes `timestamp,dist,motion` in the current directory. Timestamps retain the device's actual intervals and start at zero in each clip. Distance is in centimeters, with 400 cm encoding an invalid echo as at inference time. PIR is 0 or 1. Keep clips with a measured rate near 5 Hz, and investigate and re-record timing failures.

## Train and export in Edge Impulse Studio

1. Create a time-series project. In **Data acquisition**, upload each CSV and explicitly assign `good`, `too_close`, or `absent`. Keep entire independent recordings in the testing set so overlapping windows from one session stay together. Verify the imported axis order and measured sample rate. [Edge Impulse CSV format](https://docs.edgeimpulse.com/tools/specifications/data-acquisition/csv)
2. Create an impulse with frequency **5 Hz**, window size **4000 ms**, window increase **1000 ms**, and axes **`dist`, `motion`** in that order. Add **Flatten** processing and a **Classification (Keras)** learning block. Generate features, train, then review the confusion matrix on the held-out sessions.
3. Under **Deployment**, choose **Arduino library** and build the ZIP. Extract the library folder directly into `firmware2/lib/`, with its `library.properties` and `src/` at the library root. Set `EI_HEADER` in `firmware2/include/config.h` to the exported header, for example `<desk_posture_inferencing.h>`.
4. Check the exported metadata for 20 time steps, two axes ordered `dist + motion`, 40 raw DSP input values, a 200 ms interval, and three labels. The runtime passes interleaved pairs from oldest to newest. The DSP block generates the neural network's input features.

## Build and verify on Board 2

Use Board 2's serial port in the upload and monitor commands.

```powershell
pio run -d firmware2 -e yolo_uno
pio run -d firmware2 -e yolo_uno_ei
pio run -d firmware2 -e yolo_uno_ei -t upload --upload-port COM6
pio device monitor -d firmware2 -e yolo_uno_ei --port COM6
```

Build `yolo_uno_ei` after installing the real export. The default `yolo_uno` environment logs rule-based development mode.

Look for the Edge Impulse startup line, then exercise each posture with both boards running. After the first 20 samples, a healthy stream yields a prediction every five samples. Confirm that `ble_span_ms` is near 3800 ms across the 19 arrival intervals and that predictions include confidence and `inference_ms`. Established posture changes after two consecutive matching predictions. Classifier errors and invalid outputs preserve the last accepted state.

For the course report, save per-class recording totals, the measured acquisition rate, the impulse settings, held-out confusion matrix, and Board 2 Serial logs showing all three predictions, BLE timing, and inference durations. Compare the stabilized posture with the existing telemetry.
