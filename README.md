# Out of Range

**One island. One survivor. One last chance to be heard.**

*Out of Range* is a single-player, offline first-person survival-shooter made in **Unreal Engine 5.8** for **GAMORA – Gaming Buildathon & Interactive Expo** (SESA × IEEE Student Branch, University of Kelaniya), built on the official GAMORA game topic **"Last Signal"**.

Your fighter jet goes down over a remote island. Every tower is dead and you are out of range of everyone. A salvaged recon drone, **KITE**, wakes beside the wreck and becomes your only voice. To call a rescue you must repair the island's Military Radio with three parts: a **fuse** packed in a wooden supply crate, a coil of **power cable**, and a **battery**. The battery's signal comes from inside an overgrown robotics factory where the old security robots still shoot on sight.

![Crash site start](screenshots/01_crash_site_start.jpg)

## Gameplay flow

1. **Crash.** A cinematic shows the jet going down. You wake beside the wreck and KITE briefs you.
2. **Explore.** The objective becomes *Find the radio parts (0/3)*. A waypoint always points to the nearest part.
3. **The gorge.** A river gorge cuts the island. The official Bridge is the only dry crossing, and the current below drains your health. Crossing it saves a checkpoint.
4. **The factory.** Stealth or fight through the security robots to reach the battery room.
5. **Restore the signal.** Return to the radio with all three parts and press **E** to transmit.
6. **Rescue.** A helicopter lands, you board, and the *Signal Received* screen shows your time, kills, deaths and accuracy.

![Objective HUD and minimap](screenshots/02_pavilion_objective_hud.jpg)

## Controls

| Action | Keyboard / mouse | Gamepad |
|---|---|---|
| Move / look | W A S D / Mouse | Left stick / Right stick |
| Sprint / jump | Shift / Space | - / A |
| Interact, use radio | E | - |
| Fire / aim down sights | Left mouse / Right mouse | RT / LT |
| Reload | R | X |
| KITE ping (mark nearby hostiles) | F | Y |
| Pause menu | Esc or P | Menu |

## Features

- **First-person pistol combat** with hitscan, headshots, recoil, aim down sights, reload and ammo reserve.
- **Robot AI** built as a hand-written state machine (Patrol, Investigate, Combat, Search) with vision, hearing and squad call-outs.
- **KITE drone companion** that follows you, spots enemies, pings and gives objective guidance.
- **Three difficulties** (Recruit, Survivor, Veteran), checkpoints, retry on death, settings, pause menu and a results screen.
- **Cinematics** for the arrival crash and the rescue, with a MetaHuman player character.
- **Gameplay written in C++** on top of the Unreal first-person template, with editor Python scripts that rebuild the level reproducibly.

## Screenshots

| | |
|---|---|
| ![Power cable](screenshots/03_power_cable_part.jpg) | ![Run to the rescue helicopter](screenshots/04_run_to_rescue_heli.jpg) |
| ![Boarding the helicopter](screenshots/05_boarding_helicopter.jpg) | |

## Downloads

The packaged game and the full Unreal project are too large for GitHub. They are in the team's shared Google Drive folder:

- **Everything (Drive folder):** https://drive.google.com/drive/folders/10ykxvab6ndiYtmdQppl9SDXWSN31BcCp?usp=sharing
- **Playable build (macOS, Apple Silicon):** https://drive.google.com/drive/folders/17HSpTyEq1sRYN-Ul8Vm8AjlgTPdx8OK_?usp=sharing
- **Gameplay video:** https://drive.google.com/drive/folders/13bNttEYpAtp8kbsvpMjmrGAkaz8YoKxv?usp=sharing
- **Supporting document:** https://drive.google.com/drive/folders/1GvPTgPVJln23AcRDCFcAKY2mXwplve0y?usp=sharing
- **Full Unreal Engine 5.8 project:** https://drive.google.com/drive/folders/1MRlbyv16GdOTn0xP3DVkdRB5eKDUJwlr?usp=sharing

### Running the macOS build

1. Download and unzip `OutOfRange_Mac.zip`.
2. Right-click `Out_of_Range.app` and choose **Open**. You only need to do this the first time, because the build is not notarised.
3. Recommended: Apple M1 or newer, 16 GB RAM, about 12 GB free disk space.

## Source code

This repository contains the game's own code only: the C++ module (`Source/Out_of_Range`), the editor Python scripts that build the level (`Tools/`), the project config (`Config/`) and `Out_of_Range.uproject`. Fab and Marketplace content (`Content/`) is **not** included because those licences forbid redistribution. The complete project with all content is in the Drive folder above.

## Built with

- Unreal Engine 5.8 (C++, UMG, Sequencer, Enhanced Input, MetaHuman)
- First-person template character with a MetaHuman (pilot) body

## Asset credits

**Organizer-provided assets (GAMORA official pack):**
- Military Radio by DTry (Fab Standard, Personal): the radio objective
- Power Cable by Quixel Megascans (Fab Standard): radio part
- Wooden Crate Low-poly PBR by Max3d (Fab Standard): fuse crate
- "Bridge" by TAK0YT0 on Fab, licensed CC-BY (https://creativecommons.org/licenses/by/4.0/): the gorge crossing

**Self-sourced assets:**
- KCISA - Yun Seon-do Garden: Seyeonjeong - Korean Heritage Environment, by KCISA (Fab, CC-BY): island terrain, pavilion, vegetation
- Post-Apocalyptic Factory Overgrown Factory Facility & Vehicles, by Indus North (Fab, Standard License): factory area
- Pistol M84 | Mesh and Blend, by R21 (Fab, Standard License; special credits to Lidio Maria): player weapon
- Advanced Companion Drone System, by Kozak Assets (Fab, Standard License): drone art, sounds and effects only; KITE's behaviour is our own C++
- Jet Fighter (Camo Desert), by Eloy (Fab, CC-BY): crashed jet
- MH-6 Little Bird Helicopter Animated, by Hephaestus Studio (Fab, Standard License): rescue helicopter
- Rajdhani font (Indian Type Foundry, SIL Open Font License 1.1): UI text
- Unreal Engine mannequin, first-person template and MetaHuman (Epic Games)

Fab assets are not redistributed in this repository.

## AI usage disclosure

As GAMORA's AI Tool Policy requires, we disclose significant AI use:

- **Claude** (Anthropic), an AI coding assistant, helped write and debug the C++ gameplay code and the editor Python level scripts, and draft documentation.
- **AI-generated voice audio.** All spoken story lines (KITE the drone, the pilot and the rescue crew) are synthetic speech generated with **Chatterbox** (Resemble AI, open-source, run locally). KITE uses Chatterbox's built-in voice. The pilot and rescue-crew voices were generated from short reference clips recorded from macOS system voices. The lines were written by the team, and the generation scripts are in `Tools/voice/`.
- No other game assets (models, textures, music) were AI-generated.

All design decisions, asset choices, integration, play-testing and review were done by the team, and all AI-generated code was reviewed, built and tested in Unreal Engine.

## Team

**Nova Flakes**, Sabaragamuwa University of Sri Lanka.

| Member | Role |
|---|---|
| Sachindu | Game developer |
| Chathura | Game developer |
| Ashan | Game developer |
| Bimsara | Game developer |

---

*Out of Range – Will your signal reach the outside world?*
