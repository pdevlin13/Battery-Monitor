"""Talking to the battery monitor over USB serial: shared by monitor_gui.py
and download.py.

The port is opened with DTR and RTS held off, so the board is not reset and
a session in progress carries on counting.

Settings use the monitor's key=value protocol (src/config_kv.h):
'config' lists every key between "# begin config" and "# end config", and
'set key=value' changes one, answering "# ok ..." or "# err key: why".
"""

import re
import time

try:
    import serial
    import serial.tools.list_ports
except ImportError:  # reported by the caller, which knows how to show it
    serial = None

BAUD = 115200
NUM_BATTERIES = 4

# Chemistry token on the wire -> name shown, and its preset (warning, critical).
CHEMISTRIES = {
    "lifepo4": ("LiFePO4 4S", 12.4, 12.0),
    "liion3s": ("Li-ion 3S", 10.8, 10.2),
    "lipo3s": ("LiPo 3S", 10.8, 10.5),
    "sla": ("SLA 12V", 12.0, 11.7),
}
BACKLIGHT_LEVELS = ("25", "50", "100")
GRAPH_WINDOWS = ("2", "10", "30")

BATTERY_FIELDS = ("name", "capacity", "chem", "alarm")
GENERAL_KEYS = ("start", "backlight", "autodim", "powersave", "graph")
CAL_KEYS = ("shunt", "gain", "vgain", "zero_ma", "cellgain")


def all_keys():
    keys = ["active"]
    for i in range(1, NUM_BATTERIES + 1):
        keys += [f"bat{i}.{f}" for f in BATTERY_FIELDS]
    return keys + list(GENERAL_KEYS) + list(CAL_KEYS)


# ---------------- Serial ----------------

def list_ports():
    if serial is None:
        return []
    return [p.device for p in serial.tools.list_ports.comports()]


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


# ---------------- Settings ----------------

def read_config(port, timeout=5):
    """Returns {key: value} as the monitor reports it (all strings)."""
    command(port, "config")
    deadline = time.monotonic() + timeout
    while read_line(port, deadline) != "# begin config":
        pass
    cfg = {}
    while True:
        line = read_line(port, deadline)
        if line == "# end config":
            return cfg
        if "=" in line and not line.startswith("#"):
            key, value = line.split("=", 1)
            cfg[key] = value


def set_value(port, key, value, timeout=3):
    """Sends one 'set'. Returns (True, '') or (False, reason)."""
    command(port, f"set {key}={value}")
    deadline = time.monotonic() + timeout
    while True:
        line = read_line(port, deadline)
        if line.startswith("# ok "):
            return True, ""
        if line.startswith("# err "):
            return False, line[6:]
        # anything else is a status message printed in between


def validate(cfg):
    """Checks a config before sending it; returns a list of problems.
    The same limits as the firmware, which checks again anyway."""
    errors = []

    def number(key, lo, hi, integer=False):
        try:
            v = int(cfg[key]) if integer else float(cfg[key])
        except (KeyError, ValueError):
            errors.append(f"{key}: not a number")
            return None
        if not lo <= v <= hi:
            errors.append(f"{key}: must be {lo} to {hi}")
        return v

    number("active", 1, NUM_BATTERIES, integer=True)
    for i in range(1, NUM_BATTERIES + 1):
        name = cfg.get(f"bat{i}.name", "")
        if not 1 <= len(name) <= 10 or not all(32 <= ord(c) <= 126 for c in name):
            errors.append(f"Battery {i} name: 1-10 plain characters")
        number(f"bat{i}.capacity", 100, 100000, integer=True)
        if cfg.get(f"bat{i}.chem") not in CHEMISTRIES:
            errors.append(f"Battery {i} chemistry: unknown")
        try:
            warn, crit = (float(x) for x in cfg.get(f"bat{i}.alarm", "").split(","))
            if not (8 <= crit < warn <= 15):
                errors.append(f"Battery {i} alarm: 8-15 V, warning above critical")
        except ValueError:
            errors.append(f"Battery {i} alarm: warning,critical in volts")
    number("start", 1, 100, integer=True)
    if cfg.get("backlight") not in BACKLIGHT_LEVELS:
        errors.append("backlight: 25, 50 or 100")
    if cfg.get("autodim") not in ("0", "1"):
        errors.append("autodim: 0 or 1")
    if cfg.get("powersave") not in ("0", "1"):
        errors.append("powersave: 0 or 1")
    if cfg.get("graph") not in GRAPH_WINDOWS:
        errors.append("graph: 2, 10 or 30")
    number("shunt", 0.001, 0.02)
    number("gain", 0.8, 1.2)
    number("vgain", 0.8, 1.2)
    number("zero_ma", -100, 100)
    number("cellgain", 0.8, 1.2)
    return errors


def plan_writes(new, old=None):
    """The 'set' commands to send, in a safe order, as (key, value) pairs.

    Only keys that differ from `old` (the last config read) are sent, so the
    flash isn't rewritten needlessly. Setting a chemistry loads its preset
    thresholds on the monitor, so the alarm is always sent after it. The
    battery in use is sent last: changing it starts a new session, and by
    then that battery's profile is already up to date.
    """
    def changed(key):
        return old is None or _norm(old.get(key, "")) != _norm(new[key])

    writes = []
    for i in range(1, NUM_BATTERIES + 1):
        chem_sent = False
        for field in BATTERY_FIELDS:
            key = f"bat{i}.{field}"
            if changed(key) or (field == "alarm" and chem_sent):
                writes.append((key, new[key]))
                chem_sent = chem_sent or field == "chem"
    for key in GENERAL_KEYS + CAL_KEYS:
        if changed(key):
            writes.append((key, new[key]))
    if changed("active"):
        writes.append(("active", new["active"]))
    return writes


def _norm(v, places=4):
    """'11.9' and '11.90' are the same value; names are compared as text."""
    try:
        return ",".join(f"{float(x):.{places}f}" for x in v.split(","))
    except ValueError:
        return v


def same_numbers(a, b):
    """Compare two configs, numbers to 4 decimals (the monitor rounds)."""
    return all(_norm(a.get(k, "")) == _norm(b.get(k, "")) for k in all_keys())


# ---------------- Readings ----------------

WATCH_RE = re.compile(r"^(-?[\d.]+) V\s+(-?[\d.]+) A\s+(-?[\d.]+) W\s+\((\d+) readings\)$")
CELL_RE = re.compile(r"^monitor cell (-?[\d.]+) V smoothed, (-?[\d.]+) %, state (\d)")
ALARM_RE = re.compile(r"^alarm level (\d)(?: \(forced\))?, filtered (-?[\d.]+|nan) V")
CELL_STATES = ("on USB", "ok", "low", "flat")


def parse_watch(line):
    """A 'watch' line as {'v', 'a', 'w', 'n'}; 'no readings' as {}; else None."""
    if line == "no readings":
        return {}
    m = WATCH_RE.match(line)
    if not m:
        return None
    return {"v": float(m.group(1)), "a": float(m.group(2)), "w": float(m.group(3)),
            "n": int(m.group(4))}


def drain(port, seconds):
    """Every line that arrives within `seconds`."""
    lines, deadline = [], time.monotonic() + seconds
    while time.monotonic() < deadline:
        raw = port.readline()
        if raw:
            lines.append(raw.decode("ascii", errors="replace").rstrip("\r\n"))
    return lines


def start_watch(port):
    """Turns the monitor's 1 s readings on. 'watch' only toggles, so look
    first: if lines are already coming, leave it. Returns True when on."""
    if any(parse_watch(l) is not None for l in drain(port, 1.3)):
        return True
    command(port, "watch")
    return any(parse_watch(l) is not None for l in drain(port, 1.6))


def _wait_for(port, pattern, timeout):
    deadline = time.monotonic() + timeout
    while True:
        m = pattern.match(read_line(port, deadline))
        if m:
            return m


STATS_USED_RE = re.compile(r"^\s*used\s+(-?[\d.]+) mAh\s+(-?[\d.]+) Wh")
STATS_SESSION_RE = re.compile(r"^session (\S+) \(uptime (\S+),")
STATS_SOC_RE = re.compile(r"^\s*SoC\s+(-?[\d.]+) % \(started (\d+) % of (.*), (\d+) mAh\), (\S+) left")


def read_status(port, timeout=3):
    """Session totals, monitor cell and alarm, as one dict."""
    out = {}
    command(port, "stats")
    deadline = time.monotonic() + timeout
    while "soc" not in out:
        line = read_line(port, deadline)
        m = STATS_SESSION_RE.match(line)
        if m:
            out["elapsed"], out["uptime"] = m.group(1), m.group(2)
        m = STATS_USED_RE.match(line)
        if m:
            out["mah"], out["wh"] = float(m.group(1)), float(m.group(2))
        m = STATS_SOC_RE.match(line)
        if m:
            out.update(soc=float(m.group(1)), battery=m.group(3),
                       capacity=int(m.group(4)), left=m.group(5))
    command(port, "cell")
    m = _wait_for(port, CELL_RE, timeout)
    out.update(cell_v=float(m.group(1)), cell_pct=float(m.group(2)), cell_state=int(m.group(3)))
    command(port, "alarm")
    m = _wait_for(port, ALARM_RE, timeout)
    out.update(alarm=int(m.group(1)), filtered_v=float(m.group(2)))
    return out


# ---------------- Calibration ----------------

ZERO_RE = re.compile(r"^zero saved: ([-+]?[\d.]+) mA$")
# Replies to calA/calV/calCell: success, or the reason it was refused.
CAL_OK_RE = re.compile(r"^(cal: .*|cell gain [\d.]+ saved)$")
CAL_REFUSED = ("no readings", "use at least", "needs a cell", "out of range")


def zero(port, timeout=10):
    """Zeroes the current with no load connected; returns the offset in mA."""
    command(port, "zero")
    return float(_wait_for(port, ZERO_RE, timeout).group(1))


def calibrate(port, what, meter, timeout=3):
    """what: 'A', 'V' or 'cell'. Scales the gain so the monitor's last 1 s
    average matches `meter`. Returns (True, reply) or (False, reason)."""
    cmd = {"A": "calA", "V": "calV", "cell": "calCell"}[what]
    command(port, f"{cmd} {meter}")
    deadline = time.monotonic() + timeout
    while True:
        line = read_line(port, deadline)
        if CAL_OK_RE.match(line):
            return True, line
        if line.startswith(CAL_REFUSED):
            return False, line


# ---------------- Logs ----------------

class MonitorError(RuntimeError):
    """The monitor answered, but said no."""


LIST_RE = re.compile(r"^\s*(\d+)\s+(s\d+\.csv)\s+(\d+)(\s+current)?\s*$")
BEGIN_RE = re.compile(r"^# begin (s\d+\.csv) (\d+) bytes$")
END_RE = re.compile(r"^# end (s\d+\.csv) (\d+) bytes (\d+) lines$")
CSV_HEADER = "t_s,V,A,W,mAh,alarm"
# t_s, then V, A, W (all empty when there were no readings), mAh, alarm.
ROW_RE = re.compile(r"^\d+,(-?[\d.]+,-?[\d.]+,-?[\d.]+|,,),-?[\d.]+,\d$")


def list_sessions(port, timeout=5):
    """Returns ([(id, file name, bytes)], id of the current session or None)."""
    command(port, "list")
    deadline = time.monotonic() + timeout
    sessions, current = [], None
    while True:
        line = read_line(port, deadline)
        if line == "# end list":
            return sessions, current
        if line.startswith("# no log"):
            raise MonitorError("the monitor has no log file system")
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
            raise MonitorError(line.lstrip("# "))
        if line.startswith("# busy"):
            raise MonitorError("the monitor is busy with another dump")
        if BEGIN_RE.match(line):
            break
    lines = []
    while True:
        line = read_line(port, deadline)
        m = END_RE.match(line)
        if m:
            sent_bytes, sent_lines = int(m.group(2)), int(m.group(3))
            break
        if line == CSV_HEADER or ROW_RE.match(line):
            lines.append(line)
        # anything else is a status message printed between lines
    got = sum(len(l) + 1 for l in lines)
    if len(lines) != sent_lines or got != sent_bytes:
        raise MonitorError(f"incomplete: got {len(lines)} lines / {got} bytes, "
                           f"sent {sent_lines} / {sent_bytes}")
    return "\n".join(lines) + "\n"


def clear_old(port, timeout=5):
    """Deletes every session except the current one; returns the reply."""
    command(port, "clear")
    deadline = time.monotonic() + timeout
    while True:
        line = read_line(port, deadline)
        if line.startswith("# cleared"):
            return line.lstrip("# ")
        if line.startswith(("# busy", "# no log")):
            raise MonitorError(line.lstrip("# "))
