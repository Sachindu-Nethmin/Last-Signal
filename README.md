# Out of Range

**One island. One survivor. One last chance to be heard.**

*Out of Range* is a single-player, offline survival-adventure game made in **Unreal Engine 5.8** for **GAMORA – Gaming Buildathon & Interactive Expo** (SESA × IEEE Student Branch, University of Kelaniya), built on the official GAMORA game topic **"Last Signal"**.

Your jet goes down over a remote island. You survive the crash, but the island's old radio is broken and nobody knows you're alive. To get home you have to cross the island, find the radio's missing parts, repair it, and send a rescue signal before it's too late.

![Crash site start](screenshots/01_crash_site_start.jpg)

## Gameplay flow

1. **Arrival.** A cinematic shows your jet crashing into the island's mountainside. You parachute down and start next to the wreck.
2. **Explore.** Follow the minimap from the crash site down through the forest to the old pavilion on the lake.
3. **Collect.** Find the three missing radio parts. They're spread across the island and shown as yellow markers on the minimap:
   - **Radio Battery**, halfway along the path from the crash site
   - **Fuse Crate**, out on the east fields
   - **Power Cable**, across the lake to the north
4. **Repair.** Bring all three parts back to the radio inside the pavilion (green marker) to repair it.
5. **Transmit.** Press **E** at the radio to send a MAYDAY. A rescue helicopter flies in and lands on the field. You run to it, climb aboard and fly home.

An on-screen objective bar always tells you what to do next and how many parts you have.

![Objective HUD and minimap](screenshots/02_pavilion_objective_hud.jpg)

## Controls

| Action | Key |
|---|---|
| Move | W A S D |
| Look | Mouse |
| Jump | Space |
| Collect a radio part | Walk into it |
| Repair the radio | Walk up to the radio with all 3 parts |
| Call the rescue helicopter | **E** (at the repaired radio) |

## Features

- **Explorable island.** A mountain-ringed island with forest, a lake, stone paths and a traditional pavilion. You can walk the whole route from the crash to the rescue field.
- **Rotating minimap.** It turns with your heading and shows yellow markers for parts and a green marker for the radio. Parts that are off the map show on its edge, pointing the way.
- **Objective system.** Live objective text and on-screen messages at every stage (collect → return → repair → press E → rescue).
- **Cinematics.** An arrival crash sequence and a rescue sequence. In the rescue, a stand-in for the player runs to the landed helicopter and boards it.
- **Character animation.** The player's MetaHuman body follows the animated mannequin's pose, so the feet plant properly instead of sliding.

**In development:** hostile AI robots with shooting combat, a pistol, a companion drone with custom AI, difficulty settings, a main menu, pause and win screens, and a larger island.

## Screenshots

| | |
|---|---|
| ![Power cable](screenshots/03_power_cable_part.jpg) | ![Run to the rescue helicopter](screenshots/04_run_to_rescue_heli.jpg) |
| ![Boarding the helicopter](screenshots/05_boarding_helicopter.jpg) | |

## Downloads

The packaged game and the full Unreal project are too large for GitHub. They're on Google Drive:

- **Playable build (macOS):** *link coming soon*
- **Full Unreal Engine 5.8 project:** *link coming soon*
- **Gameplay video (5 min):** *link coming soon*

### Running the macOS build

1. Download and unzip the build.
2. Right-click `Out_of_Range.app` and choose **Open**. You only need to do this the first time, to get past Gatekeeper.
3. Requirements: a Mac that can run Unreal Engine 5 games, with 8 GB RAM or more.

## Built with

- Unreal Engine 5.8 (Blueprints, Sequencer, Enhanced Input, MetaHuman)
- First-person template character with a MetaHuman (chuuti) body

## Asset credits

**Organizer-provided assets (GAMORA official pack):**
- Military Radio by DTry (Fab Standard, Personal): the damaged radio objective
- Power Cable by Quixel Megascans (Fab Standard): radio part
- Wooden Crate Low-poly PBR by Max3d (Fab Standard): fuse crate radio part
- "Bridge" by TAK0YT0 on Fab, licensed CC-BY

**Third-party assets:**
- Seyeonjeong Pavilion environment pack (Fab): island terrain, pavilion, trees and props
- Jet Fighter Camo Desert (Fab): crashed jet
- MetaHuman "chuuti" (Epic Games MetaHuman): player body
- Unreal Engine mannequin and first-person template (Epic Games)
- Poly Haven textures (CC0)
- MH-6 style helicopter model: rescue helicopter

## AI usage disclosure

As GAMORA's AI Tool Policy requires: the team used an AI coding assistant (Claude Code) to help with Blueprint logic (objective system, pickups, minimap markers, radio interaction), cutscene scripting, level layout tooling and debugging. All design decisions, integration and testing were done and reviewed by the team.

## Team

| Member | Role |
|---|---|
| Sachindu Nethmin | Team lead, gameplay and level design |
| *(add members)* | |

---

*Out of Range – Will your signal reach the outside world?*
