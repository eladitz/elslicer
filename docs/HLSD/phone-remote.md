# Phone Remote

Phone Remote lets a phone watch the printer and drive Elslicer, at home or away. The phone side is an installable web app with its relay at itzkin.com/remote; that code is in the separate `elslicer-remote` project. The Elslicer side is `src/slic3r/GUI/ElslicerRemote.cpp`.

## Why a relay

The relay runs on shared hosting, which serves plain PHP requests only: no WebSockets and no long-running processes. So Elslicer and the phone never connect to each other. Both make short HTTPS calls to `api.php`:

- **Phone:** leaves commands in an inbox and polls for replies and the latest state.
- **Elslicer:** polls the inbox. It polls every second while a phone has polled in the last minute, and every five seconds otherwise.
- **Elslicer posts back:** its state (printer report, plate summary, camera time), replies to commands, and files such as camera pictures, plate thumbnails, maker folders and the models the phone sends.

Everything on the relay is deleted after 24 hours.

## Trust

The pairing link carries a random token after `#t=`. The fragment never reaches the server, and the phone keeps the token in local storage. Every call sends the token in `X-Remote-Token`, and the relay stores only its SHA-256.

**What never leaves the Mac:**
- the printer's address, serial number and access code;
- the AI key.

The printer report is cut to a fixed list of fields (`PRINTER_FIELDS`) before it is posted.

**What the phone may do to the printer:** pause, continue, cancel and the light. Heaters, motion and other printer commands are refused.

## Commands

| Command | What Elslicer does |
|---|---|
| `control` | `jobCtl_cmd` through `send_flashforge_control`. |
| `light` | `lightControl_cmd`. |
| `plates` | Lists the plates and their objects, and uploads a thumbnail of each. |
| `slice` | Selects the plate and posts `EVT_GLTOOLBAR_SLICE_PLATE`, as the Slice plate button does. |
| `load` | Fetches the file and loads it as a model only (`LoadStrategy::LoadModel`), so a project's settings never replace the Mac's. |
| `makers` / `maker_open` | Uploads the maker's folder once per version and returns what the page needs at start: `maker_printer_info()` and the maker's store. |
| `maker_add` | Fetches the page's add message and runs `add_maker_objects()`, the same code as the maker window. |
| `store_set` | Saves a value in the maker's store. |
| `send` | `Plater::send_gcode_unattended`: the Print button's path, with `UnattendedSend` set. The pre-print checks ask nothing, the Flashforge send window's choices come from `FlashforgePrintHostSendDialog::automatic_choices` (last options, and each filament on the slot the window would pick), and errors go back to the phone. If the printer still shows the last print as finished, the reply asks the phone whether the bed is clear, and the phone sends again with `bed_clear`. |

## Makers on the phone

Maker pages talk to Elslicer only through `window.wx.postMessage` and `window.fromApp`.

The phone app loads the maker's files from the relay as blob URLs and rewrites the page's `src`/`href` attributes to point at them. It then shows the page in a `srcdoc` iframe with a stand-in `window.wx` that forwards each message:

- `ready`, `store_set` and `close` are handled on the phone.
- `pick_image` uses the phone's photo picker, and the picture is scaled to at most 2000 px.
- `add` is uploaded and passed on to Elslicer.
- `ai` is answered with an error: the AI service runs only for makers opened in Elslicer on the Mac.

The pages themselves are unchanged.
