# NOLA: Known issues

[← Back to the overview](README.md)

- **Game patch:** v1.6.8 needs the latest STALKER 2 game update (Steam build 27465765, released 2026-12-21). On another game build NOLA turns itself off at start with a message and the game runs unmodded; use the NOLA version made for that build.

- **Items a joiner picked up after the host's last save** come back as fresh items without their upgrades when the host reloads.
- **Weapon upgrades** carry over when items are put into a box or dropped (v1.1). A joiner's money and items are kept on rejoin (v1.3.0), but upgrades have not been verified after a join or reload.
- **NPC animations** on a joiner's screen sometimes reset or stutter (better in v1.3.0, not fixed).
- **Compass:** since v1.6.3 the joiner gets the detected alert and the red band under the compass, but nearby enemies still get no direction marker (not fixed yet).
- **One huge hit** (for example a grenade at close range) can kill a joiner outright, without the downed state.
- **The host going silent** is not tested in game, so what a joiner sees then may not be right yet.
- **Running enemies and mutants:** on a joiner's PC the legs now follow the body more often, but fast running can still slide a little, and dogs less well than humans.
- **An extra body** of another player can sometimes be seen after a very long jump (a long teleport).
- **Messages:** the NOLA message box borrows the game's tutorial box, so a game tutorial hint can replace a NOLA message.
- **Quitting the game while Steam is running** used to crash the game on exit (no data is lost). A fix has been included since v1.0 but has not been confirmed in game yet.
- **Dead bodies:** a body that was already emptied before the host reloaded can become lootable again after the reload.
- **Cover:** enemies in cover show the cover animation in most checks, but can stand up for a moment when they change cover.
- **Dead enemies:** about 1 in 8 dead enemies lay upright on a joiner's screen in a test.
- **First mission:** the cave fire, a few journal lines and a sound from the host's story do not reach the joiner.
- **Graphics settings:** if a joiner's hair or object detail setting is lower than the host's, enemies look coarser on that PC. Set them the same.
- **Dropped items:** after a host reload, an item restored on the ground can be removed again by a later save and load.
- **Not yet checked live in v1.3.0:** host-only story quests, neutral enemy copies, wounded enemy sync and the bar cutscene dialog (see the changelog).
- **No crouch-walk animation** on the partner: the game has none for other characters, so a crouched partner slides along with still legs.
- **Throwing the bolt** on the partner uses the rifle grenade-throw motion.
- **Movement smoothing over the Steam relay** is in, but the remaining delay there was not measured (testing used LAN).
- **Double A-Life bubble (experimental, since v1.6.4):** it only works with 2 players. While a third player is in the session it is off: one bubble around the host and the distance leash is back. Turn it off with `bubble2=0` in `C:\nola_bridge\flags.txt` if it causes trouble.
- **Livelier Zone (experimental, since v1.6.5, off by default):** tested with 2 players only. With `alifelife=1` a passing squad can fight and kill other NPCs, and that can include main quest NPCs, so keep a save from before you turn it on. Visitors are small groups and can die at an enemy camp on the way, so some places stay quiet. Set `alifelife=0` in `C:\nola_bridge\flags.txt` to go back to the normal A-Life. Not tested: 3 to 5 players, later story quests and DLC quests.
- **Duga freezes:** short freezes and invisible enemies were reported in the Duga fight ([issue #94](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/94)); not reproduced in testing (worst joiner freeze 0.3 s).
- **Joining takes about 20 s longer (since v1.6.6):** the host sends the world to a joiner at a steady pace so Steam's send queue does not fill. This was tested on LAN only, not over the Steam relay. `sxrate=0` in the host's `C:\nola_bridge\flags.txt` brings the old behaviour back.
- **Anomaly discharges (since v1.6.6):** a bolt or a walk that sets off an anomaly now shows on the other player's PC. Tested on expulsion anomalies only; other types were not tested one by one.
- **Mutant on a trader's spot (since v1.6.6):** a mutant is no longer treated as the trader of a nearby trader spot; not confirmed in game yet.
- **Psi-antenna markers (Like a Moth to the Flame):** since v1.6.6 the marker of an antenna the joiner destroyed is removed for the joiner. An antenna that only the host destroyed is not covered.
- **Joiner saves from before the 2026-12-21 game patch (v1.6.8):** the host's world is not merged into them on the first join. It works after the joiner has saved once.
- **Settings reset once (v1.6.8):** updating from v1.6.7 or older puts `flags.txt` back to the defaults. Your old file is kept as `flags_previous.txt` in the same folder; later updates keep your changes.
- **Same lamp or door at the same instant:** when both players use it at once it can end up different on the two PCs. Use it again to line it up.
- **Shared stash with three or more players:** two joiners who take the same item at the same instant can both keep it. A duplicate between host and guest was also reported ([issue #93](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/93)) and is still open.
- **Wandering traders:** some of them cannot trade with a joiner.
- **Mixed versions:** every player must use the same version; update everyone to v1.6.8.
- **Vendors:** trades are local to each player (own money, own copy of the stock). Two players at one vendor at the same time has not been tested.
- **Team marks:** the opt-out has not been tested in a live session yet.
- **Guest bolt after a skipped prologue:** a guest whose host loaded a save past the prologue can still have no bolt ([issue #113](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/113)).
- **Burer:** since v1.6.4 the joiner sees the shield, is knocked down by the push and is hurt by thrown objects, but the Burer never disarms the joiner ([issue #120](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/120)).
- **Four or five players and long play sessions** have not had proper testing yet.

If something breaks, please say what you were doing. Back up your saves before you try it.

---

[← Back to the overview](README.md)
- **Three or more players:** a joiner crash after a host gear change has been reported in a 3-player session ([issue #110](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/110)); it has not been reproduced with 2 players yet.
