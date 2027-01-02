#!/usr/bin/env python3
"""Runs the ROM in the emulator, and reads the screen's text. The emulator has no modem, so the feeds are files.
Then tests the proxy's text cleaning. The ROM must have been built. A few seconds.

  tests/run.py"""

import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build/llvm-mos/release/homemonitor"
sys.path.insert(0, str(ROOT / "src"))
sys.dont_write_bytecode = True
import rss_proxy  # noqa: E402

ROWS = 27


def screens(folder, script, *args):
    """Runs a script. Each line "look" in it gives a screen: a list of rows."""
    dump = f"dump xram:0 {ROWS * 160}"
    (folder / "script.txt").write_text(script.replace("look", dump) + "\npress q\nrun 20\nexpect exit 0\n")
    r = subprocess.run([BUILD / "rp6502-emu", BUILD / "homemonitor.rp6502", "--script", "script.txt", "--", *args], cwd=folder,
                       capture_output=True, text=True, timeout=60)
    assert r.returncode == 0, r.stdout[-300:] + r.stderr
    data = bytes(int(b, 16) for b in re.findall(r"\b[0-9A-F]{2}\b", r.stdout))
    size = ROWS * 160
    assert len(data) % size == 0, len(data)
    return [[data[at + row * 160:at + row * 160 + 160:2].decode("cp850") for row in range(ROWS)] for at in range(0, len(data), size)]


def key(name):
    return f"press {name}\nrun 3\nrelease {name}\nrun 30\n"


def has(screen, *texts):
    for text in texts:
        assert any(text in row for row in screen), f"{text!r} isn't in:\n" + "\n".join(screen)


def demo(folder):
    first, news, down, wrong = screens(folder, "run 150\nlook\n" + key("right") + "look\n" + key("down") * 2 + "look\n" + key("3") + "look")
    has(first, "This is a demo", "3 stories", "Outside temperature", "-6.0°C", "NOW", "11 km/h", "3 Not there")
    has(news, "7 stories", "A home computer from 1982", "do the rest: USB, VGA,")
    has(down, "Sécurité: why HTTPS", "becomes 6.", "«Français»")
    has(wrong, "The file isn't there")


def menu(folder):
    def pad(button):
        return f"pad 0 press {button}\nrun 3\npad 0 release {button}\nrun 30\n"

    opened, on, resumed, tour = screens(folder, "pad 0 connect western sticks\nrun 150\n" + pad("start") + "look\n" + pad("down") + pad("b") + "look\n"
        + key("escape") + key("escape") + "look\n" + pad("start") + pad("down") + pad("a") + "look\n" + pad("select") + pad("home") + pad("start") + pad("up") + "look"
        + "\npad 0 press a\nrun 20\nexpect exit 0")[:4]
    has(opened, "RESUME", "TOUR", "REFRESH", "QUIT")
    for s in (on, resumed, tour):
        assert not any("RESUME" in r for r in s)


def parser(folder):
    long = (ROOT / "tests/hard.xml").read_text().replace("LONG", "Long " * 80).replace("DESCRIPTION", "word " * 400)
    (folder / "hard.xml").write_text(long)
    (folder / "my.txt").write_text("1|Hard|-|0|hard.xml\r\n# no\r\n1|Broken line\r\n0|Old|-|0|hard.xml|<title>|</title>|1")
    a, b = screens(folder, "run 100\nlook\n" + key("end") + "look", "my.txt")
    has(a, "6 stories", "1 Hard", "2 Old", "Brackets [a]] & boldtext", "One Two & 3 < 4 - é", "Spaces and lines ", "AT&T; &bogus; AB \"quotes\" naïve...",
        "Untitled", "No title")
    has(b, "Atom", "-3°C", "Long Long Long", "word word word")
    assert not any("Never" in r or "After" in r or "Image" in r for r in a + b)


def many(folder):
    # As many feeds and stories as there can be, and then some
    item = "<item><title>Story %d of this feed</title><description>" + "text " * 50 + "</description></item>"
    (folder / "many.xml").write_text("<rss>" + "".join(item % n for n in range(1, 40)) + "</rss>")
    (folder / "ten.txt").write_text("".join(f"1|Feed {n}|-|0|many.xml\n" for n in range(1, 13)))
    a, b, c = screens(folder, "run 600\nlook\n" + key("0") + "look\n" + key("r") + "run 600\n" + key("end") + "look", "ten.txt")
    has(a, "Feed 10", "Story 1 of")
    has(b, "Story 1 of this feed")
    has(c, "Story ", "Feed 10")
    assert not any("Feed 11" in r or "Loading" in r for r in a + c)


def proxy(_):
    p, p_date = rss_proxy.plain, rss_proxy.when
    assert p("<p>One</p><p>T<b>w</b>o &amp; 3</p>", 99) == "One Two & 3"
    assert p("<b>A:</b> 1<br/>\n<b>B:</b> 2<br/>C: 3<br/>D: 4<br/>", 99) == "A: 1; B: 2; C: 3; D: 4"
    assert p("one two three four", 13) == "one two..."
    small = rss_proxy.small('<feed xmlns="http://www.w3.org/2005/Atom"><title>T</title><entry><title>A &amp; B</title><summary>S</summary></entry></feed>'.encode())
    assert b"<item><title>A &amp; B</title><description>S</description></item>" in small, small
    # Several feeds as one: by date, whatever the kind, and with a share for each
    assert p_date("Fri, 01 Jan 2027 10:00:00 EST") == p_date("2027-01-01T15:00:00Z") > p_date("2027-01-01") > p_date("what?")
    busy = [(p_date(f"2027-01-{d:02}"), f"Busy {d}", "text") for d in range(1, 31)]
    quiet = [(p_date("2026-10-09"), "Quiet", "Quiet")]
    found = rss_proxy.together([("", busy), ("Q: ", quiet)])
    assert [t for _, t, _ in found] == [f"Busy {d}" for d in range(30, 23, -1)] + ["Q: Quiet"], found
    assert found[-1][2] == "" and found[0][2] == "text"


def compiler(_):
    r = subprocess.run([sys.executable, ROOT / "tools/check_flags.py", BUILD / "homemonitor.elf"], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout + r.stderr


failed = 0
for test in (demo, menu, parser, many, proxy, compiler):
    with tempfile.TemporaryDirectory() as folder:
        try:
            test(Path(folder))
            print("ok  ", test.__name__)
        except AssertionError as e:
            failed = 1
            print("FAIL", test.__name__, e)
sys.exit(failed)
