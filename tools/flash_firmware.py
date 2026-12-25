"""One-click ESP32 flasher for AIDEN Pocket Cinema (no_ota 2MB app + 1.875MB LittleFS Vault)."""

from __future__ import annotations

import argparse
import glob
import os
import subprocess
import sys
from pathlib import Path
from typing import Optional

import serial.tools.list_ports

REPO_ROOT = Path(__file__).resolve().parent.parent
BIN_DIR = REPO_ROOT / "firmware" / "bin"


def detect_port(requested: Optional[str]) -> str:
    if requested:
        return requested
    default_port = None
    first_port = None
    for p in serial.tools.list_ports.comports():
        if first_port is None:
            first_port = p.device
        hwid_u = (p.hwid or "").upper()
        desc_u = (p.description or "").upper()
        if "10C4:EA60" in hwid_u or "CP210" in desc_u or "CH340" in desc_u or "CH343" in desc_u:
            default_port = p.device
            break
    if default_port:
        return default_port
    if first_port:
        return first_port
    raise RuntimeError("No serial COM port detected. Plug in your ESP32 via USB.")


def find_esptool_cmd() -> list[str]:
    local_app = os.environ.get("LOCALAPPDATA", "")
    if local_app:
        pattern = os.path.join(local_app, "Arduino15", "packages", "esp32", "tools", "esptool_py", "*", "esptool.exe")
        matches = sorted(glob.glob(pattern))
        if matches:
            # Prefer 4.5.1 (ESP32 core 2.0.11 default), else newest
            for m in matches:
                if "4.5.1" in m:
                    return [m]
            return [matches[-1]]
    return [sys.executable, "-m", "esptool"]


def flash(port: Optional[str] = None, baud: int = 921600) -> tuple[bool, str, str]:
    target_port = detect_port(port)

    required = ["bootloader.bin", "partitions.bin", "boot_app0.bin", "firmware.bin"]
    for name in required:
        if not (BIN_DIR / name).exists():
            raise FileNotFoundError(f"Missing firmware binary: {BIN_DIR / name}")

    cmd = find_esptool_cmd() + [
        "--chip", "esp32",
        "--port", target_port,
        "--baud", str(baud),
        "--before", "default_reset",
        "--after", "hard_reset",
        "write_flash", "-z",
        "--flash_mode", "dio",
        "--flash_freq", "80m",
        "--flash_size", "4MB",
        "0x1000", str(BIN_DIR / "bootloader.bin"),
        "0x8000", str(BIN_DIR / "partitions.bin"),
        "0xe000", str(BIN_DIR / "boot_app0.bin"),
        "0x10000", str(BIN_DIR / "firmware.bin"),
    ]

    proc = subprocess.run(cmd, capture_output=True, text=True)
    combined = ((proc.stdout or "") + "\n" + (proc.stderr or "")).strip()
    if proc.returncode != 0:
        if "PermissionError" in combined or "Access is denied" in combined or "could not open port" in combined:
            msg = (
                f"Port {target_port} is busy/locked. "
                f"Close any browser tab or Arduino Serial Monitor using {target_port} and try again.\n{combined}"
            )
            return False, target_port, msg
        elif "No serial data received" in combined or "Failed to connect to ESP32" in combined:
            msg = (
                f"ESP32 did not respond on {target_port} (No serial data received). "
                "Make sure your nRFBox power switch is turned ON, or hold the BOOT button on the ESP32 for 2 seconds while clicking Flash Firmware."
                f"\n{combined}"
            )
            return False, target_port, msg
        return False, target_port, combined
    return True, target_port, combined


def main() -> int:
    parser = argparse.ArgumentParser(description="Flash AIDEN Pocket Cinema (no_ota) to ESP32")
    parser.add_argument("--port", default=None, help="Serial port (e.g. COM6)")
    parser.add_argument("--baud", type=int, default=921600)
    args = parser.parse_args()

    try:
        print("Flashing AIDEN Pocket Cinema (no_ota: 2MB app + 1.875MB LittleFS Vault)...")
        ok, target_port, output = flash(args.port, args.baud)
        print(output)
        if ok:
            print(f"\nSUCCESS: AIDEN Pocket Cinema flashed to {target_port}!")
            print("Open http://127.0.0.1:8765 or https://chanmyae-cpu.github.io/aiden-pocket-cinema/")
            return 0
        print(f"\nFAILED flashing {target_port}.", file=sys.stderr)
        return 1
    except Exception as e:
        print(f"ERROR: {e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
