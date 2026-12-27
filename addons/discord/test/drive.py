"""The bot's own code with Discord played by this file. One line in, one line out. Used by cloud/test/post.test.js:  drive.py KEY_JSON FOLDER"""
import asyncio
import json
import os
import sys
import types

import aiohttp
import discord
from discord import app_commands

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import tinyou_discord  # noqa: E402
import tinyou_link  # noqa: E402

tinyou_link.SOON, tinyou_link.QUIET, tinyou_link.GRACE, tinyou_link.PATIENCE = .1, .5, .4, 2
say = lambda what, **more: print(json.dumps({"what": what, **more}, ensure_ascii=False), flush=True)  # noqa: E731
labels = lambda view: [c.item.custom_id.split(":")[1] for c in view.children] if view else []  # noqa: E731
OWNER, tinyou_discord.PER_MINUTE = 1, 60


class Room:
    name, sees = "tinyou", {}
    def __init__(self, id): self.id = id
    overwrites = property(lambda self: self.sees)
    def overwrites_for(self, who): return next(p for o, p in self.sees.items() if o.id == who.id)
    async def send(self, text, view=None, nonce=None, allowed_mentions=None): say("posted", room=self.id, text=text, buttons=labels(view), pings=[o.id for o in allowed_mentions.users or []] if allowed_mentions else [])


class Who:
    def __init__(self, id): self.id, self.bot = id, False


class Guild:
    default_role = Who(0)
    rooms = []
    async def fetch_channels(self): return self.rooms
    async def fetch_member(self, id): return Who(id)
    async def create_text_channel(self, name, topic, reason, overwrites):
        say("room", name=name, sees=sorted(k.id for k, v in overwrites.items() if v.view_channel), hidden=sorted(k.id for k, v in overwrites.items() if v.view_channel is False))
        self.rooms.append(Room(77))
        self.rooms[-1].sees = overwrites
        return self.rooms[-1]


class Reply:
    done = False
    def is_done(self): return self.done
    async def defer(self, **_): self.done = True
    async def send_message(self, text, ephemeral=False, view=None): self.done = True; say("reply", text=text, private=ephemeral, buttons=labels(view))


class Later:
    async def send(self, text, ephemeral=False): say("reply", text=text, private=ephemeral, buttons=[])


async def main():
    client = discord.Client(intents=discord.Intents.none())
    guild = Guild()
    bot = types.SimpleNamespace(user=types.SimpleNamespace(id=9), application_id=9, add_dynamic_items=client.add_dynamic_items, get_partial_messageable=Room)
    async def fetch_guild(_): return guild
    bot.fetch_guild = fetch_guild
    tree = app_commands.CommandTree(client)
    async with aiohttp.ClientSession() as http:
        t = tinyou_discord.Tinyou(bot, tree, lambda: {OWNER}, sys.argv[1], sys.argv[2], os.path.join(sys.argv[2], "status.json"))
        bot.tinyou = t
        [c.to_dict(tree) for c in tree.get_commands()]                   # what Discord would be told: raises when it is not allowed
        await t.start(http)
        reader = asyncio.StreamReader(limit=2**20)
        await asyncio.get_running_loop().connect_read_pipe(lambda: asyncio.StreamReaderProtocol(reader), sys.stdin)
        while line := (await reader.readline()).decode().strip():
            d = json.loads(line)
            it = types.SimpleNamespace(user=types.SimpleNamespace(id=d.get("who", OWNER)), channel_id=d.get("room", 77), guild_id=5, client=bot, response=Reply(), followup=Later(), app_permissions=types.SimpleNamespace(manage_channels=True))
            if d["do"] == "press":
                await t.press(it, d["act"])
            elif d["do"] == "facts":
                say("facts", linked=bool(t.link and t.link.linked), online=t.link.online, awake=t.link.data["awake"], waiting=t.link.waiting, relays=t.link.data["relays"])
            elif d["do"] == "ping":
                t.link.pinged = 0
                t.link.wake.set()
            elif d["do"] == "choose":
                say("choices", list=[c.value for c in await tree.get_command("tinyou").get_command("send")._params["what"].autocomplete(it, d["typed"])])
            else:
                args = {"send": [d.get("text")], "note": [d.get("text")]}.get(d["do"], [])
                await tree.get_command("tinyou").get_command(d["do"]).callback(it, *args)
asyncio.run(main())
