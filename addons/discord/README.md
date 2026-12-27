# Discord

A private Discord channel sends hearts, reminders and short notes to the board, and shows what is tapped there as an answer. Typed answers never go to Discord.

You need Tinyou [running through AWS](../../docs/guide.md#4-aws-for-messages-from-anywhere) first, and a computer that is always on, such as a Raspberry Pi. The bot connects out only, so your router needs no open port. The Pi and the board do not have to be in the same home.

## Build the board with it

Set `"discord": true` in `mine/addons.json` ([how](../README.md#turn-one-on)), then build and load the board. Without that, the board hands no key to anything on its cable.

## Make the bot

1. Open the [Discord developer page](https://discord.com/developers/applications), **New Application**, and give it a name.
2. Under **Bot**, press **Reset Token** and copy it. Treat it like a password.
3. On the Pi:

```sh
git clone https://github.com/niviandbeyond/tinyou && cd tinyou/addons/discord
sudo install -d /opt/tinyou && sudo install -m 644 bot.py tinyou_link.py tinyou_discord.py requirements.txt /opt/tinyou/
sudo python3 -m venv /opt/tinyou/venv && sudo /opt/tinyou/venv/bin/pip install -r /opt/tinyou/requirements.txt
sudo install -m 755 tinyou-link /usr/local/bin/
sudo install -m 644 tinyou-bot.service /etc/systemd/system/
sudo install -d -m 700 /etc/tinyou && sudo install -m 600 /dev/null /etc/tinyou/discord-token
sudo nano /etc/tinyou/discord-token          # paste the token, save
sudo systemctl daemon-reload && sudo systemctl enable --now tinyou-bot
```

4. Add it to your server with this link. Put the Application ID in it: `https://discord.com/oauth2/authorize?client_id=APPLICATION_ID&scope=bot%20applications.commands&permissions=19472`

Already have a bot made with discord.py? Add `Tinyou` from `tinyou_discord.py` to it instead. The top of that file shows how, and the first lines of `tinyou-link` say where your bot lives.

## Link it to the board

1. Plug the board into a USB port of the Pi. The screen restarts.
2. Type `sudo tinyou-link` and wait for **DONE**. The board makes a key and hands it over through the cable. It is not shown anywhere.
3. Put the board back in its place.
4. In Discord, type `/tinyou setup` and pick your partner. It makes the channel **tinyou**, which only the two of you, the bot and the server's administrators can see.

## The commands

| Command | What it does |
|---|---|
| `/tinyou buttons` | A button for everything you can send |
| `/tinyou send` | Hearts, hugs, "Time for lunch", "Drink some water" and the other ready-made lines |
| `/tinyou note` | A short note of up to 160 letters |
| `/tinyou calendar` | The shared reminders and festivals of the next two weeks |
| `/tinyou status` | Is the board online, awake, and does something wait for it? |
| `/tinyou setup` | The owner makes the channel. A channel called tinyou is used when it is there already and only the two of you can see it |
| `/tinyou unlink` | The owner ends the link, on both sides |

What is tapped on the board as an answer appears in the channel, with buttons to answer again. An answer can take up to a minute. The board cannot tell the two of you apart in Discord: whatever comes from there plays as a message from the figure.

The channel also hears when a shared reminder is due and when one of you has finished it. Every command works only in that channel; only `/tinyou setup` works elsewhere too.

**What Discord never gets:** messages between the phone and the board, and the words of a typed answer. The channel only says that there is one on the phone.

## A page for your own screen

The bot writes `/run/tinyou/status.json`: `{"seen": 1790000000, "awake": true, "last": 1790000000}`. It holds times and one yes or no, never names or words. The bot asks the board every ten minutes, so "offline" can come that late.

## When something does not work

| What you see | What to do |
|---|---|
| `tinyou-link`: "I see no screen on USB" | Many cables only charge. Try another one |
| `tinyou-link`: "It needs a program that was built with the Discord add-on" | Set `"discord": true`, build again and load it onto the board |
| Discord says that the screen removed this link | Somebody removed **Discord** in the list of phones. Run `sudo tinyou-link` again |
| Discord shows no `/tinyou` | `systemctl status tinyou-bot` on the Pi. New commands can also need a restart of the Discord app |
