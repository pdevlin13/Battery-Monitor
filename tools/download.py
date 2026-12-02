#!/usr/bin/env python3
"""Download session logs from the battery monitor over USB serial.

    python tools/download.py COM5                  # new sessions into ./logs
    python tools/download.py COM5 --all            # every session, overwriting
    python tools/download.py COM5 --session 12     # just one
    python tools/download.py COM5 --list           # show what's on the unit
    python tools/download.py COM5 --clear          # download, then delete all
                                                   # but the current session

Saves session_0012.csv etc. The port is opened with DTR and RTS held off,
so the board is not reset and the session carries on counting.

Needs pyserial:  pip install pyserial
"""

import argparse
import os
import re
import sys
import time

try:
    import serial
except ImportError:
    sys.exit("pyserial is needed: pip install pyserial")

BAUD = 115200
LIST_RE = re.compile(r"^\s*(\d+)\s+(s\d+\.csv)\s+(\d+)(\s+current)?\s*$")
BEGIN_RE = re.compile(r"^# begin (s\d+\.csv) (\d+) bytes$")
END_RE = re.compile(r"^# end (s\d+\.csv) (\d+) bytes (\d+) lines$")
HEADER = "t_s,V,A,W,mAh,alarm"
# t_s, then V, A, W (all empty when there were no readings), mAh, alarm.
ROW_RE = re.compile(r"^\d+,(-?[\d.]+,-?[\d.]+,-?[\d.]+|,,),-?[\d.]+,\d$")


def open_port(name):
    port = serial.Serial()
    port.port = name
    port.baudrate = BAUD
    port.timeout = 0.5
    # Set before open(): pyserial applies them as the port opens, so the
    # auto-reset circuit never sees a pulse.
    port.dtr = False
    port.rts = False
    port.open()
    time.sleep(0.2)
    port.reset_input_buffer()
    return port


def read_line(port, deadline):
    while time.monotonic() < deadline:
        raw = port.readline()
        if raw:
            return raw.decode("ascii", errors="replace").rstrip("\r\n")
    raise TimeoutError("no reply from the monitor")


def command(port, text):
    port.write((text + "\n").encode("ascii"))
    port.flush()


def list_sessions(port):
    command(port, "list")
    deadline = time.monotonic() + 5
    sessions, current = [], None
    while True:
        line = read_line(port, deadline)
        if line == "# end list":
            return sessions, current
        if line.startswith("# no log"):
            sys.exit("the monitor has no log file system")
        m = LIST_RE.match(line)
        if m:
            sid, size = int(m.group(1)), int(m.group(3))
            sessions.append((sid, m.group(2), size))
            if m.group(4):
                current = sid


def dump_session(port, sid, size):
    """Returns the CSV text, checked against the monitor's byte count."""
    command(port, f"dump {sid}")
    # 115200 baud is ~11 KB/s; allow plenty for the loop's pacing.
    deadline = time.monotonic() + 10 + size / 2000
    while True:
        line = read_line(port, deadline)
        if line.startswith("# no session"):
            raise RuntimeError(line)
        if line.startswith("# busy"):
            raise RuntimeError("the monitor is busy with another dump")
        if BEGIN_RE.match(line):
            break
    lines, skipped = [], 0
    while True:
        line = read_line(port, deadline)
        m = END_RE.match(line)
        if m:
            sent_bytes, sent_lines = int(m.group(2)), int(m.group(3))
            break
        if line == HEADER or ROW_RE.match(line):
            lines.append(line)
        else:
            skipped += 1   # a status message printed between lines
    got = sum(len(l) + 1 for l in lines)
    if len(lines) != sent_lines or got != sent_bytes:
        raise RuntimeError(f"incomplete: got {len(lines)} lines / {got} bytes, "
                           f"sent {sent_lines} / {sent_bytes}")
    if skipped:
        print(f"  ({skipped} status lines skipped)")
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("port", help="serial port, e.g. COM5 or /dev/ttyUSB0")
    ap.add_argument("--out", default="logs", help="folder to save into (default ./logs)")
    ap.add_argument("--session", type=int, help="download only this session")
    ap.add_argument("--all", action="store_true", help="re-download sessions already saved")
    ap.add_argument("--list", action="store_true", help="list sessions and stop")
    ap.add_argument("--clear", action="store_true",
                    help="after a good download, delete all but the current session")
    args = ap.parse_args()
    if args.clear and args.session is not None:
        ap.error("--clear deletes every other session: use it without --session")

    port = open_port(args.port)
    try:
        sessions, current = list_sessions(port)
        if args.list or not sessions:
            for sid, name, size in sessions:
                print(f"{sid:6d}  {name:12s} {size:8d}{'  current' if sid == current else ''}")
            if not sessions:
                print("no sessions on the monitor")
            return

        os.makedirs(args.out, exist_ok=True)
        failed = 0
        for sid, name, size in sessions:
            if args.session is not None and sid != args.session:
                continue
            path = os.path.join(args.out, f"session_{sid:04d}.csv")
            # The current session is still growing: always fetch it.
            if os.path.exists(path) and not args.all and sid != current and args.session is None:
                continue
            print(f"session {sid} ({size} bytes){' - current' if sid == current else ''}")
            try:
                text = dump_session(port, sid, size)
            except (RuntimeError, TimeoutError) as e:
                print(f"  FAILED: {e}")
                failed += 1
                continue
            with open(path, "w", newline="\n") as f:
                f.write(text)
            print(f"  saved {path} ({text.count(chr(10)) - 1} rows)")

        if args.clear:
            if failed:
                print("not clearing: some downloads failed")
            else:
                command(port, "clear")
                deadline = time.monotonic() + 5
                while True:
                    line = read_line(port, deadline)
                    if line.startswith(("# cleared", "# busy", "# no log")):
                        print(line.lstrip("# "))
                        break
    finally:
        port.close()


if __name__ == "__main__":
    main()
