# Tinyou, step by step

Each part works without the ones after it. You can stop after any of them. Parts 1 to 5 need no programming.

1. [The board](#1-the-board)
2. [A first phone, at home](#2-a-first-phone-at-home)
3. [Home Wi-Fi](#3-home-wi-fi)
4. [AWS, for messages from anywhere](#4-aws-for-messages-from-anywhere)
5. [The phone, from anywhere](#5-the-phone-from-anywhere)
6. [Add-ons: Spotify and Discord](#6-add-ons)
7. [Updates through GitHub](#7-updates-through-github)
8. [Your own figure and add-ons](#8-your-own-figure-and-add-ons)
9. [When something does not work](#9-when-something-does-not-work)

## 1. The board

You need the board from the [README](../README.md#what-you-need), a USB cable that carries data, and a computer with Chrome or Edge.

1. Open **[niviandbeyond.github.io/tinyou](https://niviandbeyond.github.io/tinyou/)**, plug in the board and press **Connect the board**. The page explains the rest.
2. The screen stays black for one to two minutes while it loads. That is normal.
3. Check the colours, then tap the three targets. Now the board knows where your finger is.

A small robot called Alex walks in. You are "Sam" for now; your own names and figure are in [part 8](#8-your-own-figure-and-add-ons).

Taps in the wrong place later? Menu, **Phones**, **Taps land in the wrong place?**

The BOOT button also works when touch does not:

| Hold it | What happens |
|---|---|
| A short press | The figure says "I love you" |
| 1 second | Add a phone |
| 4 seconds | Color and touch setup |
| 10 seconds | Ask on the screen whether to forget everything: phones, Wi-Fi and AWS. It needs two taps there. After that the board needs a new board code |

## 2. A first phone, at home

The board has a Wi-Fi of its own for this. It needs no internet and no account.

1. On the board: Menu, **Phones**, **Add a phone**.
2. Scan the first code with the phone's camera. The phone joins the board's Wi-Fi.
3. Tap the screen and scan the second code. A page opens, and its buttons make the figure hug, wave or bring lunch.

The page also tells the board the time and the time zone, so do this once even if you want to use AWS later. Under **Dates and settings** you can enter birthdays, working hours and reminders.

## 3. Home Wi-Fi

Menu, **Wi-Fi**, tap your network, type the password, **Join**. The board can only use 2.4 GHz networks. If your router shows two names, take the one without "5G".

From now on the board gets the time from the internet, also after a power cut.

## 4. AWS, for messages from anywhere

This makes a small post office in your **own** AWS account. Nobody else can see it, and nobody else pays for it.

Do these two first, because an AWS account can cost money:

- Turn on MFA for the account.
- Set a budget alert, for example at 1 dollar. Two people stay far below that. The alert only tells you; it stops nothing.

Then:

1. Download **[tinyou-aws.yaml](https://niviandbeyond.github.io/tinyou/tinyou-aws.yaml)**. Built your own figure? Then [make your own file](#8-your-own-figure-and-add-ons) instead.
2. In the AWS console, choose the region nearest to you, open CloudFormation and choose **Create stack**, **Upload a template file**.
3. Give it a name such as `tinyou`, tick the box about IAM resources and create it. It takes a few minutes.
4. Open the **Outputs** tab and copy **BoardCode**. Send it to the phone from part 2, open the board's page there, then **Dates and settings**, **From anywhere**, and paste it.
5. The board says **Works from anywhere** on its **Phones** page when it is done.

With the board on USB and Python on the computer, `python3 cloud/join.py COM6` passes the code on without showing it. It needs `pip install pyserial`.

The board code works once. For a new one, raise `BoardCodeNumber` by one and update the stack. With [updates through GitHub](#7-updates-through-github), change the number in `tinyou-deploy.yaml` and push, not in the AWS console.

Once the board has joined, its own Wi-Fi is off, because there is not enough memory for both. **Phones**, **Settings page** on the board opens it for a few minutes; messages wait in AWS meanwhile.

Deleting the stack removes everything again.

## 5. The phone, from anywhere

1. On the board: Menu, **Phones**, **Add a phone**.
2. Scan the first code with the phone's camera. A page opens.
3. On an iPhone: **Share**, **Add to Home Screen**. Close Safari and open Tinyou from the Home Screen.
4. On the board, tap **Next**. In Tinyou, tap **Scan the code** and scan the second one. It works once, for three minutes.
5. Allow notifications, so an answer arrives while the page is closed.

Up to eight phones can be added. To remove one: Menu, **Phones**, **Remove**, and tap it twice.

## 6. Add-ons

Spotify and Discord are off until you turn them on in one small file, and they need your own build ([part 8](#8-your-own-figure-and-add-ons)). [What each one does and costs you in privacy](../addons/README.md).

Start from the ready example, in which both are off:

```sh
mkdir -p mine && cp addons/addons.json mine/addons.json
```

| To turn on | Change this in `mine/addons.json` | Then |
|---|---|---|
| **Spotify** | `"client_id": "..."` with the client ID of your own Spotify app | Build the board and the AWS file, and [connect the phone](../addons/spotify/README.md#set-it-up) |
| **Discord** | `"discord": true` | Build the board, and [set up the bot](../addons/discord/README.md#make-the-bot) |

Git ignores `mine/`, so your settings stay with you. To turn one off again, see [here](../addons/README.md#turn-one-off).

## 7. Updates through GitHub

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

### Lost, sold or given away

**You are giving the board away.** Removing the phones on the screen is not enough, because old data can stay in the memory until it is overwritten. Erase everything over the cable: `esptool --chip esp32 erase-flash`. Then, if you will not use Tinyou again, delete the stack in CloudFormation.

**The board was lost or stolen.** Do these three, in this order:

1. In AWS, open **IoT Core**, **Security**, **Certificates**, and deactivate the certificate of the board. From then on it gets no messages. A new board code alone does not do this: the old certificate goes only when another board joins.
2. Change your Wi-Fi password.
3. If Spotify was on, remove the app on your Spotify account page, under **Manage apps**. When you have a new board, add each phone again with a new code.

## 8. Your own figure and add-ons

This part needs a computer with a command line. The commands are for Linux and macOS; on Windows, use WSL to build and then load the board from Windows.

### Get the tools

- [Python](https://www.python.org/downloads/) 3.11 or newer, [Node.js](https://nodejs.org) 22 or newer, and the Noto Color Emoji font (on Ubuntu: `sudo apt install fonts-noto-color-emoji`)
- [Arduino CLI](https://arduino.github.io/arduino-cli/latest/installation/) with the ESP32 core:

```sh
git clone https://github.com/niviandbeyond/tinyou && cd tinyou
pip install -r pictures/requirements.txt esptool
npm install -g playwright && npx playwright install chromium && export NODE_PATH=$(npm root -g)
arduino-cli config init --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index && arduino-cli core install esp32:esp32@3.3.13
```

### Put your own things into `mine/`

Git ignores this folder, and the build uses what is in it instead of the sample. Everything is optional.

| File | What it is |
|---|---|
| `mine/talk.json` | Both names and all ready-made messages. Start from `pictures/talk.json` |
| `mine/character/picture.png`, `rig.json` | The figure, and where its joints are. Start from `pictures/sample/` |
| `mine/him.png` | The person at the desk, shown on the phone |
| `mine/festivals.json` | Festivals and public holidays; the rules are explained in `pictures/festivals.json` |
| `mine/festivals.py` | Your own drawings for festivals. Without one, the emoji is shown |
| `mine/addons.json` | [Which add-ons to build in](../addons/README.md#turn-one-on) |

The built files hold those pictures and words, so Git ignores them too. **Ask people before you turn them into a figure**, and never publish the built files.

### Build and load it

```sh
sh pictures/build.sh
arduino-cli compile -b esp32:esp32:esp32 --build-property upload.maximum_size=4128768 --build-path /tmp/tinyou board/Tinyou
```

For a **new board**, load everything (`COM6` is the board's port; on Linux it looks like `/dev/ttyUSB0`):

```sh
arduino-cli upload -b esp32:esp32:esp32 -p COM6 --input-dir /tmp/tinyou board/Tinyou
```

For an **update**, load only the program. The command above also writes to a place where the board keeps its phones and keys, and can damage them:

```sh
esptool --chip esp32 -p COM6 write-flash 0x10000 /tmp/tinyou/Tinyou.ino.bin
```

### Your own AWS file

The page on the phone shows your ready-made messages, so it needs a build too, after `pictures/build.sh`:

```sh
cd cloud && npm install && python3 build.py tinyou-aws.yaml
```

Create the stack with it as in [part 4](#4-aws-for-messages-from-anywhere). To change one that exists, choose **Update stack** and upload the new file.

## 9. When something does not work

| What you see | What to do |
|---|---|
| The page that loads the board finds no port | Many cables only charge. Try another one. On Windows, some boards need the [CH340 driver](https://www.wch.cn/downloads/CH341SER_ZIP.html) |
| The board stays black for more than three minutes | Unplug it, wait five seconds, plug it in. If it stays black, load the program again |
| **Wi-Fi:** it does not join | Type the password again. Check that the network is 2.4 GHz and the board is not far from the router |
| **Phones** says "That code did not work" | A board code works once. Raise `BoardCodeNumber`, update the stack, and use the new one |
| The phone says "Waiting for the desk screen" | The second code is older than three minutes. Tap **Back** on the board and open it again |
| The phone asks for a code again | It was opened in Safari. Open Tinyou from the Home Screen |
| "Kept until the desk screen is back online" | The board is off or without Wi-Fi. Messages wait in AWS for up to 14 days |
| The time is wrong | Open the board's own page once from a phone (**Phones**, **Settings page**). It tells the board the time zone |

Trouble with an add-on is explained [there](../addons/README.md).
