# Build on Tinyou

First build the sample once with [part 8 of the guide](guide.md#8-your-own-figure-and-add-ons). Then pick what you want to change.

## Another message

Ready-made messages are words in one file. Copy `pictures/talk.json` to `mine/talk.json` and add a line:

- `answers`: what the phone can send. Add `"button": true` to give it a button on the first page.
- `replies`: what the board can say. `does` is the move that goes with it, `answers` lists what the phone offers back.
- `after`: which three replies the board offers after each message.

## Another move

1. Moves are functions in `pictures/puppet.py`. Each gets the time and gives a pose, such as `arm`, `lean`, `head` or `open` for the eyes. Copy a short one, for example the wave.
2. Add a line to `ACTIONS` in `board/Tinyou/config.h` to give it a button.
3. Build. `test/run.sh` compares every picture with its original.

All pictures have to fit into the 4 MB chip together with the program. The compiler says how much is left.

## Another board

Copy `board/Tinyou/src/tinypeople/boards/E32R28T.h`, change the pins, include it in `config.h` and set `BOARD` in `private.h`. The program expects an ESP32 with 4 MB flash, a 320x240 screen and resistive touch. Another size or a touch chip of another kind needs changes in `Screen.cpp` or `Touch.cpp`.

## Another way to send

A message is plain text such as `v=1&do=hug`. New fields can be added, and older versions skip what they don't know.

From any Python program, `addons/discord/tinyou_link.py` sends one and hears the answers, through your own AWS account and locked from end to end:

```python
import asyncio, json, aiohttp
from tinyou_link import Link

async def main():
    key = open("link.json").read()                       # from tinyou-link, over the USB cable
    async with aiohttp.ClientSession() as http:
        link = Link(key, "state.json", http)             # remembers what was sent and read
        async def show(answer):
            print("The board says", answer.id)
        listening = asyncio.create_task(link.run(show))
        print(await link.send("hug"))                    # sent, full, unlinked or offline
        await listening

asyncio.run(main())
```

It counts as the board's one helper, like the Discord bot, so use one or the other. Build the board with `"discord": true` so that it hands out a key. A helper gets ready-made answers to its own messages. Of a typed answer it only learns that there is one.

## Send a change back

Open a pull request. Keep these in mind:

- `mine/`, built files and keys stay out. Git ignores them; please don't force them in.
- Something that needs another company's service is an add-on: off by default, with a page that says who can read what.
- Say on which board you tried it.
