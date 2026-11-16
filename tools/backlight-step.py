"""Step a backlight through raw levels from the keyboard.

Written to find where the internal OLED stops getting brighter: the panel
advertises a 16-bit range (0..65535) but responds to only part of it.

The level is set through systemd-logind's Session.SetBrightness, which the
user of the active session may call without root. Run as root, it writes the
sysfs file directly instead. Nothing else is written. On exit the starting
level is restored unless you leave with K.

Keys:
  Left / Right    step down / up by the step size
  Down / Up       halve / double the step size
  PgDn / PgUp     halve / double the level
  Home / End      level 0 / maximum
  g               type a level
  m               mark the current level
  Space           swap between the current and the marked level (A/B test)
  q               quit and restore the starting level
  K               quit and keep the current level
"""

import argparse
import curses
import os
import subprocess
import sys
from pathlib import Path

SYSFS = Path("/sys/class/backlight")
BATTERY = Path("/sys/class/power_supply")


def pick_device(name):
    if name:
        return SYSFS / name
    devices = sorted(SYSFS.iterdir())
    if not devices:
        sys.exit("no backlight device in /sys/class/backlight")
    return devices[0]


def battery_power():
    """Battery power in watts, if a battery reports power_now, else None."""
    for supply in sorted(BATTERY.iterdir()):
        try:
            if (supply / "type").read_text().strip() != "Battery":
                continue
            status = (supply / "status").read_text().strip()
            uw = int((supply / "power_now").read_text())
        except (OSError, ValueError):
            continue
        return abs(uw) / 1e6, status
    return None


class Backlight:
    def __init__(self, path):
        self.path = path
        self.name = path.name
        self.max = int((path / "max_brightness").read_text())
        self.direct = os.access(path / "brightness", os.W_OK)

    def get(self):
        return int((self.path / "brightness").read_text())

    def actual(self):
        return int((self.path / "actual_brightness").read_text())

    def set(self, level):
        level = max(0, min(self.max, level))
        if self.direct:
            (self.path / "brightness").write_text(str(level))
        else:
            subprocess.run(
                ["busctl", "call", "org.freedesktop.login1",
                 "/org/freedesktop/login1/session/auto",
                 "org.freedesktop.login1.Session", "SetBrightness",
                 "ssu", "backlight", self.name, str(level)],
                check=True, capture_output=True,
            )
        return level


def prompt_number(scr, row, text):
    curses.echo()
    curses.curs_set(1)
    scr.move(row, 0)
    scr.clrtoeol()
    scr.addstr(row, 0, text)
    try:
        raw = scr.getstr(row, len(text), 8).decode()
        return int(raw)
    except ValueError:
        return None
    finally:
        curses.noecho()
        curses.curs_set(0)


def run(scr, bl, step):
    curses.curs_set(0)
    scr.timeout(1000)  # redraw once a second so the power reading stays fresh
    start = level = bl.get()
    mark = None
    message = ""
    keep = False

    while True:
        scr.erase()
        scr.addstr(0, 0, f"{bl.name}  max {bl.max}  "
                         f"({'sysfs' if bl.direct else 'logind'})")
        scr.addstr(2, 0, f"level   {level:6d}   {100 * level / bl.max:7.3f} %"
                         f"   (0x{level:04x}, readback {bl.actual()})")
        scr.addstr(3, 0, f"step    {step:6d}")
        scr.addstr(4, 0, f"mark    {mark if mark is not None else '-':>6}")
        power = battery_power()
        if power:
            scr.addstr(5, 0, f"battery {power[0]:6.2f} W  {power[1]}")
        scr.addstr(7, 0, "Left/Right step  Up/Down step size  PgUp/PgDn x2 /2")
        scr.addstr(8, 0, "Home/End 0/max  g go to  m mark  Space swap with mark")
        scr.addstr(9, 0, "q quit and restore  K quit and keep")
        scr.addstr(11, 0, message)
        scr.refresh()

        key = scr.getch()
        message = ""
        new = level
        if key == curses.KEY_RIGHT:
            new = level + step
        elif key == curses.KEY_LEFT:
            new = level - step
        elif key == curses.KEY_UP:
            step = min(step * 2, bl.max)
        elif key == curses.KEY_DOWN:
            step = max(step // 2, 1)
        elif key == curses.KEY_PPAGE:
            new = max(level * 2, 1)
        elif key == curses.KEY_NPAGE:
            new = level // 2
        elif key == curses.KEY_HOME:
            new = 0
        elif key == curses.KEY_END:
            new = bl.max
        elif key == ord("g"):
            typed = prompt_number(scr, 11, "level: ")
            if typed is not None:
                new = typed
        elif key == ord("m"):
            mark = level
        elif key == ord(" ") and mark is not None:
            new, mark = mark, level
        elif key == ord("q"):
            break
        elif key == ord("K"):
            keep = True
            break

        if new != level:
            try:
                level = bl.set(new)
            except (OSError, subprocess.CalledProcessError) as err:
                message = f"could not set {new}: {err}"

    if not keep:
        bl.set(start)
    return start, level, keep


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("device", nargs="?",
                        help="backlight under /sys/class/backlight (default: first)")
    parser.add_argument("--step", type=int, default=64, help="initial step size")
    args = parser.parse_args()

    bl = Backlight(pick_device(args.device))
    start, level, keep = curses.wrapper(run, bl, max(args.step, 1))
    if keep:
        print(f"{bl.name}: kept {level} (started at {start})")
    else:
        print(f"{bl.name}: restored {start}")


if __name__ == "__main__":
    main()
