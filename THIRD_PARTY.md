# Parts by others

| Part | Where | Licence |
|---|---|---|
| [Fredoka](https://github.com/hafontia/Fredoka-One) font | `pictures/fredoka-*` (the two woff2 files are the [Fontsource](https://fontsource.org/fonts/fredoka) builds), and drawn into `board/Tinyou/font.h` | SIL Open Font License 1.1, `pictures/fredoka-LICENSE.txt` |
| [AWS Architecture Icons](https://aws.amazon.com/architecture/icons/) | in `docs/how-it-works.svg` | Of Amazon Web Services, who let customers use them in architecture diagrams. Taken from the [aws-icons](https://github.com/MKAbuMattar/aws-icons) package (MIT) |

| [Inter](https://github.com/rsms/inter) font | inside `docs/esp32-and-pi.pdf` | SIL Open Font License 1.1 |

Not in this repository, but used when you build it:

| Part | What for | Licence |
|---|---|---|
| [Noto Color Emoji](https://github.com/googlefonts/noto-emoji) | The emoji on the screen | SIL Open Font License 1.1 |
| [qr](https://github.com/paulmillr/qr) | Reads the code with the phone's camera; built into the page | MIT or Apache 2.0 |
| [jpeg-js](https://github.com/jpeg-js/jpeg-js) | Reads a song's cover; built into the post office | BSD 3-Clause, with parts under Apache 2.0 |
| [esbuild](https://github.com/evanw/esbuild) | Packs `qr` and `jpeg-js` | MIT |
| [miniz](https://github.com/richgel999/miniz) | Unpacks pictures; built into the ESP32, and used by the test | MIT |
| [Arduino core for ESP32](https://github.com/espressif/arduino-esp32) | The board's system | LGPL 2.1, with parts under Apache 2.0 |
| [Playwright](https://github.com/microsoft/playwright) | Tests and setup cards | Apache 2.0 |

The phone, board and Raspberry Pi in the diagram, the logo (`docs/logo.png`), the icons (`cloud/page/icon-*.png`), the room (`pictures/room.png`) and the sample figures (`pictures/sample/`) were made for this project.

The names and icons of AWS services are trademarks of Amazon; iPhone and Apple are trademarks of Apple, Raspberry Pi of Raspberry Pi Ltd. This project is not affiliated with or endorsed by any of them.
