# What of the old game is gone since 77, and what stays on purpose

Kubeek, 29 December 2026: "прибери що ще не є частиною рубіжу. чиста гра має бути".

| Where | Gone | How |
|---|---|---|
| Texts, both languages | 414 lines still those of the old game or its older Ukrainian translation: our own words. 2,327 labels of old campaigns, armies and the online lobby: emptied | `tools/texts/clean.py`, step of `tools/pack/test_pack.sh` |
| Names of the old game | «генерал», Повелитель, Майстер бою, Безумство, СКАД Шторм, Молекулярна гармата, Привид, Паладин, ГВА... The player is «командир» with a level 1 to 5 | `own_words.txt` |
| Program file | RUBIZH-game | `tools/ship/own_name.py`, see tools/ship/README.md |
| Window, log, properties of the exe, graphics driver | RUBIZH | strings in the engine, RTS.RC |
| Question to the releases of GeneralsX at the start | off (it never went out, only because the build names localhost) | UpdateChecker.cpp |
| INSTALL.txt "copy into a licensed installation" | not in the package | own_name.py |

Stays:
- Notices the licence demands: GPL and EA's additional terms, (c) lines in the source, credits of GeneralsX, TheSuperHackers and the others in `licences`.
- Inner names nobody sees: labels (`CONTROLBAR:ConstructGLA...`), sides (`GLAToxinGeneral` is Ukraine), files in the archives (`airforcegeneral.ini`), `generalsx.big`,
  `GENERALSUA_*`, the name of the build. A change of them is a risk without a gain.
- Words anybody uses: Ranger, Tomahawk, Avenger, hacker, Gatling.
- 40 Ukrainian one-word labels equal to the older translation («Скасувати», «Синій»): there is no other word for them.

How the labels were found: from the eight armies, the map, the scripts, the windows (.wnd) and the engine code to every label they can show. A label the
search missed shows as an empty text, not as an old one: take it out of `gone.txt` and give it words in `own_words.txt`.
