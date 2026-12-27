# Spotify

The person with the phone signs in to Spotify on the phone page and shares what plays now. The board shows a small round button; a tap opens the title and the singer, with a code that opens the song in Spotify. The phone shows while sharing is on, and it can be stopped there at any time.

## Set it up

You need Tinyou [running through AWS](../../docs/guide.md#4-aws-for-messages-from-anywhere) first.

1. Make an app at [developer.spotify.com](https://developer.spotify.com/dashboard). Its owner needs Spotify Premium. Add the address of your Tinyou page, with the `/` at the end, as a redirect URI.
2. Under **User Management**, add the account of the person who will share. Spotify allows five accounts for such an app.
3. Put the app's client ID into `mine/addons.json` ([how](../README.md#turn-one-on)). It is not a secret. The client secret is not needed anywhere.
4. Build and load the board, and build and update the AWS file.
5. On the phone: **⋯**, then **Share my music**. Spotify asks for a new sign-in after about six months.

## Safety

The sign-in is stored locked, with a key that only the board has. The board sends that key along with each question, so for that moment the post office on AWS can open it. It asks for the song that plays now, stores no song and logs none. The permission allows nothing else.

## Spotify's rules

You make your own Spotify app, so you agree to Spotify's [terms](https://developer.spotify.com/terms) and [design rules](https://developer.spotify.com/documentation/design) yourself. Two of them matter here:

- **Covers must not be cropped.** `"cover": true` shows the cover inside a small circle, which does crop it. That is why it is off, and a music note is shown instead.
- **Spotify's logo has to stand beside what comes from Spotify.** Tinyou names Spotify and links to the song, but does not show the logo. Add it before you show this to more people than your own household.
