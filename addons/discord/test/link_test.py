"""What the link does when AWS, the board or the memory card misbehave. The post office is played by this file."""
import asyncio
import json
import os
import sys
import tempfile

import aiohttp
from aiohttp import web

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import tinyou_link as L  # noqa: E402

L.SOON = L.QUIET = .02
L.PATIENCE = .3
KEY, bad = "tinyou:abcdefgh." + "K" * 43, 0


def ok(x, what):
    global bad
    bad += not x
    if not x:
        print("FAILED", what)


def days():
    from datetime import date, timedelta as T
    d = date(2028, 2, 29)
    ok(L.is_on(d, 2, date(2029, 2, 28)) and L.is_on(d, 2, date(2032, 2, 29)) and not L.is_on(d, 2, date(2032, 2, 28)) and not L.is_on(d, 2, date(2027, 2, 28)), "29 February")
    ok(L.is_on(d, 1, d + T(7)) and not L.is_on(d, 1, d + T(8)) and not L.is_on(d, 1, d - T(7)) and L.is_on(d, 0, d) and not L.is_on(d, 0, d + T(7)), "weekly and once")


async def main():
    days()
    now, box, answer = [1.79e9], [], {"send": 200, "inbox": None}

    async def page(q):
        r = web.StreamResponse()
        await r.prepare(q)
        text = {"config.js": "self.TINYOU=" + json.dumps({"api": base + "/"}) + ";\n", "words.js": 'const WORDS={"actions":[["hug","x","Hug"]],"say":{},"act":{}};\n' + "//" + "x" * 3000}[q.match_info["n"]]
        for i in (0, 1):                                                  # in two pieces, as the internet likes to do
            await r.write(text.encode()[i * 40:40 if not i else None])
            await asyncio.sleep(.05)
        return r

    async def send(_):
        if answer["send"] == 200: box.append(1)
        return web.json_response({}, status=answer["send"])

    async def inbox(_):
        return web.Response(text=answer["inbox"], content_type="application/json") if answer["inbox"] is not None else web.json_response({"said": [], "waiting": len(box)})
    app = web.Application(); app.add_routes([web.post("/send", send), web.post("/inbox", inbox), web.get("/{n}", page)])
    run = web.AppRunner(app); await run.setup(); site = web.TCPSite(run, "127.0.0.1", 0); await site.start(); base = f"http://127.0.0.1:{site._server.sockets[0].getsockname()[1]}"
    async with aiohttp.ClientSession() as http:
        make = lambda: L.Link(json.dumps({"page": base, "code": KEY}), tempfile.mkdtemp() + "/t.json", http, None, lambda: now[0])
        k = make()
        for _ in range(100): await k.look(); now[0] += 25
        ok(len(box) == 1, f"one hello waits, not {len(box)}")
        answer["send"] = 429; k.waiting = 0; box.clear(); now[0] += 999; await k.look(); ok(not k.data["gone"], "a full mailbox does not end the link")
        answer["send"] = 401; now[0] += 999; await k.look(); ok(k.data["gone"], "a refused key does")
        answer["send"] = 200; k = make(); k.save(linked=True)
        ok(await k.send("hug") == L.Old and not box, "an older screen would take it for the partner's"); k.save(relays=True)
        ok([await k.send("hug") for _ in range(12)].count(L.Sent) == L.MOST and len(box) == L.MOST, "it leaves room for the phones")
        box.clear(); k = make(); k.save(linked=True); shown = []

        async def show(a): shown.append(a)
        task = asyncio.create_task(k.run(show))
        for t in ("null", "[]", "nope", '{"said":[{"n":"x","c":"y"}]}', '{"said":[{"n":-5,"c":"y"},{"n":1.5,"c":"y"},{"n":7,"c":null}]}', '{"said":5}'):
            answer["inbox"] = t; k.wake.set(); await asyncio.sleep(.05); ok(not task.done(), "still running after " + t)
        code, tries = k.keys, []
        n = int(now[0] * 1000); box.clear()
        said = [{"n": n, "c": L.to64(code.down.encrypt(code._terms(n, "down")[0], b"v=1&say=heart&by=A", code._terms(n, "down")[1]))}]

        async def broken(a):
            tries.append(a)
            if len(tries) < 3: raise OSError
        task.cancel(); answer["inbox"] = json.dumps({"said": said, "waiting": 0}); task = asyncio.create_task(k.run(broken)); await asyncio.sleep(.6)
        ok(len(tries) == 3 and tries[0] == tries[2], f"what Discord refuses comes again, then not any more: {len(tries)}")
        path, k.path = k.path, "/nowhere/x"; answer["inbox"] = None; k.pinged = 0; k.wake.set(); await asyncio.sleep(.1); ok(not task.done(), "and with a full memory card")
        k.path = path; task.cancel()
    await run.cleanup()
    print("link:", "failed" if bad else "ok"); sys.exit(bool(bad))
asyncio.run(main())
