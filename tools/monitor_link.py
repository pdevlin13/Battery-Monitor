"""Talking to the battery monitor over USB serial: shared by download.py and
config_gui.py.

The port is opened with DTR and RTS held off, so the board is not reset and
a session in progress carries on counting.

Settings use the monitor's key=value protocol (src/config_kv.h):
'config' lists every key between "# begin config" and "# end config", and
'set key=value' changes one, answering "# ok ..." or "# err key: why".
"""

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
GENERAL_KEYS = ("start", "backlight", "autodim", "graph")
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
