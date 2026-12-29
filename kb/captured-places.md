# Places that infantry captures

- Ask `UAPlaces_*` (UAPlaces.h) who owns a derrick, radar, gun or workshop, never `getControllingPlayer()` for something on the screen: the truth gives away what is in the fog.
- A new kind of place needs a template with TECH_BUILDING + CAPTURABLE, that is all; its own sign and words are in `UAPlaces_kind`, `UARadarShapes.h`, `payOf` (UATip.cpp).
- In the fog the mouse hits the copy of a building, which has no drawable: a hint there needs `UAPlaces_inFog`. No order may be given through it.
- A capture takes about 20 seconds; the self-test says "refused" in the frame in which it gives the upgrade, the soldier works all the same.
- Self-test: `Russia_Soldier` never stands on Rubizh, map.ini turns him into one of six (`RF_StormBur` ...). `foe` and `give` obey a later `until`, not the frame of the line.
- `capture 1 Ukraine_Soldier @UA_CornerRadar` = the soldier of slot 1, 60 frames after the last `until`, the same frame on both sides of a pair. A soldier of a bot soon gets other orders.
- Quiet corner for a capture: 4050 3960 (radar). The derricks lie under fire, use `tough`.
- Cloud set of 25 December lacks what came between it and night98 (UA_FordShop, UA_TrSigns): a magenta square or an invisible workshop means this.
- A script that quits within seconds of the start can end with 139 in the cloud: `dxvk-shader-l` still compiles in the software Vulkan while the process leaves ("exited main loop" stands before it). Not the game.
