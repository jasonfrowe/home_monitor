#!/usr/bin/env python3
"""RSS proxy for the Picocomputer: fetches feeds over HTTPS and serves them over HTTP, trimmed to what the screen can show.

  http://<this computer>:8080/cbc         a small RSS feed: titles and short descriptions, without HTML
  http://<this computer>:8080/cbc?raw=1   the feed as it came

Feeds are kept for a few minutes. If a site can't be reached, the last copy is served."""

import html
import re
import threading
import time
import urllib.request
import xml.etree.ElementTree as ET
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT = 8080
KEEP = 240         # Seconds. Less than the Picocomputer's 5 minutes, so each update is a new one
TIMEOUT = 10
MAX_ITEMS = 14
MAX_TITLE = 150
MAX_TEXT = 300
MAX_BYTES = 4_000_000

FEEDS = {
    "/cbc": "https://www.cbc.ca/webfeed/rss/rss-topstories",
    "/bbc": "https://feeds.bbci.co.uk/news/rss.xml",
    "/wea": "https://weather.gc.ca/rss/weather/45.403_-71.901_e.xml",
    "/slashdot": "https://rss.slashdot.org/Slashdot/slashdotMain",
}

# Some sites refuse what doesn't look like a browser
HEADERS = {"User-Agent": "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0 Safari/537.36"}

cache = {}  # path: (when, raw, small)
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


def small(raw):
    """The feed as a short RSS 2.0 one. Reads RSS, RDF and Atom."""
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
    out = ['<?xml version="1.0" encoding="UTF-8"?>\n<rss version="2.0"><channel>\n<title>%s</title>\n'
           % html.escape(plain(child(top, "title"), MAX_TITLE), quote=False)]
    items = [e for e in root.iter() if name(e) in ("item", "entry")]
    if not items:
        raise ValueError("no items")
    for e in items[:MAX_ITEMS]:
        title, text = plain(child(e, "title"), MAX_TITLE), plain(child(e, "description", "summary", "content"), MAX_TEXT)
        out.append("<item><title>%s</title><description>%s</description></item>\n"
                   % (html.escape(title, quote=False), html.escape(text, quote=False)))
    out.append("</channel></rss>\n")
    return "".join(out).encode()


def get(path):
    with locks[path]:
        old = cache.get(path)
        if old and time.monotonic() - old[0] < KEEP:
            return old
        try:
            request = urllib.request.Request(FEEDS[path], headers=HEADERS)
            with urllib.request.urlopen(request, timeout=TIMEOUT) as response:
                raw = response.read(MAX_BYTES)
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
