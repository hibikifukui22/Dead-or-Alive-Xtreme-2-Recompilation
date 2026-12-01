# Changelog

## 1.2.4

### Launcher: Save Editor

- **New Save Editor.** Press **SAVE EDITOR** on the main screen to edit your
  save without extra tools. It opens the save the recomp uses
  automatically; **CHOOSE FILE...** opens another `ups.dat` (for example
  from a backup or a save extracted from a console).
- **Girls:** each girl's money and inventory. The inventory is split into
  **Swimsuits**, **Accessories** and **Items**. Add, change or remove items,
  and set whether an item is worn, a wrapped present (and who it is from),
  its wrapping paper and its amount. Changing an item to another category
  moves it to that category's tab.
- **Collections:** set each item to Locked, Known or Unlocked per girl, a
  whole girl at a time, or everything at once with **UNLOCK ALL** /
  **LOCK ALL**.
- **General:** profile name, the file being edited and the total play time.
- **Nothing is written until you press SAVE.** **DISCARD** undoes all
  changes, and leaving or closing the launcher with unsaved changes asks
  first. Saving is blocked while the game is running.
- **BACKUP SAVE...** copies all your saves, photos and achievements to a
  folder you choose, as an extra copy next to the automatic backup the
  launcher makes every time it opens.
- **INFORMATION** opens a guide that explains every button.
- **Fixes over the old 2012 save editor:**
  - Money is limited to 9,999,999. Higher amounts can crash the game.
  - The game only shows 48 inventory slots per girl. The old editor could put
    items in hidden slots 49-51, where they never appear in game. This
    editor only uses slots 1-48, and **REPAIR** moves items out of the
    hidden slots of saves edited before.
  - Items whose wrapping paper the old editor did not know (such as Kasumi's
    starting accessory) no longer cause an error; every byte the editor does
    not change is kept as it is.
- The save format is documented in `docs/SAVE_FORMAT.md`.

Credits: thanks to @mc711 for bringing up the save editor in
[issue 20](https://github.com/hibikifukui22/Dead-or-Alive-Xtreme-2-Recompilation/issues/20), and to the
[360haven forum](https://www.360haven.com/forums/showthread.php/12067-Dead-or-Alive-Xtreme-2-Save-Editor)
for posting the original 2012 save editor, which this one is based on.

## 1.2.3

### Launcher

- **Automatic update check.** When the launcher opens, it contacts a server
  (GitHub) to see whether a newer version is out. Only if there is one, the
  main screen shows **Update available** with an **UPDATE** button that goes
  straight to the Update page. Nothing is shown when you are up to date or
  offline, and nothing is downloaded until you press **INSTALL UPDATE**.
  Turn it off with **Check for Updates at Startup** in Settings.

### Volleyball (60 FPS)

I personally playtested the Volleyball minigame extensively. That is why it
worked very well in the initial release. After reading feedback, I have
chosen to make some changes to have smoother gameplay during this minigame.
Read below:

- **Serves now behave like at 30 FPS.** Pressing the button with the same
  timing you use at 30 FPS now gives the same serve, including the perfect
  serve and its bonus. At 60 FPS the press reached the game too early in the
  toss, so it was graded as a weaker serve. Two causes were fixed: some of
  the game's action timers were counted twice per frame at 60 FPS, so they
  ran at double speed, and the serve press is now timed as it is at 30 FPS.
- **Strong spikes are a little easier to land.** At 30 FPS the strong spike
  needs a press within a single frame of the jump; at 60 FPS the window is
  now slightly wider, so a well-timed press gives the strong spike more
  reliably. A press after the automatic swing still gives the same result as
  before.
- **Character action timing matches 30 FPS more closely.** The fix for the
  double-speed timers also applies to the CPU girls, whose approaches and
  reactions now follow the original timing.
- **The end-of-match celebration lasts 2 seconds longer** (issue #22), so it
  is no longer cut off before the results screen.
- Diagnostic Logging now records volleyball serve, spike and set timing, to
  help with any future reports.

- **Fixed the game closing after pressing Start at the title screen**
  (issue #18): when the "Please choose where you would like to save the
  game" prompt is open, it reads the controller at the same time as the
  game. The input system rebuilt its device list on every controller read
  without any locking, so the two reads could corrupt the list and Windows
  closed the game (exception 0xc000001d in rexruntime.dll). It depended on
  timing, which is why it only happened on some PCs, whatever the renderer,
  window mode, folder or antivirus settings. Controller reads are now
  serialized, which also covers the movie-skip check that reads the
  controller from another game thread.

## 1.2.1

- **Fixed the picture freezing after Alt+Tab on Vulkan** (issue #19): if the
  game drew a frame while its window was minimized, the renderer lost its
  connection to the window and waited for a window resize to reconnect.
  Coming back at the same size (always the case in fullscreen) sends no
  resize, so the picture stayed frozen for good while the game kept running
  and responding to the controller. The renderer now reconnects when the
  window is restored or regains focus.
- **Vulkan: the final screen pass is no longer rebuilt every frame.** A
  missing setting made the renderer think the pipeline that draws the game
  image to the screen was out of date on every frame, so it recreated it and
  waited for the previous frame to finish first. In GPU-heavy scenes this
  could cost a lot of frame rate.
- **Vulkan: lighter shaders.** Shaders with jumps and loops are now compiled
  as plain structured code instead of a jump-table loop, texture sampling
  uses the GPU's own level-of-detail calculation where possible, and the
  auto-exposure pass sums its 14,400 points in one step instead of blending
  them one by one. Pool scene: GPU time 5.3 -> 4.9 ms per frame, with
  identical images.
- **Less CPU work in the GPU command thread (D3D12 and Vulkan):** shader
  constants rewritten with the same values no longer invalidate the constant
  buffers, shader loads reuse their content hash instead of rehashing the
  whole shader every time, draw-extent estimates are cached, and memory pages
  that change every frame are no longer hashed before every upload.
- Vulkan: the driver's pipeline cache is saved in the background once no new
  pipelines are being created, and only when it has changed.
- After updating, Vulkan recompiles its shaders once (the shader cache format
  changed), so the first visit to each area may show brief extra loading.

## 1.2.0

- **Vulkan: much smoother while new shaders compile.** When a draw needed a
  pipeline that wasn't built yet, the renderer compiled a placeholder
  pipeline on the spot, skipped the draw, waited for the real pipeline at the
  end of the submission and then dropped the frame, so camera pans that kept
  revealing new materials ran at about half rate. Draws now bind the pipeline
  when the submission is executed (it already waited for the creation
  threads), so there are no placeholder pipelines, skipped draws or dropped
  frames (vulkan_async_deferred_pipelines, default on). Fresh shader cache,
  pool scene: 446 -> 224 pipeline compiles, 27 -> 0 dropped frames, worst
  frame 159 -> 97 ms.

## 1.1.9

- **Fixed repeated and wrong thumbnails in the photo album** (issue #13, all
  renderers): the album reads each thumbnail into a 16 KB buffer and passes
  its size in a variable it never resets. XamContentGetThumbnail stores the
  returned thumbnail's size there, so the next, slightly larger thumbnail
  failed as "buffer too small" and the album showed the previous photo's
  thumbnail again. The size is now reset to the real 16 KB before every
  album thumbnail read. The saved thumbnails were always correct, so all
  existing photos show correctly again.
- Photos keep their original order in the content list (save files still
  come first, so the save-overwrite fix from 1.1.8 is unchanged).

## 1.1.8

- **Fixed saves being overwritten when you have more than 62 album photos:**
  at startup the game looks for its save in one list of 64 items that also
  holds the album photos. The photos came first, so with more than 62 of
  them the save was left off the list, the game decided there was no save
  and created a new, empty one over it. The save files are now always listed
  first, then the photos newest first. Existing photos are kept.
- **Automatic save backup:** every time the launcher opens it copies
  `userdata` (saves, album photos, achievements; not the shader cache) to a
  `save-backup` folder next to the launcher, replacing the previous backup.
- **Fixed album thumbnails on Vulkan** (issue #13): every thumbnail showed
  the first photo, or came out black, and the full-resolution PNG was not
  saved. At 3x Resolution Scale Vulkan keeps its upscaled screen copies in
  one buffer of about 4.5 GB, and copies stored past the 4 GB mark could
  not be read back. The camera frame and the album thumbnail are now also
  always copied in full rather than skipped or trimmed as "unchanged".
- **No stutter when taking photos:** with Save Photos to PC on, the
  full-resolution image was untiled and cropped on the graphics thread,
  holding one frame for about 50 ms (3 dropped frames). Only a memory copy
  is left there now (about 10-15 ms in total per photo); the rest runs on
  the PNG writer thread.

## 1.1.7

- **Fixed the in-game camera:** photos taken in relax scenes were not
  saved, and opening the photo album (Precious Memories) froze the game.
  Photos now save and show correctly, with their album thumbnails, and the
  album opens. The camera's frame and the 64x64 album thumbnail are read
  back from the graphics card; nothing else is, so it costs no FPS (reading
  back every screen copy halved the frame rate at 4K and could hang the GPU
  on DX12 when leaving the camera). The album freeze came from two game
  functions the recompiler had missed and from the game's JPEG error
  handling (setjmp / longjmp) not being supported.
- **Photo Settings** (new page on the main screen):
  - **Save Photos to PC** (on by default): every photo is also saved as a
    PNG at the game's full resolution (for example 3240 x 2160 at 3x
    Resolution Scale, cropped to the photo's 3:2) in the photos folder next
    to the launcher, named by date and time. The album keeps its
    normal-size photos.
  - **Photo FXAA** (off by default): an FXAA pass on the saved PNG for
    smoother thin details (eyelashes, hair); can soften textures slightly.
  - **Supersampled Photos** (off by default): saves at two thirds of the
    render size, averaging the extra pixels (3x -> 2160 x 1440, 2x ->
    1440 x 960); needs Resolution Scale 2x or higher.
  - EXAMPLE buttons show what each option looks like. All processing runs
    while saving, not in the game.
- **Fixed the girl flipping over on the long floatie** (pool relax scene,
  and any scene where a girl lies on it): an exact 90-degree pitch made the
  game's angle conversion flip the model between two equal readings every
  few frames.
- **Graphics device loss is now logged:** if the graphics driver resets,
  the log now records the reason before the game closes, so these crashes
  can be diagnosed.
- Updates through the launcher never touch the photos folder.

## 1.1.6

- **Renderer setting with a new Vulkan renderer (experimental)** (Graphics):
  Emulated, DX12 (Native) or Vulkan (Native). Vulkan (Native) has the same
  native-renderer speed-ups as DX12 and is the base for a future Android
  version; try it if DX12 runs poorly on your GPU or driver. It presents
  without tearing and without waiting for the display, like DX12. Fixed on
  the way: 3D scenes drawn black, wrong alpha in some screen copies, and a
  crash in a copy that wraps around the EDRAM end. Swimsuit menu at 4K:
  39 -> 60 FPS in tests. The old Native Renderer toggle becomes this
  setting (on = DX12 (Native), off = Emulated).
- **Faster texture reloads after screen copies:** a texture that a copy
  writes only partly now reloads just the rows that were written (both
  renderers). Vulkan swimsuit menu GPU time at 4K: 23 -> 12 ms in tests.
- **Much lower GPU load with Vulkan (Native):** screen copies (bloom,
  depth of field, picture-in-picture, the swimsuit menu, the shadow map)
  go straight from the render target into the texture that uses them, and
  are written to the emulated memory only if something else reads that
  memory, like on the Xbox 360 where these copies were almost free. Texture
  uploads after copies use a compute shader instead of a slow image copy.
  At 4K in tests: volleyball 10.3 -> 4.6 ms of GPU time per frame,
  swimsuit menu 6.8 -> 5.7 ms on top of the gains above. DX12 (Native) has
  the partial-reload speed-up only.
- **Character Shadows** (Graphics, on by default): turn off to skip
  drawing the characters' real-time shadows (saves GPU and CPU time on
  slow machines). Scenery shadows are part of the scenery's textures and
  cost nothing, so they stay.
- **Smooth 60 FPS on any display:** the game's clock follows the display
  when its refresh rate is a multiple of the game's (60, 120, 180, 240 Hz
  and up), so every frame lands on its own refresh: no dropped frames or
  judder in camera pans. Other refresh rates and G-SYNC / FreeSync use a
  precise timer instead, automatically. Never tears.
- **Fixed lines across the screen on the water** (Marine Race and other
  water scenes, Native Renderer): native clears used a wrong stencil value.
- **Fixed the corrupted lower half of the screen in the roulette payout**
  (Native Renderer): draws without depth overwrote colour with depth data.
- **Fixed a yellow tint in some water scenes** (Vulkan): a screen copy could
  go into a smaller leftover texture and lose most of its rows.
- **FPS overlay fix:** with the overlay on, the screen was redrawn at every
  monitor refresh plus once per game frame (about 300 times a second on a
  240 Hz display), taking GPU time from the game. It is now redrawn once per
  game frame.
- **Faster swimsuit menu and repeated screen copies (Native Renderer):**
  when the game copies the same render target to the same texture again,
  only the part that changed since is copied, and only those rows of the
  texture are reloaded. Swimsuit menu GPU time: about -30% in tests at 4K.
- **Lower CPU load in the renderer:** GPU register writes are processed in
  batches, unchanged game memory is no longer re-copied to the graphics card
  every frame, and a second CPU thread records and submits most of each
  frame's GPU work (swimsuit menu: 4.1 -> 2.1 ms per frame in tests).
- The log now lists the launch settings (graphics options) at startup, and
  with MSAA Mode Off it no longer fills with "Incorrect resolve sample
  selected" warnings.
- **Native Renderer (experimental, on by default):** DX12 (Native) in the
  Renderer setting.
  The renderer now follows the game's own render passes instead of only
  emulating the Xbox 360's EDRAM: the main 3D scene is drawn once instead
  of in two halves (about half the draw calls in 3D scenes), and clears are
  done directly by the graphics card, and full-screen passes no longer copy
  render target contents they overwrite. In tests at 4K, GPU time dropped
  by about 40% at the pool and 35% in the swimsuit menu. Lower CPU and GPU
  load; see
  docs/NATIVE-RENDERER.md. If anything looks wrong, turn it off and report
  whether that fixes it.
- **MSAA Mode: Off (use FXAA)** (Graphics): draws the game without
  multisample anti-aliasing, the fastest choice for lower-end graphics
  cards; turn on Post-Process Anti-Aliasing (FXAA) to smooth edges instead.
- **Display Refresh Compatibility** (Settings, off by default): presents
  frames on a separate GPU queue (the 1.1.4a test build). Turn it on if the
  frame rate drops a lot while the game window is focused.

## 1.1.4a (experimental pre-release)

- Test build for players whose frame rate drops while the game window is
  focused (for example with G-SYNC, frame limiters, forced V-Sync or
  overlays): the renderer paints and presents on its own GPU queue, so a
  present that waits on the display can no longer stall the game.
  Runtime setting `d3d12_separate_present_queue` (on in this build).

## 1.1.4

- Pool Hopping at 60 FPS runs at the original speed: the intro and outro
  length, your partner's hops (she no longer finishes at double speed) and
  the hop timing (quick taps give short hops again) all match 30 FPS.
- Known issue: the camera pan at the start of the Pool Hopping intro can
  hitch a few times at 60 FPS; a fix is in progress.

## 1.1.3

- **Input page is experimental.**
- Keyboard controls work: the keyboard acts as a controller (together with
  a connected pad), so Enter presses Start on the title screen. Earlier
  versions did not read the keyboard in the game.
- New **Input** page in the launcher, with the controller diagram:
  - Keyboard tab: two keys for every controller input, keyboard on/off,
    Reset to Defaults.
  - Controller tab: remap player 1's buttons, triggers and stick
    directions; picking a button that is in use swaps the two. Detects
    Xbox, PlayStation, Switch and other controllers and shows their own
    button names. Reset to Defaults.
- New **Update** page in the launcher: checks GitHub for the latest
  release, then downloads it, verifies its SHA-256 checksum, extracts it and
  installs it, with a progress bar for every step. Saves, settings and game
  files are kept, and the previous version is restored if anything fails.
  It only goes online while the page is open (see docs/NETWORK.md).
- Runtime: new `pad_remap` setting for player 1's controller (keyboard
  input is not remapped).

## 1.1.2

- All network access is blocked. The game no longer opens a network port
  (UDP 1000, the original game's System Link port), so Windows Firewall no
  longer asks about doax2.exe. Winsock is never started, and every socket,
  send, receive and lookup call fails as if no network cable is connected.
  Developers can turn networking back on with `--guest_network=true`; see
  docs/NETWORK.md.
- No local communication either: debug output is only sent while a debugger
  is attached, and the diagnostic tools load debug symbols from the game
  folder only, never from a symbol server.

## 1.1.1

- **Winnings Multiplier is experimental.**
- Casino payouts now show the multiplied amount while you play:
  - blackjack win popup and table chips, including double down, split and
    insurance payouts;
  - roulette spin winnings and chips (your money is right as soon as you
    leave the table);
  - poker win counter and balance.
- Minigame payout screens show every prize and bonus multiplied, and the
  total matches the money you receive.
- Launcher: the "DOAX2 is running" message clears when the game closes.

## 1.1

- New launcher option in Settings: **Winnings Multiplier** (Normal, 10x,
  15x, 20x, 100x). Multiplies casino payouts (blackjack, poker, roulette,
  slots) and minigame prize money; bets, losses and shop prices are not
  changed.

## 1.0.0

First public release.

- Native Windows x64 port of Dead or Alive Xtreme 2 through ReXGlue static
  recompilation; Direct3D 12 renderer.
- Native 60 FPS mode with the original game speed: base game timing halved,
  minigame, animation and camera timing fixes (volleyball, Beach Flags, pose
  camera, Butt Battle, Tug of War, Niki Marina, Pool Slide), smooth 60 FPS
  Pool Slide motion.
- Menus at the original speed in 60 FPS mode: window pop in/out, held
  direction scrolling, option/image bounce.
- Licensed soundtrack playback with the in-game music volume; song title and
  artist shown once per song change; optional Continuous Music Playback
  (the song plays on across scenes and minigames; movies and the title
  screen still stop the music).
- Boot movies can be skipped with A / Start / Enter / Space; the title voice
  plays once when they are skipped.
- Launcher: 30 FPS or 60 FPS on the main page; Settings and Graphics
  Settings pages with a ? explanation popup for every option.
- Renderer fixes and performance work (A8 shadow resolve, EDRAM wrap, exact
  screen-space draw extents, batched uploads).
