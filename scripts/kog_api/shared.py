"""Shared KoG API. Run behind a TLS reverse proxy, never expose the browser."""
import json
import logging
import os
import queue
import re
import sqlite3
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

from server import KoG, sync_playwright

CATALOG_TTL = 3600
RANK_TTL = 300
PLAYER = "\x00player:"
DB = os.environ.get("KOG_CACHE", "maps.sqlite3")


class Cache:
    def __init__(self, path):
        self.lock = threading.Lock()
        self.pending = {}
        self.jobs = queue.Queue(maxsize=8)
        self.retry = {}
        self.db = sqlite3.connect(path, check_same_thread=False)
        self.db.execute("CREATE TABLE IF NOT EXISTS cache (key TEXT PRIMARY KEY, updated REAL, body TEXT)")

    def read(self, key):
        with self.lock:
            row = self.db.execute("SELECT updated, body FROM cache WHERE key=?", (key,)).fetchone()
        if not row:
            return None, False
        ttl = RANK_TTL if key else CATALOG_TTL
        return json.loads(row[1]), time.time() >= row[0] + ttl

    def save(self, key, value):
        body = json.dumps(value, ensure_ascii=False, allow_nan=False, separators=(",", ":"))
        with self.lock, self.db:
            if key.startswith(PLAYER):
                self.db.execute("DELETE FROM cache WHERE key IN (SELECT key FROM cache WHERE substr(cast(key as blob),1,1)=x'00' ORDER BY updated DESC LIMIT -1 OFFSET 499)")
            self.db.execute("INSERT OR REPLACE INTO cache VALUES (?, ?, ?)", (key, time.time(), body))

    def schedule(self, key):
        with self.lock:
            if key in self.pending:
                return self.pending[key]
            if len(self.retry) > 256:
                self.retry = {k: t for k, t in self.retry.items() if t > time.monotonic()}
            if self.retry.get(key, 0) > time.monotonic():
                return None
            event = threading.Event()
            try:
                self.jobs.put_nowait(key)
            except queue.Full:
                return None
            self.pending[key] = event
            return event

    def is_pending(self, key):
        with self.lock:
            return key in self.pending

    def finish(self, key, ok):
        with self.lock:
            if ok:
                self.retry.pop(key, None)
            else:
                self.retry[key] = time.monotonic() + (60 if key else 900)
            self.pending.pop(key).set()

    def get(self, key, wait=32):
        data, stale = self.read(key)
        if data is not None and not stale:
            return data, False
        if data is not None and not key and wait:
            return data, True  # background catalog job refreshes stale snapshots
        event = self.schedule(key)
        if key.startswith(PLAYER) and data is not None:
            return data, True  # Show the previous profile while the worker refreshes it.
        # Keep the catalog fast when refreshing. For ranks, prefer a fresh
        # response, falling back to the last successful snapshot on failure.
        if event and (key or data is None):
            event.wait(wait)
            return self.read(key)
        return data, stale


def browser_worker(cache):
    # Playwright objects never cross threads. One queue bounds the upstream load.
    with sync_playwright() as pw:
        browser = reader = None
        while True:
            try:
                key = cache.jobs.get(timeout=45)
            except queue.Empty:
                if browser:
                    browser.close()
                    browser = reader = None
                continue
            ok = False
            try:
                data, stale = cache.read(key)
                if data is None or stale:
                    if not browser:
                        browser = pw.chromium.launch(headless=False, chromium_sandbox=True,
                                                     args=["--disable-gpu", "--disable-background-networking", "--window-size=800,600"])
                        page = browser.new_page(viewport={"width": 800, "height": 600})
                        # Only text and tables are used. Avoid decoding the entire map gallery.
                        page.route(re.compile(r"\.(?:png|jpg|gif|webp|woff2?|ttf)(?:\?|$)", re.I), lambda route: route.abort())
                        reader = KoG(page)
                    if key.startswith(PLAYER):
                        result = reader.player(key[len(PLAYER):])
                        if data and not result.get("history") and data.get("history"):
                            result["history"] = data["history"]
                            result["history_cached"] = True
                    elif key:
                        # Reuse the validated catalog even after an idle browser
                        # restart. Only the hourly job needs the full maps page.
                        catalog, _ = cache.read("")
                        if key not in catalog:
                            raise KeyError("Map removed from catalog")
                        reader.cache[None] = (time.monotonic() + CATALOG_TTL, catalog)
                        reader.cache.pop(key, None)
                        result = reader.get(key, 99)
                    else:
                        reader.cache.clear()
                        result = reader.catalog()
                        if len(result) < 100:
                            raise ValueError("Incomplete KoG catalog")
                    cache.save(key, result)
                ok = True
            except Exception as exc:
                if key.startswith(PLAYER):
                    logging.warning("Player refresh failed (%s)", type(exc).__name__)
                else:
                    logging.exception("KoG refresh failed")
                if browser:
                    try:
                        browser.close()
                    except Exception:
                        logging.exception("Browser close failed")
                browser = reader = None
                time.sleep(2)
            finally:
                cache.finish(key, ok)


def handle(cache, path):
    url = urlsplit(path)
    if url.path == "/v1/player":
        names = parse_qs(url.query, keep_blank_values=True).get("name", [])
        if len(names) != 1 or not names[0].strip() or len(names[0].encode()) > 16 or not names[0].isprintable():
            return 400, {"error": "Expected a DDNet player name"}
        key = PLAYER + names[0]
        data, stale = cache.get(key, wait=2)
        if not data and cache.is_pending(key):
            return 202, {"pending": True}
        if not data:
            return 503, {"error": "Player unavailable"}
        return 200, dict(data, stale=stale, refreshing=stale and cache.is_pending(key))
    if url.path not in ("/v1/maps", "/v1/map"):
        return 404, {"error": "Not found"}
    catalog, stale = cache.get("")
    if not catalog:
        return 503, {"error": "Catalog unavailable"}
    if url.path == "/v1/maps":
        return 200, list(catalog.values())
    args = parse_qs(url.query, keep_blank_values=True)
    name = args.get("name", [""])[0]
    limit = args.get("limit", ["10"])[0]
    if not name or len(name) > 128 or not re.fullmatch("[0-9]{1,2}", limit):
        return 400, {"error": "Expected name and limit 0..99"}
    # Only canonical names from the public catalog may reach the browser.
    if name not in catalog:
        matches = [n for n in catalog if n.casefold() == name.casefold()]
        if len(matches) != 1:
            return 404, {"error": "Map not found"}
        name = matches[0]
    if not int(limit):
        return 200, dict(catalog[name], stale=stale)
    result, stale = cache.get(name)
    if not result:
        return 503, {"error": "Ranking unavailable"}
    return 200, dict(result, top=result["top"][:int(limit)], stale=stale)


class Handler(BaseHTTPRequestHandler):
    timeout = 5

    def do_GET(self):
        try:
            status, data = handle(self.server.cache, self.path)
        except ValueError:
            status, data = 400, {"error": "Bad request"}
        body = json.dumps(data, ensure_ascii=False, allow_nan=False, separators=(",", ":")).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def log_message(self, *args):
        pass


class Api(ThreadingHTTPServer):
    request_queue_size = 32

    def service_actions(self):
        if not self.worker.is_alive():
            raise RuntimeError("Browser worker stopped")
        if time.monotonic() >= self.check_at:
            self.check_at = time.monotonic() + 60
            self.cache.get("", wait=0)


if __name__ == "__main__":
    with Api(("127.0.0.1", 8765), Handler) as api:
        api.cache = Cache(DB)
        api.worker = threading.Thread(target=browser_worker, args=(api.cache,), daemon=True)
        api.worker.start()
        api.check_at = time.monotonic() + 180 if api.cache.read("")[0] else 0
        api.serve_forever()
