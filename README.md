<div align="center">

<img alt="Elslicer" src="branding/icon_512.png" width="128" height="128">

# Elslicer

**A slicer that sets itself up.**

Free and open source · Mac (Apple Silicon, macOS 27) and Windows (64-bit) · based on OrcaSlicer 2.5

[Download for Mac](https://github.com/eladitz/elslicer/releases/latest/download/Elslicer.dmg) ·
[Download for Windows](https://github.com/eladitz/elslicer/releases/latest/download/Elslicer-Setup.exe) ·
[Website](https://ai.itzkin.com/elslicer.html) ·
[Makers](https://ai.itzkin.com/makers/) ·
[Support on Ko-fi](https://ko-fi.com/eladitzkin)

</div>

Elslicer is [OrcaSlicer](https://github.com/OrcaSlicer/OrcaSlicer) with the parts I kept wishing for:
- AI picks the settings once you say what the print is for.
- You can ask about a problem in your own words.
- Makers build origami animals, folding boxes, lace masks, star maps and more.
- It mixes new colours from the filaments you have, and can paint patterns over a whole object.
- You can watch the printer, its camera and every print you've made, without leaving the app.

Every OrcaSlicer printer, profile and setting is still there.

> Elslicer is not ElegooSlicer, and it is not made by or affiliated with the OrcaSlicer team.

## Features

### AI
- **AI Setup:** say whether the print is to look at, has to take load, is a quick test or a gift, and the AI picks the settings.
  - The AI is asked once. After that, sliders move between the settings it sent, at no extra cost.
  - Only measurements of your model are sent, never the model itself.
  - Every change is checked against a list of safe settings and limits.
- **Elai:** ask "my print has strings" or "how do I remove the brim" and follow up like you would with a person.
  - It looks up Elslicer's own settings and fixes first, and links to the right setting.
  - A setting changes only when you click its button.
- **Any AI:**
  - On a Mac with Apple Intelligence, Elai uses Apple's model: free, offline and private.
  - You can also use Ollama or LM Studio on your own computer.
  - Or use your own key for Claude, OpenAI, Gemini, Groq, OpenRouter or Mistral.
- **Guide me:** sections of the settings explain what they do for your print.

### Make
Each maker sits in the **Make** menu, and under Add Models when you right-click the plate. You can get more from [the makers catalogue](https://ai.itzkin.com/makers/). Makers update only when you click Update.
- **Origami:** thirteen animals, a mask, or your own model, unfolded into flat sheets with grooved, numbered folds.
- **Folding boxes:** trays, lidded boxes and mailers that lock shut without glue.
- **Lace masks:** carnival masks in lace, filigree or net, printed flat and thin.
- **Star maps:** the real sky over any place and night, as a card, a full-sky print, an arch or a coaster, with a zodiac sign and a leaning stand or easel.
- **Picture frames, lampshades, lithophanes, boxes, TPU bags and ink stamps.**
- **Block figures:** a poseable figure in snap-together pieces, at brick scale or bigger for display.
- **Mirror birds:** half a bird with a flat side; on a mirror the reflection makes the other half. Eight birds, with the wings in any position.
- **Horns:** devil, ram, antlers, unicorn and ten more, that screw onto a headband, a forehead tiara or sew-on discs. One thread for all of them, so you can swap horns.
- **Cat Hands:** tiny human hands for your cat's paws, for a photo. Praying, clasped, plotting and seven more poses, as human hands with painted nails, cartoon gloves or a skeleton. Shaped to print without supports, except the skeleton.
- **Micro didgeridoo:** a full-length didgeridoo folded into standing legs or a snake coil, tuned to the note you choose. No supports, inside the pipe either.
- **Nesting dolls:** smaller copies of your objects that fit inside each other.
- **Fit to head:** scales a crown, headband or mask to a head of your size.

### Colour
- **Palette:** pick two filaments of the same material and get up to 8 mixed colours between them. The colours are printed as alternating thin layers.
- **Colour gradient:** fade an object from one colour to the other in any direction, using one mixed filament slot.
- **Paint a pattern:** right-click an object to cover it in one of 33 patterns, such as spots, camouflage, marble, scales, flames or stained glass. Each colour goes to a filament you choose, and the pattern wraps around any shape with no seams.
- **True colours:** mixes are predicted with Prusa's open pigment-mixing model, so the swatch is close to the print.

### Printer
- **Device page:** status, light, fans, temperatures, speed, Z offset, pause and cancel, loaded filaments, and the camera in its own window.
- **Filament sync:** sets the app's filaments and colours from what the printer reports.
- **Phone Remote:** watch and control a print from your phone.
- **Print Journal:** logs every print with a photo when it ends. You can add your own photos and notes. Optionally, an AI suggests fixes, and they appear the next time you print something similar.
- **Continue from layer:** carries on a failed print from the layer you choose. This is experimental, so test it on an empty bed first.

The printer dashboard, filament sync and camera work with Flashforge printers in LAN mode (tested on the Creator 5). Slicing works with every printer OrcaSlicer supports.

### Fixes
- A prime tower that would run off the plate moves to the nearest free space instead of stopping the slice.
- Large overhangs are flagged, and you're asked before sending a print with support off.
- A project made for another printer opens on your printer and settings.
- Dark throughout, with no cloud account or sign-in.

## Install

**Mac:** download [Elslicer.dmg](https://github.com/eladitz/elslicer/releases/latest/download/Elslicer.dmg) and drag **Elslicer** to Applications. It's signed and notarized by Apple, and needs Apple Silicon and macOS 27.

**Windows:** download [Elslicer-Setup.exe](https://github.com/eladitz/elslicer/releases/latest/download/Elslicer-Setup.exe), for 64-bit Windows 10 or 11.
- The installer isn't code-signed yet, so Windows SmartScreen may warn you. Click **More info → Run anyway**.
- These don't work on Windows yet: Elai's on-device model, HEIC photos, and USD, USDZ, ABC or PLY import.

Then pick your printer in the setup wizard. To use the printer dashboard, add the printer's address and allow Elslicer on your local network when asked.

Both download links always point at the [latest release](https://github.com/eladitz/elslicer/releases/latest).

## Privacy

Models, prints and photos stay on your computer. Only what you send to an AI service you chose leaves it. Phone Remote passes printer status and camera snapshots through a relay on itzkin.com while it is on.

## Build from source

Elslicer builds like OrcaSlicer: see the [OrcaSlicer build guide](https://www.orcaslicer.com/wiki/how_to_build).
- **Mac:** `./build_release_macos.sh -a arm64 -t 27.0`. The app is then in `build/arm64/OrcaSlicer/`, and `./branding/install.sh` installs it as Elslicer.
- **Windows:** the installer is built by GitHub Actions in `.github/workflows/elslicer_windows.yml`.

## Credits and license

Elslicer is built on [OrcaSlicer](https://github.com/OrcaSlicer/OrcaSlicer), which in turn draws on [Bambu Studio](https://github.com/bambulab/BambuStudio), [PrusaSlicer](https://github.com/prusa3d/PrusaSlicer), [SuperSlicer](https://github.com/supermerill/SuperSlicer) and [Slic3r](https://github.com/Slic3r/Slic3r). Thanks to everyone who made those.

- Elslicer, like OrcaSlicer, is licensed under the **GNU Affero General Public License, version 3**. If you use any part of it in any way (even behind a web server), your software must be released under the same license.
- It includes a **pressure advance calibration pattern test** adapted from Andrew Ellis' generator, licensed under the GNU General Public License, version 3. Ellis' generator is itself adapted from Sineos' generator for Marlin, also GPL-3.0.
- The optional **Bambu networking plugin** is based on non-free libraries from Bambu Lab.

Made by [Elad Itzkin](https://ai.itzkin.com). If it saves you a failed print, [a coffee on Ko-fi](https://ko-fi.com/eladitzkin) keeps it going.
