"""Tinyou in Discord: a private channel where two people send hearts and short notes to the desk screen and see what is answered there.

It adds one group of commands, /tinyou, to a discord.py bot that you already have:

    self.tinyou = Tinyou(self, tree, owners=lambda: {123}, key=key_text, folder="/var/lib/mybot")
    await self.tinyou.start(http)                                    # in setup_hook, before the commands are synced

Only the owner and the one person they named may use it, and only in that channel. Discord can read what is in the channel,
so private messages belong on the phone page. A typed answer from the screen is announced here, never shown.
Reminders are the exception: /tinyou calendar shows them, and the channel hears when one is due or finished.
"""
import asyncio
import json
import os
import re
import time
import unicodedata
from collections import deque
from datetime import datetime, timedelta

import discord
from discord import app_commands

from tinyou_link import NOTE_BYTES, Full, Link, Offline, Sent, Unlinked

NAME, PER_MINUTE = "tinyou", 15
WHY = {Full: "A lot is waiting for the screen already. Please try later.", Unlinked: "The desk screen is not linked any more. Link it again on the Pi.",
       Offline: "That did not go: no answer from AWS. Please try again in a minute."}


def tidy(s):
    """Typed words the way the phone page sends them: plain quotes and dashes, no accents."""
    s = unicodedata.normalize("NFKD", s)
    s = re.sub(r"([A-Za-z])[\u0300-\u036f]+", r"\1", s)
    for a, b in (("\u2018\u2019\u201a\u2032", "'"), ("\u201c\u201d\u201e\u2033", '"'), ("\u2010\u2011\u2012\u2013\u2014\u2015\u2212", "-"), ("\u2022", "*")):
        s = re.sub(f"[{a}]", b, s)
    s = re.sub(r"[\ufe0e\ufe0f\u200b-\u200f\u2060-\u206f\U0001f3fb-\U0001f3ff]", "", s)
    return " ".join("".join(" " if unicodedata.category(c) == "Cc" else c for c in s).split())


def plain(s):
    return discord.utils.escape_mentions(discord.utils.escape_markdown(s))


def calendar_text(plans, today, most=1900):
    out, day = [], None
    for p in plans:
        lines = []
        if p.day != day:
            day = p.day
            name = {today: "Today", today + timedelta(1): "Tomorrow"}.get(day, f"{day:%A} {day.day} {day:%B}")
            lines.append(f"\n**{name}**" + (" (not finished)" if day < today else ""))
        when = "" if p.minute is None else f"{(p.minute // 60 + 11) % 12 + 1}:{p.minute % 60:02} {'am' if p.minute < 720 else 'pm'}  "
        lines.append(f"{'✅' if p.done else '▫️'} {when}{plain(p.text)}" + ["", ", every week", ", every year"][p.repeat if p.repeat in (1, 2) else 0] + (f", finished by {plain(p.by)}" if p.done and p.by else ""))
        if sum(map(len, out + lines)) + len(out) > most:
            out.append("... and more, on the phone.")
            break
        out += lines
    return "\n".join(out).strip() or "Nothing is planned for the next two weeks."


class ActButton(discord.ui.DynamicItem[discord.ui.Button], template=r"tinyou:(?P<act>[a-z0-9-]{1,15})"):
    """Works after a restart too, because the button itself says what it sends."""

    def __init__(self, act, emoji=None, label=None):
        super().__init__(discord.ui.Button(label=label or act, emoji=emoji, custom_id="tinyou:" + act, style=discord.ButtonStyle.secondary))
        self.act = act

    @classmethod
    async def from_custom_id(cls, it, item, match):
        return cls(match["act"])

    async def callback(self, it):
        await it.client.tinyou.press(it, self.act)


class Tinyou:
    def __init__(self, bot, tree, owners, key, folder, status=None):
        self.bot, self.owners, self.key, self.folder, self.status = bot, owners, key, folder, status
        self.link, self.task, self.times = None, None, deque()
        self.room = {"channel": 0, "person": 0}
        self.room_file = os.path.join(folder, "tinyou-room.json")
        try:
            with open(self.room_file) as f:
                d = json.load(f)
            self.room = {"channel": int(d["channel"]), "person": int(d["person"])}
        except (OSError, ValueError, KeyError, TypeError):
            pass
        self._commands(tree)

    async def start(self, http):
        self.bot.add_dynamic_items(ActButton)
        if not self.key:
            return
        try:
            self.link = Link(self.key, os.path.join(self.folder, "tinyou.json"), http, self.status)
        except Exception as err:                                       # a damaged key must not stop the rest of the bot
            print(f"tinyou key: {type(err).__name__}", flush=True)
            return
        self.task = asyncio.create_task(self.link.run(self.show))

    # ---- what comes back ----
    def _view(self, acts):
        view, known = discord.ui.View(timeout=None), self.link.words["all"]
        for a in [a for a in acts if a in known and a != "text"][:25]:
            view.add_item(ActButton(a, *known[a]))
        return view

    async def show(self, a):
        if not self.room["channel"]:
            return
        to, once = self.bot.get_partial_messageable(self.room["channel"]), {"nonce": str(a.n)}      # Discord shows a message with the same number only once
        if a.id == "gone":
            await to.send("The desk screen removed this link. To link it again, run the link command on the Pi.")
            return
        if a.id in ("due", "done"):
            await to.send(f"⏰ **Reminder:** {plain(a.text)}" if a.id == "due" else plain(a.text), **once)
            return
        known = self.link.words["say"].get(a.id)
        if not known:
            return
        who = f"**{discord.utils.escape_markdown(a.by) or 'The desk'}:** "
        if a.id == "text":
            await to.send(who + "typed an answer. It is private, so it is only on the phone, in Tinyou.", **once)
        else:
            await to.send(f"{who}{known[0]} {known[1]}", view=self._view(known[2]), **once)

    # ---- what goes there ----
    async def _may(self, it):
        why = None
        if it.user.id not in self.owners() and it.user.id != self.room["person"]:
            why = "Sorry, this is only for the two people it belongs to."
        elif not self.link or not self.link.linked:
            why = "The desk screen is not linked yet. First run the link command on the Pi."
        elif not self.room["channel"]:
            why = "First type /tinyou setup."
        elif it.channel_id != self.room["channel"]:
            why = f"Use this in <#{self.room['channel']}>."
        else:
            now = time.monotonic()
            while self.times and now - self.times[0] > 60:
                self.times.popleft()
            if len(self.times) >= PER_MINUTE:
                why = "Slow down. Try again in a minute."
            else:
                self.times.append(now)
        if why:
            await it.response.send_message(why, ephemeral=True)
        return not why

    async def _send(self, it, act, text=""):
        await it.response.defer(thinking=True)
        how = await self.link.send(act, text)
        if how != Sent:
            await it.followup.send("⚠️ " + WHY[how])
            return
        emoji, label = self.link.words["all"].get(act, ("💌", act))
        late = "\nThe screen is offline. It gets this when it is back." if (self.link.stuck or self.link.data["seen"]) and not self.link.online else ""
        await it.followup.send(f"{emoji} {discord.utils.escape_markdown(text) if text else label}{late}")

    async def press(self, it, act):
        if not await self._may(it):
            return
        if not self.link.words or act == "text" or act not in self.link.words["all"]:
            await it.response.send_message("That button is from an older version. Type /tinyou buttons for new ones.", ephemeral=True)
            return
        await self._send(it, act)

    # ---- the commands ----
    def _commands(self, tree):
        group = app_commands.Group(name=NAME, description="Send hearts and short notes to the desk screen")
        tree.add_command(group)

        @group.command(name="send", description="Send a heart, a hug, a reminder or another ready-made line")
        @app_commands.describe(what="Start typing, or pick one from the list")
        async def send(it: discord.Interaction, what: str):
            if not await self._may(it):
                return
            known = (self.link.words or {}).get("actions", {})
            act = what if what in known else next((a for a, (_, l) in known.items() if l.lower() == what.strip().lower()), None)
            if not act:
                await it.response.send_message("I don't know that one. Pick one from the list.", ephemeral=True)
                return
            await self._send(it, act)

        @send.autocomplete("what")
        async def choose(it: discord.Interaction, typed: str):
            known = (self.link.words or {}).get("actions", {}) if self.link and it.channel_id == self.room["channel"] else {}
            return [app_commands.Choice(name=f"{e} {l}"[:100], value=a) for a, (e, l) in known.items() if typed.lower() in l.lower()][:25]

        @group.command(name="note", description="Send a short note. Discord can read it, so keep private words for the phone page")
        @app_commands.describe(text=f"Up to {NOTE_BYTES} letters")
        async def note(it: discord.Interaction, text: app_commands.Range[str, 1, NOTE_BYTES]):
            if not await self._may(it):
                return
            words = tidy(text)
            if not words or len(words.encode()) > NOTE_BYTES:
                await it.response.send_message("There is nothing to send." if not words else "That is too long for the desk screen. Please make it a bit shorter.", ephemeral=True)
                return
            await self._send(it, "text", words)

        @group.command(name="buttons", description="Show a button for everything you can send")
        async def buttons(it: discord.Interaction):
            if not await self._may(it):
                return
            if not self.link.words:
                await it.response.send_message(WHY[Offline], ephemeral=True)
                return
            await it.response.send_message("Tap to send:", view=self._view(self.link.words["actions"]))

        @group.command(name="calendar", description="Show the shared reminders and festivals of the next two weeks")
        async def calendar(it: discord.Interaction):
            if not await self._may(it):
                return
            await it.response.defer(thinking=True)
            today = datetime.now().date()
            plans = await self.link.plans(today)
            await it.followup.send("I cannot read the calendar right now. The desk screen has to be online once after a restart. Please try again in a minute." if plans is None else calendar_text(plans, today))

        @group.command(name="status", description="Is the desk screen online?")
        async def status(it: discord.Interaction):
            if not await self._may(it):
                return
            k = self.link
            text = ("🟢 The desk screen is online" + {True: " and awake.", False: " and asleep."}.get(k.data["awake"], ".")) if k.online else "⚪ The desk screen is offline."
            if not k.online and k.data["seen"]:
                text += f" Last seen <t:{int(k.data['seen'])}:R>."
            if k.waiting:
                text += f"\nWaiting for it: {k.waiting}"
            await it.response.send_message(text, ephemeral=True)

        @group.command(name="setup", description="Owner only: make the private channel for the two of you")
        @app_commands.describe(person="Your partner. Leave it out to try it alone first")
        async def setup(it: discord.Interaction, person: discord.Member | None = None):
            await self._setup(it, person)

        @group.command(name="unlink", description="Owner only: forget the desk screen")
        async def unlink(it: discord.Interaction):
            if it.user.id not in self.owners():
                await it.response.send_message("Only the bot's owner can do that.", ephemeral=True)
            elif self.room["channel"] and it.channel_id != self.room["channel"]:
                await it.response.send_message(f"Use this in <#{self.room['channel']}>.", ephemeral=True)
            elif not self.link or not self.link.linked:
                await it.response.send_message("No desk screen is linked.", ephemeral=True)
            else:
                await it.response.defer(ephemeral=True, thinking=True)
                await it.followup.send("Done. The link is gone on both sides." if await self.link.leave() else WHY[Offline], ephemeral=True)

    async def _setup(self, it, person):
        async def tell(text):
            await (it.followup.send if it.response.is_done() else it.response.send_message)(text, ephemeral=True)

        if it.user.id not in self.owners():
            return await tell("Only the bot's owner can do that.")
        if not self.link or not self.link.linked:
            return await tell("The desk screen is not linked yet. First run the link command on the Pi.")
        if person and person.bot:
            return await tell("That is a bot. Pick a person.")
        if not it.guild_id or not it.app_permissions.manage_channels:
            return await tell("I may not make channels yet. Open this link once, choose this server, and try again:\n"
                              f"https://discord.com/oauth2/authorize?client_id={self.bot.application_id}&scope=bot%20applications.commands&permissions=2147503120")
        await it.response.defer(ephemeral=True, thinking=True)
        try:
            guild = await self.bot.fetch_guild(it.guild_id)
            rooms = await guild.fetch_channels()
            if self.room["channel"] in {c.id for c in rooms}:
                return await tell(f"There is one already: <#{self.room['channel']}>. To start over, delete that channel and type this again.")
            me, see = await guild.fetch_member(self.bot.user.id), discord.PermissionOverwrite(view_channel=True, send_messages=True, use_application_commands=True)
            who = {it.user.id} | ({person.id} if person else set())
            mine = discord.PermissionOverwrite(view_channel=True, send_messages=True, embed_links=True)
            room = next((c for c in rooms if c.name == NAME and isinstance(c, discord.TextChannel)), None)
            if room:                                                   # one with this name is used, if only the two of you can see it
                everyone = room.overwrites_for(guild.default_role).view_channel is False
                others = [o for o, p in room.overwrites.items() if p.view_channel and o.id not in who | {me.id}]
                if not everyone or others:
                    return await tell(f"There is already a <#{room.id}>, but other people can see it. Rename it, delete it or make it private for the two of you, and type this again.")
                for i in who - {o.id for o, p in room.overwrites.items() if p.view_channel}:
                    await room.set_permissions(discord.Object(i, type=discord.Member), overwrite=see)
                await room.set_permissions(me, overwrite=mine)
            else:
                room = await guild.create_text_channel(NAME, topic="Hearts and short notes for the desk screen", reason="Tinyou", overwrites={
                guild.default_role: discord.PermissionOverwrite(view_channel=False), me: mine,
                **{discord.Object(i, type=discord.Member): see for i in who}})
        except discord.HTTPException as err:
            print(f"tinyou channel: {err.status} {err.code}", flush=True)
            return await tell("Discord did not let me make the channel. Is my role allowed to manage channels?")
        self.room = {"channel": room.id, "person": person.id if person else 0}
        try:
            with open(self.room_file + ".new", "w") as f:
                json.dump(self.room, f)
            os.replace(self.room_file + ".new", self.room_file)
        except OSError:
            await tell("The Pi could not write this down, so it forgets the channel at the next restart. Is its memory card full?")
        hello = "What you send here plays on the desk screen, and what is tapped there as an answer comes back here.\nTyped answers stay on the phone. Server administrators and Discord itself can read this channel, so keep private words for the phone page."
        await self.bot.get_partial_messageable(room.id).send(hello, **({"view": self._view(self.link.words["actions"])} if self.link.words else {}))
        await tell(f"Done: <#{room.id}>. It is hidden from everyone except " + ("the two of you" if person else "you") + " and server administrators.")
