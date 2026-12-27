# Add-ons

Tinyou is complete without any of these. All of them are off until you ask for them.

| Add-on | What it adds | What it needs | What it costs you in privacy |
|---|---|---|---|
| [Spotify](spotify/README.md) | What the person with the phone listens to, on the desk screen | AWS set up, a Spotify Premium account | AWS can open the Spotify sign-in for the moment it asks |
| [Discord](discord/README.md) | Hearts, short notes and reminders from a private channel | AWS set up, a computer that is always on, such as a Raspberry Pi | Discord can read what is sent there |
| [Vector](vector/README.md) | Nothing in Tinyou. It is a separate project for the Vector robot | A Vector robot | None for Tinyou |

## Turn one on

1. Copy `addons/addons.json` to `mine/addons.json`. Git ignores the folder `mine/`.
2. Change it there:

```json
{
  "spotify": {"client_id": "your app's client ID", "cover": false},
  "discord": true
}
```

3. Build and load the board again, and for Spotify also build and update the AWS file. The [guide](../docs/guide.md#8-your-own-figure-and-add-ons) shows how.

The ready-made file that loads from the browser has no add-ons in it.

## Turn one off

Stop it first where you use it: **Stop sharing** on the phone for Spotify, **Remove** beside Discord in the board's list of phones. Then change `mine/addons.json` back and build again. With Spotify off, AWS erases the stored sign-in the next time the board connects.

## Make your own

A program with the class `Link` from [`discord/tinyou_link.py`](discord/tinyou_link.py) can send to the board and hear the answers, from anywhere. The Discord bot is one example. [Build on Tinyou](../docs/build-on-it.md) has a short one to start from.
