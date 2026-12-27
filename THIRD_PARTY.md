# Parts by others

Tinyou's own code is under the [MIT licence](LICENSE). The parts below are not: they keep the licence in the table.

| Part | Where | Licence |
|---|---|---|
| [Fredoka](https://github.com/hafontia/Fredoka-One) font | `pictures/fredoka-*` (the two woff2 files are the [Fontsource](https://fontsource.org/fonts/fredoka) builds), and drawn into `board/Tinyou/font.h` | SIL Open Font License 1.1, `pictures/fredoka-LICENSE.txt` |
| [AWS Architecture Icons](https://aws.amazon.com/architecture/icons/) | in `docs/how-it-works.svg` and `docs/aws.svg` | Of Amazon Web Services, who let customers use them in architecture diagrams. Taken from the [aws-icons](https://github.com/MKAbuMattar/aws-icons) package (MIT) |
| [Inter](https://github.com/rsms/inter) font | inside `docs/esp32-and-pi.pdf` | SIL Open Font License 1.1 |

Not in this repository, but used when you build it:

| Part | What for | Licence |
|---|---|---|
| [Noto Color Emoji](https://github.com/googlefonts/noto-emoji) | The emoji on the screen | SIL Open Font License 1.1 |
| [qr](https://github.com/paulmillr/qr) | Reads the code with the phone's camera; built into the page | MIT or Apache 2.0 |
| [jpeg-js](https://github.com/jpeg-js/jpeg-js) | Reads a song's cover; built into the post office, only with the Spotify add-on and covers on | BSD 3-Clause, with parts under Apache 2.0 |
| [esbuild](https://github.com/evanw/esbuild) | Packs `qr` and `jpeg-js` | MIT |
| [miniz](https://github.com/richgel999/miniz) | Unpacks pictures; built into the ESP32, and used by the test | MIT |
| [Arduino core for ESP32](https://github.com/espressif/arduino-esp32) | The board's system | LGPL 2.1, with parts under Apache 2.0 |
| [ESP Web Tools](https://github.com/esphome/esp-web-tools) | Loads the board from the browser; on the page in `site/` | Apache 2.0 |
| [discord.py](https://github.com/Rapptz/discord.py), [aiohttp](https://github.com/aio-libs/aiohttp), [cryptography](https://github.com/pyca/cryptography) | The Discord add-on | MIT; Apache 2.0; Apache 2.0 or BSD 3-Clause |
| [Pillow](https://github.com/python-pillow/Pillow), [NumPy](https://github.com/numpy/numpy), [SciPy](https://github.com/scipy/scipy) | Draw the pictures | MIT-CMU; BSD 3-Clause; BSD 3-Clause |
| [Playwright](https://github.com/microsoft/playwright) | Tests and setup cards | Apache 2.0 |

The phone, board and Raspberry Pi in the diagram, the logo (`docs/logo.png`), the icons (`cloud/page/icon-*.png`), the room (`pictures/room.png`) and the sample figures (`pictures/sample/`) were made for this project.

## When you pass on a finished program

The code is easy to share. A finished `.bin` file holds more than Tinyou:

- The **Arduino core** is under the LGPL. Say so, and offer the source that the file was built from, so that others can build it with a changed core. A link to this repository at the right version does that for the sample.
- It also holds pictures of **Fredoka** and **Noto Color Emoji** letters, and Espressif's system with its own parts, listed [by Espressif](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/COPYRIGHT.html).
- **Your figure and your words** are in it too, if you built your own.

## Not covered by any licence here

- **AWS icons**: Amazon allows them in architecture diagrams. Do not take them out for something else.
- **Spotify** and **Discord**: whoever turns on the add-on makes their own app there and agrees to those companies' rules. [Spotify's rules](addons/spotify/README.md#spotifys-rules) forbid cropped covers, so covers are off.

The names and icons of AWS services are trademarks of Amazon; iPhone and Apple are trademarks of Apple, Raspberry Pi of Raspberry Pi Ltd, Spotify of Spotify AB, Discord of Discord Inc. This project is not affiliated with or endorsed by any of them.
