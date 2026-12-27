# Lower HUD backgrounds

320x240 race frames, 2026-12-27: minimap and command card above, selection and
portrait below. `source/*.webp` are the user's drawings; `tools/hud_frames.py`
moves the post between the minimap and the card so that five icons fit, and
scales them down.

`tools/prepare_hud.py art/hud <private-stage> [--portraits <original-SMK-directory>]`
packs three separate 512x256 RGBA5551 atlas files. Only the selected human
race's 256 KiB atlas is resident. Backgrounds, fixed 10px text and uniform
12px key labels share that atlas. Purchased portraits are not stored here.
