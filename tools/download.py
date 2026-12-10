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
import sys

import monitor_link as link
from monitor_link import MonitorError, clear_old, dump_session, list_sessions, open_port


def session_path(folder, sid):
    return os.path.join(folder, f"session_{sid:04d}.csv")


def save_csv(path, text):
    with open(path, "w", newline="\n") as f:
        f.write(text)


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
    if link.serial is None:
        sys.exit("pyserial is needed: pip install pyserial")
    if args.clear and args.session is not None:
        ap.error("--clear deletes every other session: use it without --session")

    port = open_port(args.port)
    try:
        try:
            sessions, current = list_sessions(port)
        except MonitorError as e:
            sys.exit(str(e))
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
            path = session_path(args.out, sid)
            # The current session is still growing: always fetch it.
            if os.path.exists(path) and not args.all and sid != current and args.session is None:
                continue
            print(f"session {sid} ({size} bytes){' - current' if sid == current else ''}")
            try:
                text = dump_session(port, sid, size)
            except (MonitorError, TimeoutError) as e:
                print(f"  FAILED: {e}")
                failed += 1
                continue
            save_csv(path, text)
            print(f"  saved {path} ({text.count(chr(10)) - 1} rows)")

        if args.clear:
            if failed:
                print("not clearing: some downloads failed")
            else:
                try:
                    print(clear_old(port))
                except MonitorError as e:
                    print(e)
    finally:
        port.close()


if __name__ == "__main__":
    main()
