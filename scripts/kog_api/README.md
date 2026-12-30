# KoG map API

ExoraClient uses the shared [HTTPS catalog](https://pnvkeyftg.lol/exora/kog/v1/maps)
and [map records](https://pnvkeyftg.lol/exora/kog/v1/map?name=001&limit=10).
Players do not need a local server. The game sends the map name when opening
the KoG map card. Opening an individual KoG profile sends the selected nickname
to the shared service via GET /v1/player?name=EL. DDNet profiles use ddnet.org directly.
The shared endpoint returns points, ranks, progress, teammates and map lists.
HTTP 202 means the profile is queued. Retry after a short delay. HTTP 503 means
no cached profile is available after a failure. On HTTP 200, show the snapshot
immediately. When stale and refreshing are true, request an update after six seconds.
The optional history array contains [YYYY-MM, points] pairs from the public chart.
If history_cached is true, this series comes from an earlier successful read.
The body and feet fields contain optional skin colors in DDNet format.

The bundled catalog contains 1,104 maps as of 2026-12-27 UTC. Open F1 and use
`xc_kog_maps`, `xc_kog_maps 001` or `xc_kog_maps Hard 2` to search it.
On a KoG server, open Esc and click the map name for the top ten.

## Shared service

`shared.py` imports the public page reader from `server.py`. Use a dedicated
unprivileged account, a Python virtual environment with Playwright, Chromium
and Xvfb. See `exora-kog.service` for the working directory and environment.
Place a rate-limiting HTTPS reverse proxy in front of the loopback listener.
The public prefix `/exora/kog/v1/` maps to `http://127.0.0.1:8765/v1/`.

The service refreshes the catalog hourly and requested leaderboards after
five minutes. A single worker handles the bounded queue and merges concurrent
requests for the same map. SQLite preserves completed responses across restarts.
If refresh fails, the last available map result has `stale: true`, with its
original UTC `fetched_at`. An uncached failure returns HTTP 503. Cloudflare
or changes to the site can interrupt updates.

Run `python -m unittest test_shared` here to test the cache and API offline.

## Local development only

Run from this directory with Python 3.12 and a desktop session.

```sh
python -m pip install playwright==1.66.1
python -m playwright install chromium --no-shell
python server.py
```

Leave the dedicated Chromium window open. The first request loads the public
[KoG catalog](https://kog.tw/#p=maps). Close the window or press Ctrl+C to stop.
No account required. This unofficial reader depends on the website layout and availability.

- [GET /v1/maps](http://127.0.0.1:8765/v1/maps) returns the catalog, cached for one hour.
- [GET /v1/map?name=001&limit=10](http://127.0.0.1:8765/v1/map?name=001&limit=10)
  returns map, difficulty, stars, fetched_at (UTC) and top, cached for five minutes.
  Each entry has rank, player (null if blank) and seconds. Use a URL-encoded map
  name and keep leading zeros. Limit defaults to 10, maximum 99. Zero skips the
  leaderboard and uses catalog data only.

The server listens on loopback only. Call it from a local application or backend.
Requests are serialized with a two-second pause between website loads.
HTTP 400 means invalid input, 404 unknown map, 502 unavailable or unreadable data
(including missing ranking tables). A website verification prompt may interrupt loading.
