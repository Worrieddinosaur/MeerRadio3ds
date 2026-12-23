<div align="center">

<img src="assets/banner.png" alt="Meer Radio" width="384">

# Meer Radio

**AM/FM radio for the Nintendo 3DS**

Pixel-art tuner · real station frequencies · song titles · spectrum visualizer

[![Build](https://github.com/meerok/MeerRadio3ds/actions/workflows/build.yml/badge.svg)](https://github.com/meerok/MeerRadio3ds/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/meerok/MeerRadio3ds?label=download)](https://github.com/meerok/MeerRadio3ds/releases/latest)

<img src="preview.png" alt="Meer Radio running on 3DS" width="400">

</div>

---

## Install

### QR code (fastest)

On your 3DS open **FBI > Remote Install > Scan QR Code** and point the camera at this:

<img src="assets/qr.png" alt="QR code to install MeerRadio.cia" width="200">

### Manual

1. Download `MeerRadio.cia` from the [latest release](https://github.com/meerok/MeerRadio3ds/releases/latest).
2. Copy it to your SD card.
3. Open FBI, find the file and choose **Install CIA**.

Meer Radio then shows up on your HOME Menu.

### Homebrew Launcher (.3dsx)

1. Download `MeerRadio.3dsx` from the [latest release](https://github.com/meerok/MeerRadio3ds/releases/latest).
2. Copy it to `sdmc:/3ds/` on your SD card.
3. Open the Homebrew Launcher and pick Meer Radio.

> **Before you start:** you need custom firmware (Luma3DS) and a DSP dump. Run **DSP1** once so `sdmc:/3ds/dspfirm.cdc` exists, otherwise homebrew has no sound.

---

## How it works

The 3DS has no AM/FM radio chip, so Meer Radio plays real AM and FM stations from their internet streams over Wi-Fi. Every station sits at its real frequency on the dial.

Meer Radio waits for the console to be on Wi-Fi before it tunes in or scans: open it before the 3DS has connected, or lose the signal while listening, and the station starts (again) once the connection is back. The signal bars at the top turn red while there's no connection.

## Features

| | |
|---|---|
| 📻 **FM, AM and Favorites** | A frequency dial with a sliding needle and a marker for every station |
| 📡 **SCAN** | Loads real AM/FM stations for any of 80 countries from radio-browser.info |
| 🎵 **Now playing** | Song titles from the station scroll across the LCD |
| 📊 **Visualizer** | 16-band spectrum meter with peak caps and a speaker grille that pulses with the bass |
| 🌫️ **Tuning static** | Soft static while a station locks on, like a real radio |
| 🎧 **Lid closed** | Keeps playing with the lid shut when headphones are plugged in (the 3DS turns its speakers off when closed) |
| 💾 **Remembers** | Volume, favorites, country and your last station. Favorites stay in FAV whatever country is picked |

## Controls

| Button | Action |
|---|---|
| D-Pad ◀ ▶ | Previous / next station |
| D-Pad ▲ ▼ | Move through the list |
| A | Play the selected station (press again to stop) |
| B | Stop (while searching: clear the search) |
| X | Favorite on/off |
| Y | Switch band: FM, AM, FAV |
| L / R | Volume down / up |
| SELECT (on its own) | Screens off (any button turns them back on). Luma's L + Down + SELECT still opens Rosalina |
| START | Exit |
| Touch | Tap stations, tabs and buttons. Drag the list to scroll |
| SEARCH box | Find stations by name or frequency across FM and AM: `rock`, `89.1`, `89`, `fm 98`. Tap a tab to leave the search |
| Update button | Small download button next to the country badge: check GitHub for a newer release and install it |

## Picking your country

On first launch Meer Radio picks your country from your 3DS's system settings and scans its stations. To change it, tap the country button at the top of the touch screen and pick from the list (Philippines, Chile, Sweden, Brazil and 75 more). Picking a country swaps in its stations. Each country's scan is saved on the SD card, so going back to a country shows its stations at once, without downloading. Tap **SCAN** to download a fresh list for the current country.

Only stations with a frequency in their name or tags show up, so some countries have more than others.

## Adding your own stations

Edit `sdmc:/3ds/MeerRadio/stations.txt`. One station per line:

```
FM|90.3|KEXP Seattle|https://kexp-mp3-128.streamguys1.com/kexp128.mp3
AM|580|My Station|http://example.com/stream.mp3
```

Streams need to be **MP3 or AAC** (AAC-LC or HE-AAC, plain HTTP/HTTPS, Shoutcast/Icecast, or a .pls/.m3u that points to one). HE-AAC v2 streams play in mono. HLS (.m3u8) streams aren't supported yet, so some big commercial stations won't appear after a scan.

### Files on your SD card

| File | What it is |
|---|---|
| `/3ds/MeerRadio/stations.txt` | Your station list, edit freely |
| `/3ds/MeerRadio/scanned_XX.txt` | Stations SCAN found for country XX (e.g. `scanned_BR.txt`). SCAN replaces it; delete it to scan that country again next time |
| `/3ds/MeerRadio/settings.txt` | Volume, country, favorites and last station. Set `static=0` to turn off tuning static |
| `/3ds/MeerRadio/log.txt` | What the app was doing, handy to attach to a bug report |

## Reporting a crash

If Meer Radio crashes, take a photo of the Luma3DS crash screen and post it with your `log.txt` in an issue. The **PC** and **LR** values show exactly where it happened.

---

## Building from source

Every push to `main` is built by GitHub Actions, which publishes `MeerRadio.cia` and `MeerRadio.3dsx` to the latest release.

To build on your own computer:

1. Install [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the 3DS tools.
2. Install the libraries:
   ```
   sudo dkp-pacman -S 3ds-dev 3ds-curl 3ds-mbedtls 3ds-zlib 3ds-mpg123
   ```
3. Put [makerom](https://github.com/3DSGuy/Project_CTR/releases) and [bannertool](https://github.com/diasurgical/bannertool/releases) on your PATH.
4. Run `make cia`.

Built with libctru, citro2d, libcurl, mbedTLS and libmpg123.

## Credits

- Station directory: [radio-browser.info](https://www.radio-browser.info)
- Colors: Sweetie 16 palette by GrafxKid
- Made by **Meer**
