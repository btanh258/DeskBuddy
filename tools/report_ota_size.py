"""Report the built application against the smallest configured OTA slot."""
import csv
from pathlib import Path

image = Path(".pio/build/desk-buddy-cyd/firmware.bin")
with Path("partitions.csv").open(encoding="utf-8") as table:
    slots = [
        int(row[4].strip(), 0) for row in csv.reader(table)
        if len(row) >= 5 and row[1].strip() == "app" and row[2].strip().startswith("ota_")
    ]
capacity = min(slots)
size = image.stat().st_size
print(f"CYD image **{size:,} B** · OTA space remaining **{capacity - size:,} B**")
previous = Path("size-base") / image
if previous.is_file():
    print(f"\nChange from base **{size - previous.stat().st_size:+,} B**")
if size > capacity:
    raise SystemExit("Firmware exceeds the OTA slot")
