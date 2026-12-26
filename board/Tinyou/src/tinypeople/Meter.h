#pragma once
#include <Arduino.h>

// How smoothly the board runs, over the USB cable at 115200. It prints by itself once a minute.
// Letters to send: m = the numbers now, b = draw every picture as fast as possible, w = drop the home Wi-Fi once.
namespace Meter {
void picture(uint32_t us, uint32_t wireUs, int skipped);      // one was drawn; wireUs = the part spent sending it to the screen
void tapped();                                                 // a finger was lifted; ends at the next picture
void round(uint32_t now, char letter);                         // once in every loop, with the letter that was sent, or 0
}
