# Proposed Sound Effects for `SOUNDBEEP` Replacements

## Scope

There are 37 `SOUNDBEEP` placeholders in the Dragons of Destiny game modes.
This proposal assigns them to 17 reusable cues, rather than introducing a
different asset for every call site. That keeps the table's sound palette
consistent and respects the four simultaneous-effect-slot limit.

The links below point to local review clips in the ignored
`build/sound-review` directory. They are temporary, are not checked into Git,
and may be deleted by a clean build. The adjacent durations are measured from
the trimmed WAV files, not rounded Pixabay durations. The
[source manifest](../build/sound-review/manifest.json) records each
candidate's creator, original Pixabay page, original length, trim start, and
clip length.

The previews were automatically trimmed around the first substantial audible
event, with brief fades and clipping prevention. They have **not** been
auditioned: the best segment, tails, volume balance, and suitability for the
game need human review, especially for fanfares, dragon sounds, and healing
effects. No gameplay audio files have been replaced.

## Existing assets to retain where appropriate

| Asset | Measured length | Recommended use |
|---|---:|---|
| `click.mp3` | 0.157 s | UI navigation / cancel / tower-door movement |
| `swordcut.mp3` | 1.176 s | Sword-ramp attack |
| `doorclose.mp3` | 3.144 s | Keep for any explicit close action; do not use for door-open transitions |

## Proposed cue mapping

Each row retains the original proposal first and adds two or three alternatives.
The sound links play local clips; the manifest provides the original source
pages for provenance. A short effect can be replayed frequently, whereas
fanfares and dragon cues can be slightly longer for major transitions.

| Cue | Placeholders to replace | Candidates: local clip and measured duration |
|---|---|---|
| UI tick / reject | Attract-screen navigation; reset cancelled; tower-door selection movement | [Existing click](../src/user/resources/sound/click.mp3) 0.157 s; [UI click](../build/sound-review/43196.wav) 0.245 s; [UI Mouse Click](../build/sound-review/366460.wav) 0.245 s |
| UI confirm | Reset confirmed; D20 result locked | [Magic Twinkle](../build/sound-review/244951.wav) 1.000 s; [UI Confirm](../build/sound-review/398847.wav) 0.165 s; [Festive Notification](../build/sound-review/439616.wav) 1.000 s |
| Castle / tower door open | Game-start door transition; tower-mode entry; tower-door open / room entry; missing-champion exit; failed-champion exit; tower-defeat exit | [Open Door Stock SFX](../build/sound-review/454246.wav) 1.500 s; [Old Wooden Door](../build/sound-review/402153.wav) 1.500 s; [Opening Door](../build/sound-review/450444.wav) 1.355 s |
| Playfield impact | Playfield impact / coin reward; inn-lane hit; key-target impact | [Fast Collision Reverb](../build/sound-review/14611.wav) 0.535 s; [Collision](../build/sound-review/83248.wav) 0.931 s; [Zoom Whip Hit Collision Reverb](../build/sound-review/103407.wav) 0.975 s |
| Gold / minor score reward | Inn unlocked; key obtained; ball save armed; critical-success bonus | [Coin Collect (3)](../build/sound-review/540190.wav) 0.885 s; [Coin Collect (1)](../build/sound-review/540179.wav) 1.000 s; [Collect Points](../build/sound-review/190037.wav) 0.455 s; [Game Bonus](../build/sound-review/144751.wav) 1.000 s |
| Major success | Champion-challenge discovery; champion-challenge victory; dragon defeat / level completion | [Level Up Fanfare](../build/sound-review/151765.wav) 1.925 s; [Success Fanfare Trumpets](../build/sound-review/6185.wav) 2.000 s; [Victory Fanfare](../build/sound-review/152480.wav) 2.000 s |
| Ball drain | Ball drain / lost ball | [Instant Drain](../build/sound-review/101940.wav) 1.400 s; [Life Lost Game Over](../build/sound-review/89697.wav) 1.400 s; [8-Bit Lose Life](../build/sound-review/634767.wav) 1.147 s |
| Critical failure | Critical failure / tower defeat | [Game Over](../build/sound-review/160612.wav) 1.400 s; [Game Over Arcade](../build/sound-review/6435.wav) 1.345 s; [Game Over Retro 8Bit](../build/sound-review/499656.wav) 1.000 s |
| Dragon retreat | Dragon encounter failure / retreat | [Epic Dragon Roar](../build/sound-review/364481.wav) 1.800 s; [Dragon Growl](../build/sound-review/364483.wav) 1.800 s; [Dragon Growl 7](../build/sound-review/364612.wav) 0.935 s |
| New turn / ball launch | Next-player turn; ball launch / turn start | [Launch Sequence](../build/sound-review/81945.wav) 1.000 s; [Spring loaded release](../build/sound-review/47861.wav) 0.485 s; [Metallic latch release](../build/sound-review/43678.wav) 0.375 s |
| Ball-save expiry | Ball-save expired warning | [UI Warning Alert Beep](../build/sound-review/534607.wav) 1.000 s; [Warning Notification](../build/sound-review/199277.wav) 0.525 s; [Error Notification](../build/sound-review/352286.wav) 0.755 s |
| Ball-save recovery | Ball saved recovery callout | [Festive Chime](../build/sound-review/439612.wav) 1.000 s; [Healing Magic (4)](../build/sound-review/378668.wav) 1.000 s; [Healing Magic (2)](../build/sound-review/378663.wav) 1.000 s |
| Sword-ramp attack | Sword-ramp attack | [Existing swordcut](../src/user/resources/sound/swordcut.mp3) 1.176 s; [Sword Slash and Swing](../build/sound-review/185432.wav) 0.765 s; [Sword Air Swing 2](../build/sound-review/437695.wav) 0.215 s |
| Shield block | Shield-ramp block; shield block | [Shield Block Shortsword](../build/sound-review/143940.wav) 0.385 s; [Sword Slash With Metal Shield Impact](../build/sound-review/185433.wav) 0.805 s; [Sword Block](../build/sound-review/257226.wav) 0.625 s |
| Enemy hit / player hurt | Enemy hit and defeat; tower damage / player hurt | [Armor Impact from Sword](../build/sound-review/393843.wav) 0.715 s; [Armor Hit Soft 01](../build/sound-review/266303.wav) 0.445 s; [Armor Hit Soft 02](../build/sound-review/266298.wav) 0.445 s |
| Combat round resolved | Champion-challenge start; combat round resolution | [Sword Clash/Hit](../build/sound-review/393837.wav) 0.565 s; [Sword Clash](../build/sound-review/241729.wav) 1.000 s; [Sword clash 1](../build/sound-review/6917.wav) 0.455 s |
| D20 roll | D20 roll start; instant D20 result when the model is unavailable | [Dice Roll On Wood](../build/sound-review/37414.wav) 0.665 s; [rolling dice 2](../build/sound-review/102706.wav) 1.000 s; [Dice roll](../build/sound-review/37917.wav) 1.000 s |

These are sound-effect suggestions for placeholders labelled as callouts; they
are not spoken voice callouts. In particular, the same sound is not necessarily
ideal for a champion discovery and a victory, or for both enemy hits and
player damage; use the alternatives to distinguish those events if desired.

## Exact call-site inventory

| Cue | Source locations |
|---|---|
| UI tick / reject | `Pinball_Table_ModeStart.cpp:376`; `Pinball_Table_ModeReset.cpp:112`; `Pinball_Table_ModeInTower.cpp:1883` |
| UI confirm | `Pinball_Table_ModeReset.cpp:100`; `Pinball_Table_ModeInTower.cpp:1936` |
| Castle / tower door open | `Pinball_Table_ModeStart.cpp:368`; `Pinball_Table_ModeMain.cpp:1104`; `Pinball_Table_ModeInTower.cpp:1027`; `Pinball_Table_ModeInTower.cpp:1161`; `Pinball_Table_ModeInTower.cpp:1265`; `Pinball_Table_ModeInTower.cpp:1889` |
| Playfield impact | `Pinball_Table_ModeMain.cpp:840`; `Pinball_Table_ModeMain.cpp:878`; `Pinball_Table_ModeMain.cpp:945` |
| Gold / minor score reward | `Pinball_Table_ModeMain.cpp:885`; `Pinball_Table_ModeMain.cpp:952`; `Pinball_Table_ModeMain.cpp:978`; `Pinball_Table_ModeInTower.cpp:1130` |
| Major success | `Pinball_Table_ModeInTower.cpp:985`; `Pinball_Table_ModeInTower.cpp:1127`; `Pinball_Table_ModeDragonMultiball.cpp:60` |
| Ball drain | `Pinball_Table_ModeMain.cpp:1023` |
| Critical failure | `Pinball_Table_ModeInTower.cpp:1107` |
| Dragon retreat | `Pinball_Table_ModeDragonMultiball.cpp:50` |
| New turn / ball launch | `Pinball_Table_ModePlayerEnd.cpp:92`; `Pinball_Table_ModePlayerEnd.cpp:110` |
| Ball-save expiry | `Pinball_Table_ModeMain.cpp:991` |
| Ball-save recovery | `Pinball_Table_ModeMain.cpp:1008` |
| Sword-ramp attack | `Pinball_Table_ModeMain.cpp:1071` |
| Shield block | `Pinball_Table_ModeMain.cpp:1083`; `Pinball_Table_ModeInTower.cpp:1204` |
| Enemy hit / player hurt | `Pinball_Table_ModeInTower.cpp:1187`; `Pinball_Table_ModeInTower.cpp:1226` |
| Combat round resolved | `Pinball_Table_ModeInTower.cpp:1046`; `Pinball_Table_ModeInTower.cpp:1256` |
| D20 roll | `Pinball_Table_ModeInTower.cpp:1915`; `Pinball_Table_ModeInTower.cpp:1924` |

## License note

The selected candidates are from Pixabay. Pixabay's
[Content License Summary](https://pixabay.com/service/license-summary/) permits
free use, adaptation, and use without required attribution. The sounds are not
public-domain or license-free. In particular, do not redistribute an unchanged
download as a standalone asset, use content containing recognizable marks in
commercial product marketing, use it illegally or deceptively, or use it as a
trademark or service mark. Recheck the individual asset page before download.
