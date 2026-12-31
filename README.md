# Home Monitor

News and weather on the [Picocomputer 6502](https://picocomputer.github.io/), over WiFi. It reads RSS and Atom feeds, up to ten, and keeps them up to date.

<!-- rp6502
preset: llvm-mos/Release
publish: homemonitor.zip
frames: 240
-->
[![Home Monitor showing a feed, the weather and the time](images/Screenshot.png)](https://jasonfrowe.github.io/home_monitor/homemonitor/)

▶ **[Try the demo in your browser](https://jasonfrowe.github.io/home_monitor/homemonitor/)** (a browser has no modem, so its feeds are made up)

- **All feeds are loaded at the start**, half a second for each, and again every 5 minutes. Changing to another one takes no time.
- **The time, and the temperature** of your weather station, in large digits. Its other readings are always on the screen too.
- **The tour** goes through all stories by itself, for a screen on the wall.
- A dot marks a feed with something new. The bar under the title shows when the feed is read again.

You need a Picocomputer with WiFi (RIA-W), and firmware 0.47 or newer.

## Controls

| Key | Gamepad | |
|---|---|---|
| Left, Right, Tab, 1-9, 0 | D-pad | Another feed |
| Up, Down | D-pad | Another story. All of its text is shown |
| PgUp, PgDn, Home, End | | Further |
| R | A | Read all feeds again |
| Space | X | The tour |
| Esc | Start | The menu: tour, refresh, and quit |
| Q | | Quit at once |

## Setting it up

1. In the monitor, connect to WiFi. `help set` has the time zone and more.

   ```text
   SET RF 1
   SET SSID your_network_name
   SET PASS your_network_password
   STATUS
   ```
2. Change `feeds.txt` to the feeds you want.
3. Copy it and `homemonitor.rp6502` to the same folder of a USB drive, and `load homemonitor.rp6502` there. Another list: `load homemonitor.rp6502 other.txt`.

### feeds.txt

A line for each feed, and `#` before a comment:

```text
Type|Name|Host|Port|Path
0|Weewx|192.168.1.40|80|/weewx/rss.xml
1|Slashdot|192.168.1.50|8080|/slashdot
```

- **Type**: `0` for a weather station such as [WeeWX](https://weewx.com/), whose first readings are always shown, or `1`.
- **Host**: a name or an address. With `-`, the path is a file on the drive.
- The files of older versions work too: the fields after the path aren't used any more.

Text like `Humidity: 85 %; Wind: 21 km/h; Pressure: 101 kPa` is shown as a table, in any feed.

### HTTPS: the proxy

Most sites want HTTPS, which the Picocomputer doesn't have. `src/rss_proxy.py` runs on another computer in your network, such as a Raspberry Pi: it fetches the feeds and hands them on, without HTML
and with only what fits on the screen. Slashdot goes from 63 KB to 6. It needs Python 3 and nothing else. `FEEDS`, near its top, has the addresses, and [Proxy_notes.md](Proxy_notes.md) says how to start it as a service.
`/slashdot?raw=1` gives a feed as it came.

## Building

With [llvm-mos and CMake](https://picocomputer.github.io/sdk.html#installing-the-prerequisites):

```bash
cmake --preset llvm-mos/Release
cmake --build --preset llvm-mos/Release
python3 tests/run.py
```

That makes `build/llvm-mos/release/homemonitor/homemonitor.rp6502`. The tests run it in the emulator, with files for feeds.

## How it works

- **The modem** dials from its own name: opening `AT:E0\N0Dhost:port` turns the echo off, chooses plain TCP, and calls. `feeds.c` then asks for the feed, and stops as soon as it has the last byte.
- **The parser** (`story.c`) takes the feed as it comes, 128 bytes at a time, so its size doesn't matter. It undoes CDATA, entities, HTML and UTF-8, and keeps titles and texts in XRAM.
- **There's a slot in XRAM** for each feed, and a spare one. A feed is read into the spare one, so the old stories stay until the new ones are complete.
- **Nothing takes long**: each turn of the main loop draws one row, or reads one piece. So the keys always work.
- **The screen** is 640x480: text in 16 colors, and a band of 2-bit graphics with a palette for every 4 lines, which is the gradient.
- `tools/gen_art.py` makes the fonts: [Barlow](https://github.com/jpt/barlow) (SIL Open Font License) and the Picocomputer's own (BSD-3-Clause). The licenses are in `images/`.
