"""Tests monitor_link.py, monitor_gui.py, download.py and plot.py against a
simulated monitor that speaks the firmware's serial protocol. No hardware
needed.

    python tools/test_monitor_link.py

Needs pyserial, matplotlib and Tkinter (it opens a hidden window)."""
import os
import sys
import tempfile

tools = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, tools)
import monitor_link as link  # noqa: E402

PRESETS = {"lifepo4": (12.4, 12.0), "liion3s": (10.8, 10.2), "sla": (12.0, 11.7), "lipo3s": (10.8, 10.5)}


class FakeMonitor:
    """Behaves like the firmware's serial protocol."""

    def __init__(self):
        self.cfg = {"version": "1", "active": "1"}
        for i in range(1, 5):
            self.cfg.update({f"bat{i}.name": f"Bat {i}", f"bat{i}.capacity": "2500",
                             f"bat{i}.chem": "lifepo4", f"bat{i}.alarm": "12.40,12.00"})
        self.cfg.update({"start": "100", "backlight": "50", "autodim": "0", "powersave": "1", "graph": "2",
                         "shunt": "0.005000", "gain": "1.00000", "vgain": "1.00000",
                         "zero_ma": "0.00", "cellgain": "1.0000"})
        self.out = b""
        self.dtr = self.rts = None
        self.sets = []
        self.new_sessions = 0
        self.files = {3: "t_s,V,A,W,mAh,alarm\n10,13.283,0.421,5.60,1.2,0\n20,,,,1.2,0\n"}
        self.current = 3
        self.watching = False
        self.commands = []
        self.in_waiting = 0
        self.raw_cell = 3.95

    # pyserial surface
    def open(self):
        assert self.dtr is False and self.rts is False, "DTR/RTS must be off before open"

    def close(self): pass
    def reset_input_buffer(self): pass
    def flush(self): pass

    def readline(self):
        if not self.out:
            return b""
        i = self.out.find(b"\n")
        line, self.out = self.out[:i + 1], self.out[i + 1:]
        return line.replace(b"\n", b"\r\n")

    def say(self, text):
        self.out += (text + "\n").encode()

    def write(self, b):
        cmd = b.decode().strip()
        self.commands.append(cmd)
        if self.watching:
            self.say("13.6625 V  5.2025 A  71.077 W  (26 readings)")
        if cmd == "watch":
            self.watching = not self.watching
            if self.watching:
                self.say("13.6625 V  5.2025 A  71.077 W  (26 readings)")
        elif cmd == "stats":
            self.say("session 0:12:05 (uptime 0:12:30, sensor gaps 0.0 s)")
            self.say("  used    412.3 mAh  5.512 Wh")
            self.say("  peak    6.01 A   min 13.12 V  max 14.10 V")
            self.say("  average 2.046 A (session)  1.850 A (10 min)")
            self.say("  SoC     83.5 % (started 100 % of Bat 1, 2500 mAh), 1:07 left")
        elif cmd == "cell":
            self.say("monitor cell 3.952 V smoothed, 78 %, state 1 (0 USB, 1 ok, 2 low, 3 flat), "
                     f"raw 3.951 V, gain {self.cfg['cellgain']}")
        elif cmd == "alarm":
            self.say("alarm level 1, filtered 12.310 V, warn 12.40 V, crit 12.00 V, "
                     "hyst 0.10 V, hold 5000 ms")
        elif cmd == "zero":
            self.say("zeroing: keep the load disconnected")
            self.say("13.6625 V  0.0001 A  0.001 W  (26 readings)")
            self.cfg["zero_ma"] = "-0.20"
            self.say("zero saved: -0.20 mA")
        elif cmd.startswith(("calA ", "calV ")):
            meter = float(cmd[5:])
            key, shown = ("gain", 5.2025) if cmd[3] == "A" else ("vgain", 13.6625)
            if not meter > 0:
                return self.say("out of range: the meter reading must be above 0")
            if cmd[3] == "A" and meter < 0.2:
                return self.say("use at least 0.2 A (1 A or 5 A is better)")
            g = float(self.cfg[key]) * meter / shown
            if not 0.8 <= g <= 1.2:
                return self.say(f"out of range: correction to gain {g:.5f} (gains 0.8-1.2): "
                                "check the meter reading")
            self.cfg[key] = "%.5f" % g
            self.say(f"cal: shunt 0.005000 ohm, gain {self.cfg['gain']}, zero -0.00020 A, "
                     f"vgain {self.cfg['vgain']}")
        elif cmd.startswith("calCell "):
            g = float(cmd[8:]) / self.raw_cell
            if not 0.8 <= g <= 1.2:
                return self.say("needs a cell fitted and a meter reading within 20 %")
            self.cfg["cellgain"] = "%.4f" % g
            self.say(f"cell gain {g:.4f} saved")
        elif cmd == "clear":
            for sid in [k for k in self.files if k != self.current]:
                del self.files[sid]
            self.say("# cleared 1 sessions; kept the current one")
        elif cmd == "config":
            self.say("monitor cell ok (3.90 V)")   # status noise
            self.say("# begin config")
            for k, v in self.cfg.items():
                self.say(f"{k}={v}")
            self.say("# end config")
        elif cmd.startswith("set "):
            key, value = cmd[4:].split("=", 1)
            self.sets.append(key)
            self.say("alarm cleared (filtered 13.100 V)")   # noise before the reply
            if key.endswith(".chem"):
                if value not in PRESETS:
                    return self.say(f"# err {key}: chem: lifepo4, liion3s, sla or lipo3s")
                self.cfg[key] = value
                self.cfg[key[:-4] + "alarm"] = "%.2f,%.2f" % PRESETS[value]
            elif key.endswith(".alarm"):
                w, c = (float(x) for x in value.split(","))
                if not 8 <= c < w <= 15:
                    return self.say(f"# err {key}: alarm: 8-15 V, warning above critical")
                self.cfg[key] = "%.2f,%.2f" % (w, c)
            elif key == "active":
                if value != self.cfg["active"]:
                    self.new_sessions += 1
                self.cfg[key] = value
            elif key in self.cfg and key != "version":
                self.cfg[key] = value
            else:
                return self.say(f"# err {key}: unknown key")
            self.say(f"# ok {key}={value}")
        elif cmd == "list":
            self.say(f"# logs: {len(self.files)} sessions, 1 of 2 bytes used (50%)")
            for sid, t in sorted(self.files.items()):
                mark = "  current" if sid == self.current else ""
                self.say(f"  {sid:4d}  s{sid:04d}.csv {len(t):8d}{mark}")
            self.say("# end list")
        elif cmd.startswith("dump "):
            sid = int(cmd[5:])
            t = self.files[sid]
            self.say(f"# begin s{sid:04d}.csv {len(t)} bytes")
            self.out += t.encode()
            self.say(f"# end s{sid:04d}.csv {len(t)} bytes {t.count(chr(10))} lines")


fake = FakeMonitor()
link.serial.Serial = lambda: fake
link.time.sleep = lambda s: None


def fast_drain(port, seconds):
    """drain() without waiting: everything the fake has queued."""
    lines = []
    while True:
        raw = port.readline()
        if not raw:
            return lines
        lines.append(raw.decode().rstrip("\r\n"))


link.drain = fast_drain


def check(cond, msg):
    if not cond:
        raise AssertionError(msg)
    print("ok  ", msg)


# ---------------- monitor_link ----------------
port = link.open_port("COM9")
cfg = link.read_config(port)
check(cfg["bat1.name"] == "Bat 1" and len(cfg) == 28, "read_config skips status lines")
check(link.validate(cfg) == [], "defaults validate")
check(set(link.all_keys()) == set(cfg) - {"version"}, "all_keys matches the firmware's keys")

new = dict(cfg)
new["bat2.chem"] = "sla"          # alarm unchanged in the form, but must follow chem
new["bat2.name"] = "Yuasa 7Ah"
new["active"] = "2"
new["backlight"] = "100"
w = link.plan_writes(new, cfg)
keys = [k for k, _ in w]
check(keys == ["bat2.name", "bat2.chem", "bat2.alarm", "backlight", "active"],
      f"plan_writes order and minimal set: {keys}")
check(link.plan_writes(cfg, cfg) == [], "nothing to write when unchanged")

bad = dict(cfg, **{"bat1.alarm": "12.0,12.4", "bat3.name": "", "backlight": "75",
                   "bat4.capacity": "50", "gain": "2"})
errs = link.validate(bad)
check(len(errs) == 5, f"validate finds 5 problems: {errs}")

ok, why = link.set_value(port, "bat1.alarm", "12.0,12.4")
check(not ok and "warning above critical" in why, "set_value reports the monitor's refusal")

# ---------------- readings, calibration and logs in monitor_link ----------------
fake.__init__()
check(link.start_watch(port) and fake.watching, "start_watch turns the 1 s readings on")
fake.say("13.6625 V  5.2025 A  71.077 W  (26 readings)")   # still streaming
check(link.start_watch(port) and fake.commands.count("watch") == 1,
      "start_watch leaves them on when they're already coming")
st = link.read_status(port)
check(st["mah"] == 412.3 and st["soc"] == 83.5 and st["left"] == "1:07"
      and st["battery"] == "Bat 1" and st["capacity"] == 2500, f"read_status session: {st}")
check(st["cell_v"] == 3.952 and st["cell_state"] == 1 and st["alarm"] == 1
      and st["filtered_v"] == 12.31, "read_status cell and alarm")
check(link.zero(port) == -0.2, "zero returns the saved offset")
ok, why = link.calibrate(port, "A", 0.1)
check(not ok and "at least 0.2 A" in why, "calibrate reports a refusal")
gain_before = fake.cfg["gain"]
ok, why = link.calibrate(port, "A", 0)
check(not ok and "above 0" in why and fake.cfg["gain"] == gain_before, "calibrate refuses a zero meter reading")
ok, why = link.calibrate(port, "A", 7.0)
check(not ok and "out of range" in why and fake.cfg["gain"] == gain_before,
      "calibrate refuses a correction outside 0.8-1.2 and changes nothing")
ok, _ = link.calibrate(port, "V", 13.70)
check(ok and fake.cfg["vgain"] == "1.00274", "calibrate V")
fake.__init__()

# ---------------- GUI ----------------
import tkinter as tk  # noqa: E402
import monitor_gui as gui  # noqa: E402

asked = []
gui.messagebox.askyesno = lambda title, msg: asked.append(title) or True
gui.messagebox.askokcancel = lambda title, msg: asked.append(title) or True
gui.messagebox.showinfo = lambda title, msg: errors.append((title, msg))
errors = []
gui.messagebox.showerror = lambda title, msg: errors.append((title, msg))

root = tk.Tk()
root.withdraw()
app = gui.App(root, threaded=False)
app.port.set("COM9")
logs_dir = tempfile.mkdtemp()
app.logs.folder.set(logs_dir)
fake.__init__()
app.connect()
check(app.conn.connected and app.watching, "connect turns readings on")
check(app.settings.form_config() == {k: v for k, v in fake.cfg.items() if k != "version"},
      "connect reads the settings into the form")
check(app.live.v.get() == "13.66" and app.live.a.get() == "5.20", "live V and A from watch lines")
check(app.live.fields["used"][0].get().startswith("412 mAh"), "live session totals")
check(app.live.fields["alarm"][0].get() == "Warning", "live alarm level")
check(app.logs.tree.get_children() == ("3",), "connect lists the logs")
check(app.cal.stored["vgain"].get() == "1.00000", "calibration tab shows the stored gains")

# Settings: edit Bat 3 to an SLA, rename it, make it the one in use.
st = app.settings
row = st.rows[2]
row.name.set("Yuasa 7Ah")
row.capacity.set("7000")
row.chem.set("SLA 12V")
st.chem_changed(row)
check((row.warn.get(), row.crit.get()) == ("12.00", "11.70"), "chemistry fills preset voltages")
row.warn.set("11.9")
st.active.set("3")
fake.sets.clear()
st.write()
check(not errors, f"write succeeded: {errors}")
check(asked == ["Change battery?"], "asked before changing battery")
check(fake.cfg["bat3.alarm"] == "11.90,11.70" and fake.cfg["bat3.capacity"] == "7000",
      "Bat 3 written, custom warning kept after chemistry")
check(fake.sets[-1] == "active" and fake.new_sessions == 1, "battery changed last, one new session")
check("Written" in app.status.get(), f"status: {app.status.get()}")
check(app.graph.warn.get() == "11.90", "graph lines follow the battery in use")

fake.sets.clear()
st.write()
check(fake.sets == [] and "already has" in app.status.get(), "second write sends nothing")

# Monitor changed from its own menu since the read: only the form's real changes go.
fake.cfg["backlight"] = "25"
st.rows[0].capacity.set("3000")
fake.sets.clear()
st.write()
check(fake.sets == ["bat1.capacity", "backlight"], f"diff against the monitor now: {fake.sets}")

# Invalid form: nothing sent.
st.rows[1].name.set("")
fake.sets.clear()
st.write()
check(fake.sets == [] and errors and errors[-1][0] == "Please check", "invalid form not sent")
st.rows[1].name.set("Bat 2")
errors.clear()

# File save/load round trip.
path = os.path.join(tempfile.mkdtemp(), "cfg.json")
gui.filedialog.asksaveasfilename = lambda **k: path
gui.filedialog.askopenfilename = lambda **k: path
saved = st.form_config()
st.save_file()
st.rows[0].name.set("changed")
st.load_file()
check(st.form_config() == saved, "save to file and load back")

# Calibration: an unsaved edit in the form must not undo a calibration on Write.
st.rows[0].name.set("Edited")
app.cal.meter["V"].set("13.70")
app.cal.calibrate("V")
check(fake.cfg["vgain"] == "1.00274" and app.cal.result["V"].get() == "Saved",
      "voltage calibration sent and saved")
check(st.cal["vgain"].get() == "1.00274" and st.rows[0].name.get() == "Edited",
      "form takes the new gain and keeps its unsaved edit")
fake.sets.clear()
st.write()
check("vgain" not in fake.sets and fake.cfg["vgain"] == "1.00274", "Write doesn't undo it")

asked.clear()
app.cal.meter["A"].set("5.9")    # +13 %: asks first
app.cal.calibrate("A")
check(asked == ["Large change"], "a large current correction asks first")
app.cal.meter["A"].set("0.1")
app.cal.calibrate("A")
check(errors and "at least 0.2 A" in errors[-1][1], "too small a current is refused here")
errors.clear()
app.cal.meter["cell"].set("4.10")
app.cal.calibrate("cell")
check(fake.cfg["cellgain"] == "1.0380" and app.cal.stored["cellgain"].get() == "1.0380",
      "cell calibration")
app.cal.calibrate(None)
check(app.cal.result[None].get() == "-0.20 mA" and app.cal.stored["zero_ma"].get() == "-0.20 mA",
      "zero")

# Logs: download, graph, clear.
fake.files[1] = "t_s,V,A,W,mAh,alarm\n10,13.300,1.000,13.30,2.8,0\n20,13.200,2.000,26.40,8.3,1\n"
app.logs.refresh()
check(app.logs.tree.get_children() == ("3", "1"), "refresh lists both, newest first")
app.logs.download_new()
got = open(os.path.join(logs_dir, "session_0001.csv"), newline="").read()
check(got == fake.files[1] and os.path.exists(os.path.join(logs_dir, "session_0003.csv")),
      "download new saves every session")
check(app.logs.tree.item("1")["values"][2] == "yes", "list shows it's on the PC")
check(app.graph.list.get(0, "end") == ("session_0003", "session_0001"),
      "graph tab lists the downloaded sessions, newest first")
app.logs.tree.selection_set("1")
app.logs.graph_selected()
fig = app.graph.fig
check(fig is not None and len(fig.axes) == 2 and app.tabs.index("current") == 4,
      "graph selected draws V and A on the Graph tab")
check(app.graph.list.curselection() == (1,) and "2.8" not in app.graph.summary.get()
      and app.graph.summary.get().startswith("session_0001: 0:00:20"),
      f"graph tab shows the summary: {app.graph.summary.get()}")
app.graph.title.set("G/SP-012")
app.graph.redraw()
check("G/SP-012" in app.graph.fig._suptitle.get_text(), "redraw uses the title")
png = app.graph.save_png(os.path.join(logs_dir, "out.png"))
check(os.path.getsize(png) > 1000, "save PNG")
app.graph.copy_summary()
check(root.clipboard_get() == app.graph.summary.get(), "copy summary")

# The monitor's flash was erased: session 1 is now a different log.
first = fake.files[1]
second = "t_s,V,A,W,mAh,alarm\n10,12.900,0.500,6.45,1.4,0\n"
fake.files[1] = second
app.logs.refresh()
check(app.logs.tree.item("1")["values"][2] == "older copy, or another log",
      "a different log with the same number isn't shown as saved")
app.logs.download_new()


def saved(name):
    return open(os.path.join(logs_dir, name), newline="").read()


check(saved("session_0001.csv") == first and saved("session_0001_2.csv") == second,
      "a reused number keeps the old log and saves the new one as _2")
check("session_0001_2.csv" in app.status.get(), "and the status bar says so")
app.logs.tree.selection_set("1")
app.logs.graph_selected()
check(app.graph.summary.get().startswith("session_0001_2:"), "graph selected opens the right one")
app.logs.download_new()
check(not os.path.exists(os.path.join(logs_dir, "session_0001_3.csv"))
      and app.status.get() == "Nothing new to download.", "downloading again adds nothing")
app.logs.clear()
check(list(fake.files) == [3] and app.logs.tree.get_children() == ("3",), "clear keeps the current")

# Console and disconnect.
app.console.entry.set("help")
app.console.send()
check(fake.commands[-1] == "help", "console sends a command")
text = app.console.text.get("1.0", "end")
check("> help" in text and " V  5.2025 A" not in text, "console shows commands, hides readings")
app.disconnect()
check(not app.conn.connected and not fake.watching, "disconnect turns readings back off")
root.destroy()

# ---------------- download.py still works ----------------
import download  # noqa: E402
fake.__init__()
out = tempfile.mkdtemp()
sys.argv = ["download.py", "COM9", "--out", out]
download.main()
got = open(os.path.join(out, "session_0003.csv"), newline="").read()
check(got == fake.files[3], "download.py via monitor_link")

# save_session: rows on the PC are never lost.
d = tempfile.mkdtemp()
H = "t_s,V,A,W,mAh,alarm\n"
a1, a2 = H + "10,13.3,1,13.3,2.8,0\n", H + "10,13.3,1,13.3,2.8,0\n20,13.2,2,26.4,8.3,0\n"
b = H + "10,12.9,1,12.9,2.8,0\n"
names = lambda: sorted(os.listdir(d))
check(download.save_session(d, 7, a1)[1] and names() == ["session_0007.csv"], "first save")
download.save_session(d, 7, a2)
check(names() == ["session_0007.csv"], "a session that has grown updates its file")
check(download.save_session(d, 7, a1) == (os.path.join(d, "session_0007.csv"), False)
      and open(os.path.join(d, "session_0007.csv")).read() == a2, "a shorter copy never replaces it")
check(len(a1) == len(b) and download.needs_fetch(d, 7, len(a2)),
      "short logs are compared by contents, not size")
download.save_session(d, 7, b)
download.save_session(d, 7, b + "20,12.8,1,12.8,5.6,0\n")
check(names() == ["session_0007.csv", "session_0007_2.csv"], "the second log grows in its own file")
with open(os.path.join(d, "session_0008.csv"), "w", newline="") as f:
    f.write(a2.replace("\n", "\r\n"))
check(not download.save_session(d, 8, a2)[1], "Windows line endings still match")
big = H + "10,13.3,1,13.3,2.8,0\n" * 300
download.save_session(d, 9, big)
check(not download.needs_fetch(d, 9, len(big)) and download.needs_fetch(d, 9, len(big) + 30),
      "a long log is fetched only if its size differs")

# download.py --clear keeps both logs before it deletes anything.
fake.files[1] = second
download.save_session(out, 1, first)
sys.argv = ["download.py", "COM9", "--out", out, "--clear"]
download.main()
check(open(os.path.join(out, "session_0001.csv")).read() == first
      and open(os.path.join(out, "session_0001_2.csv")).read() == second
      and list(fake.files) == [3], "download.py --clear saves a reused number first")
print("ALL PASSED")
