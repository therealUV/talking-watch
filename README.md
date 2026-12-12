<div align="center">

# ⌚ Ticko

**A talking Hebrew watch that helps little kids get through their day.**

It tells the time out loud, reminds them what's next (brush teeth, get dressed, shoes on…), and gives a sticker when they're done.

[![Version](https://img.shields.io/badge/version-1.0-7C3AED)](https://github.com/therealUV/talking-watch/releases/tag/v1.0)
[![License: MIT](https://img.shields.io/badge/license-MIT-22C55E)](LICENSE)
[![Works offline](https://img.shields.io/badge/works-offline-2563EB)](#-privacy-and-offline)
[![Buy me a coffee](https://img.shields.io/badge/Buy%20me%20a%20coffee-FFDD00?logo=buymeacoffee&logoColor=000)](https://buymeacoffee.com/yuvalh)

[עברית](README.he.md) · [How it works](#-how-it-works) · [What to buy](#-what-to-buy) · [Build and flash](#-build-and-flash) · [Disclaimer](DISCLAIMER.md)

<img src="docs/images/figures.png" alt="The two Ticko figures on the round watch screen: a princess and a superhero kid" width="640">

</div>

---

## ✨ What Ticko does

- **Says the time.** A short press on the PWR button and the watch says the time in Hebrew ("השעה שבע ועשרים", "it's seven twenty").
- **Reminds about tasks.** Before each task a "soon" icon appears. When it's time, the watch says what to do and shows the task.
- **Celebrates when it's done.** The child taps ✓, a gift box opens with a "ta-da" and a new sticker for the collection.
- **Lets kids start early.** Tapping the "soon" icon starts the task before its time.
- **Keeps unfinished tasks.** If a new task arrives before the last one is done, the old one stays as a small icon (up to 3, for 90 minutes) so it can still be finished.
- **Night mode.** The screen dims during the hours the parents choose.
- **Made for small hands.** Multi-finger touches and long presses are ignored, so holding the watch doesn't press buttons by accident.
- **Two editions.** A princess for girls and **Hero Kid**, an original little superhero, for boys. Each has its own voice, animations and sticker set.

<div align="center">
<img src="docs/images/stickers.png" alt="Some of the reward stickers: star, rocket, dinosaur, crown, rainbow, robot, owl, ball, heart, car, sun, planet" width="720">
</div>

---

## 🧭 How it works

1. **Get the board.** One ready-made round watch board, no soldering (see [What to buy](#-what-to-buy)).
2. **Flash Ticko onto it.** Connect it with USB and run one script. It writes the app plus all the voice clips and pictures. Choose the girl or boy edition.
3. **Connect it to home Wi-Fi.** On first start the watch opens a Wi-Fi network called `Watch-Setup`. Join it from your phone, pick your home network, and choose a 4-digit parent code.
4. **Plan the day.** Open **`http://watch.local`** on a phone or computer at home (or the watch's IP address). Set which tasks happen when, plus volume, brightness and night hours.
5. **Hand it over.** The watch does the rest: it speaks, reminds, celebrates, and logs what was done, skipped or missed, so you can see it on the parent page.

Everything is saved on the watch itself and survives power-off.

---

## 🛒 What to buy

| Part | Where |
|---|---|
| **Waveshare ESP32-S3-Touch-AMOLED-1.75C**: round 1.75" AMOLED touch board with speaker, microphone and battery socket | [AliExpress](https://s.click.aliexpress.com/e/_c3JcezvR) (affiliate link, see below) |
| A USB-C **data** cable (not a charge-only cable) | Any |

> Buy exactly the **1.75C** model. The code is written for this board's pin wiring.

> Ticko is an independent project. It is not affiliated with, sponsored or endorsed by Waveshare, Espressif, AliExpress or any seller. The author does not make or sell any hardware and is not responsible for its quality, safety or anything else about it. See the [Disclaimer](DISCLAIMER.md).

---

## 💛 Free, and an honest note

**Ticko is free.** The code, art and voice clips are all here under the MIT license. There's no app, no account and no subscription.

**The AliExpress link above is an affiliate link.** If you buy through it, I may earn a small commission at no extra cost to you. You don't have to use it: the same board from any seller works exactly the same.

If Ticko helps your family and you'd like to say thanks, you can [buy me a coffee ☕](https://buymeacoffee.com/yuvalh). It's never required.

---

## 🔧 Build and flash

**You need:**
- [ESP-IDF 5.5](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/get-started/) (tested on 5.5.6)
- Python 3 with Pillow, and `rsvg-convert` (`brew install librsvg` on macOS)

> ⚠️ Flashing can make a board unusable or erase it, and you do it at your own risk. See the [Disclaimer](DISCLAIMER.md).

**Flash** (watch connected by USB):

```bash
cd watch-firmware
./scripts/flash_all.sh                  # girl edition (princess)
./scripts/flash_all.sh --edition boy    # boy edition (Hero Kid)
./scripts/flash_all.sh --edition boy --build-only   # build without flashing
```

The script renders the pictures, packs the voice clips into the storage image, builds the app, and flashes both.

**If flashing fails** with "No serial data received", put the board in download mode and try again:
1. Press and hold **BOOT**.
2. Press **PWR** briefly.
3. Release **BOOT**.

**Tests** run on your computer, no watch needed:

```bash
make -C watch-firmware/tests
```

---

## 🛠️ How it was made

- **Hardware:** an ESP32-S3 with a 466×466 round AMOLED screen, the CST9217 touch chip, the ES8311 audio codec and speaker, and the AXP2101 battery chip.
- **Software:** ESP-IDF and LVGL 9. The schedule and task logic live in a small core library covered by host unit tests (9,000+ checks).
- **Art:** every figure, icon and sticker is original, drawn as code-generated SVG (`scripts/make_svgs.py`, `scripts/make_boy_svgs.py`) and rendered for the screen. No copyrighted characters.
- **Voices:** 742 Hebrew clips per edition (every minute of a 12-hour clock plus each task's "soon" and "now"). They were made with a text-to-speech service (ElevenLabs voices), then trimmed and evened out in volume by our own scripts. The finished clips are in the repo, so building needs no API key.
- **Battery:** the screen really sleeps, Wi-Fi wakes only for a short clock sync every 30 minutes, and the speaker and CPU rest between uses.

---

## 🔒 Privacy and offline

Ticko works without the internet. Wi-Fi is used only at setup and for a short clock sync every 30 minutes. The parent page is served by the watch itself on your home network: no cloud, no tracking, no data leaves the house.

---

## 📁 What's in the repo

| Folder | What's in it |
|---|---|
| `watch-firmware/main` | The watch app: screen (LVGL 9), audio, Wi-Fi and the parent page |
| `watch-firmware/components/core` | Schedule and task logic, with unit tests |
| `watch-firmware/components/waveshare__…` | Waveshare's board driver, with small fixes (listed in `PATCHED.md`) |
| `watch-firmware/assets` | Figures, icons and stickers for both editions |
| `watch-voice/device` | The princess voice: 742 Hebrew clips plus sound effects |
| `watch-voice/voices/hero` | The Hero Kid voice |
| `watch-voice/scripts` | Scripts that made and checked the clips |

---

## ⚠️ Disclaimer

**Ticko is a free hobby project, provided "as is", with no warranty of any kind, and you use it entirely at your own risk.** The author is not responsible for any damage to any hardware, device, battery, property or data, for any injury, or for any result of building, flashing, wearing or using it. The author has no connection to the hardware or its makers and sellers, and is not responsible for its quality, safety or impact. It is not a toy, not a certified children's product, and not a safety, medical or alarm device: reminders and times can be wrong or missed. Lithium batteries and small parts are dangerous for children, so an adult must always supervise.

By using the project you accept the full [Disclaimer and Limitation of Liability](DISCLAIMER.md). Please read it before you start.

---

## 📝 Credits

- **Font:** [Baloo 2](https://github.com/EkType/Baloo2), under the SIL Open Font License.
- **License:** [MIT](LICENSE). Use is also subject to the [Disclaimer](DISCLAIMER.md).

<div align="center">

Made with ❤️ for little kids and their parents.

[![Buy me a coffee](https://img.shields.io/badge/Buy%20me%20a%20coffee-FFDD00?logo=buymeacoffee&logoColor=000)](https://buymeacoffee.com/yuvalh)

</div>
