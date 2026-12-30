"""Read the public KoG map page. Run with python server.py."""
import json
import re
import time
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs, quote, urlsplit

from playwright.sync_api import Error, sync_playwright

BASE = "https://kog.tw/#p=maps"
READ = """() => ({
    cards: [...document.querySelectorAll('.card a[href*="map="]')].map(a => {
        const card = a.closest('.card');
        const items = card.querySelectorAll('li');
        return [a.innerText.trim(), items[1]?.innerText.trim(),
            card.querySelectorAll('.bi-star-fill').length];
    }),
    rows: [...document.querySelectorAll('table')]
        .filter(t => t.rows[0]?.innerText.trim().split(/\\s+/).join(' ') === 'Rank Time Name')
        .flatMap(t => [...t.rows].slice(1).map(r => [...r.cells].map(c => c.innerText.trim())))
})"""


class SourceError(Exception):
    pass


def leaderboard(rows):
    top = []
    for rank, seconds, player in rows:
        if not re.fullmatch(r"\d+(?:\.\d+)?", seconds):
            raise SourceError("Invalid leaderboard")
        top.append(dict(rank=int(rank), player=player or None, seconds=float(seconds)))
    top.sort(key=lambda entry: entry["rank"])
    if [r["rank"] for r in top] != list(range(1, len(top) + 1)):
        raise SourceError("Incomplete leaderboard")
    return top


READ_PLAYER = """() => {
    const text = el => el?.textContent.trim() || '';
    const list = sel => [...document.querySelectorAll(sel)].map(text).filter(Boolean);
    const rows = sel => [...document.querySelectorAll(sel + ' tbody tr')]
        .map(row => [...row.cells].map(text));
    const skin = new URL(document.querySelector('#playerSkin')?.src || location.href, 'https://kog.tw/');
    return {
        player: text(document.querySelector('.card h2')),
        scores: list('.card:first-child li').slice(0, 3),
        skin: skin.searchParams.get('skin'),
        body: skin.searchParams.get('body_color'),
        feet: skin.searchParams.get('feet_color'),
        aliases: list('#recent_names li'),
        partners: rows('#nav-general table').slice(0, 10),
        duration: text(document.querySelector('#nav-general h6')),
        labels: list('#nav-maps > table thead th'),
        progress: list('#nav-maps > table tbody td'),
        finished: rows('#pills-finished table'),
        unfinished: rows('#pills-unfinished table').map(row => row[0]).filter(Boolean)
    };
}"""


def point_history(response, name):
    """Use only the public monthly series the profile page draws."""
    if not isinstance(response, dict) or not isinstance(response.get("data"), str):
        return []
    info = json.loads(response["data"])
    if info.get("points", {}).get("Name") != name:
        return []
    months = {}
    for entry in info.get("points_over_time") or []:
        label, value = entry.get("label"), entry.get("y")
        if isinstance(label, str) and re.fullmatch(r"[0-9]{4}-(0[1-9]|1[0-2])", label) and type(value) is int:
            months[label] = value
    return sorted(months.items())[-240:]


def profile(name, data):
    if data["player"] != name or len(data["scores"]) != 3:
        raise SourceError("Unconfirmed player")
    for key in ("body", "feet"):
        raw = data.get(key)
        data[key] = int(raw) if raw and re.fullmatch(r"[0-9]{1,8}", raw) and int(raw) <= 0xffffff else None
    scores = [re.findall(r"-?[0-9]+", line.replace(",", "")) for line in data.pop("scores")]
    if not scores[0] or not scores[1] or not scores[2]:
        raise SourceError("Incomplete player points")
    if len(data["labels"]) != len(data["progress"]) or not data["labels"]:
        raise SourceError("Missing completion data")
    if any(len(row) != 4 for row in data["finished"]):
        raise SourceError("Invalid finish list")
    return dict(data, rank=int(scores[0][0]) if len(scores[0]) > 1 else None,
                points=int(scores[0][-1]), fixed=int(scores[1][0]), season=int(scores[2][0]),
                fetched_at=datetime.now(timezone.utc).isoformat())


class KoG:
    def __init__(self, page):
        self.page = page
        self.cache = {}
        self.next_request = 0

    def read(self, url):
        time.sleep(max(0, self.next_request - time.monotonic()))
        page = self.page
        try:
            if page.url == url:
                page.reload(wait_until="commit", timeout=45000)
            else:
                page.goto(url, wait_until="commit", timeout=45000)
            page.wait_for_function("""() => {
                const cards = document.querySelectorAll('.card a[href*="map="]');
                const name = new URLSearchParams(location.hash.slice(1)).get('map');
                if (!name) return cards.length > 1;
                return cards.length === 1 && cards[0].innerText.trim() === name &&
                    /fastest finishers on this map/i.test(document.body.innerText);
            }""", timeout=75000)
            return page.evaluate(READ)
        finally:
            self.next_request = time.monotonic() + 2

    def player(self, name):
        time.sleep(max(0, self.next_request - time.monotonic()))
        history = []

        def capture(request):
            if request.method != "POST" or request.url != "https://kog.tw/api.php":
                return
            try:
                query = request.post_data_json
                if query.get("type") == "players" and query.get("player") == name:
                    history[:] = point_history(request.response().json(), name)
            except (Error, ValueError, TypeError, AttributeError):
                pass  # The graph is optional, even when the site changes.

        self.page.on("requestfinished", capture)
        try:
            # Start from an empty document so a prior player's rows cannot leak across requests.
            self.page.goto("about:blank", wait_until="commit")
            self.page.goto("https://kog.tw/#p=players&player=" + quote(name, safe=""),
                           wait_until="commit", timeout=45000)
            self.page.wait_for_selector("#pills-unfinished table", state="attached", timeout=180000)
            # Names and the chart load separately. Do not wait on graphical assets.
            for _ in range(12):
                self.page.wait_for_timeout(100)
                if history and self.page.query_selector("#recent_names li"):
                    break
            result = profile(name, self.page.evaluate(READ_PLAYER))
            return dict(result, history=history)
        finally:
            self.page.remove_listener("requestfinished", capture)
            self.next_request = time.monotonic() + 2

    def catalog(self):
        now = time.monotonic()
        if None not in self.cache or self.cache[None][0] <= now:
            cards = self.read(BASE)["cards"]
            if len(cards) < 2:
                raise SourceError("Catalog unavailable")
            fetched = datetime.now(timezone.utc).isoformat()
            maps = {n: dict(map=n, difficulty=d, stars=s, fetched_at=fetched)
                    for n, d, s in cards if n and d}
            self.cache = {None: (now + 3600, maps)}
        return self.cache[None][1]

    def get(self, name, limit):
        maps = self.catalog()
        if name not in maps:
            matches = [n for n in maps if n.casefold() == name.casefold()]
            if len(matches) != 1:
                raise KeyError(name)
            name = matches[0]
        result = maps[name].copy()
        if limit:
            now = time.monotonic()
            if name not in self.cache or self.cache[name][0] <= now:
                data = self.read(BASE + "&map=" + quote(name, safe=""))
                if len(data["cards"]) != 1 or data["cards"][0][0] != name:
                    raise SourceError("Map not confirmed by KoG")
                _, difficulty, stars = data["cards"][0]
                if not difficulty or not data["rows"]:
                    raise SourceError("Missing map details or ranking")
                self.cache[name] = (now + 300, dict(map=name, difficulty=difficulty,
                    stars=stars, top=leaderboard(data["rows"]),
                    fetched_at=datetime.now(timezone.utc).isoformat()))
            result = self.cache[name][1].copy()
            result["top"] = result["top"][:limit]
        return result


class Handler(BaseHTTPRequestHandler):
    timeout = 5

    def do_GET(self):
        url = urlsplit(self.path)
        if url.path == "/v1/maps":
            try:
                return self.send_json(200, list(self.server.kog.catalog().values()))
            except (SourceError, Error, ValueError):
                return self.send_json(502, {"error": "KoG catalog unavailable"})
        if url.path != "/v1/map":
            return self.send_json(404, {"error": "Use /v1/map?name=001&limit=10"})
        args = parse_qs(url.query, keep_blank_values=True)
        name = args.get("name", [""])[0]
        limit = args.get("limit", ["10"])[0]
        if not name.strip() or len(name) > 128 or not re.fullmatch("[0-9]{1,2}", limit):
            return self.send_json(400, {"error": "Expected name and limit 0..99"})
        try:
            result = self.server.kog.get(name, int(limit))
        except KeyError:
            return self.send_json(404, {"error": "Map not found"})
        except (SourceError, Error, ValueError) as exc:
            print(str(exc)[:180], flush=True)
            return self.send_json(502, {"error": "KoG data unavailable"})
        self.send_json(200, result)

    def send_json(self, status, result):
        body = json.dumps(result, ensure_ascii=False, allow_nan=False).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


if __name__ == "__main__":
    with sync_playwright() as pw, HTTPServer(("127.0.0.1", 8765), Handler) as server:
        browser = pw.chromium.launch(headless=False)
        context = browser.new_context()
        page = context.new_page()
        server.kog = KoG(page)
        print("http://127.0.0.1:8765/v1/map?name=001", flush=True)
        server.timeout = 0.5
        try:
            while not page.is_closed():
                server.handle_request()
                page.wait_for_timeout(25)
        except (KeyboardInterrupt, Error):
            pass
        finally:
            browser.close()
