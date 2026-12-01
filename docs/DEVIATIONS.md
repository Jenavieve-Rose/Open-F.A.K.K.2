# Deviations from Ritual's game code

Every behaviour change the port forces on Ritual's `fgame` and `cgame` code (audit A3.5). The rule is to keep what the retail 32-bit Windows build did wherever its behaviour was defined, even when it looks wrong, and to take the evident intent only where the original was undefined behaviour that a 64-bit system or another compiler would turn into something else (a crash, garbage, a different value). Changes that keep retail behaviour exactly, such as the C++ dialect fixes, are not listed here; `git log -- game/` has them.

## Printed text

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| `str` objects passed to `%s` (11 calls, including the "You need the %s" centre prints in `doors.cpp`, `misc.cpp`, `scriptslave.cpp`, `trigger.cpp`) | Printed the bytes of the string's internal block, starting with a pointer: a few garbage characters | Prints the string | Passing a non-POD object through `...` is undefined; clang aborts at run time |
| Boss health cvar (`actor.cpp`) | `sprintf( "%.5f", 0 )`: an `int` read as a `double`, whatever the stack held | `"0.00000"` | Undefined; on arm64 the value comes from a floating-point register |
| `Fov = %d` (`player.cpp`) | The low half of a `double` | The field of view as an integer | Undefined (`float` passed for `%d`) |
| `Illegal syntax '%s'` (`characterstate.cpp`) | The bytes of a `str *` | The offending token | Undefined (`&token` passed for `%s`) |
| `no free spots for lightstyle %s` (`cg_lightstyles.cpp`) | Whatever followed on the stack | The light style's name | Undefined (missing argument) |
| `Processing Ent Commands` debug line (`cg_commands.cpp`) | Three conversions, two arguments | The entity number, animation and frame | Undefined (missing argument) |
| `Archive is from version %.2f` (`archive.cpp`) | An `unsigned` read as a `double` | The version number | Undefined |
| Event documentation dump (`listener.cpp`, twice) | The format held `% =`, an invalid conversion, so the line depended on the C runtime | The line reads `% = cache command.` (written `%%`) | Undefined |
| Text handed straight to a printf-style function as its format (19 calls: centre prints of level messages, debug output) | Any `%` in the text was read as a conversion | Printed through `"%s"` | Identical unless the text holds a `%`, which was undefined |
| Formatted text longer than its buffer (`sprintf`, `vsprintf` into fixed arrays, `va`, `Com_sprintf`) | Overran the buffer | Truncated at the buffer's size | Buffer overflow |

## Saves

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| `ps.groundTrace.ent` after loading a save (`G_ArchiveClient`) | The pointer value from the session that wrote the save, dangling until the next move recomputed it | `NULL` until the next move | The value is meaningless in a new process and 8 bytes wide on 64-bit systems. The 4 bytes the save holds are kept and written back unchanged, so retail saves still round-trip byte for byte |

| Script positions in saves (`GameScriptMarker`, written for every script and thread) | The 256-byte token buffer was written whole: the token, then whatever the stack held, often pointer values | The token, then zeros | A save must not hold pointer values (A3.3), and stack contents differ on every run. Reading ignores those bytes, so retail saves load the same |

| `Entity::groundplane` and `orientation`, written raw in every entity | Left as whatever the allocation held until the entity first touched the ground or turned | Zero until then | Uninitialised bytes in a save differ from run to run; an archive written twice must match (T3.6) |

The on-disk format is otherwise Ritual's, byte for byte: 32-bit size records, 4-byte safe-pointer indexes and the 2,112-byte 32-bit layout of `gclient_t`, whatever the host's type sizes (chunk 3.6).

## Arithmetic

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| `Q_rsqrt` (`q_math.c`) | x87 assembly: the bit trick, then one Newton step in 80-bit precision | The C version: the same bit trick, one Newton step in single precision | No assembly in the port (design doc, section 5). Results differ in the last bits; replay tests pin the effect (T3.9) |
| `BoxOnPlaneSide` (`q_math.c`) | x87 assembly | Ritual's own C version | As above; the comparisons are the same, intermediate precision is not |
| Script `%` by zero (`ScriptVariable::Var_Mod`) | The x86 division trapped and the game crashed | A script error; the variable keeps its value | Integer division by zero is undefined, and arm64 returns 0 without trapping |
| Script `/` into an integer (`Var_Div`) when the quotient is outside `int`'s range, a division by zero among them | x86's conversion gave INT_MIN | INT_MIN, written out | The conversion is undefined in C; arm64 saturates instead |
| `Q_rand` (`q_math.c`) | `69069 * seed + 1` in `int`, overflowing | The same in `unsigned`, converted back | Signed overflow is undefined (UBSan, suite T6); the sequence is the same |
| Actor flags 32 to 63 (`Actor::SetActorFlag`, `GetActorFlag`) | `1 << flag` with `flag` up to 63; the x86 shift instruction used the count modulo 32, which picked the right bit of `actor_flags2` | `1u << ( flag & 31 )`: the same bit, written out | Shifting a 32-bit value by 32 or more is undefined; arm64 does not mask the same way for every width |

## Build

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| Debug configuration of `fgame` and `cgame` | Ritual's Debug build stopped at `assert` calls that retail maps reach (for example `Entity::SetTargetName` on a map that names the world); the shipped Release build had none | The game code is built with `NDEBUG` in every configuration, as retail was. The CMake option `FAKK2_GAME_ASSERTS` puts the asserts back | Retail behaviour in every build; sanitizers still check Debug builds |


## Memory

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| `Sentient` constructor | `memset` over its `SafePtr<Weapon>` array, zeroing their vtable pointers and safe-pointer links | Each element set to `NULL` | Overwriting a vtable pointer is undefined; the elements were already empty |
| `G_Error` (`g_main.cpp`) | Threw the address of a local array, read by every `catch` after the frame was gone; a Debug build also stopped at `assert( 0 )` | Throws a pointer to a static buffer; no assert, so Debug and Release report the error the same way | Reading a dead stack frame is undefined |
| `Emitter`'s response table (`nature.cpp`) | Had no `{ NULL, NULL }` terminator, so building its event lookup read on into whatever the compiler placed next | Terminated after its one entry | Reading past an array is undefined; the class answers the same event either way |
| `Class::operator new` in Release builds (`class.cpp`) | Kept the size in a 4-byte header, so objects were 4-byte aligned (fine on 32-bit x86) | The header is one `max_align_t` wide | Misaligned 8-byte members are undefined on 64-bit systems |
| `Entity::SurfaceCommand` with an empty surface name (`entity.cpp`) | Tested the byte before the string for `*` | An empty name is never a wildcard | Reading before an array is undefined; the byte was almost never `*` |
| `Entity::setModel` called with the entity's own model name, as loading a save does (`entity.cpp`) | Read the name again after assigning `model`, which had freed it | Reads the new copy, which ends with the same name | Use after free; the freed block usually still held the old text |
| `ArchiveEnum` when loading (`archive.h`; 17 enum fields, such as `Weapon::weaponstate`) | Read the field, then overwrote it with the saved value | Reads it only when saving | The field is uninitialised while an object loads, and reading an out-of-range enum is undefined (UBSan, suite T4.11); the loaded value is the same |
| Event deallocation (`listener.cpp`) | `delete[]` through `void *` | `delete[]` through `char *`, matching the `new char[]` | Undefined |
| Light style pictures (`cg_lightstyles.cpp`, the TGA header) | Read its 16-bit fields through `short` pointers at odd offsets | Read byte by byte (`memcpy`) | A misaligned read is undefined (UBSan, suite T6); the values are the same |

## Engine (phase 4)

Phase 4 changed no Ritual code. The engine side of the game interface (`engine/fakkcompat`, `engine/server/sv_level.c`) is new code standing in for `fakk2.exe`; where its behaviour is a choice rather than a match with retail evidence, it is listed here.

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| Animation numbers (`gi.Anim_*`, `entityState_t.anim`, saves) | Ordered by alias name; an animation whose file did not load was left out (the `.cik` caches show both) | The same, from the `.tik` text | Matches retail: saved animation numbers and the game's `anim` commands depend on it. File order made a restored flashbang replay its `fire` animation and kill the player |
| Model bounds (`gi.CalculateBounds`, `Frame_Bounds`) | The union of every frame's box, moved by the `.tik` `origin`, unscaled until queried (the `.cik` caches) | The same | Matches 769 of the 771 caches; the other two caches predate their sources |
| Tag positions of a model with a `.tik` `origin` | Unknown: no retail data records a tag | Not moved by the origin | No evidence either way. 89 retail models set an origin; 8 of them have tags, among them `weapon_cbow.tik` and `weapon_shotgun.tik`, whose barrel tags place projectiles. To check against the original game in chunk 6.5, when tags are drawn |
| Models whose files are missing (`lochnar.tik`'s two animations) | Unknown: retail may have read its `.cik` cache, compiled when the files existed | No animations; the model's box is the ±4 default | The engine reads `.tik` text, as retail did for every model without a cache |
| Lip-sync amplitudes (`gi.SoundAmplitudes`) | Bytes from the `.lip` file | The file's levels, clamped to 255 | A level above 255 in a `.lip` file would wrap in a byte |
| `gi.SetBrushModel` | Unknown | Sets the inline model's bounds; leaves `contents` to the game, and keeps an archived entity's bounds while a level is being read | The game sets contents itself; overwriting them, or the archived size of a resized `PushObject`, changed loaded saves |
| Loaded TIKI data | A TIKI cache that outlived a level | Kept by name for the process; alias lists are per level | A level that sets a large model on its first frame (every map's player) loaded it again on each level |
| A load in a new process | The client connected afresh | The local client connects with `firstTime` false, so `G_ClientConnect` keeps the client data the save restored, as in a running server | A fresh connect zeroed `playerState`, and the first move after a load ran with `commandTime` 0 |
| Random numbers after a load | Not saved; the sequence went on from wherever the process was | With `sv_seed` set (tests only: it needs `developer`, phase 8), `rand()` restarts from the seed once a loaded level is ready | Save and load tests need the same sequence as an uninterrupted run that reseeds at the same frame |
| Memory the game allocates (`gi.Malloc`) | Quake 3's zone returned a block with whatever it last held | Zeroed | The game reads fields it never sets (a new `Actor`'s first move direction, in training's intro): two runs of the same input differed with what freed memory happened to hold (suite T4.7 failed one run in two) |
| A save that is not a FAKK2 level archive | Unknown | `loadgame` refuses it with the reason before the running level is torn down | Audit A4.3 |

Whole-file byte identity of a retail `.sav` written back (T3.12's second half) cannot hold: retail files hold uninitialised memory in raw-archived fields (heap and stack addresses from the Windows build, 6,838 runs of differing bytes in `config_training0000.sav`), their alias tables include the aliases the client added to shared TIKI models (footsteps and the like from `init client` sections), and Ritual's post-load hooks add script threads and events on every load. The written-back `.spv` is byte-identical, the `.ssv` portal state is identical, and the `.sav` has the same objects in the same order (T4.11).

## Renderer (phase 5)

Phase 5 changed no Ritual code. Ritual's renderer was never released: the new one is Quake3e's Vulkan renderer with FAKK2's features ported from openmohaa's `renderergl1`, which reimplements Ritual's later engine. Where the original's exact behaviour is not known and a choice was made, it is listed here; T5.5 checks the result against a recording of the original game (each level's light within 50%).

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| Distance fog (worldspawn `farplane`, `farplane_color`, `farplane_cull`) | OpenGL fixed-function fog; the start distance is not known (Ritual's later engines added `farplane_bias`, which FAKK2's worldspawn lacks) | Linear from the viewer to the far plane in the map's colour; the view is first filled with the colour unless the sky portal is behind it; with `farplane_cull` the far plane also clips the main view | openmohaa's reading of the same keys, with no bias. The fogged levels (fog, swamp1, swamp2) are within T5.5's tolerance of the recording |
| Gamma (`r_gamma`) | The display's gamma ramp, set by the game | Applied by the last pass's shader; the display's ramp is never touched | Changing the system gamma ramp is not allowed for a windowed app on macOS, and a crash would leave it changed. Overbright and the other renderer defaults are FAKK2's own, read from `fakk2.exe`'s `Cvar_Get` calls: `r_overBrightBits 0` (Quake3e: 1), `r_mapOverBrightBits 2`, `r_ambientScale 0.5` (Quake3e: 0.6) |
| Model shadows (`cg_shadows`) | 1 a blob under the model (the cgame's `markShadow` mark), 3 the model squashed onto the ground below it (`projectionShadow`), 2 stencil volumes | The same; the renderer adds the shadow passes for TIKI models as Quake3e does for MD3s (`tr_model.c`): 3 for models the cgame marks `RF_SHADOW_PLANE`, 2 for `RF_SHADOW_PRECISE`. Stencil (2), which the menus do not offer, draws nothing visible on Metal | The TIKI path had no shadow passes, so "Complex" drew none |
| Bloom and the screen map (`r_bloom`, the screen-map stage) | Not in FAKK2 | Quake3e's, on Vulkan only; off by default | FAKK2's shaders do not use them |
| Flare surfaces (`r_flares`) on Metal | — | Always drawn at full brightness; Vulkan tests their visibility on the GPU (Quake3e's dot pipeline) | The Metal back end has no storage-buffer readback. No content is affected: none of the 49 retail and 32 example maps has a flare surface |
| Renderer back end (`r_renderer`, latched) | OpenGL | `metal` by default on macOS, `vulkan` elsewhere; the Video/Audio menu switches it and `vid_restart` applies it | Metal is native on Apple's GPUs; MoltenVK is kept as the alternative |
| Anti-aliasing (`r_ext_multisample`) | The driver's setting | 8 samples by default; 0 (off), 2, 4 or 8 offered in the Video/Audio menu; Metal resolves the scene into the frame (sample counts the GPU lacks fall back) | — |
| Anisotropic filtering (`r_ext_texture_filter_anisotropic`, `r_ext_max_anisotropy`) | The driver's setting | On at 16×; Advanced Options offers Off, 2×, 4×, 8×, 16× | — |
| Default picture quality | Bilinear textures, Simple shadows (`cg_shadows 1`), model detail `r_lodscale 5`, box-filtered mipmaps | The highest settings: trilinear (`r_textureMode GL_LINEAR_MIPMAP_LINEAR`), Complex shadows (`cg_shadows 3`), `r_lodscale 10` (the Model Detail slider's top), linear-filtered mipmaps (`r_simpleMipMaps 0`); Advanced Options' Default restores these | Modern GPUs |
| Models baked into the world (`make_static` TIKIs, such as the training hall's banners) | Lit; how is not known | Shader stages with `rgbGen lightingDiffuse` on world surfaces take the light grid's light at the surface's centre, with a floor of ambient, both faces lit (`tr_shade.c`) | The world entity has no light, so they drew black |


## Client and interface (phase 6)

Phase 6 changed Ritual's code only where the sanitizers found undefined behaviour in the client game (`Q_rand` under Arithmetic, the light-style picture loader under Memory) and to bound the client game's last `sprintf` calls (Printed text, the row on formatted text). FAKK2's interface executable was never released; the client is openmohaa's, and the interface is openmohaa's `uilib` running FAKK2's menus (`ui/*.urc`), inventory (`global/inventory.scr`) and HUD. Where FAKK2's exact behaviour is not known, or a choice was made for today's displays, it is listed here; the retail footage (`t5-references/video`) and the strings in `fakk2.exe` are the references.

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| Menu size | 1.02 draws the 640-by-480 menus at their own size in the middle of the screen (footage); the 1.4 patch's menus in `pak5.pk3` are laid out on a 1920-by-1080 grid | One scale fits the menu grid (`ui/main.urc`) to the window, keeping its shape, centred (`cl_ui.cpp`, `UI_SetMenuScale`); 4:3 windows show the 16:9 menus with bars | The patch's menus are made for wide screens; drawn at their own size they would not fit smaller windows |
| Field of view | `cg_view.c` keeps the horizontal angle (90) and derives the vertical from the window, so a wide window loses picture at the top and bottom | `cl_widescreenFov 1` (default): the angle is read as a 4:3 one and wide windows widen the view ("Hor+"), in the engine's cgame seam (`fc_cgame.cpp`, `CG_R_RenderScene`); `cl_widescreenFov 0` gives retail's | 16:9 and 16:10 windows are the norm; Ritual's code is unchanged |
| Start-up logos | `dointro` shows `textures/menu/ritual` then `textures/menu/gathering`, chained with `wait %d; _intro` (frames) | The same commands and pictures, each timed in milliseconds: a second's fade in, three held, a second's fade out (measured from the footage); any key skips; at every start (`com_introplayed` is set but not consulted), not when the command line starts something. `music/intro.mus` plays under the logos and whenever the main menu is up with no level loaded | A frame count depends on the frame rate |
| Cursor | Drawn by the game (`gfx/2d/mouse_arrow`) | The system cursor, made from the same picture, shown whenever a menu or the console is up, in full screen too (held on the game's display there) | openmohaa's way; the pointer stays smooth whatever the frame rate |
| Loading screen | `textures/menu/loading` (the executable's string; the footage shows it small and centred) | Drawn centred at its own size on the menu grid | No loading menus exist in FAKK2's data |
| Controls menu | Lists the keys bound to each action | Keyboard and mouse keys only; controller buttons keep their binds but take no slot | Default controller binds (chunk 6.3) would otherwise fill the Alternate column |
| Inventory and HUD | Not documented; behaviour from the executable's strings and the data | Number keys open a column and step through it, the attack buttons equip the highlighted item (right hand, left hand, two-handed), the inventory closes after equipping from a number key and when a full-screen menu opens; HUD models take `hudangles` and bob or spin by `hudangledeltas` | openmohaa's `FakkInventory` with its bugs fixed (`docs/audit-phase6.md`, Findings) |
| Full screen | Exclusive full screen at `r_mode`'s size | The video menu's resolution list offers "Desktop (borderless)" (`r_borderless 1`, the default: the desktop's full screen) and each of the display's modes (`r_borderless 0`, `r_width`/`r_height` in points: the display switches to the nearest mode); Alt+Enter (Cmd+Return on the Mac) and the menu remake the window | The patch's menu listed only 1920 by 1080; borderless keeps the desktop's mode, which macOS switches to and from faster |
| Keyboard while playing | The game read the keys directly (DirectInput) | Text input is off while the game has the mouse and on for the console, menus and loading, so dead keys and held keys show no accent marks or picker (`ApplePressAndHoldEnabled` is also off for the game's run); in full screen the system's shortcuts are held off while playing (`in_grabkeyboard 1`) | macOS composes accented characters whenever text input is on |
| Menu version label | The main and quit menus showed "1.4" in the top right corner | They show the port's version ("1.0.0", from `q_version.h`), patched into the menu text as it loads | The retail number described Ritual's patch, not this build |
| Auto-save on level change | `gamemap` queued "wait 1500; pause ; autosavegame ; pause": the level froze while the save was written | `gamemap` queues "wait 1500; autosavegame" (`engine/server/sv_level.c`); `autosavegame` writes a new `<map><4 digits>` slot as retail's did | The port writes a save in one synchronous call, so there is nothing to freeze, and toggling pause would unpause a player who had paused |
| Verbose log | Developer messages only with `developer 1` | `com_verbose 1` (the default, archived) prints them without developer's other effects, with a line for each texture ("...image name (w x h)"), shader and model loaded; they go to the console and log, not the mini console | To see what loads; `com_verbose 0` quiets it |
| Frame rate cap | `com_maxfps 85`, whole-millisecond frames | `com_maxfps 120` by default; the leftover fraction of a millisecond carries over, so the cap is the rate asked for (120 fps runs 8, 8, 9 ms frames, not 125 fps) | 120 Hz displays (ProMotion) |
| Vertical sync (`r_swapInterval`) | The OpenGL driver's setting; not in the menus | On by default; Advanced Options has a Vertical Sync check box in place of Enable GL Extensions, and a change takes effect on the next frame (Metal and Vulkan) | No tearing |
| Game Mode | — | The build also makes `openfakk2.app` (`LSSupportsGameMode`, games category); started from it, macOS gives the game Game Mode in full screen | macOS ignores a bare program for Game Mode |
| Video restart | (openmohaa) `vid_restart` dropped the menus | The menus that were up come back after it (Apply in the video menu returns to that menu), and a full-screen menu's pause is let go first | Restarting the client game waits for a server snapshot, which a paused server never sends: Apply in the game left the screen black |
| Mini console | (openmohaa) Drawn under the HUD; a long line ran off the screen | Drawn over the HUD (clicks pass through it); a line wider than the box wraps, at a space where it can | The HUD's corner pieces covered it |
| Quick save | `savegame quick` (F6) printed "Saving game..." to the console | The same save, and "Game Saved" in the middle of the screen; on the Mac Cmd+S also quick saves and Cmd+L quick loads while playing | The console is not shown, so a save gave no sign; with the Mac's top row as media keys (the default) macOS takes F6 (Do Not Disturb) and F9 unless Fn is held |
| Saved games | `savegame` with no name made a new save, named `<map><4 digits>` and titled with the level's name; the load/save menu listed `save/*.ssv` with a picture of each | The same names and titles; the menu reads the saves' own records (newest first, with the level time played) and shows no picture for the port's saves, which record none | openmohaa's list read MOHAA's save header in another folder and showed nothing |
| Prediction | The same game code | Unchanged: Ritual's server sets the player's speed from the animation state machine each think, so pressing or releasing a movement key can miss by a few units for a snapshot | Measured in T6.3; the engine does not change it |
| Option menus | Colour depth, texture bits, OpenGL driver, 3dfx and Miles settings (`ui/options.urc`, `ui/advancedoptions.urc`) | Edited as they load (`cl_uimenupatch.cpp`): the renderer (Metal on macOS, Vulkan), anti-aliasing and the sound back end (PHASE on macOS, OpenAL Soft) take the colour depth, texture bits and Miles driver rows; anisotropic filtering takes the OpenGL driver's; the extension, 8-bit sound and GL fog rows go; the texture filter reads Bilinear/Trilinear | The retail settings have no meaning on today's drivers; editing the text keeps Ritual's and the fan patch's menu files unchanged |
| Animation between frames | Not documented | A frame pair lerps between neighbouring frames, including the wrap from the last to the first; any other jump shows the new frame (`SampleBetweenFrames`) | Lerping across a restart swept through the whole animation |

## Sound (phase 7)

Phase 7 changed none of Ritual's code. FAKK2 played sound through the Miles Sound System 6 (`mss32.dll`, Ritual's Sound System document); the sound system here is new (`engine/sound`): a core that keeps the game's rules (channels, `global/sound0.txt`, the `.mus` moods) and hands its state to OpenAL Soft or, on macOS, PHASE. Where Miles' behaviour is not known, or a choice was made, it is listed here.

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| Attenuation | Miles 3D: full volume to the minimum distance, then halved each time the distance doubles (Ritual's Sound System document) | The same curve: OpenAL Soft's inverse-clamped model with the reference distance at the minimum distance; PHASE's own model off and the curve in the gain (T7.3) | — |
| Listener direction | Ritual's cgame negates the listener's yaw "because of the miles sound system" (`cg_view.c`); Miles presumably undid it | The engine's cgame seam mirrors the axis back (`fc_cgame.cpp`, `CG_S_Respatialize`) | Taken as given, every sound was heard mirrored left for right whenever the player faced away from yaw 0 |
| Panning and head-related audio | Miles' speaker setting (`s_speaker_type`: normal, headphones, surround, quad) | OpenAL Soft pans for the device's speakers; HRTF follows `s_hrtf` (-1 automatic, 0 off, 1 on), and `s_speaker_type 1` (the options menu's "Headphones") turns it on when `s_hrtf` is automatic. PHASE: binaural or channel based by `s_hrtf`; head tracking on AirPods by `s_headtracking` (macOS 15) | Today's libraries; the retail menu setting keeps a meaning |
| Doppler | Not documented | Off | No evidence Miles used it; the game sends velocities, which are kept |
| Reverb | EAX 2 environments through Miles (`s_reverb`), 26 named in `game/shared/q_shared.h` | OpenAL Soft: EFX's EAX reverb with the preset of the same name, the game's level as the send gain. PHASE: the nearest of its reverb presets (`snd_phase.m`), its send the game's level times the EFX preset's gain, as OpenAL Soft plays it (`s_phasereverb` scales it, 1 by default; T7.14) | EAX is gone from today's sound hardware and drivers. PHASE's presets carry no level of their own: sent the game's level as it stood, the reverb played about 10 dB above OpenAL Soft's and buried short sounds such as a door opening into a stone corridor |
| Walls (PHASE) | Miles heard every sound through walls; the level's geometry played no part | `s_phasegeometry` (latched). **1, the default:** the game's collision model traces four rays from the listener to each sound in the world (body, head, either side), and the share a solid brush stops lowers the sound's gain toward `s_occlusion` (0.4, about -8 dB; live), eased over 150 ms. Doors and platforms count, except for their own sounds (on their entity, or within 16 units of them: a door's loop has no entity), and a sound carried into solid rock (a door slid up into the wall) is first moved out toward the listener. A sound behind a wall is quieter, never silent. **2:** the level's opaque solid surfaces, detail included (`snd_geometry.cpp`; homes1 16.6k triangles, towncenter 23.3k, cliff1 17.4k), are PHASE occluders with materials from the surface types (wood as wood, rock and untyped as concrete, metal and windows as glass, dirt and organic as brick, grill as cardboard, squishy as drywall), plus early reflections (`s_phasereflections`, 0.5); level-wide sounds (`LEVEL_WIDE_MIN_DIST`: script dialogue, the intro's narrator standing outside the level) play unplaced, since an occluder would cut them off from wherever their entity stands. **0:** the empty world. Late reverb stays the EAX preset mapping above; OpenAL Soft is unchanged (T7.14) | PHASE's occluders muffle the sound behind them, but its six fixed materials leave no control over how much passes, and play-testing found sounds behind one or two walls all but silenced. The traced gain keeps them audible and can be tuned. PHASE's late reverb is a preset only, and the levels' EAX areas already follow the rooms. Detail is kept because FAKK2's levels mark whole roofs and floors detail |
| Underwater | No filter known | A low-pass on sounds in the world while the view is under water (`s_underwater 1`; OpenAL Soft only) | The design doc's chunk 7.5 |
| `sound0.txt` | `localsound`, `loopstart`/`loopend`, `maxnumber`, `maxfactor` | `localsound`, the loop block (a sound with one loops it until stopped) and `maxnumber` (the oldest copy stops) as read; `maxfactor` is read and unused, its meaning unknown (22 entries, values 1.2 to 3) | Under PHASE the loop block plays without its lead-in |
| Voices | Miles' sample handles | 96 voices (`s_voices`) plus two for the music. When all are busy a new sound takes the oldest one-shot that is not dialogue, and looping sounds may take any one-shot's voice, so the ambience never drops out (T7.7) | No limit known for retail |
| Music fades | Linear fades over the song's `fadetime` (openmohaa's copy computes the fade-out rising; a slip) | Linear: the old song falls to silence while the new one rises | — |
| MP3 decoding | Miles' decoder | minimp3 (chunk 2.8), whole for sounds and a piece at a time for music (`fakk::SoundStream`); the design doc named libmad | minimp3 is CC0 and was already the project's decoder |
| Pause | Not documented | The game's pause holds the world's sounds; the interface's sounds and the music go on | — |
| Output device | The one Miles opened at start | `s_device` names one (`snd_devices` lists them); empty follows the system's default, also when it changes or a device is unplugged. PHASE always follows the system's output | — |
| Back end (`s_backend`, latched) | Miles | `phase` by default on macOS, `openal` elsewhere; the Video/Audio menu switches it and `snd_restart` applies it | PHASE is Apple's spatial audio engine |
| Interface sounds | Not documented | On the menu channel at the listener: one at a time (a new hover line stops the last), never paused | — |

## Campaign (phase 8)

Phase 8 changed none of Ritual's code. Suite T8 walks the campaign in the order the levels' own exits chain them (`tests/unit/Campaign.h`); with the community 1.4 `pak4.pk3` installed, blood leads into pak4's maf207, maf208 and maf211 before cemetery, because pak4 ships its own `maps/blood.scr`. That is the retail 1.4 install's behaviour, not a change.

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| Test commands | — (the port added them) | The commands the test suites drive the game with (`after`, `in_event`, `statehash`, `runframes`, `replay_*`, `importexercise`, `clientstate`, `ui_currentmenu` and the rest, listed in `cmd.c`'s `Cmd_IsTestHook`) answer "is a test command; it runs with developer 1" without `developer`, and `sv_manualframes` and `sv_seed` do nothing without it (audit A8.2) | No automation is reachable in a player's game by accident. The retail game's own console commands, its cheats included (`god`, `noclip`, `give`, `script`), are unchanged: Ritual's code blocks cheats only in deathmatch without `cheats` |

## Release (phase 9)

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| Game data location (macOS) | The game ran from its install folder and read `fakk` beside `fakk2.exe` | On its first start the game finds the installation (the folder chosen in the launcher, else the folders around the game, `/Applications`, `~/Applications`, `~/Games` and CrossOver or Wine C: drives) or asks for it, and copies the files it reads (`fakk`'s paks and `default.cfg`, each language folder's paks) into `~/Library/Application Support/Open-F.A.K.K.2/Game/fakk`, which it plays from after that. The installation is left as it is; on an APFS volume the copy is a clone and takes no more space. `FAKK2_DATA_DIR` and `+set fs_basepath` still read a folder in place and copy nothing (`engine/sys/sys_osx_gamedata.m`) | The game keeps working when the installation moves or its disk is gone, and needs no Windows programs, saves or logs from it. Deleting the `Game` folder starts the setup again |
| Missing `default.cfg` | "Couldn't load default.cfg" and the game stopped | With the game's paks loaded but no `default.cfg` anywhere in the search path, the game writes its own into the home `fakk` folder and loads it: the retail controls, the port's highest picture settings, `r_renderer` and `s_backend` at the platform's default (Metal and PHASE on macOS), and `com_blood 1` (excessive violence). An existing `default.cfg` is never replaced; with no paks the error stands (`files.cpp`, `FS_EnsureDefaultConfig`) | Retail keeps `default.cfg` loose beside the paks, so a game folder copied as paks only, or from some editions, has none |
| Player build (`scripts/build-app.sh`) | — | Builds `Open-F.A.K.K.2.app` into `build/macos-app` and shows it in Finder; the player moves it to Applications | The script does not write outside the source folder |

## After 1.0

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| Clip traces against box entities (BUG-005) | Ritual's `sv_world.c` turned every entity's clip model by its `currentAngles`, a box (`SOLID_BBOX`, or a model with no brushes) included | Only a brush model's clip turns with its angles; a box is traced as linked, unturned, as in Quake III's `SV_ClipMoveToEntities` ("boxes don't rotate"). One rule, `SV_ClipAnglesForEntity`, serves the box and sight traces, `SV_HitEntity` and `SV_PointContents`. The cgame's own prediction already traced boxes unturned | The game turns a box's size with its angles before it links it, so the trace turned it a second time. The first crank in creeperpens (angle 270, a 30 x 77 box) had its solid swung off its model: Julie's use trace found it only from a 56-unit strip in front of it and hit the wall behind from the rest. Now any spot along the wheel's 96 units grabs it |
