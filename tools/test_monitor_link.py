"""Tests monitor_link.py, config_gui.py and download.py against a simulated
monitor that speaks the firmware's serial protocol. No hardware needed.

    python tools/test_monitor_link.py

Needs pyserial and Tkinter (it opens a hidden window)."""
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
        self.cfg.update({"start": "100", "backlight": "50", "autodim": "0", "graph": "2",
                         "shunt": "0.005000", "gain": "1.00000", "vgain": "1.00000",
                         "zero_ma": "0.00", "cellgain": "1.0000"})
        self.out = b""
        self.dtr = self.rts = None
        self.sets = []
        self.new_sessions = 0
        self.files = {3: "t_s,V,A,W,mAh,alarm\n10,13.283,0.421,5.60,1.2,0\n20,,,,1.2,0\n"}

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
        if cmd == "config":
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
            self.say("# logs: 1 sessions, 1 of 2 bytes used (50%)")
            self.say(f"     3  s0003.csv {len(self.files[3]):8d}  current")
            self.say("# end list")
        elif cmd.startswith("dump "):
            t = self.files[int(cmd[5:])]
            self.say(f"# begin s0003.csv {len(t)} bytes")
            self.out += t.encode()
            self.say(f"# end s0003.csv {len(t)} bytes {t.count(chr(10))} lines")


fake = FakeMonitor()
link.serial.Serial = lambda: fake
link.time.sleep = lambda s: None


def check(cond, msg):
    if not cond:
        raise AssertionError(msg)
    print("ok  ", msg)


# ---------------- monitor_link ----------------
port = link.open_port("COM9")
cfg = link.read_config(port)
check(cfg["bat1.name"] == "Bat 1" and len(cfg) == 27, "read_config skips status lines")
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

# ---------------- GUI ----------------
import tkinter as tk  # noqa: E402
import config_gui  # noqa: E402

asked = []
config_gui.messagebox.askyesno = lambda title, msg: asked.append(title) or True
errors = []
config_gui.messagebox.showerror = lambda title, msg: errors.append((title, msg))

root = tk.Tk()
root.withdraw()
app = config_gui.App(root)
app.port.set("COM9")
fake.__init__()
app.read()
check(app.form_config() == {k: v for k, v in fake.cfg.items() if k != "version"},
      "form round-trips the monitor's config")

# Edit Bat 3 to an SLA, rename it, make it the one in use.
row = app.rows[2]
row.name.set("Yuasa 7Ah")
row.capacity.set("7000")
row.chem.set("SLA 12V")
app.chem_changed(row)
check((row.warn.get(), row.crit.get()) == ("12.00", "11.70"), "chemistry fills preset voltages")
row.warn.set("11.9")
app.active.set("3")
fake.sets.clear()
app.write()
check(not errors, f"write succeeded: {errors}")
check(asked == ["Change battery?"], "asked before changing battery")
check(fake.cfg["bat3.alarm"] == "11.90,11.70" and fake.cfg["bat3.capacity"] == "7000",
      "Bat 3 written, custom warning kept after chemistry")
check(fake.sets[-1] == "active" and fake.new_sessions == 1, "battery changed last, one new session")
check("Written" in app.status.get(), f"status: {app.status.get()}")

fake.sets.clear()
app.write()
check(fake.sets == [] and "already has" in app.status.get(), "second write sends nothing")

# Monitor changed from its own menu since the read: only the form's real changes go.
fake.cfg["backlight"] = "25"
app.rows[0].capacity.set("3000")
fake.sets.clear()
app.write()
check(fake.sets == ["bat1.capacity", "backlight"], f"diff against the monitor now: {fake.sets}")

# Invalid form: nothing sent.
app.rows[1].name.set("")
fake.sets.clear()
app.write()
check(fake.sets == [] and errors and errors[-1][0] == "Please check", "invalid form not sent")
app.rows[1].name.set("Bat 2")

# File save/load round trip.
path = os.path.join(tempfile.mkdtemp(), "cfg.json")
config_gui.filedialog.asksaveasfilename = lambda **k: path
config_gui.filedialog.askopenfilename = lambda **k: path
saved = app.form_config()
app.save_file()
app.rows[0].name.set("changed")
app.load_file()
check(app.form_config() == saved, "save to file and load back")
root.destroy()

# ---------------- download.py still works ----------------
import download  # noqa: E402
out = tempfile.mkdtemp()
sys.argv = ["download.py", "COM9", "--out", out]
download.main()
got = open(os.path.join(out, "session_0003.csv"), newline="").read()
check(got == fake.files[3], "download.py via monitor_link")
print("ALL PASSED")
