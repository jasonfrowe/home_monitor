#!/usr/bin/env python3
"""RSS proxy for the Picocomputer: fetches feeds over HTTPS and serves them over HTTP, trimmed to what the screen can show.

  http://<this computer>:8080/cbc         a small RSS feed: titles and short descriptions, without HTML
  http://<this computer>:8080/cbc?raw=1   the feed as it came

Feeds are kept for a few minutes. If a site can't be reached, the last copy is served.
A feed can be made of several ones, put together by date."""

import html
import re
import threading
import time
import urllib.request
import xml.etree.ElementTree as ET
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone
from email.utils import parsedate_to_datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT = 8080
KEEP = 240         # Seconds. Less than the Picocomputer's 5 minutes, so each update is a new one
TIMEOUT = 10
MAX_ITEMS = 14
MAX_TITLE = 150
MAX_TEXT = 300
MAX_BYTES = 4_000_000

GITHUB = "https://github.com/picocomputer/"

# An address, or a list of them, each with what goes before its titles
FEEDS = {
    "/cbc": "https://www.cbc.ca/webfeed/rss/rss-topstories",
    "/bbc": "https://feeds.bbci.co.uk/news/rss.xml",
    "/wea": "https://weather.gc.ca/rss/weather/45.403_-71.901_e.xml",
    "/slashdot": "https://rss.slashdot.org/Slashdot/slashdotMain",
    "/globe": "https://www.theglobeandmail.com/arc/outboundfeeds/rss/category/canada/?outputType=xml",
    "/atari": [
        ("AtariAge: ", "https://www.atariage.com/news/rss.php"),
        ("Atari Crypt: ", "https://ataricrypt.blogspot.com/feeds/posts/default"),
        ("", "https://news.google.com/rss/search?q=intitle:atari+(game+OR+games+OR+console+OR+retro+OR+arcade)+when:30d&hl=en-CA&gl=CA&ceid=CA:en"),
    ],
    "/pico": [
        ("Firmware: ", GITHUB + "rp6502/releases.atom"),
        ("Firmware change: ", GITHUB + "rp6502/commits/main.atom"),
        ("Examples: ", GITHUB + "examples/commits/main.atom"),
        ("Website: ", GITHUB + "picocomputer.github.io/commits/main.atom"),
        ("llvm-mos: ", "https://github.com/llvm-mos/llvm-mos-sdk/releases.atom"),
    ],
    "/hackaday": "https://hackaday.com/category/retrocomputing/feed/",
}

# Some sites refuse what doesn't look like a browser
HEADERS = {"User-Agent": "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0 Safari/537.36"}

cache = {}  # path: (when, raw, small)
parts = {}  # address: the last stories from it, for feeds made of several
locks = {path: threading.Lock() for path in FEEDS}


def plain(text, most):
    """Text without HTML, in one line, cut at a word."""
    text = re.sub(r"<(script|style)\b.*?</\1>", " ", text or "", flags=re.S | re.I)
    # Readings, such as "Humidity: 85 %<br/>", are kept apart with "; "
    lines = [line for line in re.split(r"<br\s*/?>", text, flags=re.I) if line.strip()]
    if len(lines) > 3 and sum(":" in line for line in lines) > len(lines) / 2:
        text = "; ".join(line.strip() for line in lines)
    text = re.sub(r"</?(?:p|br|div|li|ul|ol|tr|td|h\d)\b[^>]*>", " ", text, flags=re.I)
    text = html.unescape(re.sub(r"</?[a-zA-Z!][^>]*>", "", text))
    text = " ".join(text.split())
    if len(text) > most:
        text = text[:most - 3].rsplit(" ", 1)[0].rstrip(" ,;:.") + "..."
    return text


def when(text):
    """A date of RSS or Atom. The oldest there is, if it can't be read."""
    text = text.strip()
    for read in (datetime.fromisoformat, parsedate_to_datetime):
        try:
            date = read(text)
            return date if date.tzinfo else date.replace(tzinfo=timezone.utc)
        except (ValueError, TypeError):
            pass
    return datetime.min.replace(tzinfo=timezone.utc)


def stories(raw):
    """The feed's title, and (date, title, text) of each story. Reads RSS, RDF and Atom."""
    def name(e):
        return e.tag.rsplit("}", 1)[-1] if isinstance(e.tag, str) else ""

    def child(e, *names):
        for n in names:
            for c in e:
                if name(c) == n:
                    return "".join(c.itertext())
        return ""

    root = ET.fromstring(raw)
    top = next((e for e in root if name(e) == "channel"), root)
    found = [(when(child(e, "pubDate", "published", "updated", "date")), plain(child(e, "title"), MAX_TITLE),
              plain(child(e, "description", "summary", "content"), MAX_TEXT))
             for e in root.iter() if name(e) in ("item", "entry")]
    if not found:
        raise ValueError("no items")
    return plain(child(top, "title"), MAX_TITLE), found


def written(title, found):
    """A short RSS 2.0 feed."""
    out = ['<?xml version="1.0" encoding="UTF-8"?>\n<rss version="2.0"><channel>\n<title>%s</title>\n' % html.escape(title, quote=False)]
    for _, title, text in found[:MAX_ITEMS]:
        out.append("<item><title>%s</title><description>%s</description></item>\n"
                   % (html.escape(title, quote=False), html.escape(text, quote=False)))
    out.append("</channel></rss>\n")
    return "".join(out).encode()


def small(raw):
    """The feed as a short one, in its own order."""
    return written(*stories(raw))


def together(sources):
    """(what goes before the titles, stories) of several feeds as one list, the newest first. Each has the same share, or a busy one
    would leave no room for the others."""
    share = -(-MAX_ITEMS // len(sources))
    found = []
    for before, some in sources:
        for date, title, text in sorted(some, key=lambda s: s[0], reverse=True)[:share]:
            # Google News and GitHub have the title as the text, too
            if text[:30] == title[:30] and len(text) < len(title) + 20:
                text = ""
            found.append((date, before + title, text))
    return sorted(found, key=lambda s: s[0], reverse=True)


def fetch(address):
    request = urllib.request.Request(address, headers=HEADERS)
    with urllib.request.urlopen(request, timeout=TIMEOUT) as response:
        return response.read(MAX_BYTES)


def fetch_several(path):
    """All at the same time, as the Picocomputer doesn't wait long."""
    def one(source):
        before, address = source
        try:
            parts[address] = stories(fetch(address))[1]
        except Exception as e:
            print(f"{path}: {address}: {e}")
        return before, parts.get(address, [])

    with ThreadPoolExecutor(len(FEEDS[path])) as pool:
        found = together(list(pool.map(one, FEEDS[path])))
    if not found:
        raise ValueError("none of its feeds can be read")
    return written(path[1:], found)


def get(path):
    with locks[path]:
        old = cache.get(path)
        if old and time.monotonic() - old[0] < KEEP:
            return old
        try:
            if isinstance(FEEDS[path], list):
                raw = fetch_several(path)
                new = (time.monotonic(), raw, raw)
            else:
                raw = fetch(FEEDS[path])
                try:
                    new = (time.monotonic(), raw, small(raw))
                except (ET.ParseError, ValueError) as e:
                    print(f"{path}: can't trim it, {e}")
                    new = (time.monotonic(), raw, raw)
            cache[path] = new
            print(f"{path}: {len(raw)} bytes, {len(new[2])} trimmed")
            return new
        except Exception as e:
            print(f"{path}: {e}")
            if old:
                return old
            raise


class Handler(BaseHTTPRequestHandler):
    timeout = 20

    def do_GET(self):
        path, _, query = self.path.partition("?")
        if path not in FEEDS:
            self.send_error(404, "No such feed")
            return
        try:
            _, raw, trimmed = get(path)
        except Exception:
            self.send_error(502, "Can't get the feed")
            return
        data = raw if query == "raw=1" else trimmed
        self.send_response(200)
        self.send_header("Content-Type", "application/rss+xml; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


if __name__ == "__main__":
    print(f"RSS proxy on port {PORT}")
    ThreadingHTTPServer(("", PORT), Handler).serve_forever()
