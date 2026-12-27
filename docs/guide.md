# Tinyou, step by step

Each part works without the ones after it. You can stop after any of them.

1. [The board](#1-the-board)
2. [Home Wi-Fi](#2-home-wi-fi)
3. [AWS, for messages from anywhere](#3-aws-for-messages-from-anywhere)
4. [The phone](#4-the-phone)
5. [Discord, with a Raspberry Pi](#5-discord-with-a-raspberry-pi)
6. [Updates through GitHub](#6-updates-through-github)
7. [When something does not work](#7-when-something-does-not-work)

## 1. The board

You need the board from the [README](../README.md#what-you-need) and a USB cable that carries data.

1. Build and load the program with the commands under [Build it](../README.md#build-it).
2. The screen stays black for one to two minutes while it loads. That is normal.
3. Tap the three targets. Now the board knows where your finger is.

Taps in the wrong place later? Menu, **Phones**, **Taps land in the wrong place?**

The BOOT button also works when touch does not:

| Hold it | What happens |
|---|---|
| A short press | The figure says "I love you" |
| 1 second | Add a phone |
| 4 seconds | Color and touch setup |
| 10 seconds | Forget everything: phones, Wi-Fi and AWS. After that the board needs a new board code |

## 2. Home Wi-Fi

Menu, **Wi-Fi**, tap your network, type the password, **Join**. The board can only use 2.4 GHz networks. If your router shows two names, take the one without "5G".

## 3. AWS, for messages from anywhere

Do these two first, because an AWS account can cost money:

- Turn on MFA for the account.
- Set a budget alert, for example at 1 dollar. Two people stay far below that.

Then follow [Send from anywhere](../README.md#send-from-anywhere), steps 1 to 4. The board says **Works from anywhere** on its **Phones** page when it is done.

The board code works once. For a new one, raise `BoardCodeNumber` by one and update the stack. With [updates through GitHub](#6-updates-through-github), change the number in `tinyou-deploy.yaml` and push, not in the AWS console.

## 4. The phone

1. On the board: Menu, **Phones**, **Add a phone**.
2. Scan the first code with the phone's camera. A page opens.
3. On an iPhone: **Share**, **Add to Home Screen**. Close Safari and open Tinyou from the Home Screen.
4. On the board, tap **Next**. In Tinyou, tap **Scan the code** and scan the second one. It works once, for three minutes.
5. Allow notifications, so an answer arrives while the page is closed.

Up to eight phones can be added. To remove one: Menu, **Phones**, **Remove**, and tap it twice.

## 5. Discord, with a Raspberry Pi

A small bot on a Raspberry Pi joins a private Discord channel and the board. It connects out only, so your router needs no open port. The Pi and the board do not have to be in the same home.

### Make the bot

1. Open the [Discord developer page](https://discord.com/developers/applications), **New Application**, and give it a name.
2. Under **Bot**, press **Reset Token** and copy it. Treat it like a password.
3. On the Pi:

```sh
git clone https://github.com/YOU/tinyou && cd tinyou/pi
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

### Link it to the board

1. Plug the board into a USB port of the Pi. The screen restarts.
2. Type `sudo tinyou-link` and wait for **DONE**. The board makes a key and hands it over through the cable. It is not shown anywhere.
3. Put the board back in its place.
4. In Discord, type `/tinyou setup` and pick your partner. It makes the channel **tinyou**, which only the two of you, the bot and the server's administrators can see.

### The commands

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

### A page for your own screen

The bot writes `/run/tinyou/status.json`: `{"seen": 1790000000, "awake": true, "last": 1790000000}`. It holds times and one yes or no, never names or words. The bot asks the board every ten minutes, so "offline" can come that late.

## 6. Updates through GitHub

CloudFormation can follow a repository, so an update is a push. Use a **private** repository of its own: the built template holds your names and messages.

1. Put two files in it: `tinyou-aws.yaml`, the built template, and `tinyou-deploy.yaml`:

```yaml
template-file-path: tinyou-aws.yaml
parameters:
  BoardCodeNumber: '1'
tags: {}
```

2. In CloudFormation, open the stack, **Git sync**, and connect the repository and branch. When GitHub asks, choose **Only select repositories** and pick this one.
3. Give the stack a role that can do no more than updates need: change the functions, the page and the table. Keep permission to change roles and IoT policies out of it.

From then on: change something in `cloud/`, run `python3 build.py tinyou-aws.yaml`, copy the file over and push. **Git sync** on the stack shows whether it arrived.

The board's own program is not updated this way. It is loaded over USB.

## 7. When something does not work

| What you see | What to do |
|---|---|
| The board stays black for more than three minutes | Unplug it, wait five seconds, plug it in. If it stays black, load the program again |
| **Wi-Fi:** it does not join | Type the password again. Check that the network is 2.4 GHz and the board is not far from the router |
| **Phones** says "That code did not work" | A board code works once. Raise `BoardCodeNumber`, update the stack, and use the new one |
| The phone says "Waiting for the desk screen" | The second code is older than three minutes. Tap **Back** on the board and open it again |
| The phone asks for a code again | It was opened in Safari. Open Tinyou from the Home Screen |
| "Kept until the desk screen is back online" | The board is off or without Wi-Fi. Messages wait in AWS for up to 14 days |
| `tinyou-link`: "I see no screen on USB" | Many cables only charge. Try another one |
| `tinyou-link`: "It needs its newest program first" | Load the current program onto the board |
| Discord says that the screen removed this link | Somebody removed **Discord** in the list of phones. Run `sudo tinyou-link` again |
| Discord shows no `/tinyou` | `systemctl status tinyou-bot` on the Pi. New commands can also need a restart of the Discord app |
