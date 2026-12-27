<p align="center"><img src="docs/logo.png" width="180" alt="Tinyou logo: a small desk robot and a phone"></p>

# Tinyou

A tiny figure of someone you love lives in a little room on your desk. They use their phone, you use the board. When they send a hug, the figure hugs. When they leave the office, the figure puts on a bag and walks off. You answer with a tap or a few typed words.

It runs on an ESP32 board with a 2.8 inch touch screen. The phone needs no app from a store. There is no company in the middle: messages from anywhere go through your own AWS account, locked from end to end.

**Try it:** plug in a board and load it from your browser at **[niviandbeyond.github.io/tinyou](https://niviandbeyond.github.io/tinyou/)**. Then follow the **[step by step guide](docs/guide.md)**.

> **Early version.** This version passes its tests on a computer, but has not been tried on a real board yet. An earlier one runs on an E32R28T. If something goes wrong, please [open an issue](https://github.com/niviandbeyond/tinyou/issues) and say which board you have.

![Animation: how a message travels between the phone, AWS and the desk screen, and how Discord and Spotify join in](docs/how-it-talks.gif)

*The Discord steps show the coming version. What works today is on the [Discord page](addons/discord/README.md).*

![How Tinyou works](docs/how-it-works.svg)

![The AWS side: what the stack makes and what each part may do](docs/aws.svg)

## What works

| | |
|---|---|
| **Figure** | Walks in, waves, hugs, kisses, sulks, giggles when you stroke the screen, works in office hours and sleeps at night |
| **Messages** | Ready-made ones that the figure acts out, and typed ones, both ways, in English letters with about 90 emoji. The newest 40 stay on the board |
| **Calendar** | Shared by the board and the phones. Add a reminder on either side: once, every week or every year. When one of you finishes it, the other is told and it is ticked everywhere. AWS keeps it locked and cannot read it |
| **Festivals and holidays** | The figure celebrates festivals and stays home on public holidays. Days follow rules (the first Monday in September, two days before Easter) or a list, and can be moved or left out on the phone |
| **On the board** | Menu for messages, calendar, reminders, Wi-Fi and phones |
| **From anywhere** | Through your own AWS account, locked from end to end |

### Add-ons, all off by default

| | |
|---|---|
| [Spotify](addons/spotify/README.md) | The board shows what the person with the phone listens to |
| [Discord](addons/discord/README.md) | Hearts, notes and reminders from a private channel, through a Raspberry Pi |
| [Vector](addons/vector/README.md) | A separate project for the Vector robot. Tinyou does not need it |

[How to turn one on](docs/guide.md#6-add-ons) with one small file, and what each one costs you in privacy.

Planned: a Raspberry Pi that keeps locked copies of older messages and photos.

## What you need

- An **ESP32-2432S028 type board**, tested on the LCDWiki E32R28T (ESP32, 4 MB flash, 320x240, resistive touch), and a USB cable that carries data.
- A computer with Chrome or Edge, to load the board once.
- For messages from anywhere: 2.4 GHz Wi-Fi at the desk, and an AWS account.

For your own figure, names or add-ons you also need the tools in [part 8 of the guide](docs/guide.md#8-your-own-figure-and-add-ons). What comes with the code is a small robot, "Alex", and a friend, "Sam".

**Do you want to build something with it?** [Build on Tinyou](docs/build-on-it.md) shows how to add messages, moves, other boards and add-ons.

## How safe is it

- Messages are locked with AES-256-GCM on the phone and on the board. AWS and the notification services only pass on locked text.
- Every phone has its own key. It goes from the board's screen to the phone's camera and never over the internet.
- The board makes its own AWS key and never sends it. The code to join works once.

Know the limits:

- **The code on the screen is the key.** If somebody photographed it, remove that phone on the board and add it again.
- **The phone trusts the page.** Whoever controls the AWS account could change it, so protect that account with MFA.
- **Keys are stored unlocked on the board and the phone.** Someone who holds the board can copy its memory over USB, or load other software. They get your home Wi-Fi password, the recent messages and plans kept on it, and the keys to act as the board and as each phone. [What to do when a board is lost, sold or given away](docs/guide.md#lost-sold-or-given-away).
- **Your own build holds what you put in it**: the names, the drawings and the Spotify client ID. Anybody can take them out of the `.bin` and the AWS file, so do not share those two. The ready-made files hold only the sample.
- **The ready-made file is not signed**, and the board takes any software that comes over the cable. If you would rather trust only what you can read, build it yourself.
- **Nothing caps the AWS bill if somebody floods your address.** Strangers cannot get in or store anything, but each try is a paid call. Set the budget alert, and delete the stack if it ever happens.
- AWS cannot read or change a message, but it can hold one back and deliver it later.
- Anybody with the page's address can see the list of ready-made messages, but no names, pictures or messages. Waiting messages are given out for 14 days at most; AWS erases them up to a few days after that.
- Spotify and Discord see more than AWS does. What exactly is on [their pages](addons/README.md), and both are off unless you turn them on.
- The roles can change any IoT certificate in the account. Use an account without other IoT devices.

## Challenges, and what solved them

| Challenge | What happened | What we did |
|---|---|---|
| **Pictures for a 4 MB chip** | The figure has about 1,300 pictures. Unpacked they are far bigger than the chip. | Each picture is stored as what is new since the one before. Every one is compared with its original in a test. |
| **Too little memory for a secure line** | The line to AWS needs about 50 KB at once. The board had about 43 KB left, so it could not join. | Unpacked pictures moved to a corner of memory that nothing else can use. The board’s own Wi-Fi and the AWS line now take turns. About 20 KB stays free. |
| **A page that stood still** | Phones open a second connection and say nothing on it. The board waited 5 seconds for it. | Silent connections are closed after a quarter of a second. |
| **Settings that closed by themselves** | One failed answer from the board made the page hide everything. | The page now waits for five in a row before it believes it. |
| **A long code to carry to a phone** | Joining AWS needs a code of about 70 characters that works once. | A small program passes it over the USB cable and never shows it. |
| **iPhone keeps two copies of a page** | A page in Safari and the same page on the Home Screen share nothing. | The page asks for the Home Screen first, and only then shows the scan button. |
| **Messages through somebody else’s computers** | AWS and Apple carry every message. | Phone and board lock them. The key goes from screen to camera, never over the internet. |
| **Holidays move every year** | Many follow a rule or the moon, and some get an extra day off. | Rules and lists in one file. Each day can be moved or left out on the phone. |
| **A home computer that must not break** | The Raspberry Pi already runs other things. | Tinyou works without it. The Pi has a key of its own for Discord and cannot read what the phone and the board say to each other. |
| **A bot has no camera for the code** | Every phone scans its key from the screen. A Pi cannot, and a key should not be typed or sent. | The Pi asks for it over a USB cable, once. Nobody sees it. |
| **Questions that bury a message** | The Pi asks now and then if the board is on. With the board off, those questions would fill the mailbox. | It stops asking as soon as one waits. |

How the ESP32 and a Raspberry Pi share the work, with these challenges, is also a [PDF](docs/esp32-and-pi.pdf).

## Tests

GitHub builds the sample and runs all of these for every change; [build.yml](.github/workflows/build.yml) has the exact commands and what to install.

| Test | What it checks |
|---|---|
| `test/run.sh` | Rules, calendar, menu, and every picture against its original |
| `test/page.test.js`, `test/zone.test.js` | The page on the board's own Wi-Fi, and the time zone it tells |
| `cloud/test/core.test.js` | Without add-ons, nothing of them is left in the AWS part |
| `cloud/test/post.test.js` | Phone, post office, board and every add-on together |
| `addons/discord/test/` | What the Pi does when the cable, AWS or the board misbehave |

## Where things are

| Folder | |
|---|---|
| `board/Tinyou/` | The sketch. `src/tinypeople/` holds the parts, most of them without Arduino code: `Brain` (what the figure does), `Player` (pictures), `Menu` and `Paper` (pages), `Plan` and `Diary` (days), `Away` and `Lock` (AWS), `Home` and `Phones` (Wi-Fi) |
| `pictures/` | Draws and packs the pictures |
| `cloud/` | The post office and the page for the phone |
| `addons/` | Everything that is optional |
| `site/` | The page that loads a board from the browser |

## Licence

Tinyou is under the [MIT licence](LICENSE): use it, change it and sell it, as long as the licence text stays with it. It comes without any warranty.

Fonts, AWS icons and libraries by others keep their own licences. [THIRD_PARTY.md](THIRD_PARTY.md) lists them, and what to watch for when you pass on a finished program.
