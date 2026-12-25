#!/usr/bin/env python3
"""Run the real small-screen binary the way a device would: key events in
through an event stream, 16-bit pixels out, saves on disk. Checks that it
plays, saves, and uses no processor time while it waits for a key.
Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
    device.py path/to/gridhollow gridhollow.wad"""
import os, struct, subprocess, sys, tempfile, time

binary, wad = sys.argv[1:3]
KEY = dict(enter=28, w=17, s=31, a=30, d=32, q=16, e=18, f=33, space=57, z=44, i=23, esc=1, up=103, down=108)
fails = 0

def check(ok, what):
    global fails
    fails += not ok
    print(("ok   " if ok else "FAIL ") + what)

with tempfile.TemporaryDirectory() as tmp:
    fb, keys = tmp + "/fb", tmp + "/keys"
    open(fb, "wb").close()
    os.mkfifo(keys)
    log = open(tmp + "/log", "w")

    def start():
        p = subprocess.Popen([binary, "-wad", wad, "-fb", fb, "-input", keys, "-save", tmp], stdout=log, stderr=log)
        return p, os.open(keys, os.O_WRONLY)

    def press(fd, name, wait=0.7):
        for down in (1, 0):
            os.write(fd, struct.pack("llHHi", 0, 0, 1, KEY[name], down))
            time.sleep(0.06)
        time.sleep(wait)

    def cpu(p):
        f = open(f"/proc/{p.pid}/stat").read().rsplit(")", 1)[1].split()
        return (int(f[11]) + int(f[12])) / os.sysconf("SC_CLK_TCK")

    def frame():
        return open(fb, "rb").read()

    p, fd = start()
    time.sleep(1.5)
    title = frame()
    check(len(title) == 320 * 170 * 2 and len(set(title)) > 40, "the title screen is on the 320x170 display")
    press(fd, "down"); press(fd, "down"); press(fd, "enter")                 # settings
    press(fd, "down"); press(fd, "down"); press(fd, "enter")                 # test levels
    press(fd, "up"); press(fd, "enter"); press(fd, "down"); press(fd, "down"); press(fd, "enter", 1.0)  # in turns, second level
    first = frame()
    check(first != title, "keys start a run")
    press(fd, "q"); press(fd, "w"); press(fd, "z")
    check(frame() != first, "a turn and a step change the picture")
    check(os.path.getsize(tmp + "/run.sav") > 1000, "the run is saved on disk")
    a, still = cpu(p), frame()
    time.sleep(10)
    used = cpu(p) - a
    check(used <= 0.01 and frame() == still, f"10 seconds without a key: {used * 1000:.0f} ms of processor time, nothing drawn")
    p.kill(); p.wait(); os.close(fd)
    p, fd = start()
    time.sleep(1.5)
    press(fd, "enter", 1.0)
    back = frame()
    check(back[:320 * 136 * 2] == still[:320 * 136 * 2], "after pulling the plug, Continue shows the same view")
    p.kill(); p.wait(); os.close(fd)
sys.exit(fails != 0)
