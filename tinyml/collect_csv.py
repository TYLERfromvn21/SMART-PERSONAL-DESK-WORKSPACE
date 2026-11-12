"""Ghi du lieu tu Serial ra CSV.  Dung: python collect_csv.py COM5 good 60   (cong, nhan, so giay)"""
import sys, time, serial
port, label, secs = sys.argv[1], sys.argv[2], int(sys.argv[3])
ser = serial.Serial(port, 115200, timeout=1)
out = open(f"{label}_{int(time.time())}.csv", "w")
out.write("timestamp,dist,motion\n")
t0 = time.time()
while time.time() - t0 < secs:
    line = ser.readline().decode(errors="ignore").strip()
    if line.count(",") == 1:
        out.write(f"{int((time.time()-t0)*1000)},{line}\n")
out.close()
print("xong", out.name)
