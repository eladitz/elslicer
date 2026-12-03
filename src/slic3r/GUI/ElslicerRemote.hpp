#pragma once

// Phone Remote: control Elslicer from a phone, at home or away. Elslicer and the phone never connect to each other;
// both call a small relay at itzkin.com/remote (repo elslicer-remote). Elslicer polls it for the phone's commands and
// posts back its state, replies and files: the printer's status, camera pictures while the phone watches, plate
// pictures, maker pages and the files the phone sends. The printer's address, serial number and access code never
// leave the Mac. See docs/HLSD/phone-remote.md.

#include <string>

#include <nlohmann/json.hpp>

namespace Slic3r { namespace GUI { namespace Remote {

// Starts polling the relay if Phone Remote was left on. Call once, after the main window exists.
void start();
bool enabled();
// Turns it on or off and remembers the choice.
void set_enabled(bool on);
// A new link, so phones paired with the old one stop working.
void new_link();
// What the Phone Remote page shows: {type: "remote", enabled, link, phone_seen, error}.
nlohmann::json page_state();

}}} // namespace Slic3r::GUI::Remote
