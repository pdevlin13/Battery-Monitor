#!/usr/bin/env python3
"""Download session logs from the battery monitor over USB serial.

    python tools/download.py COM5                  # new sessions into ./logs
    python tools/download.py COM5 --all            # fetch and check every session
    python tools/download.py COM5 --session 12     # just one
    python tools/download.py COM5 --list           # show what's on the unit
    python tools/download.py COM5 --clear          # download, then delete all
                                                   # but the current session

Saves session_0012.csv etc. The monitor numbers its sessions from 1 again if
its flash is erased, so a file here may be a different session with the same
number: that file is kept, and the new one is saved as session_0012_2.csv.
The port is opened with DTR and RTS held off,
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


# Logs this short often match in size by chance (a minute is always 6 rows), so
# only a longer one is taken as already saved without comparing the contents.
TRUST_SIZE_BYTES = 4096


def session_files(folder, sid):
    """The files saved for this session number: session_0012.csv, then _2, _3..."""
    paths, path, n = [], session_path(folder, sid), 1
    while os.path.exists(path):
        paths.append(path)
        n += 1
        path = os.path.join(folder, f"session_{sid:04d}_{n}.csv")
    return paths


def saved_as(folder, sid, size):
    """The file that is this size, so probably this session, or None."""
    for path in reversed(session_files(folder, sid)):
        if os.path.getsize(path) == size:
            return path
    return None


def needs_fetch(folder, sid, size):
    return size <= TRUST_SIZE_BYTES or saved_as(folder, sid, size) is None


def save_session(folder, sid, text):
    """Saves a session without ever losing rows already on the PC.

    A session only grows, so a file whose contents start the new text is an
    earlier copy of it and is replaced. Any other file is a different session
    with the same number: it's kept, and this one gets the next free name.
    Returns (path, True if anything was written)."""
    paths = session_files(folder, sid)
    earlier, longest = None, -1
    for path in paths:
        with open(path, encoding="utf-8", errors="replace") as f:   # any line endings
            old = f.read()
        if old.startswith(text):
            return path, False
        if text.startswith(old) and len(old) > longest:
            earlier, longest = path, len(old)
    path = earlier or session_path(folder, sid)
    if paths and not earlier:
        path = os.path.join(folder, f"session_{sid:04d}_{len(paths) + 1}.csv")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    return path, True


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("port", help="serial port, e.g. COM5 or /dev/ttyUSB0")
    ap.add_argument("--out", default="logs", help="folder to save into (default ./logs)")
    ap.add_argument("--session", type=int, help="download only this session")
    ap.add_argument("--all", action="store_true", help="fetch and check sessions already saved too")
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
            # Before --clear, compare every session: nothing is deleted on a guess.
            if not (args.all or args.clear or args.session is not None
                    or needs_fetch(args.out, sid, size)):
                continue
            print(f"session {sid} ({size} bytes){' - current' if sid == current else ''}")
            try:
                text = dump_session(port, sid, size)
            except (MonitorError, TimeoutError) as e:
                print(f"  FAILED: {e}")
                failed += 1
                continue
            path, written = save_session(args.out, sid, text)
            print(f"  {'saved' if written else 'already saved:'} {path} "
                  f"({text.count(chr(10)) - 1} rows)")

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
