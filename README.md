<p align="center"><img src="docs/logo.png" width="180" alt="Tinyou logo: a small desk robot and a phone"></p>

# Tinyou

A tiny figure of someone you love lives in a little room on your desk. They use their phone, you use the board. When they send a hug, the figure hugs. When they leave the office, the figure puts on a bag and walks off. You answer with a tap or a few typed words.

It runs on an ESP32 board with a 2.8 inch touch screen. The phone needs no app from a store.

![How Tinyou works](docs/how-it-works.svg)

![The AWS side: what the stack makes and what each part may do](docs/aws.svg)

## What works

| | |
|---|---|
| **Figure** | Walks in, waves, hugs, kisses, sulks, giggles when you stroke the screen, works in office hours and sleeps at night |
| **Messages** | Ready-made ones that the figure acts out, and typed ones, both ways, in English letters with about 90 emoji. The newest 40 stay on the board |
| **Calendar** | Shared by the board and the phones. Add a reminder on either side: once, every week or every year. When one of you finishes it, the other is told and it is ticked everywhere. AWS keeps it locked and cannot read it |
| **Festivals and holidays** | The figure celebrates festivals and stays home on public holidays. Days follow rules (the first Monday in September, two days before Easter) or a list, and can be moved or left out on the phone |
| **Music** | Optional. She signs in to Spotify on her phone page and shares what plays now. The board shows its cover in a small circle; a tap opens the title with a code to scan. Her phone shows while it is on, and she can stop it there |
| **On the board** | Menu for messages, calendar, reminders, Wi-Fi and phones |
| **From anywhere** | Through your own AWS account, locked from end to end |
| **Discord** | A Raspberry Pi can run a small bot: a private channel sends hearts, reminders and short notes, and shows what is tapped on the board as an answer. Typed answers never go to Discord |

**[Step by step guide](docs/guide.md)**: from an empty board to messages from anywhere, Discord, and updates through GitHub.

Planned: a Raspberry Pi that keeps locked copies of older messages and photos.

## What you need

- An **ESP32-2432S028 type board**, tested on the LCDWiki E32R28T (ESP32, 4 MB flash, 320x240, resistive touch). Other pins go into a new file next to `board/Tinyou/src/tinypeople/boards/E32R28T.h`.
- [Arduino CLI](https://arduino.github.io/arduino-cli/) or the Arduino IDE, with the ESP32 core 3.x. No other libraries.
- To draw the pictures: Python 3 with Pillow and NumPy, Node.js with Playwright, and the Noto Color Emoji font.

## Build it

```sh
sh pictures/build.sh                       # draws the figure and everything on the screen
cp board/Tinyou/private.example.h board/Tinyou/private.h      # Wi-Fi name, time zone, first plan
arduino-cli compile -b esp32:esp32:esp32 --build-property upload.maximum_size=4128768 board/Tinyou
arduino-cli upload  -b esp32:esp32:esp32 -p COM6 board/Tinyou
```

At the first start the board asks you to tap three targets. Then open the menu, **Phones**, **Add a phone**, and scan the two codes.

### Your own figure

What comes with the code is a small robot, "Alex", and a friend, "Sam". Put your own files in a folder called `mine/`. Git ignores it, and the build uses it instead of the sample:

| File | What it is |
|---|---|
| `mine/character/picture.png`, `rig.json` | The figure, and where its joints are. Start from `pictures/sample/` |
| `mine/him.png` | The person at the desk, shown on the phone |
| `mine/talk.json` | Both names and all ready-made messages. Start from `pictures/talk.json` |
| `mine/festivals.json` | Festivals and public holidays; the rules are explained in `pictures/festivals.json` |
| `mine/festivals.py` | Your own drawings for festivals. Without one, the emoji is shown |

The built files contain those pictures and words, so Git ignores them too. Ask people before you turn them into a figure.

## Send from anywhere

This creates a small post office in your own AWS account. For two people it stays far below what AWS gives away each month, but set a budget alert first.

1. `cd cloud && npm install && python3 build.py tinyou-aws.yaml`
2. In the AWS console, open CloudFormation in your region and choose **Create stack**, **Upload a template file**, `tinyou-aws.yaml`.
3. Tick the box about IAM resources and create it. It takes a few minutes.
4. Copy **BoardCode** from the **Outputs** tab. With the board on USB, run `python3 cloud/join.py COM6`: it passes the code on without showing it. Or paste it on the board's own phone page, under **Dates and settings**, **From anywhere**.
5. Open the **Page** address on the phone, put it on the Home Screen, and scan the code that the board shows under **Phones**.

Once the board has joined, its own Wi-Fi is off, because there is not enough memory for both. **Phones**, **Settings page** on the board opens it for a few minutes; messages wait in AWS meanwhile.

Deleting the stack removes everything again.

### Music from Spotify

1. Make an app at [developer.spotify.com](https://developer.spotify.com/dashboard) (its owner needs Premium). Add the address of your Tinyou page, with the `/` at the end, as a redirect URI, and add the listener's account under User Management.
2. Put the app's client ID as `"spotify"` into `mine/talk.json` and build again. The client ID is not a secret; the client secret is not needed anywhere.
3. On the phone: **⋯**, then **Share my music**. Spotify asks for a new sign-in after about six months.

## How safe is it

- Messages are locked with AES-256-GCM on the phone and on the board. AWS and the notification services only pass on locked text.
- Every phone has its own key. It goes from the board's screen to the phone's camera and never over the internet.
- The board makes its own AWS key and never sends it. The code to join works once.

Know the limits:

- **The code on the screen is the key.** If somebody photographed it, remove that phone on the board and add it again.
- **The phone trusts the page.** Whoever controls the AWS account could change it, so protect that account with MFA.
- **Keys are stored unlocked on the board and the phone.** Someone who takes the board can read them.
- Anybody with the page's address can see the list of ready-made messages, but no names, pictures or messages. Waiting messages are given out for 14 days at most; AWS erases them up to a few days after that.
- **The Spotify sign-in is stored locked**, with a key that only the board has. The board sends that key along with each question, so for that moment the post office on AWS can open it. It asks for the song that plays now, stores no song and logs none. The permission allows nothing else.
- **What is sent in Discord can be read by Discord** and by the server's administrators. Private words belong on the phone page. The bot's key gets ready-made answers to its own messages only; of a typed answer it learns that there is one.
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

```sh
MINIZ=/path/to/miniz sh test/run.sh /tmp/tinyou-pictures/frames            # rules, calendar, menu, and every picture against its original
NODE_PATH=$(npm root -g) node test/page.test.js                            # the page on the board's own Wi-Fi
node cloud/test/post.test.js                                               # phone, post office, board and Discord bot together; see the top of the file
python3 pi/test/pair_test.py                                               # the USB step between Pi and board
python3 pi/test/link_test.py                                               # what the Pi does when AWS or the board misbehave
```

## Where things are

| Folder | |
|---|---|
| `board/Tinyou/` | The sketch. `src/tinypeople/` holds the parts, most of them without Arduino code: `Brain` (what the figure does), `Player` (pictures), `Menu` and `Paper` (pages), `Plan` and `Diary` (days), `Away` and `Lock` (AWS), `Home` and `Phones` (Wi-Fi) |
| `pictures/` | Draws and packs the pictures |
| `cloud/` | The post office and the page for the phone |
| `pi/` | `tinyou_link.py` is the locked line for any Python program, `tinyou_discord.py` adds `/tinyou` to any discord.py bot, `bot.py` is a bot with only that, `tinyou-link` fetches the key over USB |

A message is plain text such as `v=1&do=hug`. New fields can be added, and older versions skip what they don't know.

## Licences

The project itself has no licence yet, so all rights are reserved for now. Parts by others are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
