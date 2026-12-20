<div align="center">

# OVson

**An in-game stats overlay for Hypixel Bedwars, 1.8.9.**

[![Release](https://img.shields.io/github/v/release/alperenproo/ovson?label=release)](https://github.com/alperenproo/ovson/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/alperenproo/ovson/total)](https://github.com/alperenproo/ovson/releases)
![Minecraft](https://img.shields.io/badge/Minecraft-1.8.9-62b47a)
![Platform](https://img.shields.io/badge/Windows-x64-0078d4)
![License](https://img.shields.io/badge/license-MIT-blue)

[Download](https://github.com/alperenproo/ovson/releases/latest) ·
[Getting started](#getting-started) ·
[Features](#features) ·
[Loader](#the-loader) ·
[Plugins](#plugins) ·
[Docs](https://alperen.cat/ovson/docs) ·
[Building](#building-from-source)

</div>

OVson looks up the players in your game and shows their Bedwars stats, tags
and team where you need them: in an overlay, in the tab list, above their
heads or in chat.

It comes as two parts:

| | |
| --- | --- |
| **OVson.dll** | the client itself, injected into a running Minecraft |
| **OVsonLoader.exe** | the desktop app that finds your game and injects OVson. The DLL is built in, so this is the only file you need |

> [!WARNING]
> OVson is not affiliated with Hypixel, Mojang or Microsoft. It is injected
> into the game, and some features may be against the rules of the server you
> play on. Using it is at your own risk.

## Getting started

1. Download **`OVsonLoader.exe`** from the
   [latest release](https://github.com/alperenproo/ovson/releases/latest).
2. Start Minecraft 1.8.9 and the loader, in any order. The game shows up in
   the loader on its own.
3. Select it and press **Inject**. OVson says hello in chat.
4. Press **`Insert`** in game to open the settings. The key can be changed.

No API key is needed. To use your own, type `.api new <key>` in chat.

### Supported clients

| Client | Status |
| --- | --- |
| Lunar Client | Supported, used for development |
| Badlion Client | Supported |
| Forge | Beta |
| Vanilla | Beta |
| OneClient | Experimental |

Windows x64 and Minecraft **1.8.9** only.

## Features

**Stats**
- Overlay, tab list, name tags and chat, each with its own columns: star,
  final kills, FKDR, wins, WLR, winstreak, beds, ping, tags and more
- BetterTab: a full stats table in place of the vanilla tab list, with a
  compact mode. Games with many players (Castle) get two tables side by side
- Sort by team, star, finals, FKDR, wins, WLR or winstreak
- Pre-game stats of players who write in the lobby chat
- Player search in the menu, and a team report for party or team chat
- Works in Hypixel replays

**Tags and nicks**
- Urchin and Seraph tags, with a notification when a tagged player is in
  your game
- Nicked players are marked; has a Number Denicker

**Bed Wars**
- Team detection from the scoreboard, tab list and leather armour
- Team coloured hitboxes
- Alerts for what other players hold, wear and drink, with movable HUDs
- Bow hit distance, bow drop protection, steady shop clicks, block-hit sounds

**Other**
- Anticheat that watches other players for NoSlow, AutoBlock, Eagle and
  Scaffold.
- FPS Boost, Motion Blur, a Now Playing HUD, Restore Mojang capes
- Auto GG, quick queue commands, chat bypass, replay report helper
- OVson IRC: chat with other OVson users
- Themes and colors for the whole interface

Everything can be turned on and off in the menu.

## Known issues

- Breaks the antibot of other hacked clients
- Sometimes breaks their team detection too

## Commands

Type these in the game chat. `.help` lists all of them.

| Command | |
| --- | --- |
| `.stats <player> [1s\|2s\|3s\|4s\|4v4]` | Bed Wars stats of a player, overall or in one mode |
| `.urchin <player>`, `.seraph <player>` | tags of a player |
| `.dfkdr [player]`, `.wfkdr [player]`, `.mfkdr [player]` | daily, weekly and monthly FKDR |
| `.ovmode gui\|chat\|invisible` | where the stats are shown |
| `.tab on\|off` | stats in the tab list |
| `.tab display <stat>`, `.tab sort <stat>`, `.tab order asc\|desc` | which stat, and how it is sorted |
| `.teamreport [pc\|ac\|shout]` | sends the teams' stats to that chat |
| `.1s` `.2s` `.3s` `.4s` `.4v4` | queue Solo, Doubles, 3v3v3v3, 4v4v4v4, 4v4 |
| `.ac on\|off`, `.ac status` | anticheat |
| `.reportspam on\|off` | report helper for replays |
| `.api new <key>`, `.noapikey` | set an API key, switch keyless mode |
| `.irc help`, `.msg <user> <message>` | IRC |
| `.clickgui on\|off`, `.clearcache`, `.debugging on\|off` | menu, cached stats, debug messages |

The up arrow in chat brings back earlier commands, and Tab completes them.

`.commands off` turns the commands off; the menu turns them back on.

## The loader

- **Finds your game** and shows the client, version, memory use and uptime
- **Inject** by hand, or automatically as soon as a game starts
- **Updates** itself from the GitHub releases
- **Plugins:** add plugin jars, turn them on and off, and see load errors
- **Live log** of the game OVson is running in
- **Diagnostics:** checks for the usual problems and copies a report
- **Crash dumps:** lists them and helps you open an issue
- **Session card** for your Bed Wars play sessions
- Light and dark theme, tray icon, start with Windows
- **Custom DLL:** inject your own build instead of the built-in one

### Files

| Path | |
| --- | --- |
| `%APPDATA%\OVson\config.json` | settings |
| `%LOCALAPPDATA%\OVson\plugins\` | plugin jars |
| `%LOCALAPPDATA%\OVson\logs\` | logs, one per game |
| `%LOCALAPPDATA%\OVson\dumps\` | crash dumps |

### Something went wrong?

Open **Diagnostics** in the loader first. If that doesn't help,
[open an issue](https://github.com/alperenproo/ovson/issues) with your client,
what happened, and the newest `OVson_*.log`. Look through the log before you
post it: it contains player names.

## Plugins

Plugins are small Java programs that run in the game. The same jar works on
every supported client, with no Minecraft jar or mappings needed. They can
react to events and packets, hook Minecraft's methods, draw on the HUD and in
the world, open their own screens, add modules with settings to the menu, and
use OVson's stats and teams.

```java
@PluginInfo(name = "MyPrefix", version = "1.0", author = "You", apiVersion = "1.2")
public class MyPrefix extends OVsonPlugin {
    @Override
    public void onEnable() {
        ChatAPI.setPrefix(this, "§8[§bMy Client§8]§r ");
        ChatAPI.showPrefixedMessage("Hello!");
    }

    @Override
    public void onDisable() {}
}
```

**Install:** add the jar on the loader's Plugins page, or put it into
`%LOCALAPPDATA%\OVson\plugins\` and press Reload on the Plugins tab in game.

**Write your own:** read the [documentation](https://alperen.cat/ovson/docs).
It has a quick start, examples and a guide for porting mods from other clients.

> [!CAUTION]
> Plugins have full access to your game and your computer. Only install ones
> you trust.

## Building from source

You need:

- Windows and Visual Studio 2022 or newer with the *Desktop development with C++* workload
- [Slint C++ 1.16.1](https://github.com/slint-ui/slint/releases/tag/v1.16.1), for the loader
- JDK 9 or newer and Python 3, only if you change the plugin API

Run these in a *Developer PowerShell for VS*, in the folder with
`OVson.sln`:

```powershell
# 1. Only after changing OVsonAPI: rebuild the jar that goes into the DLL
cd OVsonAPI; python build_api.py; cd ..

# 2. The DLL -> x64\Release\OVson.dll
msbuild OVson.sln /t:OVson /p:Configuration=Release /p:Platform=x64

# 3. The loader, with that DLL inside -> x64\Release\OVsonLoader.exe
msbuild OVson.sln /t:OVsonLoader /p:Configuration=Release /p:Platform=x64
```

Both steps at once: open `OVson.sln` in Visual Studio, pick **Release** and
**x64**, and build the solution. If Slint isn't in
`C:\Program Files\Slint-cpp 1.16.1`, set the `SLINT_ROOT` environment variable
to its folder.

### Project layout

| Folder | |
| --- | --- |
| `OVson/` | the DLL (C++): rendering, menu, stats, game hooks |
| `OVsonLoader/` | the loader (C++ and [Slint](https://slint.dev)) |
| `OVsonAPI/` | the plugin API (Java), its documentation and example plugins |

## Privacy

To look up stats and tags, OVson sends the names or UUIDs of players in your
game to the services it uses: Mojang, Hypixel, Abyss, Bordic, Prism, Urchin, Seraph,
Khadow and Aurora, depending on your settings. The IRC server gets your
Minecraft name. The loader contacts GitHub for updates and announcements.

Your API key is stored in `config.json`. Don't share that file.

## License

[MIT](https://opensource.org/license/mit) © 2026 alperenproo

Special thanks to **pree**.
