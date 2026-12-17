# Leo's Dinosaur Adventures Gizmo

Custom smartwatch firmware for the **Waveshare ESP32-S3-Touch-AMOLED-2.06** turning it into an interactive **Leo's Dinosaur Adventures Gizmo**.

## Features

1. **Watch Face (`WATCH` tab)**
   - Digital museum clock backed by the onboard `PCF85063` RTC (auto-seeded to compile time if unset).
   - Live seconds arc around the tappable Gizmo Core.
   - `QMI8658` IMU explorer step counter & live motion bar.
   - Shake wrist (or tap **DINO ROAR!**) for an instant dinosaur roar.
2. **Size-O-Matic (`SHRINK` tab)**
   - Animated **SHRINK!** (`100%` -> `1% Ant Size`) and **GROW!** (`1%` -> `100% Normal`) energy chamber with downward/upward sci-fi FM beam sound effects.
   - Shake the watch while on the Shrink tab to toggle size!
3. **Dino-Dex Scanner (`DINO` tab)**
   - 8 prehistoric creatures: *Tyrannosaurus Rex, Triceratops, Diplodocus, Stegosaurus, Velociraptor, Pteranodon, Ankylosaurus, Spinosaurus*.
   - **SCAN** button triggers radar sweep animation & ping; **ROAR!** button (or wrist shake) plays each creature's distinct procedural roar.
4. **Gizmo Lab (`LAB` tab)**
   - AMOLED Brightness (`CO5300`), Speaker Volume (`ES8311`), Auto-Sleep timer, Raise-to-Wake, Shake-to-Roar, on-watch clock adjuster, and live hardware telemetry.
   - **PWR side button**: short-press returns to Watch tab or toggles display sleep/wake.
   - **POWER OFF** button: requires a confirmation tap, then shuts down the device through the AXP2101 PMU.

## Optional MicroSD Custom Sounds

If a MicroSD card is inserted, the Gizmo automatically plays **16 kHz, 16-bit PCM `.wav`** files if present, falling back seamlessly to the built-in audio synthesizer otherwise:

- `/sfx/boot.wav`, `/sfx/beep.wav`, `/sfx/ping.wav`, `/sfx/shrink.wav`, `/sfx/grow.wav`, `/sfx/activate.wav`
- `/dino/trex.wav`, `/dino/triceratops.wav`, `/dino/diplodocus.wav`, `/dino/stegosaurus.wav`, `/dino/raptor.wav`, `/dino/pteranodon.wav`, `/dino/ankylosaurus.wav`, `/dino/spinosaurus.wav`

Example generated WAV files are included in [sdcard/sfx/](/sdcard/sfx) and [sdcard/dino/](/sdcard/dino). Copy the entire `sdcard/sfx` and `sdcard/dino` folders to the MicroSD card root.

## Optional MicroSD Dino-Dex

Example card files are provided in [sdcard/dino/](/sdcard/dino). Copy the folder contents directly to the root of the SD card so that `dex.json` is at `/dino/dex.json` and the PNG files are at `/dino/*.png`.

Place a JSON array at `/dino/dex.json` (or an object containing a `dinosaurs` or `dinos` array). For each entry, `id`, `name`, `nickname`, `era`, `diet`, `size`, `fact`, `accent`, `badge`, and `sound` are supported:

```json
{
  "dinosaurs": [
    {
      "id": "trex",
      "name": "Tyrannosaurus Rex",
      "nickname": "Tyrant Lizard King",
      "era": "Late Cretaceous (68 MYA)",
      "diet": "Carnivore",
      "size": "12m long | 4m tall",
      "fact": "Its powerful jaws could crush solid bone.",
      "accent": "#FF5252",
      "badge": "#2E1115",
      "sound": "trex"
    }
  ]
}
```

Put the matching transparent PNG at `/dino/<id>.png`, for example `/dino/trex.png`. PNGs are displayed inside the Dino-Dex crest and scaled to fit. If `/dino/dex.json` is missing or invalid, the built-in Dino-Dex is used automatically.

Put a matching full-screen GIF at `/dino/<id>.gif`, for example `/dino/trex.gif`. When Scan is tapped for that dinosaur, the GIF is displayed over the entire screen and plays once. Tap the GIF to skip it. If the GIF is missing or invalid, the existing scan animation is used.

Example GIFs are provided in [`sdcard/dino/`](./sdcard/dino). Copy one of them to `/dino/<id>.gif` to test the feature.

## Build & Flash (PlatformIO)

```powershell
pio run
pio run -t upload
```
