"""Lay out the OUT OF RANGE social campaign the way SocialCast reads it.

usage: python3 build_campaign.py [<campaign dir>]     (default: "Social Media" in the project)

    <campaign>/
        Proposed schedule.csv
        Platforms/<Platform>/<NN-slug>/  Caption.txt, Posting notes.md, Video.mp4, Cover.jpg
        Platforms/<Platform>/Posting order.md
        Media/                             every rendered video, once

Videos come from Saved/Capture.nosync/social2 (Tools/video/edit.py social2/edit.json).
Every post waits on the release condition "Videos approved", so nothing goes out until
`socialcast condition "Videos approved" on`.
"""
import csv, json, os, shutil, subprocess, sys
from datetime import datetime
from zoneinfo import ZoneInfo

PROJ = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(PROJ, "Saved/Capture.nosync/social2")
RAW = os.path.join(PROJ, "Saved/Capture.nosync/run7/gameplay_raw.mp4")
OUT = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(PROJ, "Social Media")
FONT = "/System/Library/Fonts/Supplemental/DIN Condensed Bold.ttf"
COND = "Videos approved"
COLOMBO = ZoneInfo("Asia/Colombo")
ZONES = ["UTC", "Europe/London", "America/New_York", "America/Los_Angeles"]

TAGS = "#OutOfRange #IndieGame #UnrealEngine5 #SurvivalGame #GameDev"
CREDIT = "OUT OF RANGE is a single-player survival adventure by Out of Range Team."
AI_NOTE = "Character voices are synthetic (Chatterbox)."


def ff(*a):
    r = subprocess.run(["ffmpeg", "-loglevel", "error", "-y", *a], capture_output=True, text=True)
    if r.returncode:
        sys.exit("ffmpeg failed: " + " ".join(a) + "\n" + r.stderr[-1500:])


def dur(path):
    r = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", path],
                       capture_output=True, text=True)
    return float(r.stdout.strip())


def esc(t):
    return t.replace("\\", "\\\\").replace(":", "\\:").replace("'", "’").replace("%", "\\%")


def cover_16x9(at, title, kicker, out):
    """A 1280x720 thumbnail: a game frame, darkened on the left, big title, amber kicker."""
    vf = ("scale=1280:720,eq=brightness=-0.05:saturation=1.1,"
          "drawbox=x=0:y=0:w=740:h=720:color=black@0.62:t=fill,drawbox=x=740:y=0:w=40:h=720:color=black@0.4:t=fill,drawbox=x=780:y=0:w=40:h=720:color=black@0.2:t=fill,"
          "drawtext=fontfile='%s':text='OUT OF RANGE':fontsize=120:fontcolor=white:x=60:y=250:shadowcolor=black@0.8:shadowx=4:shadowy=4,"
          "drawtext=fontfile='%s':text='%s':fontsize=58:fontcolor=0xE8B04A:x=64:y=392,"
          "drawtext=fontfile='%s':text='%s':fontsize=34:fontcolor=0xB8B2FF:x=64:y=470") % (
        FONT, FONT, esc(title), FONT, esc(kicker))
    ff("-ss", str(at), "-i", RAW, "-frames:v", "1", "-vf", vf, "-q:v", "2", out)


def cover_9x16(video, at, out):
    ff("-ss", str(at), "-i", video, "-frames:v", "1", "-q:v", "2", out)


def chapters(edit, name):
    """YouTube chapter lines from the caption labels in edit.json, timed against the real pieces."""
    o = next(x for x in edit["outputs"] if x["name"] == name)
    t, lines = 0.0, ["0:00 Title"]
    for p in o["pieces"]:
        d = p["dur"] if "card" in p else p["clip"][1] - p["clip"][0]
        if p.get("caption", "").startswith("CHAPTER"):
            s = int(t + p.get("chapter_at", 0.0))   # a chapter starts with its segment unless edit.json says where
            lines.append("%d:%02d %s" % (s // 60, s % 60, p["caption"].split("-", 1)[1].strip().title()))
        t += d
    lines.append("%d:%02d Credits" % (int(t - 6) // 60, int(t - 6) % 60))
    return "\n".join(lines)


edit = json.load(open(os.path.join(SRC, "edit.json")))
V = {k: os.path.join(SRC, k + ".mp4") for k in [
    "OutOfRange_Cinematic_Trailer_16x9", "OutOfRange_Gameplay_Trailer_16x9", "OutOfRange_Full_Gameplay_16x9",
    "short_01_shot_down", "short_02_factory_fight", "short_03_radio_parts", "short_04_rescue"]}
for k, p in V.items():
    if not os.path.exists(p):
        sys.exit("missing render: " + p)

os.makedirs(os.path.join(OUT, "Media"), exist_ok=True)
for k, p in V.items():
    shutil.copy2(p, os.path.join(OUT, "Media", os.path.basename(p)))

# Discord: free uploads stop at 10 MB, so the fight short gets its own small encode.
DISCORD = os.path.join(OUT, "Media", "short_02_factory_fight_discord.mp4")
kbps = int(9.2 * 8 * 1024 / dur(V["short_02_factory_fight"])) - 96
ff("-i", V["short_02_factory_fight"], "-vf", "scale=720:1280", "-c:v", "libx264", "-preset", "slow", "-b:v", "%dk" % kbps,
   "-maxrate", "%dk" % int(kbps * 1.2), "-bufsize", "%dk" % (kbps * 2), "-c:a", "aac", "-b:a", "96k",
   "-movflags", "+faststart", DISCORD)

TMP = os.path.join(OUT, "Media", "_covers")
os.makedirs(TMP, exist_ok=True)
cover_16x9(226.0, "OFFICIAL CINEMATIC TRAILER", "SURVIVAL / EXPLORATION / ESCAPE", os.path.join(TMP, "cinematic.jpg"))
cover_16x9(134.5, "OFFICIAL GAMEPLAY TRAILER", "SURVIVAL / EXPLORATION / ESCAPE", os.path.join(TMP, "gameplay.jpg"))
cover_16x9(74.5, "FULL GAMEPLAY", "NO COMMENTARY", os.path.join(TMP, "full.jpg"))
cover_9x16(V["short_01_shot_down"], 5.5, os.path.join(TMP, "s1.jpg"))
cover_9x16(V["short_02_factory_fight"], 13.5, os.path.join(TMP, "s2.jpg"))
cover_9x16(V["short_03_radio_parts"], 9.0, os.path.join(TMP, "s3.jpg"))
cover_9x16(V["short_04_rescue"], 20.0, os.path.join(TMP, "s4.jpg"))

CH = chapters(edit, "OutOfRange_Full_Gameplay_16x9")

S1, S2, S3, S4 = "short_01_shot_down", "short_02_factory_fight", "short_03_radio_parts", "short_04_rescue"
CIN, GT, FULL = "OutOfRange_Cinematic_Trailer_16x9", "OutOfRange_Gameplay_Trailer_16x9", "OutOfRange_Full_Gameplay_16x9"
COV = {CIN: "cinematic", GT: "gameplay", FULL: "full", S1: "s1", S2: "s2", S3: "s3", S4: "s4"}

# (platform, order, slug, title, Colombo slot, video key, caption, note)
# Links: {link:<post-id>} is filled by SocialCast from that post's recorded public link, and a post
# waits until every link it names exists. So the order is enforced: YouTube trailer first, then
# everything that links it. The game itself is a Google Drive download, stored once with
# `socialcast link <campaign> download-01 <url>`; posts naming it wait until it is.
TRAILER, GTRAILER, DL = "{link:youtube-01}", "{link:youtube-03}", "{link:download-01}"

POSTS = [
    ("YouTube", "01", "Cinematic-Trailer", "OUT OF RANGE | Official Cinematic Trailer", "2026-12-09T17:00", CIN,
     f"""ONE ISLAND. ONE SURVIVOR. ONE LAST CHANCE TO BE HEARD.

An accident leaves you stranded on a mysterious, isolated tropical island, out of range of every tower. Explore it, survive what still guards it, rebuild a broken radio and send a rescue signal before it's too late.

Will your signal reach the outside world?

Free download (macOS): {DL}

{CREDIT}

All footage is in-engine from the current build (Unreal Engine 5). {AI_NOTE}

{TAGS}""", "First post of the campaign: most other posts link this video, so schedule it first. SocialCast records its link when it schedules it; if it doesn't, record it with `socialcast record <campaign> youtube-01 scheduled --link <url>`."),
    ("X", "01", "Cinematic-Trailer", "OUT OF RANGE cinematic trailer", "2026-12-09T19:00", CIN,
     f"ONE ISLAND. ONE SURVIVOR. ONE LAST CHANCE TO BE HEARD.\n\nOUT OF RANGE: a single-player survival adventure.\n\nFree download (macOS): {DL}\n\n#OutOfRange #IndieGame #UnrealEngine5 #GameDev", None),
    ("LinkedIn", "01", "Cinematic-Trailer", "Introducing OUT OF RANGE", "2026-12-10T09:00", CIN,
     f"""Introducing OUT OF RANGE, a single-player survival adventure built in Unreal Engine 5.

A pilot is shot down over a mysterious, isolated tropical island, out of range of every tower. With a small survival drone called KITE, you explore abandoned camps, recover the radio's missing components, bring its power back and send one last call for rescue.

Under the hood: a C++ story director, navmesh-driven enemy robots, in-engine cutscenes and a fully voiced script.

Trailer: {TRAILER}
Free download (macOS): {DL}

{AI_NOTE}

#GameDevelopment #UnrealEngine5 #IndieGame #OutOfRange""", None),
    ("YouTube", "02", "Shot-Down-Short", "Shot down. Out of range. | OUT OF RANGE #Shorts", "2026-12-10T18:00", S1,
     f"""Your aircraft is down and your radio didn't survive the crash. KITE, your survival drone, is all you have left.

Full trailer: {TRAILER}
Free download (macOS): {DL}
{AI_NOTE}

#OutOfRange #Shorts #IndieGame #UnrealEngine5""", None),
    ("Instagram", "01", "Shot-Down", "Shot down. Out of range.", "2026-12-10T19:00", S1,
     f"""Shot down. Out of range. Your radio didn't survive the crash. 📡

OUT OF RANGE is a single-player survival adventure on a mysterious, isolated island. Trailer and free download: link in bio.

{AI_NOTE}

{TAGS} #Reels""", "Post as a Reel. Instagram captions can't hold clickable links: put the Google Drive download link in the bio before this goes out."),
    ("TikTok", "01", "Shot-Down", "Shot down. Out of range.", "2026-12-10T20:00", S1,
     f"Shot down. Out of range. Now what? 📡 Trailer: link in bio. {AI_NOTE} #OutOfRange #IndieGame #GameDev #UnrealEngine5 #SurvivalGame #fyp", "TikTok captions can't hold clickable links: put the Google Drive download link in the bio."),
    ("YouTube", "03", "Gameplay-Trailer", "OUT OF RANGE | Official Gameplay Trailer", "2026-12-11T19:00", GT,
     f"""Explore. Survive. Escape.

Stranded after a crash, you cross a forgotten island, recover three missing radio components - a power cable, a fuse and a battery - fight through a robot-guarded factory, restore the radio's power and call for rescue.

Cinematic trailer: {TRAILER}
Free download (macOS): {DL}

{CREDIT}
Gameplay captured in-engine from the current build. {AI_NOTE}

{TAGS}""", None),
    ("Facebook", "01", "Gameplay-Trailer", "OUT OF RANGE gameplay trailer", "2026-12-11T20:00", GT,
     f"""ONE ISLAND. ONE SURVIVOR. ONE LAST CHANCE TO BE HEARD. 📡

Here's the gameplay trailer for OUT OF RANGE, our single-player survival adventure. Explore the island, find the missing radio parts, survive the factory and send the signal.

On YouTube: {GTRAILER}
Free download (macOS): {DL}

{AI_NOTE}

{TAGS}""", None),
    ("X", "02", "Gameplay-Trailer", "OUT OF RANGE gameplay trailer", "2026-12-11T20:30", GT,
     f"Explore. Survive. Escape. 📡\n\nThe OUT OF RANGE gameplay trailer: three missing radio parts, one robot-guarded factory.\n\nFree download (macOS): {DL}\n\n#OutOfRange #IndieGame #UnrealEngine5", "X free accounts accept video up to 140 s; this one is under that."),
    ("YouTube", "04", "Factory-Fight-Short", "8 robots. 1 pistol. | OUT OF RANGE #Shorts", "2026-12-12T18:00", S2,
     f"""The old factory's security robots are still running. Nobody told them the war ended.

Full trailer: {TRAILER}
Free download (macOS): {DL}
{AI_NOTE}

#OutOfRange #Shorts #IndieGame #FPS""", None),
    ("Bluesky", "01", "Factory-Fight", "8 robots. 1 pistol.", "2026-12-12T19:00", S2,
     f"8 robots. 1 pistol. The battery is inside. 🤖\n\nOUT OF RANGE, a survival adventure in Unreal Engine 5.\n\nFree download (macOS): {DL}\n\n#gamedev #indiegame", "Bluesky has no scheduler: run SocialCast within 20 minutes of the slot, or with --now."),
    ("TikTok", "02", "Factory-Fight", "8 robots. 1 pistol.", "2026-12-12T20:00", S2,
     f"8 robots. 1 pistol. The battery is inside. 🤖 {AI_NOTE} #OutOfRange #IndieGame #GameDev #FPS #UnrealEngine5 #fyp", None),
    ("Instagram", "02", "Factory-Fight", "8 robots. 1 pistol.", "2026-12-13T19:00", S2,
     f"""8 robots. 1 pistol. The battery is inside. 🤖

The factory's security robots never got the memo. Link in bio.

{AI_NOTE}

{TAGS} #Reels""", "Post as a Reel."),
    ("Discord", "01", "Factory-Fight", "OUT OF RANGE: the factory", "2026-12-13T20:00", "discord",
     f"""📡 **OUT OF RANGE** - you're a downed pilot on an island out of range of every tower. The battery your radio needs is inside an old factory, and its security robots are still running.

Here's the fight. Would you go in loud or look for another way round?

Trailer: {GTRAILER}
Free download (macOS): {DL}""", "Discord's free upload limit is 10 MB: this folder has a smaller encode of the factory short. Post only in your own server or a channel that allows game promotion. No scheduler: run within 20 minutes of the slot or with --now."),
    ("YouTube", "05", "Full-Gameplay", "OUT OF RANGE | Full Gameplay Walkthrough (No Commentary)", "2026-12-14T19:00", FULL,
     f"""The whole of OUT OF RANGE from crash to rescue, no commentary.

{CH}

Recorded in-engine from an automated playtest of the current build and edited for length.

Gameplay trailer: {GTRAILER}
Free download (macOS): {DL}

{CREDIT}
{AI_NOTE}

{TAGS}""", "Chapters in the description come from the edit list; check them against the upload before scheduling."),
    ("LinkedIn", "02", "Gameplay-Trailer", "OUT OF RANGE gameplay trailer", "2026-12-15T09:00", GT,
     f"""The OUT OF RANGE gameplay trailer is up.

Every shot is captured in-engine from the build. To get clean, repeatable footage we recorded an automated playtest offline at a fixed 30 fps, with the game's own audio captured straight from the mixer, then cut it into the trailers and shorts for each platform.

Watch: {GTRAILER}
Free download (macOS): {DL}

{AI_NOTE}

#GameDevelopment #UnrealEngine5 #IndieGame #OutOfRange""", None),
    ("YouTube", "06", "Radio-Parts-Short", "3 parts. 1 radio. | OUT OF RANGE #Shorts", "2026-12-15T18:00", S3,
     f"""Power cable. Fuse. Battery. Then transmit.

Full trailer: {TRAILER}
Free download (macOS): {DL}
{AI_NOTE}

#OutOfRange #Shorts #IndieGame #SurvivalGame""", None),
    ("TikTok", "03", "Radio-Parts", "3 parts. 1 radio.", "2026-12-15T20:00", S3,
     f"Power cable. Fuse. Battery. Transmit. 📻 {AI_NOTE} #OutOfRange #IndieGame #GameDev #SurvivalGame #fyp", None),
    ("Instagram", "03", "Radio-Parts", "3 parts. 1 radio.", "2026-12-16T19:00", S3,
     f"""Power cable. Fuse. Battery. Transmit. 📻

Three missing parts stand between you and rescue. Link in bio.

{AI_NOTE}

{TAGS} #Reels""", "Post as a Reel."),
    ("YouTube", "07", "Rescue-Short", "Signal received. | OUT OF RANGE #Shorts", "2026-12-17T18:00", S4,
     f"""Mayday, mayday. Someone heard.

Full trailer: {TRAILER}
Free download (macOS): {DL}
{AI_NOTE}

#OutOfRange #Shorts #IndieGame""", None),
    ("TikTok", "04", "Rescue", "Signal received.", "2026-12-17T20:00", S4,
     f"Mayday, mayday. Someone heard. 🚁 {AI_NOTE} #OutOfRange #IndieGame #GameDev #UnrealEngine5 #fyp", "TikTok schedules at most 10 days ahead; run SocialCast for this one on or after Dec 8."),
    ("Facebook", "02", "Rescue", "Signal received.", "2026-12-18T19:00", S4,
     f"""Mayday, mayday. Someone heard. 🚁

The ending of OUT OF RANGE, our single-player survival adventure.

Full gameplay: {{link:youtube-05}}
Free download (macOS): {DL}

{AI_NOTE}

{TAGS}""", "Post as a Reel."),
    ("Instagram", "04", "Rescue", "Signal received.", "2026-12-18T20:00", S4,
     f"""Mayday, mayday. Someone heard. 🚁

{AI_NOTE}

{TAGS} #Reels""", "Post as a Reel."),
    ("Bluesky", "02", "Cinematic-Trailer", "OUT OF RANGE cinematic trailer", "2026-12-18T21:00", CIN,
     f"ONE ISLAND. ONE SURVIVOR. ONE LAST CHANCE TO BE HEARD. 📡\n\nThe OUT OF RANGE cinematic trailer.\n\nFree download (macOS): {DL}\n\n#gamedev #indiegame #UnrealEngine", "Bluesky has no scheduler: run within 20 minutes of the slot, or with --now."),
]

import re
def _measured(plat, cap):
    # Links are filled in by SocialCast; X counts any link as 23 characters, others the whole URL (~60).
    return len(re.sub(r"\{link:[^}]+\}", "x" * (23 if plat == "X" else 60), cap))


LIMITS = {"X": 280, "Bluesky": 300, "TikTok": 4000, "Instagram": 2200, "YouTube": 5000, "LinkedIn": 3000, "Discord": 2000}
plat_dir = os.path.join(OUT, "Platforms")
if os.path.isdir(plat_dir):
    shutil.rmtree(plat_dir)
rows, order = [], {}
for plat, num, slug, title, slot, vkey, cap, note in POSTS:
    if _measured(plat, cap) > LIMITS.get(plat, 10 ** 6):
        sys.exit("%s %s caption is %d chars, over %d" % (plat, num, _measured(plat, cap), LIMITS[plat]))
    if plat == "YouTube" and len(title) > 100:
        sys.exit("YouTube title over 100: " + title)
    folder = os.path.join("Platforms", plat, "%s-%s" % (num, slug))
    d = os.path.join(OUT, folder)
    os.makedirs(d, exist_ok=True)
    # Hard-link the campaign's own copy (Media/), never the render folder that edit.py overwrites.
    src = DISCORD if vkey == "discord" else os.path.join(OUT, "Media", os.path.basename(V[vkey]))
    os.link(src, os.path.join(d, "Video.mp4")) if os.stat(src).st_dev == os.stat(d).st_dev else shutil.copy2(src, os.path.join(d, "Video.mp4"))
    shutil.copy2(os.path.join(TMP, COV[S2 if vkey == "discord" else vkey] + ".jpg"), os.path.join(d, "Cover.jpg"))
    open(os.path.join(d, "Caption.txt"), "w").write(cap.strip() + "\n")
    when = datetime.fromisoformat(slot).replace(tzinfo=COLOMBO)
    notes = "# %s\n\n%s\n\n**Proposed Colombo time** %s\n\n**Release condition** %s (turn on with `uv run socialcast condition \"%s\" on` once you have watched the videos)\n\n%s- [Cover.jpg](Cover.jpg)\n- [Caption.txt](Caption.txt)\n" % (
        title, note or "Captions are burned in at the top of the frame, clear of the game's own dialogue bar.",
        when.strftime("%a, %b %d at %I:%M %p"), COND, COND,
        "- [Video.mp4](Video.mp4)\n")
    open(os.path.join(d, "Posting notes.md"), "w").write(notes)
    rows.append([plat, num, "Proposed", title, when.isoformat(timespec="minutes")] +
                [when.astimezone(ZoneInfo(z)).isoformat(timespec="minutes") for z in ZONES] + [folder, COND, ""])
    order.setdefault(plat, []).append((num, slug, title, when))

rows.sort(key=lambda r: r[4])
with open(os.path.join(OUT, "Proposed schedule.csv"), "w", newline="", encoding="utf-8") as f:
    w = csv.writer(f)
    w.writerow(["Platform", "Order", "Status", "Title", "Asia/Colombo"] + ZONES + ["Folder", "Release condition", "Public link"])
    w.writerows(rows)
for plat, items in order.items():
    lines = ["# %s posting order" % plat, "", "Times shown are in Colombo. Nothing posts until \"%s\" is on." % COND, ""]
    for i, (num, slug, title, when) in enumerate(items, 1):
        lines.append("%d. [%s](<%s-%s/Posting notes.md>) · %s" % (i, title, num, slug, when.strftime("%b %d at %I:%M %p")))
    open(os.path.join(plat_dir, plat, "Posting order.md"), "w").write("\n".join(lines) + "\n")
shutil.rmtree(TMP)
print("campaign:", OUT, "posts:", len(rows))
