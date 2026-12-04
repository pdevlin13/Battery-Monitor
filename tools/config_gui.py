#!/usr/bin/env python3
"""Battery monitor configuration on the desktop.

    python tools/config_gui.py

Set up the four battery profiles (name, capacity, chemistry, alarm
voltages), the display options and the calibration, then write them to
the monitor over USB. Configurations can be saved to and loaded from files
on the PC, so a set of batteries can be kept, shared or put back after a
reflash. Nothing is sent until you press Write.

Needs pyserial:  pip install pyserial
"""

import json
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

import monitor_link as link

FILE_FORMAT = "battery-monitor-config"
CHEM_NAMES = [v[0] for v in link.CHEMISTRIES.values()]
CHEM_TOKENS = list(link.CHEMISTRIES)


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


class App:
    def __init__(self, root):
        self.root = root
        self.last_read = None   # config as last read from the monitor
        root.title("Battery monitor configuration")
        root.resizable(False, False)
        pad = {"padx": 8, "pady": 4}

        # Port
        top = ttk.Frame(root)
        top.grid(row=0, column=0, sticky="ew", **pad)
        ttk.Label(top, text="Port").pack(side="left")
        self.port = tk.StringVar()
        self.ports = ttk.Combobox(top, textvariable=self.port, width=12)
        self.ports.pack(side="left", padx=4)
        ttk.Button(top, text="Refresh", command=self.refresh_ports).pack(side="left")
        ttk.Button(top, text="Write to monitor", command=self.write).pack(side="right")
        ttk.Button(top, text="Read from monitor", command=self.read).pack(side="right", padx=4)

        # Batteries
        bats = ttk.LabelFrame(root, text="Batteries (the selected one is in use)")
        bats.grid(row=1, column=0, sticky="ew", **pad)
        for col, text in enumerate(["In use", "", "Name", "Capacity mAh", "Chemistry",
                                    "Warning V", "Critical V"]):
            ttk.Label(bats, text=text).grid(row=0, column=col, padx=2, sticky="w")
        self.active = tk.StringVar(value="1")
        self.rows = [BatteryRow(bats, i, i, self.active, self.chem_changed)
                     for i in range(1, link.NUM_BATTERIES + 1)]
        ttk.Label(bats, text="Choosing a chemistry fills in its usual alarm voltages; "
                             "adjust them after if you want.",
                  foreground="#666").grid(row=6, column=0, columnspan=7, sticky="w", pady=(4, 2))

        # General
        gen = ttk.LabelFrame(root, text="Display and session")
        gen.grid(row=2, column=0, sticky="ew", **pad)
        self.start = tk.StringVar()
        self.backlight = tk.StringVar()
        self.autodim = tk.BooleanVar()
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

        # Calibration
        cal = ttk.LabelFrame(root, text="Calibration (set at the bench: change with care)")
        cal.grid(row=3, column=0, sticky="ew", **pad)
        self.cal = {}
        labels = [("shunt", "Shunt ohm"), ("gain", "Current gain"), ("vgain", "Voltage gain"),
                  ("zero_ma", "Zero mA"), ("cellgain", "Cell gain")]
        for col, (key, text) in enumerate(labels):
            self.cal[key] = tk.StringVar()
            ttk.Label(cal, text=text).grid(row=0, column=col, padx=4, sticky="w")
            ttk.Entry(cal, textvariable=self.cal[key], width=10).grid(row=1, column=col, padx=4,
                                                                     pady=(0, 4))

        # Files and status
        bottom = ttk.Frame(root)
        bottom.grid(row=4, column=0, sticky="ew", **pad)
        ttk.Button(bottom, text="Save to file...", command=self.save_file).pack(side="left")
        ttk.Button(bottom, text="Load from file...", command=self.load_file).pack(side="left",
                                                                                  padx=4)
        self.status = tk.StringVar(value="Read from the monitor, or load a file.")
        ttk.Label(root, textvariable=self.status, foreground="#333").grid(
            row=5, column=0, sticky="w", padx=8, pady=(0, 8))

        self.refresh_ports()

    # ---------------- Form <-> config ----------------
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
        self.graph.set(cfg.get("graph", ""))
        for key, var in self.cal.items():
            var.set(cfg.get(key, ""))

    def form_config(self):
        cfg = {"active": self.active.get()}
        for row in self.rows:
            row.store(cfg)
        cfg["start"] = self.start.get().strip()
        cfg["backlight"] = self.backlight.get()
        cfg["autodim"] = "1" if self.autodim.get() else "0"
        cfg["graph"] = self.graph.get()
        for key, var in self.cal.items():
            cfg[key] = var.get().strip()
        return cfg

    # ---------------- Monitor ----------------
    def refresh_ports(self):
        ports = link.list_ports()
        self.ports["values"] = ports
        if ports and self.port.get() not in ports:
            self.port.set(ports[0])

    def _open(self):
        if link.serial is None:
            messagebox.showerror("pyserial missing", "Install it with:  pip install pyserial")
            return None
        if not self.port.get():
            messagebox.showerror("No port", "Choose the monitor's serial port (e.g. COM5).")
            return None
        try:
            return link.open_port(self.port.get())
        except Exception as e:   # serial.SerialException and OS errors
            messagebox.showerror("Can't open port", str(e))
            return None

    def read(self):
        port = self._open()
        if not port:
            return
        try:
            cfg = link.read_config(port)
        except TimeoutError as e:
            messagebox.showerror("No reply", f"{e}. Is this the monitor's port, and is it on?")
            return
        finally:
            port.close()
        self.last_read = cfg
        self.load_form(cfg)
        bat = cfg.get(f"bat{cfg.get('active', '1')}.name", "")
        self.status.set(f"Read from {self.port.get()}: battery in use is {bat}.")

    def write(self):
        cfg = self.form_config()
        problems = link.validate(cfg)
        if problems:
            messagebox.showerror("Please check", "\n".join(problems))
            return
        port = self._open()
        if not port:
            return
        failed = []
        try:
            # Compare with what the monitor has now (its menu may have been
            # used since the last read), and send only the differences.
            current = link.read_config(port)
            writes = link.plan_writes(cfg, current)
            if not writes:
                self.last_read = current
                self.status.set("The monitor already has these settings.")
                return
            if any(k == "active" for k, _ in writes):
                name = cfg[f"bat{cfg['active']}.name"]
                if not messagebox.askyesno(
                        "Change battery?",
                        f"Changing the battery in use to {name} starts a new session on the "
                        "monitor. The current session is kept in its log.\n\nContinue?"):
                    return
            for key, value in writes:
                ok, why = link.set_value(port, key, value)
                if not ok:
                    failed.append(why)
            check = link.read_config(port)
        except TimeoutError as e:
            messagebox.showerror("No reply", str(e))
            return
        finally:
            port.close()
        self.last_read = check
        if failed:
            self.load_form(check)
            messagebox.showerror("Some settings were refused", "\n".join(failed))
            self.status.set("Partly written: the form now shows what the monitor has.")
        else:
            same = link.same_numbers(cfg, check)
            self.load_form(check)   # show values as the monitor stores them
            self.status.set(f"Written {len(writes)} setting(s) and checked." if same else
                            "Written; the monitor adjusted some values (shown).")

    # ---------------- Files ----------------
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
        self.status.set(f"Saved {path}")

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
        self.status.set(f"Loaded {path}. Press Write to send it to the monitor.")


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
