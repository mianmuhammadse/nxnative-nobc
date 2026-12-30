# Discord activity (fork only)

The iPhone app can show the game you are playing on your Discord profile:

> **Playing NX Native**
> Until Then · on iPhone · 12:34 elapsed

It uses Discord's official [Social SDK](https://docs.discord.com/developers/discord-social-sdk/overview). It lives only on this fork's `no-bc` branch, and an upstream merge does not touch it (see [Merges](#merges)).

## Setup (once)

1. **Discord application** (discord.com/developers/applications, the one shared by every game):
   - its name is the bold "Playing …" line
   - under **Social SDK → Getting Started**, submit the short form to enable the SDK
   - **OAuth2:**
     - add the redirect `discord-<APPLICATION_ID>:/authorize/callback`
     - turn **Public Client** on: there is no server, so the phone exchanges the login code itself
   - **Rich Presence → Art Assets:** one picture per game, its key the game's title ID in lower case (Well Dweller: `0100217023f6c000`). The key is the file name without its extension, so name the file `<title id>.png` before uploading; a key cannot be renamed afterwards. A game without one shows no picture
   - the client secret is never needed; do not put it anywhere
2. **The SDK:**
   - download it from the application's **Social SDK → Downloads**
   - keep only what the iPhone build uses (16 MB), outside the repository: `include/`, `lib/release/discord_partner_sdk.xcframework` and `License-Notices.txt`, e.g. in `~/Documents/discord_social_sdk`
3. **The build environment** (`~/.zshrc`):
   ```
   export DM_DISCORD_SDK=~/Documents/discord_social_sdk
   export DM_DISCORD_APP_ID=<the application ID>
   ```
   Without both, an IPA builds exactly as upstream's.

## Use

1. Build and install a game's IPA as usual.
2. Turn on **Discord activity** on the game's launch page (it is off by default) and press Play.
3. The first time, Discord opens: tap **Authorize**. Each game is its own app on the phone, so each one links once.
4. From then on the activity appears when the game starts. It is cleared when the game goes to the background and set again when it comes back.

**Turning it off** forgets the link, so turning it on again asks again. While the toggle is on and the game is not linked (a cancelled or failed login), it asks at every start.

**Tested:** iPhone 15 with Well Dweller (2026-12): linked once, the activity with the game's picture and timer seen on the profile from another phone.

**Log lines:** the game's `log.txt` shows the module's lines as `[dm] [discord] …`.

## How it is built

| File | What it does |
|---|---|
| `dm/ios/Sources/DiscordPresence.mm` | The module, `dm_discord_game_started()`. Without the SDK (`DM_DISCORD_SDK_BUILD` undefined) it is an empty function. With it, it links the account (`Client::Authorize`, then `GetToken` as a Public Client), keeps the login in the Keychain (service `nxnative.discord`), refreshes it within a day of expiry, and sets the activity once the client is `Ready`. It also clears the activity on background and sets it again on foreground, through scene notifications |
| `dm/ios/tools/fork_discord.sh` | Sourced by `build_ipa.sh`. `prepare`: `DMDiscordAppID` and the `discord-<ID>` URL type in `Info.plist`; C++20, the SDK's headers, framework search path and `-framework discord_partner_sdk` in `Gen/dm.xcconfig`; the `DM_DISCORD` toggle appended to the build's `launcher.json`. `embed`: the dynamic framework copied into the app's `Frameworks/` |

The SDK runs the Discord login itself through AuthenticationServices, so the app does not handle the return URL. `--prepare-xcode` builds do not embed the framework, because the `embed` phase runs only after the unsigned `xcodebuild`.

## Merges

Everything is in new files except three hook lines marked `fork: discord`:
- `dm/ios/tools/build_ipa.sh`: `fork_discord.sh prepare` after the Info.plist keys, and `fork_discord.sh embed` after the built app is found
- `dm/ios/Sources/front_ios.m`: `dm_discord_game_started()` at the end of `finishStartGame`, before `front_ios_boot()`

After a merge, `git grep -n 'fork: discord' -- dm/ios` must still list the three lines in those places. If upstream moves the code around them, put each hook back at the same point.
