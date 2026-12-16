"""Talk to a Presto running Treadmill Buddy Pro over USB.

  python tools/presto.py flash [file.uf2]   reboot to bootloader and copy firmware
  python tools/presto.py shot out.png       screenshot of the real panel
  python tools/presto.py settime            set the Presto's clock from this PC
  python tools/presto.py wifi SSID          save Wi-Fi details and sync the clock now
                                            (asks for the password; nothing is saved on the PC)
  python tools/presto.py net                Wi-Fi / clock sync status
  python tools/presto.py tap X Y            simulate a tap
  python tools/presto.py cmd "stat"         send any console command
"""
import os
import string
import subprocess
import sys
import time

import serial
from serial.tools import list_ports

VID = 0x2E8A
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_UF2 = os.path.join(ROOT, "build", "treadmill_buddy_pro.uf2")


def find_port():
    for p in list_ports.comports():
        if p.vid == VID:
            return p
    return None


def find_drive():
    for letter in string.ascii_uppercase[3:]:
        root = f"{letter}:\\"
        if os.path.exists(os.path.join(root, "INFO_UF2.TXT")):
            return root
    return None


def open_port(timeout=2.0):
    p = find_port()
    if not p:
        sys.exit("No Presto found on USB")
    return serial.Serial(p.device, 115200, timeout=timeout)


def send(cmd, read_lines=1, timeout=2.0):
    with open_port(timeout) as s:
        s.reset_input_buffer()
        s.write((cmd + "\n").encode())
        out = []
        for _ in range(read_lines):
            line = s.readline().decode(errors="replace").strip()
            if not line:
                break
            out.append(line)
        return out


def enter_bootloader():
    if find_drive():
        return
    p = find_port()
    if not p:
        sys.exit("No Presto on USB and no bootloader drive - hold BOOT and press RESET")
    if p.pid == 0x0005:  # MicroPython
        print("MicroPython detected - asking it to reboot into the bootloader")
        subprocess.run([sys.executable, "-m", "mpremote", "connect", p.device, "bootloader"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    else:
        print("Asking the firmware to reboot into the bootloader")
        try:
            send("bootsel", 0)
        except serial.SerialException:
            pass
        time.sleep(1.0)
        if not find_drive():
            # fall back to the 1200 baud "magic" reset of the SDK's USB stdio
            try:
                serial.Serial(p.device, 1200).close()
            except serial.SerialException:
                pass


def flash(path):
    if not os.path.exists(path):
        sys.exit(f"{path} not found - run build.sh first")
    enter_bootloader()
    for _ in range(40):
        drive = find_drive()
        if drive:
            break
        time.sleep(0.25)
    else:
        sys.exit("Bootloader drive did not appear")
    print(f"Copying {os.path.basename(path)} to {drive}")
    with open(path, "rb") as src, open(os.path.join(drive, os.path.basename(path)), "wb") as dst:
        dst.write(src.read())
    for _ in range(40):
        time.sleep(0.25)
        p = find_port()
        if p and not find_drive():
            print(f"Running - console on {p.device}")
            return
    print("Copied; the board has not re-enumerated yet")


def shot(out):
    from PIL import Image
    with open_port(5.0) as s:
        s.reset_input_buffer()
        s.write(b"shot\n")
        header = s.readline().decode().strip()
        while header and not header.startswith("SHOT"):
            header = s.readline().decode().strip()
        size = int(header.split()[1])
        data = bytearray()
        while len(data) < size:
            chunk = s.read(size - len(data))
            if not chunk:
                break
            data += chunk
    if len(data) != size:
        sys.exit(f"Short read: {len(data)} of {size} bytes")
    img = Image.new("RGB", (480, 480))
    px = img.load()
    for i in range(480 * 480):
        v = (data[2 * i] << 8) | data[2 * i + 1]
        px[i % 480, i // 480] = (((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31)
    img.save(out)
    print(f"Saved {out}")


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    cmd = sys.argv[1]
    if cmd == "flash":
        flash(sys.argv[2] if len(sys.argv) > 2 else DEFAULT_UF2)
    elif cmd == "shot":
        shot(sys.argv[2] if len(sys.argv) > 2 else "shot.png")
    elif cmd == "settime":
        # UTC; the Presto applies its own time zone setting
        print("\n".join(send(f"settime {int(time.time())}")))
    elif cmd == "wifi":
        if len(sys.argv) < 3:
            sys.exit("usage: presto.py wifi SSID")
        ssid = sys.argv[2]
        # TBP_WIFI_PASSWORD lets a script supply it; otherwise ask without echoing
        password = os.environ.get("TBP_WIFI_PASSWORD")
        if password is None:
            import getpass
            password = getpass.getpass(f"Password for {ssid}: ")
        # hex keeps spaces and symbols intact through the line-based console
        print("\n".join(send(f"wifi {ssid.encode().hex()} {password.encode().hex()}")))
    elif cmd == "net":
        print("\n".join(send("net")))
    elif cmd == "tap":
        print("\n".join(send(f"tap {sys.argv[2]} {sys.argv[3]}")))
    elif cmd == "cmd":
        print("\n".join(send(" ".join(sys.argv[2:]), read_lines=5, timeout=1.0)))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
