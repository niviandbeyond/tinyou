#pragma once
#include "src/tinypeople/Brain.h"
#include "talk.h"
#include "src/tinypeople/boards/E32R28T.h"

// Settings you may want to change. Your own go into private.h beside this file (copy private.example.h); it never goes to GitHub.
#if __has_include("private.h")
#include "private.h"
#endif
#ifndef PRODUCT_NAME
#define PRODUCT_NAME  "Tinyou"
#endif
#ifndef BOARD
#define BOARD         E32R28T
#endif
#ifndef WIFI_NAME
#define WIFI_NAME     "Tinyou"         // of the board's own hotspot; a random ending is added
#endif
#ifndef TIMEZONE
#define TIMEZONE      "UTC0"           // used once the board is on the home Wi-Fi. Yours: the last line of the zone's file in /usr/share/zoneinfo
#endif
#ifndef FIRST_PLAN                     // the day at first start. Afterwards it is changed on the phone, under Settings (see Plan.h for the format)
#define FIRST_PLAN    "work=0900-1700&days=12345&night=2200-0700&wish=1&r=1230lunch&r=1500water"
#endif
#define BOOT_ACTION   "love"           // what one press of BOOT plays
#define BRIGHT_AWAKE  255
#define BRIGHT_ASLEEP 45

// The buttons on the phone. To add one: add a clip to pictures/puppet.py, then add a line here.
static const Action ACTIONS[] = {
  { "morning", "🌞", "Good morning",      "morning" },
  { "left",    "🚶", "I left the office", "leaving" },
  { "arrived", "🏢", "I'm at the office", "arrived" },
  { "love",    "😍", "I love you",        "love" },
  { "breakfast", "🍳", "Time for breakfast",  "breakfast" },
  { "lunch",   "🍱", "Time for lunch",    "lunch" },
  { "water",   "💧", "Drink some water",  "water" },
  { "wave",  "👋", "Wave",        "wave" },
  { "kiss",  "😘", "Blow a kiss", "kiss" },
  { "hug",   "🤗", "Hug",         "hug" },
  { "knock", "✊", "Knock knock", "knock" },
  { "laugh", "😂", "Laugh",       "giggle" },
  { "sleep", "😴", "Good night",  "sleepIn" },
  TALK_ACTIONS                                           // "Rough day", "Sorry" and the answers, from pictures/talk.json
};
