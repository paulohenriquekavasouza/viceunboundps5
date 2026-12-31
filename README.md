<h1 align="center">
    <img src="docs/logo.webp" alt="ViceUnbound" width="640">
</h1>

Removes the altitude ceiling for aircraft in GTA VI on a jailbroken PS5.

**Compatible with GTA VI 01.003.001, title ID `PPSA01547`, retail (PSN) copy.** With any other version or copy, the mod
changes nothing. Tested on firmware 14.40.

## Warning: a failure can crash the console

ViceUnbound writes to the memory of the running game and to the kernel's record of that memory. It checks both before
writing, but if something goes wrong there, the whole console can crash. Save your game before you load the mod.

## Support

ViceUnbound is free. If you'd like to support its development, you can donate on Ko-fi:

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/phkisnice)

## Requirements

- A jailbroken PS5 with an ELF loader on port 9021.
- **kstuff**, loaded before ViceUnbound. Tested with
  [ElKerninoStuff v0.1.6](https://github.com/Fenix46/kstuff-ng-14.xx/releases/tag/v0.1.6).
- GTA VI 01.003.001 (`PPSA01547`).

## Install

1. Load kstuff and wait until it has finished installing.
2. Send `viceunbound.elf` to port 9021 of your PS5 with any payload sender. A notification says "Waiting for the game."
3. Start the game within 10 minutes and load into story mode. A few seconds later, a notification says "Ready: no
   altitude limit."

There are no buttons or settings. Nothing is installed on the console, and the game's files are not changed. The mod
works until you close the game; send it again the next time you play.

### With an autoloader

Copy `viceunbound.elf` to the folder of your `autoload.txt`, and add it after kstuff:

```text
kstuff.elf
!30000
viceunbound.elf
```

`!30000` waits 30 seconds, which gives kstuff time to finish.

## Build from source

You need Linux (or WSL) with clang and lld 18 or newer, and the
[PS5 payload SDK](https://github.com/ps5-payload-dev/sdk) with support for your firmware. Release v0.50 has the C++
library but stops at firmware 14.22. For 14.40 and 14.42, install the SDK's source over it:

```sh
unzip ps5-payload-sdk.zip -d "$HOME/ps5"                           # release v0.50
git clone https://github.com/ps5-payload-dev/sdk "$HOME/ps5/sdk"  # commit dfcd88c or newer
make -C "$HOME/ps5/sdk" DESTDIR="$HOME/ps5/ps5-payload-sdk" install
```

Then build ViceUnbound. The output is `build/viceunbound.elf`.

```sh
PS5_PAYLOAD_SDK="$HOME/ps5/ps5-payload-sdk" ./build.sh
```

## Reporting bugs

Open an issue at
[github.com/paulohenriquekavasouza/viceunboundps5/issues](https://github.com/paulohenriquekavasouza/viceunboundps5/issues)
with:

- **What happened and what you expected**, and the steps to reproduce it: the aircraft, where you were and what you did.
- **The log**, `/data/viceunbound/viceunbound.log`, pasted as text in a code block. The log of the time before is
  `viceunbound.prev.log` in the same folder.
- **The versions**: ViceUnbound, console firmware, game and kstuff.
- **The other payloads** you load, and in which order. If you can, check whether it still happens with only kstuff and
  ViceUnbound.

Search the open issues first: if yours is there, add your log to it instead of opening a new one.

## Check out my other mods

- [ViceNativeELS](https://github.com/paulohenriquekavasouza/vicenativeels)
- [ViceRedline](https://github.com/paulohenriquekavasouza/viceredline)
- [ViceUnbound](https://github.com/paulohenriquekavasouza/viceunbound)

## Credits

- [XS-GTA6-PS5](https://github.com/XyraL/XS-GTA6-PS5), MIT, by James St-Pierre: the code that reads and writes the
  game's memory, in `third_party/xs-gta6-ps5` with its license and notice.
- [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk), GPL-3.0-or-later, by John Törnblom and contributors.
- [kstuff-ng 14.xx](https://github.com/Fenix46/kstuff-ng-14.xx) and the kstuff projects it builds on.

## License

The source code of ViceUnbound is released under the [MIT License](LICENSE). The files in `third_party/xs-gta6-ps5` keep
their own license and notice.

A built `viceunbound.elf` also contains code from the PS5 payload SDK, so the ELF file as a whole is covered by the
[GNU General Public License, version 3 or later](third_party/ps5-payload-sdk/LICENSE).

ViceUnbound is a fan-made mod. It is not affiliated with or endorsed by the developer or publisher of the game or the
manufacturer of the console.
