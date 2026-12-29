"""Record one breath_test run via the PlatformIO Python environment."""
import csv
import sys
import time
from datetime import datetime
from pathlib import Path

import serial


def record(port):
    with serial.Serial(port, 57600, timeout=1) as device:
        deadline = time.monotonic() + 30
        while device.readline().strip() != b"ARMED":
            if time.monotonic() >= deadline:
                raise RuntimeError("No diagnostic signal on the serial port")
        print("Armed. Press CENTER on the instrument.", flush=True)
        while device.readline().strip() != b"ms,adc":
            pass
        path = Path(datetime.now().strftime("breath-%Y%m%d-%H%M%S.csv"))
        with path.open("x", newline="") as output:
            writer = csv.writer(output)
            writer.writerow(("ms", "adc"))
            previous = -1
            while True:
                line = device.readline().strip()
                if line == b"END":
                    if previous < 7900:
                        raise RuntimeError(f"Incomplete recording in {path}")
                    break
                stamp, adc = map(int, line.split(b","))
                if stamp <= previous or not 0 <= adc <= 1023:
                    raise ValueError(f"Invalid sample {line!r}")
                writer.writerow((stamp, adc))
                if stamp // 500 != previous // 500:
                    print(f"{stamp} ms   ADC {adc}", flush=True)
                previous = stamp
        print(path.resolve())


if __name__ == "__main__":
    record(sys.argv[1])
