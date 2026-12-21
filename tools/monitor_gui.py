#!/usr/bin/env python3
"""Battery monitor desktop app: live readings, settings, calibration, logs.

    python tools/monitor_gui.py

One window for everything done over USB:

  Live         volts, amps and watts every second; session totals, charge
               left, the alarm and the monitor's own cell
  Settings     the four battery profiles, display options and stored
               calibration; read, write, save to and load from a file
  Calibration  zero, voltage, current and monitor cell, step by step
               against a multimeter
  Logs         list the sessions on the monitor, download them as CSV,
               graph them, delete old ones
  Console      type any serial command (see `help`)

The port is opened with DTR and RTS held off, so connecting doesn't reset
the monitor and a session in progress carries on counting. While the app is
connected no other program can use the port: Disconnect first.

Needs pyserial (and matplotlib for graphs):  pip install pyserial matplotlib
"""

import json
import os
import queue
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, scrolledtext, ttk
from tkinter import font as tkfont

import download
import monitor_link as link
import plot

FILE_FORMAT = "battery-monitor-config"
CHEM_NAMES = [v[0] for v in link.CHEMISTRIES.values()]
CHEM_TOKENS = list(link.CHEMISTRIES)
DEFAULT_LOGS = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "logs")
POLL_MS = 5000          # session totals, cell and alarm, while Live or Calibration shows
BIG = ("Segoe UI", 34, "bold")
MID = ("Segoe UI", 13)
GREY = "#666"
ALARM_TEXT = {0: ("None", "#2e7d32"), 1: ("Warning", "#e08e00"), 2: ("Critical", "#d0021b")}


# ---------------- Serial connection ----------------

class TapPort:
    """Wraps the serial port so every line in or out is also shown."""

    def __init__(self, port, heard):
        self._port = port
        self._heard = heard

    def readline(self):
        raw = self._port.readline()
        if raw:
            self._heard(raw.decode("ascii", errors="replace").rstrip("\r\n"))
        return raw

    def write(self, data):
        self._heard("> " + data.decode("ascii", errors="replace").strip())
        return self._port.write(data)

    def __getattr__(self, name):
        return getattr(self._port, name)


class Connection:
    """The port, used only by one worker thread. Jobs are functions of the
    port, run in order; their results come back on the Tk thread. Between
    jobs the worker reads whatever the monitor sends (the 1 s readings)."""

    def __init__(self, on_line, on_lost, threaded=True):
        self.on_line = on_line
        self.on_lost = on_lost
        self.threaded = threaded
        self.port = None
        self.jobs = queue.Queue()
        self.events = queue.Queue()   # callables for the Tk thread
        self.thread = None

    @property
    def connected(self):
        return self.port is not None

    def post(self, fn):
        """Run fn on the Tk thread (safe from the worker)."""
        if self.threaded:
            self.events.put(fn)
        else:
            fn()

    def _heard(self, line):
        self.post(lambda: self.on_line(line))

    def connect(self, name):
        self.port = TapPort(link.open_port(name), self._heard)
        if self.threaded:
            self.thread = threading.Thread(target=self._run, daemon=True)
            self.thread.start()

    def submit(self, job, done, fail):
        if self.threaded:
            self.jobs.put((job, done, fail))
        else:
            self._do(job, done, fail)

    def disconnect(self, last=None):
        """Runs `last` (if any) then closes the port."""
        if not self.connected:
            return
        if self.threaded:
            self.jobs.put(("close", last))
            self.thread.join(timeout=3)
        else:
            self._close(last)

    def _close(self, last):
        port, self.port = self.port, None
        try:
            if last:
                last(port)
        except Exception:
            pass   # closing anyway
        try:
            port.close()
        except Exception:
            pass

    def _do(self, job, done, fail):
        try:
            result = job(self.port)
        except (TimeoutError, link.MonitorError, ValueError) as e:
            self.post(lambda: fail(e))
            return True
        except Exception as e:   # serial errors: the cable came out
            self.post(lambda: fail(e))
            self._lost(e)
            return False
        self.post(lambda: done(result))
        return True

    def _lost(self, e):
        port, self.port = self.port, None
        try:
            port.close()
        except Exception:
            pass
        self.post(lambda: self.on_lost(e))

    def _run(self):
        while self.port is not None:
            try:
                item = self.jobs.get(timeout=0.05)
            except queue.Empty:
                try:
                    if self.port.in_waiting:
                        self.port.readline()
                except Exception as e:
                    self._lost(e)
                    return
                continue
            if item[0] == "close":
                self._close(item[1])
                return
            if not self._do(*item):
                return


# ---------------- App ----------------

class App:
    def __init__(self, root, threaded=True):
        self.root = root
        self.conn = Connection(self.heard, self.lost, threaded)
        self.cfg = None          # config as last read from the monitor
        self.reading = {}        # last 1 s average
        self.state = {}          # last session/cell/alarm poll
        self.watching = False    # we turned the 1 s readings on
        self.pending = 0
        root.title("Battery monitor")
        # List rows tall enough for the font at any display scaling.
        line = tkfont.nametofont("TkDefaultFont").metrics("linespace")
        ttk.Style(root).configure("Treeview", rowheight=line + 6)

        top = ttk.Frame(root)
        top.pack(fill="x", padx=8, pady=(8, 4))
        ttk.Label(top, text="Port").pack(side="left")
        self.port = tk.StringVar()
        self.ports = ttk.Combobox(top, textvariable=self.port, width=12)
        self.ports.pack(side="left", padx=4)
        ttk.Button(top, text="Refresh", command=self.refresh_ports).pack(side="left")
        self.connect_btn = ttk.Button(top, text="Connect", command=self.toggle_connect)
        self.connect_btn.pack(side="left", padx=8)
        self.link_text = tk.StringVar(value="Not connected")
        ttk.Label(top, textvariable=self.link_text, foreground=GREY).pack(side="left")

        # Packed before the tabs, so a short window squeezes the tabs, not this.
        self.status = tk.StringVar(value="Choose the monitor's port and press Connect.")
        ttk.Label(root, textvariable=self.status, foreground="#333").pack(
            side="bottom", fill="x", padx=10, pady=(0, 8))
        self.tabs = ttk.Notebook(root)
        self.tabs.pack(fill="both", expand=True, padx=8, pady=4)
        self.live = LiveTab(self)
        self.settings = SettingsTab(self)
        self.cal = CalTab(self)
        self.logs = LogsTab(self)
        self.graph = GraphTab(self)
        self.console = ConsoleTab(self)


        self.refresh_ports()
        if threaded:
            root.after(50, self.pump)
            root.after(POLL_MS, self.poll)
        root.protocol("WM_DELETE_WINDOW", self.close)

    # ---- plumbing ----
    def pump(self):
        for _ in range(500):
            try:
                fn = self.conn.events.get_nowait()
            except queue.Empty:
                break
            fn()
        self.root.after(50, self.pump)

    def run(self, job, done=None, fail=None, busy=None):
        """Runs job(port) on the worker; done(result) or fail(error) after."""
        if not self.conn.connected:
            messagebox.showerror("Not connected", "Connect to the monitor first.")
            return False
        self.pending += 1
        if busy:
            self.status.set(busy)

        def finish(fn, arg):
            self.pending -= 1
            if fn:
                fn(arg)
        self.conn.submit(job, lambda r: finish(done, r),
                         lambda e: finish(fail or self.failed, e))
        return True

    def failed(self, e):
        self.status.set(f"Failed: {e}")
        messagebox.showerror("Monitor", f"{e}" if str(e) else type(e).__name__)

    # ---- connection ----
    def refresh_ports(self):
        ports = link.list_ports()
        self.ports["values"] = ports
        if ports and self.port.get() not in ports:
            self.port.set(ports[0])

    def toggle_connect(self):
        if self.conn.connected:
            self.disconnect()
        else:
            self.connect()

    def connect(self):
        if link.serial is None:
            messagebox.showerror("pyserial missing", "Install it with:  pip install pyserial")
            return
        if not self.port.get():
            messagebox.showerror("No port", "Choose the monitor's serial port (e.g. COM6).")
            return
        try:
            self.conn.connect(self.port.get())
        except Exception as e:   # serial.SerialException and OS errors
            hint = ("Is the monitor plugged in? Press Refresh to list the ports."
                    if "FileNotFound" in str(e) else
                    "Is another program (a serial terminal, PlatformIO monitor or upload) "
                    "using it?")
            messagebox.showerror("Can't open port", f"{e}\n\n{hint}")
            return
        self.connect_btn.config(text="Disconnect")
        self.link_text.set(f"Connected on {self.port.get()}")
        self.run(link.start_watch, self.watch_started, busy="Connecting...")
        self.run(link.read_config, self.config_read)
        self.run(link.list_sessions, self.logs.listed, self.logs.list_failed)
        self.run(link.read_status, self.status_read, lambda e: None)

    def watch_started(self, on):
        self.watching = on
        self.status.set("Connected." if on else
                        "Connected, but no 1 s readings are arriving. Try Disconnect and "
                        "Connect again.")

    def disconnect(self):
        watching = self.watching

        def last(port):
            if watching:
                link.command(port, "watch")   # leave it as we found it
        self.conn.disconnect(last)
        self.disconnected("Disconnected.")

    def disconnected(self, message):
        self.watching = False
        self.pending = 0
        self.reading = {}
        self.connect_btn.config(text="Connect")
        self.link_text.set("Not connected")
        self.status.set(message)
        self.live.show()
        self.cal.show()

    def lost(self, e):
        self.disconnected(f"Connection lost ({e}). Check the USB cable, then Connect.")

    def close(self):
        if self.conn.connected:
            self.disconnect()
        self.root.destroy()

    # ---- data from the monitor ----
    def heard(self, line):
        self.console.add(line)
        r = link.parse_watch(line)
        if r is not None:
            self.reading = r
            self.live.show()
            self.cal.show()

    def poll(self):
        tab = self.tabs.index(self.tabs.select()) if self.tabs.tabs() else 0
        if self.conn.connected and self.pending == 0 and tab in (0, 2):
            self.run(link.read_status, self.status_read, lambda e: None)
        self.root.after(POLL_MS, self.poll)

    def status_read(self, state):
        self.state = state
        self.live.show()
        self.cal.show()

    def config_read(self, cfg):
        """A fresh config from the monitor: the form, if it has nothing
        unsaved, and the calibration and graph defaults."""
        self.cfg = cfg
        self.settings.monitor_config(cfg)
        self.cal.show()
        self.graph.config_read(cfg)
        if self.status.get() in ("Connecting...", ""):
            self.status.set("Connected.")


# ---------------- Live ----------------

class LiveTab:
    def __init__(self, app):
        self.app = app
        f = ttk.Frame(app.tabs, padding=12)
        app.tabs.add(f, text="Live")
        big = ttk.Frame(f)
        big.pack(fill="x")
        self.v = tk.StringVar()
        self.a = tk.StringVar()
        self.w = tk.StringVar()
        for col, (var, unit, colour) in enumerate(
                [(self.v, "V", "#222"), (self.a, "A", "#0077aa"), (self.w, "W", "#b8860b")]):
            box = ttk.Frame(big)
            box.grid(row=0, column=col, padx=(0, 36), sticky="w")
            tk.Label(box, textvariable=var, font=BIG, fg=colour).pack(side="left")
            tk.Label(box, text=unit, font=MID, fg=colour).pack(side="left", anchor="s", pady=8)
        self.rate = tk.StringVar()
        ttk.Label(f, textvariable=self.rate, foreground=GREY).pack(anchor="w", pady=(0, 10))

        row = ttk.Frame(f)
        row.pack(fill="x")
        self.fields = {}

        def group(title, items, col):
            box = ttk.LabelFrame(row, text=title, padding=8)
            box.grid(row=0, column=col, sticky="nsew", padx=(0, 10))
            for r, (key, label) in enumerate(items):
                ttk.Label(box, text=label).grid(row=r, column=0, sticky="w", padx=(0, 12))
                var = tk.StringVar(value="-")
                lab = tk.Label(box, textvariable=var, font=MID)
                lab.grid(row=r, column=1, sticky="w")
                self.fields[key] = (var, lab)
        group("Session", [("battery", "Battery"), ("used", "Used"), ("soc", "Charge left"),
                          ("left", "Time left"), ("elapsed", "Session time"),
                          ("uptime", "Since power-up")], 0)
        group("Alarm", [("alarm", "Level"), ("filtered", "10 s average")], 1)
        group("Monitor cell", [("cell", "Voltage"), ("cellpct", "Charge"),
                               ("cellstate", "State")], 2)
        ttk.Label(f, text="Session figures, the alarm and the cell update every 5 s.",
                  foreground=GREY).pack(anchor="w", pady=(10, 0))
        self.show()

    def set(self, key, text, colour=None):
        var, lab = self.fields[key]
        var.set(text)
        lab.config(fg=colour or "#222")

    def show(self):
        r, s = self.app.reading, self.app.state
        if r:
            self.v.set(f"{r['v']:.2f}")
            self.a.set(f"{r['a']:.2f}" if abs(r["a"]) < 9.995 else f"{r['a']:.1f}")
            self.w.set(f"{r['w']:.1f}")
            self.rate.set(f"1 s average of {r['n']} readings")
        else:
            for var in (self.v, self.a, self.w):
                var.set("--")
            self.rate.set("No readings" if self.app.conn.connected else "Not connected")
        if not s:
            return
        self.set("battery", f"{s['battery']}, {s['capacity']} mAh")
        self.set("used", f"{s['mah']:.0f} mAh   {s['wh']:.2f} Wh")
        self.set("soc", f"{s['soc']:.0f} %")
        self.set("left", s["left"])
        self.set("elapsed", s["elapsed"])
        self.set("uptime", s["uptime"])
        text, colour = ALARM_TEXT.get(s["alarm"], ("?", None))
        self.set("alarm", text, colour)
        self.set("filtered", f"{s['filtered_v']:.2f} V")
        state = s["cell_state"]
        self.set("cell", f"{s['cell_v']:.2f} V")
        self.set("cellpct", f"{s['cell_pct']:.0f} %")
        self.set("cellstate", link.CELL_STATES[state] if state < len(link.CELL_STATES) else "?",
                 "#d0021b" if state >= 2 else None)


# ---------------- Settings ----------------

class BatteryRow:
    def __init__(self, parent, row, index, active_var, on_chem):
        self.index = index
        self.name = tk.StringVar()
        self.capacity = tk.StringVar()
        self.chem = tk.StringVar()
        self.warn = tk.StringVar()
        self.crit = tk.StringVar()
        ttk.Radiobutton(parent, variable=active_var, value=str(index)).grid(row=row, column=0)
        ttk.Label(parent, text=f"Bat {index}").grid(row=row, column=1, sticky="w", padx=(0, 6))
        ttk.Entry(parent, textvariable=self.name, width=13).grid(row=row, column=2, padx=2, pady=2)
        ttk.Entry(parent, textvariable=self.capacity, width=8).grid(row=row, column=3, padx=2)
        box = ttk.Combobox(parent, textvariable=self.chem, values=CHEM_NAMES, width=11,
                           state="readonly")
        box.grid(row=row, column=4, padx=2)
        box.bind("<<ComboboxSelected>>", lambda e: on_chem(self))
        ttk.Entry(parent, textvariable=self.warn, width=6).grid(row=row, column=5, padx=2)
        ttk.Entry(parent, textvariable=self.crit, width=6).grid(row=row, column=6, padx=2)

    def load(self, cfg):
        i = self.index
        self.name.set(cfg.get(f"bat{i}.name", ""))
        self.capacity.set(cfg.get(f"bat{i}.capacity", ""))
        token = cfg.get(f"bat{i}.chem", "lifepo4")
        self.chem.set(link.CHEMISTRIES.get(token, link.CHEMISTRIES["lifepo4"])[0])
        warn, _, crit = cfg.get(f"bat{i}.alarm", ",").partition(",")
        self.warn.set(_fmt_volts(warn))
        self.crit.set(_fmt_volts(crit))

    def store(self, cfg):
        i = self.index
        cfg[f"bat{i}.name"] = self.name.get().strip()
        cfg[f"bat{i}.capacity"] = self.capacity.get().strip()
        cfg[f"bat{i}.chem"] = CHEM_TOKENS[CHEM_NAMES.index(self.chem.get())] \
            if self.chem.get() in CHEM_NAMES else ""
        cfg[f"bat{i}.alarm"] = f"{self.warn.get().strip()},{self.crit.get().strip()}"


def _fmt_volts(v):
    try:
        return f"{float(v):.2f}"
    except ValueError:
        return v


class SettingsTab:
    def __init__(self, app):
        self.app = app
        self.shown = None     # config the form was last filled from
        f = ttk.Frame(app.tabs, padding=8)
        app.tabs.add(f, text="Settings")
        pad = {"padx": 4, "pady": 4}

        buttons = ttk.Frame(f)
        buttons.grid(row=0, column=0, sticky="ew", **pad)
        ttk.Button(buttons, text="Read from monitor", command=self.read).pack(side="left")
        ttk.Button(buttons, text="Write to monitor", command=self.write).pack(side="left", padx=4)
        ttk.Button(buttons, text="Load from file...", command=self.load_file).pack(side="right")
        ttk.Button(buttons, text="Save to file...", command=self.save_file).pack(side="right",
                                                                                padx=4)

        bats = ttk.LabelFrame(f, text="Batteries (the selected one is in use)")
        bats.grid(row=1, column=0, sticky="ew", **pad)
        for col, text in enumerate(["In use", "", "Name", "Capacity mAh", "Chemistry",
                                    "Warning V", "Critical V"]):
            ttk.Label(bats, text=text).grid(row=0, column=col, padx=2, sticky="w")
        self.active = tk.StringVar(value="1")
        self.rows = [BatteryRow(bats, i, i, self.active, self.chem_changed)
                     for i in range(1, link.NUM_BATTERIES + 1)]
        ttk.Label(bats, text="Choosing a chemistry fills in its usual alarm voltages; "
                             "adjust them after if you want.",
                  foreground=GREY).grid(row=6, column=0, columnspan=7, sticky="w", pady=(4, 2))

        gen = ttk.LabelFrame(f, text="Display and session")
        gen.grid(row=2, column=0, sticky="ew", **pad)
        self.start = tk.StringVar()
        self.backlight = tk.StringVar()
        self.autodim = tk.BooleanVar()
        self.powersave = tk.BooleanVar()
        self.graph = tk.StringVar()
        ttk.Label(gen, text="Start charge %").grid(row=0, column=0, sticky="w")
        ttk.Spinbox(gen, from_=1, to=100, increment=10, textvariable=self.start,
                    width=5).grid(row=0, column=1, padx=4, pady=2)
        ttk.Label(gen, text="Backlight %").grid(row=0, column=2, sticky="w", padx=(12, 0))
        ttk.Combobox(gen, textvariable=self.backlight, values=link.BACKLIGHT_LEVELS, width=5,
                     state="readonly").grid(row=0, column=3, padx=4)
        ttk.Label(gen, text="Graph window, min").grid(row=0, column=4, sticky="w", padx=(12, 0))
        ttk.Combobox(gen, textvariable=self.graph, values=link.GRAPH_WINDOWS, width=4,
                     state="readonly").grid(row=0, column=5, padx=4)
        ttk.Checkbutton(gen, text="Auto-dim after 60 s", variable=self.autodim).grid(
            row=0, column=6, padx=(12, 0))
        ttk.Checkbutton(gen, text="Power save (sleep after 30 min with no battery)",
                        variable=self.powersave).grid(row=1, column=0, columnspan=7, sticky="w",
                                                      pady=(2, 4))

        cal = ttk.LabelFrame(f, text="Stored calibration (use the Calibration tab to measure "
                                     "it; type values here only to restore them)")
        cal.grid(row=3, column=0, sticky="ew", **pad)
        self.cal = {}
        labels = [("shunt", "Shunt ohm"), ("gain", "Current gain"), ("vgain", "Voltage gain"),
                  ("zero_ma", "Zero mA"), ("cellgain", "Cell gain")]
        for col, (key, text) in enumerate(labels):
            self.cal[key] = tk.StringVar()
            ttk.Label(cal, text=text).grid(row=0, column=col, padx=4, sticky="w")
            ttk.Entry(cal, textvariable=self.cal[key], width=10).grid(row=1, column=col, padx=4,
                                                                     pady=(0, 4))

    # ---- form <-> config ----
    def chem_changed(self, row):
        token = CHEM_TOKENS[CHEM_NAMES.index(row.chem.get())]
        _, warn, crit = link.CHEMISTRIES[token]
        row.warn.set(f"{warn:.2f}")
        row.crit.set(f"{crit:.2f}")

    def load_form(self, cfg):
        self.active.set(cfg.get("active", "1"))
        for row in self.rows:
            row.load(cfg)
        self.start.set(cfg.get("start", ""))
        self.backlight.set(cfg.get("backlight", ""))
        self.autodim.set(cfg.get("autodim") == "1")
        self.powersave.set(cfg.get("powersave", "1") == "1")
        self.graph.set(cfg.get("graph", ""))
        for key, var in self.cal.items():
            var.set(cfg.get(key, ""))
        self.shown = self.form_config()

    def form_config(self):
        cfg = {"active": self.active.get()}
        for row in self.rows:
            row.store(cfg)
        cfg["start"] = self.start.get().strip()
        cfg["backlight"] = self.backlight.get()
        cfg["autodim"] = "1" if self.autodim.get() else "0"
        cfg["powersave"] = "1" if self.powersave.get() else "0"
        cfg["graph"] = self.graph.get()
        for key, var in self.cal.items():
            cfg[key] = var.get().strip()
        return cfg

    def edited(self):
        return self.shown is not None and self.form_config() != self.shown

    def monitor_config(self, cfg):
        """Called with every config read. Unsaved edits are kept, but the
        calibration always follows the monitor, so a later Write can't put
        back the values from before a calibration."""
        if self.edited():
            for key, var in self.cal.items():
                var.set(cfg.get(key, ""))
            self.shown.update({k: cfg.get(k, "") for k in self.cal})
        else:
            self.load_form(cfg)

    # ---- monitor ----
    def read(self):
        def done(cfg):
            self.load_form(cfg)
            self.app.config_read(cfg)
            bat = cfg.get(f"bat{cfg.get('active', '1')}.name", "")
            self.app.status.set(f"Settings read: battery in use is {bat}.")
        self.app.run(link.read_config, done, busy="Reading settings...")

    def write(self):
        cfg = self.form_config()
        problems = link.validate(cfg)
        if problems:
            messagebox.showerror("Please check", "\n".join(problems))
            return

        def plan(port):
            # Compare with what the monitor has now (its menu may have been
            # used since the last read), and send only the differences.
            current = link.read_config(port)
            return current, link.plan_writes(cfg, current)

        def planned(result):
            current, writes = result
            if not writes:
                self.app.config_read(current)
                self.app.status.set("The monitor already has these settings.")
                return
            if any(k == "active" for k, _ in writes):
                name = cfg[f"bat{cfg['active']}.name"]
                if not messagebox.askyesno(
                        "Change battery?",
                        f"Changing the battery in use to {name} starts a new session on the "
                        "monitor. The current session is kept in its log.\n\nContinue?"):
                    self.app.status.set("Not written.")
                    return

            def apply(port):
                failed = []
                for key, value in writes:
                    ok, why = link.set_value(port, key, value)
                    if not ok:
                        failed.append(why)
                return failed, link.read_config(port)
            self.app.run(apply, lambda r: self.written(cfg, writes, *r), busy="Writing...")
        self.app.run(plan, planned, busy="Writing...")

    def written(self, cfg, writes, failed, check):
        self.load_form(check)   # show values as the monitor stores them
        self.app.config_read(check)
        if failed:
            messagebox.showerror("Some settings were refused", "\n".join(failed))
            self.app.status.set("Partly written: the form now shows what the monitor has.")
        elif link.same_numbers(cfg, check):
            self.app.status.set(f"Written {len(writes)} setting(s) and checked.")
        else:
            self.app.status.set("Written; the monitor adjusted some values (shown).")

    # ---- files ----
    def save_file(self):
        cfg = self.form_config()
        problems = link.validate(cfg)
        if problems and not messagebox.askyesno(
                "Save anyway?", "These need fixing before writing:\n\n" + "\n".join(problems) +
                "\n\nSave the file anyway?"):
            return
        path = filedialog.asksaveasfilename(defaultextension=".json",
                                            filetypes=[("Monitor config", "*.json")])
        if not path:
            return
        with open(path, "w") as f:
            json.dump({"format": FILE_FORMAT, "version": 1, "settings": cfg}, f, indent=2)
        self.app.status.set(f"Saved {path}")

    def load_file(self):
        path = filedialog.askopenfilename(filetypes=[("Monitor config", "*.json")])
        if not path:
            return
        try:
            with open(path) as f:
                data = json.load(f)
            if data.get("format") != FILE_FORMAT:
                raise ValueError("not a battery monitor config file")
            cfg = {k: str(v) for k, v in data["settings"].items()}
        except (OSError, ValueError, KeyError, AttributeError) as e:
            messagebox.showerror("Can't load", str(e))
            return
        self.load_form(cfg)
        # Unsaved until written: a config read from the monitor mustn't replace it.
        self.shown = {k: (self.app.cfg or {}).get(k, "") for k in cfg}
        self.app.status.set(f"Loaded {path}. Press Write to send it to the monitor.")


# ---------------- Calibration ----------------

class CalTab:
    def __init__(self, app):
        self.app = app
        f = ttk.Frame(app.tabs, padding=10)
        app.tabs.add(f, text="Calibration")

        head = ttk.Frame(f)
        head.pack(fill="x")
        live = ttk.LabelFrame(head, text="The monitor reads now", padding=8)
        live.pack(side="left", fill="y")
        self.live_v = tk.StringVar()
        self.live_a = tk.StringVar()
        self.live_cell = tk.StringVar()
        for r, (label, var) in enumerate([("Voltage (1 s average)", self.live_v),
                                          ("Current (1 s average)", self.live_a),
                                          ("Monitor cell (every 5 s)", self.live_cell)]):
            ttk.Label(live, text=label).grid(row=r, column=0, sticky="w", padx=(0, 12))
            tk.Label(live, textvariable=var, font=MID).grid(row=r, column=1, sticky="e")
        stored = ttk.LabelFrame(head, text="Stored on the monitor", padding=8)
        stored.pack(side="left", fill="y", padx=10)
        self.stored = {}
        for r, (key, label) in enumerate([("zero_ma", "Zero offset"), ("vgain", "Voltage gain"),
                                          ("gain", "Current gain"), ("cellgain", "Cell gain"),
                                          ("shunt", "Shunt")]):
            ttk.Label(stored, text=label).grid(row=r, column=0, sticky="w", padx=(0, 12))
            var = tk.StringVar(value="-")
            ttk.Label(stored, textvariable=var).grid(row=r, column=1, sticky="e")
            self.stored[key] = var

        ttk.Label(f, text="Do the steps in order with a multimeter. Each result is saved on the "
                          "monitor straight away. Let readings settle for a few seconds first.",
                  foreground=GREY, wraplength=640).pack(anchor="w", pady=(10, 4))

        self.meter = {}
        self.result = {}

        def step(n, title, how, key=None, unit=None, button="Calibrate"):
            box = ttk.LabelFrame(f, text=f"{n}. {title}", padding=6)
            box.pack(fill="x", pady=3)
            ttk.Label(box, text=how, wraplength=440, justify="left").grid(
                row=0, column=0, rowspan=2, sticky="w")
            col = 1
            if key:
                ttk.Label(box, text=f"Meter reads ({unit})").grid(row=0, column=col, padx=(12, 4))
                var = tk.StringVar()
                ttk.Entry(box, textvariable=var, width=9).grid(row=1, column=col, padx=(12, 4))
                self.meter[key] = var
                col += 1
            ttk.Button(box, text=button, command=lambda: self.calibrate(key)).grid(
                row=0, column=col, rowspan=2, padx=6)
            res = tk.StringVar()
            ttk.Label(box, textvariable=res, foreground="#2e7d32", wraplength=160).grid(
                row=0, column=col + 1, rowspan=2, sticky="w")
            self.result[key] = res
            box.columnconfigure(0, weight=1)

        step(1, "Zero", "Unplug the load completely (nothing on the radio Powerpole), "
                        "with the battery or supply still connected.", button="Zero now")
        step(2, "Voltage", "Supply at about 13 V. Measure across the radio-side Powerpole.",
             "V", "V")
        step(3, "Current", "A steady load of 1 to 5 A (5 A is best), meter in series. On a "
                           "radio use a carrier (CW, FM), not speech.", "A", "A")
        step(4, "Monitor cell", "Measure across the monitor's own cell (its JST socket).",
             "cell", "V")
        self.show()

    def show(self):
        r, s, cfg = self.app.reading, self.app.state, self.app.cfg
        self.live_v.set(f"{r['v']:.3f} V" if r else "--")
        self.live_a.set(f"{r['a']:.4f} A" if r else "--")
        self.live_cell.set(f"{s['cell_v']:.3f} V" if s else "--")
        if cfg:
            fmt = {"zero_ma": "{} mA", "vgain": "{}", "gain": "{}", "cellgain": "{}",
                   "shunt": "{} ohm"}
            for key, var in self.stored.items():
                var.set(fmt[key].format(cfg.get(key, "?")))

    def calibrate(self, what):
        if what is None:
            return self.zero()
        try:
            meter = float(self.meter[what].get().replace(",", "."))
        except ValueError:
            messagebox.showerror("Meter reading", "Type the meter's reading as a number.")
            return
        r, s = self.app.reading, self.app.state
        shown = {"V": r.get("v"), "A": r.get("a"), "cell": s.get("cell_v") if s else None}[what]
        limits = {"V": (5, 16, "at least 5 V"), "A": (0.2, 16, "at least 0.2 A (1-5 A is best)"),
                  "cell": (2.5, 4.5, "a cell voltage, 2.5-4.5 V")}[what]
        if not limits[0] <= meter <= limits[1]:
            messagebox.showerror("Meter reading", f"Use {limits[2]}.")
            return
        if shown:
            change = meter / shown - 1
            if abs(change) > 0.05 and not messagebox.askyesno(
                    "Large change",
                    f"The monitor reads {shown:.3f} and the meter {meter:.3f}, a "
                    f"{change * 100:+.1f} % change. Usual corrections are under 5 %.\n\n"
                    "Is the meter on the right range, and the reading steady?\n\nCalibrate "
                    "anyway?"):
                return

        def done(result):
            ok, reply = result
            if ok:
                self.result[what].set("Saved")
                self.app.status.set(f"Calibrated: {reply}")
                self.reread()
            else:
                self.result[what].set("")
                messagebox.showerror("Not calibrated", reply)
        self.result[what].set("")
        self.app.run(lambda p: link.calibrate(p, what, meter), done, busy="Calibrating...")

    def zero(self):
        if not messagebox.askokcancel(
                "Zero the current",
                "Is the load unplugged, so no current flows through the monitor?"):
            return

        def done(ma):
            self.result[None].set(f"{ma:+.2f} mA")
            self.app.status.set(f"Zero saved: {ma:+.2f} mA." + (
                "" if abs(ma) < 10 else "  That's large: check nothing is connected, and "
                "that VBS is wired to the shunt pad (wiring step 2)."))
            self.reread()
        self.result[None].set("")
        self.app.run(link.zero, done, busy="Zeroing (about 3 s)...")

    def reread(self):
        self.app.run(link.read_config, self.app.config_read)


# ---------------- Logs ----------------

class LogsTab:
    def __init__(self, app):
        self.app = app
        self.sessions, self.current = [], None
        f = ttk.Frame(app.tabs, padding=8)
        app.tabs.add(f, text="Logs")

        row = ttk.Frame(f)
        row.pack(fill="x", pady=(0, 6))
        ttk.Label(row, text="Save to folder").pack(side="left")
        self.folder = tk.StringVar(value=DEFAULT_LOGS)
        ttk.Entry(row, textvariable=self.folder, width=50).pack(side="left", padx=4, fill="x",
                                                                expand=True)
        ttk.Button(row, text="Browse...", command=self.browse).pack(side="left")
        ttk.Button(row, text="Open folder", command=self.open_folder).pack(side="left", padx=4)

        cols = ("session", "size", "pc")
        self.tree = ttk.Treeview(f, columns=cols, show="headings", height=10,
                                 selectmode="extended")
        for col, text, width in [("session", "Session", 160), ("size", "Size", 100),
                                 ("pc", "On this PC", 180)]:
            self.tree.heading(col, text=text)
            self.tree.column(col, width=width, anchor="w")
        self.tree.pack(fill="both", expand=True)
        self.tree.bind("<Double-1>", lambda e: self.graph_selected())

        b = ttk.Frame(f)
        b.pack(fill="x", pady=6)
        ttk.Button(b, text="Refresh", command=self.refresh).pack(side="left")
        ttk.Button(b, text="Download new", command=self.download_new).pack(side="left", padx=4)
        ttk.Button(b, text="Download selected", command=self.download_selected).pack(side="left")
        ttk.Button(b, text="Graph selected", command=self.graph_selected).pack(side="left",
                                                                                padx=4)
        ttk.Button(b, text="Delete old sessions on the monitor...",
                   command=self.clear).pack(side="right")


    # ---- list ----
    def listed(self, result):
        self.sessions, self.current = result
        self.fill()

    def list_failed(self, e):
        self.sessions, self.current = [], None
        self.fill()
        self.app.status.set(f"Logs: {e}")

    def fill(self):
        self.tree.delete(*self.tree.get_children())
        for sid, name, size in reversed(self.sessions):
            label = f"{sid}  (current)" if sid == self.current else str(sid)
            pc = ""
            if download.saved_as(self.folder.get(), sid, size):
                pc = "yes (still growing)" if sid == self.current else "yes"
            elif download.session_files(self.folder.get(), sid):
                pc = "older copy, or another log"
            self.tree.insert("", "end", iid=str(sid), values=(label, f"{size:,} bytes", pc))

    def refresh(self):
        self.app.run(link.list_sessions, self.listed, self.list_failed, busy="Listing...")

    # ---- download ----
    def download_new(self):
        ids = [sid for sid, _, size in self.sessions
               if download.needs_fetch(self.folder.get(), sid, size)]
        self.download(ids)

    def download_selected(self):
        ids = [int(i) for i in self.tree.selection()]
        if not ids:
            messagebox.showinfo("Download", "Select one or more sessions first.")
            return
        self.download(ids)

    def download(self, ids, then=None):
        if not ids:
            self.app.status.set("Nothing new to download.")
            return
        folder = self.folder.get()
        sizes = {sid: size for sid, _, size in self.sessions}
        try:
            os.makedirs(folder, exist_ok=True)
        except OSError as e:
            messagebox.showerror("Folder", str(e))
            return

        def job(port):
            paths, new, failed = {}, 0, []   # paths: where each session is
            for n, sid in enumerate(ids, 1):
                self.app.conn.post(lambda n=n, sid=sid: self.app.status.set(
                    f"Downloading session {sid} ({n} of {len(ids)})..."))
                try:
                    text = link.dump_session(port, sid, sizes.get(sid, 0))
                except (link.MonitorError, TimeoutError) as e:
                    failed.append(f"session {sid}: {e}")
                    continue
                paths[sid], written = download.save_session(folder, sid, text)
                new += written
            return paths, new, failed

        def done(result):
            paths, new, failed = result
            self.fill()
            self.app.graph.refresh()
            msg = f"Downloaded {new} session(s) to {folder}." if new else "Nothing new to download."
            renamed = [os.path.basename(p) for sid, p in paths.items()
                       if p != download.session_path(folder, sid)]
            if new and renamed:
                msg += f" Number already used by another log: see {', '.join(renamed)}."
            self.app.status.set(msg if not failed else msg + f" {len(failed)} failed.")
            if failed:
                messagebox.showerror("Some downloads failed", "\n".join(failed))
            if then and paths:
                then(paths)
        self.app.run(job, done, busy="Downloading...")

    def clear(self):
        if not messagebox.askyesno(
                "Delete old sessions?",
                "Delete every session on the monitor except the current one?\n\n"
                "Download them first if you want to keep them."):
            return

        def done(reply):
            self.app.status.set(reply)
            self.refresh()
        self.app.run(link.clear_old, done, busy="Deleting...")

    # ---- graphs ----
    def graph_selected(self):
        ids = [int(i) for i in self.tree.selection()]
        if len(ids) != 1:
            messagebox.showinfo("Graph", "Select one session.")
            return
        sid = ids[0]
        folder = self.folder.get()
        size = next(size for s, _, size in self.sessions if s == sid)
        if not download.needs_fetch(folder, sid, size):
            self.app.graph.show_file(download.saved_as(folder, sid, size))
        else:   # not on the PC, still growing, or too short to tell: fetch it first
            self.download([sid], then=lambda paths: self.app.graph.show_file(paths[sid]))

    def browse(self):
        path = filedialog.askdirectory(initialdir=self.folder.get())
        if path:
            self.folder.set(path)
            self.fill()
            self.app.graph.refresh()

    def open_folder(self):
        folder = self.folder.get()
        os.makedirs(folder, exist_ok=True)
        try:
            os.startfile(folder)   # Windows
        except AttributeError:
            import subprocess
            import sys
            subprocess.Popen(["open" if sys.platform == "darwin" else "xdg-open", folder])


# ---------------- Graph ----------------
class GraphTab:
    """plot.py in a tab: the session CSVs on this PC, graphed in place."""

    def __init__(self, app):
        self.app = app
        self.path = None
        self.files = []
        self.fig = self.canvas = None
        f = ttk.Frame(app.tabs, padding=8)
        app.tabs.add(f, text="Graph")
        self.frame = f

        side = ttk.Frame(f)
        side.pack(side="left", fill="y", padx=(0, 8))
        ttk.Label(side, text="Sessions on this PC").pack(anchor="w")
        self.list = tk.Listbox(side, width=22, exportselection=False)
        self.list.pack(fill="y", expand=True, pady=4)
        self.list.bind("<<ListboxSelect>>", lambda e: self.picked())
        ttk.Button(side, text="Refresh", command=self.refresh).pack(fill="x")
        ttk.Button(side, text="Open file...", command=self.open_file).pack(fill="x", pady=(4, 0))

        main = ttk.Frame(f)
        main.pack(side="left", fill="both", expand=True)
        opts = ttk.Frame(main)
        opts.pack(fill="x")
        ttk.Label(opts, text="Title").pack(side="left")
        self.title = tk.StringVar()
        e = ttk.Entry(opts, textvariable=self.title, width=30)
        e.pack(side="left", padx=4, fill="x", expand=True)
        ttk.Label(opts, text="Warning V").pack(side="left", padx=(8, 0))
        self.warn = tk.StringVar(value="12.40")
        ttk.Entry(opts, textvariable=self.warn, width=6).pack(side="left", padx=4)
        ttk.Label(opts, text="Critical V").pack(side="left")
        self.crit = tk.StringVar(value="12.00")
        ttk.Entry(opts, textvariable=self.crit, width=6).pack(side="left", padx=4)
        ttk.Button(opts, text="Redraw", command=self.redraw).pack(side="left", padx=(8, 0))
        e.bind("<Return>", lambda ev: self.redraw())

        self.plot_area = ttk.Frame(main, relief="sunken", borderwidth=1)
        self.plot_area.pack(fill="both", expand=True, pady=6)
        self.hint = ttk.Label(self.plot_area, foreground=GREY,
                              text="Choose a session on the left. Download them on the Logs tab.")
        self.hint.pack(expand=True)

        bottom = ttk.Frame(main)
        bottom.pack(fill="x")
        self.summary = tk.StringVar()
        ttk.Label(bottom, textvariable=self.summary, wraplength=560).pack(side="left", fill="x",
                                                                         expand=True)
        ttk.Button(bottom, text="Save PNG", command=self.save_png).pack(side="right")
        ttk.Button(bottom, text="Copy summary", command=self.copy_summary).pack(side="right",
                                                                                padx=4)
        self.refresh()

    def config_read(self, cfg):
        """Alarm lines default to the battery in use."""
        warn, _, crit = cfg.get(f"bat{cfg.get('active', '1')}.alarm", ",").partition(",")
        self.warn.set(_fmt_volts(warn))
        self.crit.set(_fmt_volts(crit))

    def refresh(self):
        folder = self.app.logs.folder.get()
        try:
            names = [n for n in os.listdir(folder) if n.lower().endswith(".csv")]
        except OSError:
            names = []
        self.files = [os.path.join(folder, n) for n in sorted(names, reverse=True)]
        self.list.delete(0, "end")
        for path in self.files:
            self.list.insert("end", os.path.splitext(os.path.basename(path))[0])
        self.select(self.path)

    def select(self, path):
        self.list.selection_clear(0, "end")
        if path in self.files:
            i = self.files.index(path)
            self.list.selection_set(i)
            self.list.see(i)

    def picked(self):
        sel = self.list.curselection()
        if sel:
            self.draw(self.files[sel[0]])

    def open_file(self):
        path = filedialog.askopenfilename(initialdir=self.app.logs.folder.get(),
                                          filetypes=[("Session log", "*.csv")])
        if path:
            self.draw(os.path.normpath(path))

    def show_file(self, path):
        """From the Logs tab: graph it and bring this tab forward."""
        self.refresh()
        if self.draw(path) is not None:
            self.app.tabs.select(self.frame)

    def redraw(self):
        if self.path:
            self.draw(self.path)

    def draw(self, path):
        try:
            from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg, NavigationToolbar2Tk
            from matplotlib.figure import Figure
        except ImportError:
            messagebox.showerror("matplotlib missing", "Install it with:  pip install matplotlib")
            return None
        try:
            warn = float(self.warn.get() or 0)
            crit = float(self.crit.get() or 0)
        except ValueError:
            messagebox.showerror("Graph", "Warning and critical must be numbers (0 = no line).")
            return None
        if self.fig is None:
            self.hint.destroy()
            self.fig = Figure(figsize=(8, 5))
            self.canvas = FigureCanvasTkAgg(self.fig, master=self.plot_area)
            NavigationToolbar2Tk(self.canvas, self.plot_area).update()   # zoom and pan
            self.canvas.get_tk_widget().pack(fill="both", expand=True)
        self.fig.clear()
        try:
            name, s = plot.draw(self.fig, path, self.title.get().strip() or None, warn, crit)
        except (OSError, ValueError, KeyError) as e:
            self.canvas.draw()
            self.path = None
            self.summary.set("")
            messagebox.showerror("Can't graph", f"{path}: {e}")
            return None
        self.canvas.draw()
        self.path = path
        self.select(path)
        self.summary.set(plot.summary_text(name, s))
        self.app.status.set(f"Graphed {path}")
        return self.fig

    def copy_summary(self):
        if self.summary.get():
            self.app.root.clipboard_clear()
            self.app.root.clipboard_append(self.summary.get())
            self.app.status.set("Summary copied.")

    def save_png(self, out=None):
        if not self.path:
            messagebox.showinfo("Save PNG", "Graph a session first.")
            return None
        if out is None:
            out = filedialog.asksaveasfilename(
                initialdir=os.path.dirname(self.path),
                initialfile=os.path.splitext(os.path.basename(self.path))[0] + ".png",
                defaultextension=".png", filetypes=[("PNG image", "*.png")])
        if out:
            self.fig.savefig(out, dpi=150)
            self.app.status.set(f"Saved {out}")
        return out


# ---------------- Console ----------------

class ConsoleTab:
    MAX_LINES = 3000

    def __init__(self, app):
        self.app = app
        f = ttk.Frame(app.tabs, padding=8)
        app.tabs.add(f, text="Console")
        self.text = scrolledtext.ScrolledText(f, height=20, font=("Consolas", 10),
                                              state="disabled", wrap="none")
        self.text.pack(fill="both", expand=True)
        row = ttk.Frame(f)
        row.pack(fill="x", pady=(6, 0))
        self.entry = tk.StringVar()
        e = ttk.Entry(row, textvariable=self.entry)
        e.pack(side="left", fill="x", expand=True)
        e.bind("<Return>", lambda ev: self.send())
        ttk.Button(row, text="Send", command=self.send).pack(side="left", padx=4)
        self.show_readings = tk.BooleanVar(value=False)
        ttk.Checkbutton(row, text="Show 1 s readings", variable=self.show_readings).pack(
            side="left")
        ttk.Button(row, text="Clear", command=self.clear).pack(side="left", padx=4)
        ttk.Label(f, text="Type help for the commands. The Live and Calibration tabs ask for "
                          "status every 5 s; this tab doesn't.", foreground=GREY).pack(
            anchor="w", pady=(4, 0))

    def add(self, line):
        if not self.show_readings.get() and link.parse_watch(line) is not None:
            return
        self.text.config(state="normal")
        self.text.insert("end", line + "\n")
        lines = int(self.text.index("end-1c").split(".")[0])
        if lines > self.MAX_LINES:
            self.text.delete("1.0", f"{lines - self.MAX_LINES}.0")
        self.text.see("end")
        self.text.config(state="disabled")

    def send(self):
        cmd = self.entry.get().strip()
        if not cmd:
            return
        if self.app.run(lambda p: link.command(p, cmd)):
            self.entry.set("")

    def clear(self):
        self.text.config(state="normal")
        self.text.delete("1.0", "end")
        self.text.config(state="disabled")


def sharp_on_windows():
    """Draw at the display's real resolution instead of being scaled up blurry."""
    try:
        import ctypes
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
    except (AttributeError, OSError):
        pass   # not Windows, or an old one


def main():
    sharp_on_windows()
    root = tk.Tk()
    App(root)
    root.mainloop()


if __name__ == "__main__":
    main()
