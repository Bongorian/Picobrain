# Picobrain quick start

[日本語](../README.md) · [Controls in Japanese](controls.md) · [Downloads](https://github.com/Bongorian/Picobrain/releases)

Picobrain is a Sega Pico emulator for the **SHARP Brain PW-SH5**. In portrait mode, the game, an optional storybook spread, and the pen pad are stacked vertically. Two demo cartridges and their storybooks are included.

| Download | What to do |
| --- | --- |
| **Picobrain-SD.zip** | Extract `Picobrain-SD.img` and write the image to a microSD card. **This erases the card.** The image includes a dedicated partition for settings and save states. |
| **Picobrain-update.zip** | Copy the extracted contents to the root of an existing FAT32 card. Merge directories. Settings and save states require the dedicated partition. |

Keep the Japanese `アプリ` directory name. On the device, open **ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 → カード → Picobrain**. Select **Pico Spectrum** in **ROM LIBRARY**, touch the pen pad, and press **X** to turn the page.

| Key | Action |
| --- | --- |
| **決定** | Pico red button |
| **Z / X** | Previous / next page |
| **戻る** | Pause menu |
| **ホーム** | Toggle portrait and landscape |
| **音声** | Toggle sound |
| **M** | Save a numbered BMP in `PICO5X/SHOTS/`. Use **Shift+M** if M is mapped to a game control. |

Use the physical keys during landscape play. The pen works on the storybook and pad in portrait mode and in the pause menu.

Use the rear **RESET** button to return to the stock menu. Put your own extracted `.BIN` or `.PCO` files in `ROMS/PICO/`. A matching `.PBK` adds a storybook. If boot stops at the splash screen, set `fastmem=0` in `PBC5.txt` on the card and restart.

[Testing and compatibility](testing.md) · [Build instructions](build.md) · [License](../LICENSE) · [Credits](../NOTICE)
