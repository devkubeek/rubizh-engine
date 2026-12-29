# Crates at docks and supply buildings

- `W3DSupplyDraw` hides the meshes `<SupplyBonePrefix>01..NN` in steps. It can only count public bones. Until 9342bf1c an object also needed
  `ExtraPublicBone = <prefix>`; without it 0 bones were found, nothing was ever hidden and an empty dock looked full (alpha 74, docks of the bases).
  Since then the prefix is enough.
- Full is `StartingBoxes`. In a real build the balance numbers make it 120 for `UA_RubizhBaseDock`, not the 60 of the INI file.
- The Ukrainian supply building shows the owner's money, 6000 = full; other players always see it full.
- A dock in the fog of war keeps the crates it had when last seen (the copy takes over hidden parts).
- Self-test: `supplies` lists every dock with its boxes, `supplies 30` puts 30 at each (solo only). Pickup: `work UA_SupplyPickup dock *`.
- Pair of 1 on 1 in the cloud: the guest clicks a seat in the East (`click 0.912 0.25`) before accepting, else the match never starts.

## Machines that carry
- What carries has `SupplyTruckAIUpdate` or `ChinookAIUpdate` with boxes and KindOf HARVESTER. Until alpha 74 `AM_SupplyDrone` (USA, TRV-150) had neither:
  it only healed, though it is sold in the supply centre. Now it carries 4 boxes and heals; bots let it work alone.
- Drones that carry are named in `UACargoDrone.cpp` (CARRIERS, buildings in HOMES): they fly to the roof, wait in no queue and do not count as trucks of a bot.
  A new one needs its name there. Its crate is a second Draw with a model only for the state CARRYING.
- They look for the next dock within `SupplyWarehouseScanDistance` (twice as far for a bot). Nothing there: they wait at the centre, and
  `UASupply_waits` tells the player once a minute. A dock he clicks himself has no limit of distance.
- 28 Dec, all eight armies in one run: every truck, helicopter and drone started alone, unloaded, and went on to the next dock.
- Self-test: `carriers` lists every carrier with boxes, state, goal, dock and money. `make <centre> <unit>` = as bought, works in a pair.
  `spawn` and `give` finish a building since then; before, nobody unloaded at a spawned centre.
- An army without its archive has no dock bones: take the W3D files of the 03 archives into one, without `*HD.w3d`, about 700 MB. Two games at once need 7 GB.

## State of a dock at a glance, new crates by plane (28 December, for 76)
- `UASupplySign.cpp` draws only: plate over a dock (pointed at, or a carrier is selected), hint, word at the cursor, sign on the minimap, refused order.
  Docks are KINDOF IGNORED_IN_GUI, so the usual "what is under the mouse" never names them: `UASupplySign_under` does.
- It is drawn in `W3DInGameUI::draw`. What is drawn at the end of the view lies under the light of the picture: a shadow behind the plate darkens its letters.
- `UASupplyDrop.cpp`: `RefillSeconds` and `RefillPart` in the dock's `SupplyWarehouseDockUpdate` are the only numbers of the rule (1800 and 100). The boxes come
  from the frame of the match alone; plane, loads and dust are drawables without an object, made by every computer for itself.
- A drawable made with `newDrawable(plan, DRAWABLE_STATUS_NO_SAVE)` throws no shadow: add `DRAWABLE_STATUS_SHADOWS`.
- `evaluateContextCommand` held its whole chain twice since the upstream merge (84b0a747): every order by a click went out twice, also over the network. After a merge look for that.
- Self-test: `supplies n x y` = only the dock near that place; `order x y` = right click; `clip n` = n pictures, one a step (a film at 30 a second).
  Real time runs much faster than the match in the cloud: what shows for 0.9 s is gone before the picture is taken.
- Refill of 30 or 60 seconds for a test: `ini.py <file> 30` of the package build/supply-sign.
