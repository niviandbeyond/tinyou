"""/tinyou setup when there is a channel called tinyou already, and commands typed somewhere else. Discord is played by this file."""
import asyncio
import os
import sys
import tempfile
import types

import discord
from discord import app_commands

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import tinyou_discord  # noqa: E402

OWNER, PARTNER, BOT, bad = 1, 2, 9, 0
see = discord.PermissionOverwrite(view_channel=True)
Who = type("Who", (), {"__init__": lambda self, id: setattr(self, "id", id), "bot": False})


class Old(discord.TextChannel):
    def __init__(self, everyone, *ids):
        self.id, self.name, self.shut = 55, "tinyou", discord.PermissionOverwrite(view_channel=everyone)
        self.now = {i: see for i in ids}
    overwrites = property(lambda self: {Who(i): p for i, p in self.now.items()})
    def overwrites_for(self, _): return self.shut


def ok(x, what):
    global bad
    bad += not x
    if not x:
        print("FAILED", what)


async def setup(rooms, where=5, room=0, do="setup"):
    said, made = [], []

    async def tell(text, **_): said.append(text)
    async def nothing(*_, **__): pass
    async def create(name, **_): made.append(name); return types.SimpleNamespace(id=77)
    async def member(i): return Who(i)
    async def all_rooms(): return rooms
    guild = types.SimpleNamespace(default_role=Who(0), fetch_channels=all_rooms, fetch_member=member, create_text_channel=create)
    async def fetch_guild(_): return guild
    client = discord.Client(intents=discord.Intents.none())
    bot = types.SimpleNamespace(user=Who(BOT), application_id=9, fetch_guild=fetch_guild, get_partial_messageable=lambda _: types.SimpleNamespace(send=tell))
    tree = app_commands.CommandTree(client)
    t = tinyou_discord.Tinyou(bot, tree, lambda: {OWNER}, None, tempfile.mkdtemp())
    t.link, t.room["channel"] = types.SimpleNamespace(linked=True, words=None), room
    done = []
    reply = types.SimpleNamespace(is_done=lambda: bool(done), defer=nothing, send_message=tell)
    it = types.SimpleNamespace(user=Who(OWNER), channel_id=where, guild_id=5, client=client, response=reply, followup=types.SimpleNamespace(send=tell), app_permissions=types.SimpleNamespace(manage_channels=True))
    if do == "setup":
        await t._setup(it)
    else:
        args = {"send": ["bighug"], "note": ["hello"]}.get(do, [])
        await tree.get_command("tinyou").get_command(do).callback(it, *args)
    return t.room["channel"], made, " ".join(said)


async def main():
    ok((await setup([]))[:2] == (77, ["tinyou"]), "none yet: it is made")
    old = Old(False, OWNER, BOT)
    got = await setup([old]); ok(got[:2] == (55, []) and "Done" in got[2] and set(old.now) == {OWNER, BOT}, "a private one is used")
    got = await setup([old], room=55); ok(got[:2] == (55, []) and "yours alone" in got[2], "the same one again: it says so")
    for room, who, what in ((Old(None, OWNER), "everyone", "open to all"), (Old(False, OWNER, PARTNER), "<@2>", "somebody else sees it")):
        for has in (0, 55):                                             # also the channel that was made for two
            got = await setup([room], room=has)
            ok(got[:2] == (has, []) and f"seen by {who}." in got[2] and set(room.now) <= {OWNER, PARTNER}, what + ": it says who, and changes nothing")
    for do in ("send", "note", "buttons", "status", "calendar", "unlink"):
        got = await setup([], where=5, room=77, do=do)
        ok(got[2] == "Use this in <#77>.", f"{do} only in the channel: {got[2]}")
    print("room:", "failed" if bad else "ok"); sys.exit(bool(bad))
asyncio.run(main())
