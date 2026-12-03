# TinyML sitting-posture classifier (T05 tooling, T04 on-device inference)

Goal: classify 3 states from a window of ultrasonic distance + PIR motion samples (5 Hz, 4 s window):
`good` (sitting correctly), `too_close` (too close to the screen), `absent` (not at the desk).

Where things run:
- **Data collection** on the board that has the sensors wired (YoloUNO 2, `firmware/`, env `collect`).
- **Inference** on the desk node (YoloUNO 1, `firmware2/`, env `yolo_uno_ei`). It gets the same `dist,motion`
  samples over BLE (T03) and feeds them to `ai_task`, so a model trained on the collected data runs there unchanged.

## B1. Collect data (T05)
```
cd firmware
pio run -e collect -t upload        # streams "52.3,0" = distance_cm,motion at 5 Hz, nothing else
```
Option 1 - CSV recorder (this folder):
```
cd tinyml
pip install -r requirements.txt
python collect_csv.py COM5 good 180
python collect_csv.py COM5 too_close 180
python collect_csv.py COM5 absent 180
```
Files land in `tinyml/data/<label>.<time>.csv` (committed, so the dataset is part of the evidence).
Close the PlatformIO serial monitor first: only one program can open the port.

Option 2 - Edge Impulse data forwarder:
```
npm install -g edge-impulse-cli
edge-impulse-data-forwarder         # pick the COM port, axis names: dist,motion ; frequency 5 Hz
```

Collect at least 3-5 minutes per label, in several sessions; vary posture, chair position and hand movement.
Screenshot the Edge Impulse "Data acquisition" page (sample counts per label) as T05 evidence.

## B2. Train on Edge Impulse (T05)
1. Upload: `edge-impulse-uploader --category split data/*.csv` (label taken from the file name), or Data acquisition
   -> Upload data -> CSV Wizard (timestamp column `timestamp`, value columns `dist`, `motion`).
2. Create impulse: Time series, window 4000 ms, stride 1000 ms, frequency 5 Hz, axes `dist`, `motion`.
3. Processing block: Flatten (or Spectral features). Learning block: Classification (Keras).
4. Train, then check the confusion matrix and Model testing accuracy (screenshot both for the report).
5. Deployment -> **Arduino library** -> Build -> download the `.zip`.

## B3. Run the model on the device (T04)
1. Unzip the library into `firmware2/lib/` (e.g. `firmware2/lib/desk_posture_inferencing/`).
2. Set `EI_HEADER` in `firmware2/include/config.h` to `<your_project_inferencing.h>`.
3. The labels in Edge Impulse must be exactly `good`, `too_close`, `absent`.
4. `cd firmware2 && pio run -e yolo_uno_ei -t upload`.
5. Check `posture` and `posture_conf` on Serial, the local web page, or CoreIOT telemetry.

Without a model, the default `yolo_uno` build uses the rule-based classifier (`TOO_CLOSE_CM`, `ABSENT_CM`)
in `firmware2/src/ai_task.cpp`, so the rest of the system can be tested first.
