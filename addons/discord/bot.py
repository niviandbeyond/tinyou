"""A small Discord bot with only the /tinyou commands. Already have a bot? Then add tinyou_discord.Tinyou to that one instead."""
import os
import sys

import aiohttp
import discord
from discord import app_commands

from tinyou_discord import Tinyou


def secret(name):
    try:
        with open(os.path.join(os.environ.get("CREDENTIALS_DIRECTORY", ""), name)) as f:
            return f.read().strip()
    except OSError:
        return ""


class Bot(discord.Client):
    def __init__(self):
        super().__init__(intents=discord.Intents.none(), allowed_mentions=discord.AllowedMentions.none())
        self.tree, self.owners, self.http_session = app_commands.CommandTree(self), set(), None
        self.tinyou = Tinyou(self, self.tree, lambda: self.owners, secret("tinyou"), os.environ.get("STATE_DIRECTORY", "."), os.environ.get("TINYOU_STATUS"))

    async def setup_hook(self):
        info = await self.application_info()
        self.owners = {m.id for m in info.team.members} if info.team else {info.owner.id}
        self.http_session = aiohttp.ClientSession()
        await self.tinyou.start(self.http_session)
        await self.tree.sync()
        print("ready", flush=True)

    async def close(self):
        if self.http_session:
            await self.http_session.close()
        await super().close()


if __name__ == "__main__":
    token = secret("discord-token") or sys.exit("no Discord token saved")
    Bot().run(token, log_level=30)
