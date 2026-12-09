# Touch Typer: touchscreen auto-typer for the Waveshare RP2350-Touch-AMOLED-1.8

This firmware makes the board act as a USB keyboard. Its touchscreen shows your
**subjects**. Tap a subject to see its **entries**, then tap an entry and the board
types the entry's text into whatever has focus on the connected computer or phone.

It works on **Linux, macOS, iOS/iPadOS** (and Windows) without drivers, because the board
is a plain USB HID keyboard.

```
┌──────────────────────┐      ┌──────────────────────┐
│ Subjects           ● │      │ <  Work            ● │
├──────────────────────┤      ├──────────────────────┤
│ ▌Work          3  >  │ tap  │ ▌E-Mail              │ tap → types
│ ▌Shell         3  >  │ ───► │ ▌Signature           │ "max@…"
│ ▌Private       2  >  │      │ ▌Login               │
└──────────────────────┘      └──────────────────────┘
  ● green = USB connected, red = not connected
```

- **Works the same on PC and Apple.** Symbols like `@ { } [ ] \ | ~ €` need different key
  combinations on Apple devices (Option) than on Linux/Windows (AltGr). On first start the
  device asks which kind of device you type into. The choice is saved on the board, and you
  can change it any time with the **PC / Mac** badge in the header. The same screen has a
  **Type test text** button so you can check the result in a text field.
- When idle (and at start-up) a pair of **googly eyes** looks around, blinks, sometimes goes
  cross-eyed or rolls its eyes, and dozes off after a while. Touch the screen and the eyes
  look at your finger. Let go and the menu opens.
- Both board revisions are supported and **detected automatically**: V1 (SH8601 + FT3168)
  and V2 (CO5300 + CST820).
- Paging with `<` `>` buttons or by swiping up/down. Swiping right goes back.
- **PIN entry with digit wheels:** one wheel per PIN digit. Swipe or flick a wheel to roll
  it, or tap above or below the middle row to step it. Then press **OK**. **Reset** sets all
  wheels back to 0.
- **Encryption with a PIN:** when a PIN is set, all names, labels and texts are stored encrypted
  and are only decrypted (into RAM) after the PIN is entered. Locking wipes them again.
- The screen switches off after a longer idle time. The touch that wakes it never types anything.
- If Caps Lock is on, the board turns it off before typing and turns it back on afterwards.

## Configuration (local only)

All subjects and texts live in **`config/macros.json`** inside this repo. That file is
listed in `.gitignore`, so it stays on your machine and is never committed or pushed.
At build time it is compiled into the firmware. There is no companion app, and the
device makes no network connections.

```bash
cp config/macros.example.json config/macros.json   # build.sh does this on first run
$EDITOR config/macros.json
```

```json
{
  "keyboard_layout": "de",
  "default_os": "ask",
  "swap_iso_keys": false,
  "key_delay_ms": 8,
  "rotation": 0,
  "brightness": 70,
  "eyes_after_s": 30,
  "off_after_s": 300,
  "lock_after_s": 300,
  "pin": "",
  "subjects": [
    {
      "name": "Work",
      "color": "#3b82f6",
      "entries": [
        { "label": "E-Mail", "text": "max.mustermann@example.com" },
        { "label": "Login",  "text": "max.mustermann\tpassword\n" }
      ]
    }
  ]
}
```

| Key | Meaning |
|---|---|
| `keyboard_layout` | Language of the keyboard layout set **on the host**: `us` or `de`. (`de-mac` from older configs still works and means `de` + `default_os: apple`) |
| `default_os` | `ask` (show the picker on first start), `pc` or `apple`. A choice made on the device always wins |
| `swap_iso_keys` | Apple + `de` only. Set to `true` if `^` and `<` come out swapped on your Mac |
| `key_delay_ms` | Delay between key events. Raise it (e.g. 20) if characters get lost. Apple devices always get at least 12 ms |
| `rotation` | Screen rotation in degrees clockwise: `0` (portrait), `90`, `180`, `270` (landscape = 90/270). Touch is rotated too |
| `brightness` | 5–100 |
| `eyes_after_s` | Seconds of inactivity before the eyes come back (`0` = never) |
| `off_after_s` | Seconds of inactivity before the screen turns off (`0` = never) |
| `lock_after_s` | Seconds of inactivity before the PIN is required again (`0` = never) |
| `pin` | 4–12 digits. Encrypts all strings and locks the device. Leave empty for no lock and **no encryption**. 10–12 digits recommended (see below) |
| `kdf_iterations` | Optional, default 30000 (≈1 s unlock time). Higher = slower brute force, slower unlock |
| `subjects[].color` | `#RRGGBB`, optional |
| `entries[].text` | UTF-8. `\n` = Enter, `\t` = Tab |

To check your config without building:
`python3 tools/gen_config.py --check config/macros.json`.
The check warns about characters that the selected layout cannot type.

Labels are drawn with an ASCII font: umlauts in **labels** show as `?`.
Umlauts in the **text** are typed correctly with the `de` and `de-mac` layouts.

## Build & flash

You need `cmake`, `python3`, `git`, the ARM toolchain (`arm-none-eabi-gcc`) and a host C
compiler. The host compiler is needed because the SDK builds `picotool` itself.

```bash
# Arch / SteamOS:   sudo pacman -S cmake arm-none-eabi-gcc arm-none-eabi-newlib
# Debian / Ubuntu:  sudo apt install cmake gcc-arm-none-eabi libnewlib-arm-none-eabi build-essential
# macOS:            brew install cmake && brew install --cask gcc-arm-embedded
./build.sh
```

`build.sh` uses `$PICO_SDK_PATH` if it is set. Otherwise it downloads Pico SDK 2.1.1.
The result is `build/touch_typer.uf2`.

**Flashing:** hold **BOOT** and plug the board in (or press RESET while holding BOOT).
A drive called `RP2350` appears. Copy `build/touch_typer.uf2` onto it, and the board reboots into the firmware.

Each time you change `config/macros.json`, run `./build.sh` and flash again.

Optional CMake flag: `./build.sh -DBOARD_VERSION=1` (or `2`) forces a board revision
instead of auto-detecting it.

## Host notes

- **Linux:** no setup. The layout you pick must match your desktop or console keymap.
- **macOS:** select **Apple** on the device. On first connect, the *Keyboard Setup
  Assistant* may appear. Press the requested keys or close it.
- **iOS / iPadOS:** select **Apple** on the device. Connect via USB-C (or the Lightning-to-USB
  camera adapter). The hardware keyboard layout is set under *Settings → General → Keyboard →
  Hardware Keyboard*. It must match `keyboard_layout`. Also turn off *Auto-Capitalization* and
  *Auto-Correction* there, or iOS may change the typed text.
- **If symbols come out wrong** (e.g. `«` instead of `@`): the PC/Mac setting on the device
  doesn't match the host. Tap the badge in the header and switch it.
- Dead keys (`^`, `` ` ``, `´`, and `~` on Mac) are followed by a space automatically, so the
  plain character appears.

## Security

**With a `pin`:**
- The build derives a key from the PIN (PBKDF2-HMAC-SHA256 with a random salt) and encrypts
  every subject name, label and text with ChaCha20.
- An HMAC-SHA256 tag tells a correct PIN from a wrong one. The PIN itself is not stored in
  the firmware, which is why you press **OK** after typing it.
- On the device, decryption happens only in RAM after the PIN is accepted. Locking (after
  `lock_after_s`) overwrites the decrypted copy.
- After 3 wrong PINs, the keypad waits 5 s, then 10 s, 20 s, and so on, up to 5 minutes.
- Visible without the PIN: the number of subjects and entries, the subject colours, and the
  PIN length (needed for the number of wheels).

**Limits:**
- Someone who copies the flash (BOOTSEL mode) can guess PINs offline on a PC, at maybe a few
  hundred to a few thousand PINs per second on a GPU at the default settings.
- A 4–6 digit PIN falls in seconds to minutes. 8 digits takes hours to days. **10–12 digits**
  take years.
- Use a long PIN if you store anything sensitive.

**Without a `pin`:** texts are stored in plain text and can be read out over USB.

`config/macros.json` on your computer is never encrypted. It stays local and is git-ignored.

## Project layout

```
config/macros.example.json   example config (committed)
config/macros.json           your config (git-ignored, local only)
tools/gen_config.py          JSON -> build/generated/macros_config.h
src/display.c  qspi.pio      AMOLED driver (PIO QSPI + DMA, full framebuffer)
src/touch.c                  FT3168 / CST820 touch + board revision detection
src/ui.c  gfx.c              screens, buttons, drawing
src/eyes.c                   idle eyes animation
src/settings.c               PC/Apple choice stored in the last flash sector
src/vault.c crypto.c         PIN unlock, decryption (ChaCha20, PBKDF2/HMAC-SHA256)
src/keyboard.c layouts.c     USB HID typing, US / DE / DE-Mac layouts
src/usb_descriptors.c        USB keyboard descriptors (TinyUSB)
```

Debug output: UART0 (GPIO 0/1), 115200 baud.

Pin map and panel init sequences come from Waveshare's official examples.
The fonts in `src/fonts/` are © STMicroelectronics, BSD-3-Clause (license header kept).
