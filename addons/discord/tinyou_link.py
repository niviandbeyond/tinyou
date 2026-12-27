"""The Raspberry Pi's locked line to the desk screen, through the same post office as the phones.

The Pi is one more "phone" with a key of its own, so it can be removed on the desk screen like any other. The key comes over
the USB cable (tinyou-link). The screen treats it as the second voice of its owner: what the Pi sends goes on to the partner's phone as
from them, and the Pi hears that the partner sent something, and which button it was, never typed words.
It may read the shared calendar, because the two people want to see it in Discord. The calendar's key stays in memory only.
The same rules for the locks are in cloud/page/keys.js and board/Tinyou/src/tinypeople/Lock.cpp.

    link = Link(key_text, "/var/lib/mybot/tinyou.json", http)       # http = an aiohttp.ClientSession
    asyncio.create_task(link.run(show))                             # show(answer) is awaited for each answer
    await link.send("bighug")                                       # Sent, Full, Unlinked, Offline or Old
"""
import asyncio
import base64
import hashlib
import json
import os
import re
import time
from collections import namedtuple
from datetime import date, datetime, timedelta
from urllib.parse import parse_qs, quote

import aiohttp
from cryptography.exceptions import InvalidTag
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.hashes import SHA256
from cryptography.hazmat.primitives.kdf.hkdf import HKDF

NOTE_BYTES = 100
MOST = 10                           # so many of ours may wait. The mailbox holds 60, and the phones need it too
SOON, QUIET = 4, 60                 # seconds between two looks: just after something was sent, and the rest of the day
PING = 600                          # how often the screen is asked how it is. Each time costs a few requests at AWS
GRACE = 30                          # so long something may wait before we say that the screen is offline
PATIENCE = 25                       # so long a message waits for the first answer of the screen
PAIRING = 240                       # so long the post office may not know a new key yet
Sent, Full, Unlinked, Offline, Old = "sent", "full", "unlinked", "offline", "old"
DAY0 = date(1970, 1, 1)
Plan = namedtuple("Plan", "day minute repeat text done by fixed")      # day = the next time; minute = None for a whole day; repeat 0 once, 1 weekly, 2 yearly; done = finished on that day
Answer = namedtuple("Answer", "id by text n", defaults=("", 0))            # id: "got" = the partner by sent the button text, or a typed note when text is "text"; "due" and "done" are about the calendar, with its words in text; "gone" = removed on the screen
PAGE = re.compile(r"https://[a-z0-9.-]+\.amplifyapp\.com|http://127\.0\.0\.1:\d+")
POST = re.compile(r"https://[a-z0-9]+\.lambda-url\.[a-z0-9-]+\.on\.aws/|http://127\.0\.0\.1:\d+/")


def to64(b):
    return base64.urlsafe_b64encode(b).decode().rstrip("=")


def from64(s):
    return base64.urlsafe_b64decode(s + "=" * (-len(s) % 4))


def is_on(first, repeat, day):
    """Does a reminder that starts on first come on day? The same as Diary::on on the board."""
    if day <= first or not repeat:
        return day == first
    if repeat == 1:
        return (day - first).days % 7 == 0
    leap = day.year % 4 == 0 and (day.year % 100 != 0 or day.year % 400 == 0)
    return (day.month, day.day) == ((2, 28) if (first.month, first.day) == (2, 29) and not leap else (first.month, first.day))


class Keys:
    def __init__(self, code):
        m = re.fullmatch(r"tinyou:([a-z2-9]{8})\.([\w-]{43})", code, re.A)
        if not m:
            raise ValueError("not a code from the desk screen")
        root = from64(m[2])
        part = lambda what: HKDF(SHA256(), 32, None, what).derive(root)  # noqa: E731
        self.id, self.up, self.down, self.token = m[1], AESGCM(part(b"tinyou up")), AESGCM(part(b"tinyou down")), to64(part(b"tinyou auth"))
        self.mark = hashlib.sha256(root).hexdigest()[:16]        # tells one key from the next, says nothing about it

    def _terms(self, n, way):
        return n.to_bytes(12, "big"), f"tinyou|{self.id}|{n}|{way}".encode()

    def lock(self, n, words):
        nonce, with_ = self._terms(n, "up")
        return to64(self.up.encrypt(nonce, words.encode(), with_))

    def open(self, n, c):
        nonce, with_ = self._terms(n, "down")
        return self.down.decrypt(nonce, from64(c), with_).decode()


class Link:
    def __init__(self, key, path, http, status=None, clock=time.time):
        """key: what tinyou_pair.py saved. path: a file of our own for what must survive a restart. status: a file for the Pi's own screen, or None."""
        d = json.loads(key)
        if not PAGE.fullmatch(d["page"].rstrip("/")):
            raise ValueError("not a Tinyou page")
        self.page, self.keys, self.http, self.path, self.status, self.clock = d["page"].rstrip("/"), Keys(d["code"]), http, path, status, clock
        self.data = {"mark": self.keys.mark, "since": self.clock(), "last": 0, "linked": False, "gone": False, "relays": False, "seen": 0, "awake": None, "message": 0, "got": []}
        try:
            with open(path) as f:
                old = json.load(f)
            if old["mark"] == self.keys.mark:
                self.data.update({k: old[k] for k in self.data if k in old})
        except (OSError, ValueError, KeyError, TypeError):
            pass
        self.words, self.api, self.read_at = None, None, 0       # from the page, so new words need no update here
        self.waiting, self.busy_until, self.pinged, self.greeted = 0, 0, 0, 0
        self.stuck = 0                                           # since when something waits that the last looks have seen, 0 = nothing
        self.took, self.absent = 0, False                        # how often it took something; it did not answer when asked
        self.failed = {}                                         # answers that could not be shown, and how often
        self.calendar, self.asked = None, 0                       # its key, which the screen sends with its hello
        self.wake = asyncio.Event()
        self.counting = asyncio.Lock()                           # so a message sent during a look is not counted as taken

    @property
    def linked(self):
        return self.data["linked"] and not self.data["gone"]

    @property
    def online(self):
        """The screen took everything, and answered not long ago."""
        return self.linked and self.lately and not self.absent and not (self.stuck and self.clock() - self.stuck > GRACE)

    @property
    def lately(self):
        return self.clock() - self.data["seen"] < PING + 3 * QUIET

    async def there(self, ask=True):
        """Finds out now whether the screen is there: it takes what waits, or answers. False = nothing came in time."""
        if not self.linked:
            return False
        seen, began = self.data["seen"], self.took
        if ask:
            if self.clock() - seen < 20 and not self.waiting:
                return True
            self.pinged = 0
        self.busy_until = max(self.busy_until, self.clock() + PATIENCE)
        self.wake.set()
        end = asyncio.get_running_loop().time() + PATIENCE
        while asyncio.get_running_loop().time() < end:
            if self.data["seen"] != seen or (self.took != began and not ask):      # what it took may have been older; its answer tells more
                return True
            await asyncio.sleep(.2)
        self.absent = self.took == began
        return not self.absent

    def save(self, **changes):
        new = {**self.data, **changes}
        with open(self.path + ".new", "w") as f:
            json.dump(new, f)
        os.replace(self.path + ".new", self.path)
        self.data = new                                          # only what is really kept

    async def look_up(self):
        """The words and the address of the post office."""
        if self.words and self.clock() - self.read_at < 21600:
            return
        try:
            found = {}
            for file, name in (("config.js", "TINYOU"), ("words.js", "WORDS")):
                async with self.http.get(f"{self.page}/{file}", allow_redirects=False, timeout=aiohttp.ClientTimeout(total=20)) as r:
                    text = ""
                    if r.status == 200:
                        whole = b""
                        while len(whole) < 200_000 and (part := await r.content.read(50_000)):      # one read gives only what is there already
                            whole += part
                        text = whole.decode()
                found[name] = json.JSONDecoder().raw_decode(text, text.index(name + "=") + len(name) + 1)[0]
            if not POST.fullmatch(found["TINYOU"]["api"]):
                raise ValueError("odd address")
            w = found["WORDS"]
            actions = {a: (e, l) for a, e, l in w["actions"]}
            low = {a for a, v in w["act"].items() if len(v) > 2}
            self.words = {"theirs": {**{a: tuple(v[:2]) for a, v in w["act"].items()}, **actions}, "low": low, "after": w.get("after", {}), "say": {k: tuple(v) for k, v in w["say"].items() if k != "text"}}
            self.api, self.read_at = found["TINYOU"]["api"], self.clock()
        except (ValueError, KeyError, TypeError, AttributeError, aiohttp.ClientError, asyncio.TimeoutError):
            if not self.words:
                raise ConnectionError("The Tinyou page did not answer") from None

    async def _call(self, what, body):
        await self.look_up()
        async with self.http.post(self.api + what, json=body, headers={"x-id": self.keys.id, "x-token": self.keys.token}, allow_redirects=False, timeout=aiohttp.ClientTimeout(total=15)) as r:
            if r.status in (401, 429):
                return r.status, {}
            if r.status != 200:
                raise ConnectionError(f"the post office answered {r.status}")
            return 200, await r.json(content_type=None)

    async def _post(self, words):
        n = max(self.data["last"] + 1, int(self.clock() * 1000))      # never the same number twice: it is part of the lock
        self.save(last=n)
        return (await self._call("send", {"n": n, "c": self.keys.lock(n, words)}))[0]

    async def send(self, action, text=""):
        if not self.linked:
            return Unlinked
        if not re.fullmatch(r"[a-z0-9-]{1,15}", action) or len(text.encode()) > NOTE_BYTES or (action == "text") != bool(text.strip()):
            raise ValueError("not a message")
        if not self.data["relays"]:                                  # an older screen would play it as if the partner had sent it
            self.pinged = 0
            self.wake.set()
            end = asyncio.get_running_loop().time() + PATIENCE
            while not self.data["relays"] and asyncio.get_running_loop().time() < end:
                await asyncio.sleep(.2)
            if not self.data["relays"]:
                return Old
        if self.waiting >= MOST:
            self.wake.set()                                            # it may be out of date: look soon
            return Full
        try:
            async with self.counting:
                code = await self._post(f"v=1&do={action}" + ("&t=" + quote(text, safe="") if text else ""))
                self.waiting += code == 200                            # until the next look says otherwise
        except (OSError, aiohttp.ClientError, asyncio.TimeoutError):
            return Offline
        if code == 200:
            self.busy_until = self.clock() + 120
            self.wake.set()
            try:
                self.save(message=int(self.clock()))
            except OSError:                                            # a full memory card. It went all the same
                pass
        return {200: Sent, 429: Full}.get(code, Unlinked)

    async def look(self):
        """One look in the mailbox. Gives the answers that came."""
        if not self.data["linked"]:
            if self.clock() - self.greeted > 20 and not self.waiting:
                self.greeted = self.clock()
                code = await self._post("v=1&do=hello")
                if code == 401 and self.clock() - self.data["since"] > PAIRING:      # before that the screen may not have told the post office about this key yet
                    self.save(gone=True)
                if code != 200:
                    return []
                self.waiting = 1
        async with self.counting:
            code, box = await self._call("inbox", {"got": self.data["got"][-100:]})
            before, now = self.waiting, int(box.get("waiting", 0))
            if code == 200:
                self.waiting = now
        if code == 401 and self.data["linked"]:                        # removed on the desk screen
            self.save(gone=True)
            return [Answer("gone", "")]
        if code != 200:
            return []
        took = now < before                    # the desk took something, so it is there
        if took:
            self.took, self.absent = self.took + 1, False
        out, got, seen = [], [], {}
        self.stuck = 0 if not now else self.clock() if took or not self.stuck else self.stuck
        for m in box.get("said", []):
            if type(m["n"]) is not int or not 0 < m["n"] < 2**53:
                continue
            got.append(m["n"])
            if m["n"] in self.data["got"]:
                continue
            try:
                f = {k: v[0] for k, v in parse_qs(self.keys.open(m["n"], m["c"])).items()}
            except (InvalidTag, ValueError, TypeError, AttributeError):
                continue                                               # not from our screen: thrown away
            seen["seen"] = max(self.data["seen"], seen.get("seen", 0), min(m["n"] / 1000, self.clock()))
            if f.get("say") == "here":
                seen["awake"], seen["relays"] = f.get("awake") == "1", f.get("me") == "1"
            elif f.get("say") == "hello":
                seen["linked"] = True
                try:
                    self.calendar = AESGCM(from64(f["k"]))
                except (KeyError, ValueError):                         # a screen from before the calendar was shared
                    pass
            elif f.get("say"):
                seen["message"] = int(self.clock())
                out.append(Answer(f["say"], f.get("her" if f["say"] == "got" else "by", "")[:20], f.get("t", "")[:200], m["n"]))
        if "seen" in seen and seen["seen"] > self.data["seen"]:
            self.absent = False
        if seen or got != self.data["got"]:
            self.save(got=got, **seen)                                 # before they are shown, so nothing is shown twice
        if self.linked and not self.waiting and self.clock() - self.pinged > PING:       # never while something waits: a full mailbox would keep the phones out
            self.busy_until = max(self.busy_until, self.clock() + 2 * SOON)
            what = "ping"
            if not self.calendar and self.clock() - self.asked > 6 * PING:       # after a restart: hello brings the calendar's key again
                what = "hello"                                         # the ping follows as soon as this one is taken
            async with self.counting:
                code = await self._post("v=1&do=" + what)
                self.waiting += code == 200
            if code == 200 and what == "hello":
                self.asked = self.clock()
            elif code == 200:
                self.pinged = self.clock()
        return out

    async def plans(self, today=None, days=14):
        """What is in the shared calendar for the next days, and what was not finished in time. None = no answer, or no key yet."""
        today = today or datetime.now().date()
        if not self.linked or not self.calendar:
            return None
        try:
            code, d = await self._call("cal", {})
        except (OSError, ValueError, aiohttp.ClientError, asyncio.TimeoutError):
            return None
        if code != 200:
            return None
        rows, out, opened = d.get("cal", []), [], 0
        for r in rows:
            try:
                b = from64(r["c"])
                f = {k: v[0] for k, v in parse_qs(self.calendar.decrypt(b[:12], b[12:], f"tinyou|cal|{r['id']}|{r['v']}".encode()).decode()).items()}
                opened += 1
                if not f.get("t"):                                     # taken off the list
                    continue
                first, repeat, did, fixed = DAY0 + timedelta(int(f["d"])), int(f.get("r", 0)), int(f.get("k", 0)), r["id"].startswith("coming")
                minute = None if fixed else int(f.get("m", 0))
            except (InvalidTag, ValueError, KeyError, TypeError, OverflowError):
                continue
            did = DAY0 + timedelta(did) if did else None
            one = lambda day, done: Plan(day, minute, repeat, f["t"][:200], done, f.get("by", "").split("~")[0][:20], fixed)  # noqa: E731
            if first < today and not repeat and not did and not fixed:
                out.append(one(first, False))
            for day in (today + timedelta(i) for i in range(days + 1)):
                if is_on(first, repeat, day):
                    out.append(one(day, bool(did) and (not repeat or did >= day)))
        if rows and not opened:                                        # the screen has a new key
            self.calendar, self.asked, self.pinged = None, 0, 0
            self.wake.set()
            return None
        return sorted(out, key=lambda p: (p.day, -1 if p.minute is None else p.minute))

    def tell(self):
        """For the Pi's own screen: when, and awake or not. No names, no words."""
        if not self.status or not self.data["seen"] or self.data["gone"]:
            return
        now = self.clock()
        try:
            with open(self.status + ".new", "w") as f:
                json.dump({"seen": int(now if self.online else min(self.data["seen"], now - 300)), "awake": self.data["awake"], "last": self.data["message"] or None}, f)
            os.replace(self.status + ".new", self.status)
        except OSError as err:
            print(f"tinyou status: {type(err).__name__}", flush=True)

    async def run(self, show):
        failed, told = 0, None
        while not self.data["gone"]:
            self.wake.clear()
            try:
                for a in await self.look():
                    try:
                        await show(a)
                    except Exception as err:                           # one that cannot be shown must not stop the rest. It stays in the mailbox and comes again
                        self.failed[a.n] = self.failed.get(a.n, 0) + 1
                        if a.n and self.failed[a.n] < 60:                     # about an hour
                            self.save(got=[n for n in self.data["got"] if n != a.n])
                            self.busy_until = 0                        # without hurry
                        print(f"tinyou show: {type(err).__name__}", flush=True)
                failed = 0
            except Exception as err:                                   # whatever comes back, the next look may work
                failed += 1
                if failed == 1:
                    print(f"tinyou: {type(err).__name__}", flush=True)
            if told != self.linked:
                told = self.linked
                print("tinyou is linked" if told else "tinyou is not linked", flush=True)
            self.tell()
            wait = min(QUIET * failed, 600) if failed and not (failed < 4 and self.clock() < self.busy_until) else SOON if self.clock() < self.busy_until or not self.linked else QUIET
            try:
                await asyncio.wait_for(self.wake.wait(), wait)
                await asyncio.sleep(1)
            except asyncio.TimeoutError:
                pass

    async def leave(self):
        try:
            if self.linked:
                await self._call("leave", {})
        except (ConnectionError, aiohttp.ClientError, asyncio.TimeoutError):
            return False
        self.save(gone=True)
        return True
