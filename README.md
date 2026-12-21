# Backrooms Escape (`BackroomsEscape`)

A first-person analog/VHS survival horror game built in **Unreal Engine 5.4.4** with a **C++-first, zero-Tick architecture**.

Explore an enclosed maze of fluorescent-lit Backrooms corridors, track down four randomized wall-gouged passcodes, unlock the cages holding torn photo pieces, reconstruct the 2×2 wall-mounted Photo Frame Hub, and escape through the Exit Gate before the escalating entity catches you.

---

## Core Gameplay Loop

1. **Search for hints:** Four randomized 4-digit cage codes are assigned every run and carved into the walls as jagged, drywall-gouged markings (`AHintActor`).
2. **Unlock the cages:** Enter the matching code on each locked cage's VCR keypad (`ALockedCage` / `UKeypadWidget`) to retract the lock barrier and swing the barred door open.
3. **Carry torn photo pieces:** Retrieve each quadrant (`APhotoPieceActor`) and carry it back to the wall-mounted Photo Frame Hub (`APhotoFrameHub`). Carrying increases tension via stamina drain and hearing noise penalties.
4. **Restore the 2×2 frame:** Each placed piece snaps flush into its true corner (`TL`, `TR`, `BL`, `BR`) and updates the corresponding quadrant on the HUD's 2×2 `FRAME` indicator.
5. **Escape:** Completing all 4 quadrants unlatches the Exit Gate (`AExitGate`) with a global unlatch/open cue (`SFX_ExitGate_Open`), flips its indicator light from red to green, and opens the win trigger.

---

## Key Features

### C++-First, Zero-Tick Architecture
- All gameplay Actors, Controllers, and ActorComponents keep `bCanEverTick = false`, and all UMG widgets avoid `NativeTick`.
- Gameplay logic, interaction traces, AI brain updates, stamina, crouch interpolation, death collapse, horror events, and HUD updates run on lightweight `FTimerManager` timers that clear cleanly in `EndPlay` / `NativeDestruct`.
- Core C++ gameplay and UI live under [`Source/MyProject2/`](Source/MyProject2/).

### Escalating Entity AI & Fair Stealth
- **Authoritative direct LOS (`ABackroomsEnemyController`):** Uses a `0.08s` `ECC_Visibility` multi-point sight check so the monster cannot track the player through walls. Losing sight immediately aborts `MoveToActor` and switches to a static `InvestigateLastSeen` location.
- **Separated hearing:** Sound stimuli trigger investigation without setting line-of-sight state, fear shake, or spotted heartbeat peaks.
- **5 Threat Tiers (`UMonsterEscalationComponent`):** Unlocking cages escalates Tiers `0`–`4`, tuning movement speed, sight/hearing range, hub patrol inclusion, permanent ceiling-panel failures, and red emergency lighting.
- **Dynamic NavMesh:** Configured with runtime `Dynamic` Recast generation (`AgentRadius = 40`, `AgentHeight = 144`, `AgentMaxStepHeight = 45`) synced to `BP_Enemy` with `SetUpdateNavAgentWithOwnersCollisions(false)`.

### Horror Event Director
- `AHorrorEventDirector` schedules 7 weighted randomized anomalies with cooldown/anti-repeat protection and a mandatory fairness distance guardrail (`MinSafeDebuffDistance = 1100 cm`) that rerolls lethal debuffs if the entity is too close:
  - `GlobalLightFlicker`
  - `LocalizedZoneBlackout`
  - `PlayerSlowness`
  - `StaminaFreeze` (*Heavy Air*)
  - `SpatialAudioDecoy`
  - `PhantomSilhouette`
  - `KeypadStaticInterference`
- Shares a unified ceiling-panel light state registry on `ABackroomsGameManager` so transient flickers never restore permanently dead Tier 3 panels or overwrite Tier 4 red emergency panels.

### Movement, Stealth & 3-Lives Survival Loop
- **Stamina & Carry (`ABackroomsPlayerCharacter`, `UCarryComponent`):** Sprint (`600 cm/s`) vs. Walk (`380 cm/s`), plus carry tension tuning.
- **Crouch & Stealth Cover:** Grounded crouch (`170 cm/s`, `54 cm` capsule half-height, smooth `-38 cm` camera drop) supporting both toggle (`C`) and hold (`Left Ctrl`) with ceiling-clearance retry on uncrouch.
- **1-Hit Kill & 3 Lives:** Catching the player triggers a rigid dropped-camera floor collapse with ray-traced macro foreground carpet depth-of-field, a `4.0s` dead-tape `NO SIGNAL` blackout between lives (silently resetting position, vitals, and monster camp distance while keeping puzzle progress), and `SIGNAL LOST` at `0` lives.
- **Fear Feedback:** Procedural fear camera shake (`UBackroomsFearCameraShake`) and proximity/LOS-escalating heartbeat audio.

### 1990s VHS / VCR OSD UI & GPU Post-Process Stack
- **GPU Post-Process Chain (`Content/Assets/PostProcess/`):** Combines `M_BackroomsNoSignal_PP` / `MI_Backrooms_NoSignal_PP` (dead-tape static floor during blackouts and defeat), `MI_Backrooms_VHS_PP`, `MI_Backrooms_OldTV_PP`, and `MI_Backrooms_Glitch_PP`.
- **Programmatic C++ UMG (`BackroomsUIStyle::MakeVCRFont`):** 100% of UI text uses `/Game/UI/Fonts/F_VCROSDMono` (`VCR_OSD_MONO_1.001`) with a centralized helper:
  - **Start Menu** (`UBackroomsStartMenuWidget`): `TAPE 01` / `BACKROOMS` (`PLAY`, `SETTINGS`, `QUIT`) framed on the dedicated `StartMenuCamera` after the skippable `intro.mp4` startup movie.
  - **In-Game Camcorder HUD** (`UBackroomsInteractionHUDWidget`): 4-corner viewfinder brackets, blinking `REC`, 2×2 `FRAME X / 4` quadrant grid, `ANOMALY MM:SS` countdown, `LIVES X / 3`, `STM` bar, crosshair, interaction prompt, and transient `NO SIGNAL` / `RECONNECTING...` blackout text.
  - **Pause Menu** (`UBackroomsPauseMenuWidget`): Raw 90s VCR `II PAUSE` OSD with `SFX` and `MUSIC` 16-step tick sliders and `LOW` / `MEDIUM` / `HIGH` graphics presets persisted via `UBackroomsUserSettingsSave`.
  - **Keypad & Hint Inspect** (`UKeypadWidget`, `UHintInspectWidget`): `LOCK ACCESS` entry overlay with static interference support and carved-hint inspection.
  - **End Screens** (`UBackroomsDefeatWidget`, `UBackroomsWinWidget`): `SIGNAL LOST` over live dead-tape static and `END OF TAPE` / `TAPE RECOVERED` over the exit feed.

### Audio Routing & Mix
- Master mix `SM_BackroomsMaster` routes all remaining `/Game/Sound/` waves into dedicated `USoundClass` channels:
  - **`SC_SFX`:** Gameplay/horror SFX, heartbeat (`SFX_Heartbeat_Beat`), glitch burst (`SFX_CameraGlitch`), keypad feedback (`SFX_Keypad_AccessGranted`, `SFX_Keypad_AccessDenied`), and exit gate open (`SFX_ExitGate_Open`).
  - **`SC_Music`:** Background ambient track with dynamic ducking driven by enemy proximity and line of sight so the heartbeat cuts through cleanly.
- All three final keypad/gate SFX are 16-bit PCM, 48 kHz `.wav` assets peak-normalized to `-3.00 dBFS` (`SFX_ExitGate_Open` cropped cleanly to the mechanical unlatch and heavy door opening segment).

---

## Controls

| Action | Input |
| --- | --- |
| Move / Look | Configured in `Content/FirstPerson/Input/IMC_Default` (`IA_Move`, `IA_Look`) |
| Sprint | `IA_Sprint` (`IMC_Default`) |
| Interact | `E` / `IA_Interact` |
| Drop Carried Piece | `IA_Drop` (`IMC_Default`) |
| Crouch (Toggle / Hold) | `C` (toggle) / `Left Ctrl` (hold) |
| Pause Menu | `Esc` or `P` |
| Keypad Entry | `0`–`9` (top row or numpad), `Backspace`, `C` / `Delete` (clear), `Enter` (submit), `Esc` / Right-Click (cancel) |

---

## Project Structure

```text
.
├── Config/                      # Engine, Game (MapsToCook, Shipping, MoviePlayer), Input, Editor INIs
├── Content/
│   ├── Assets/
│   │   ├── Materials/           # Custom photo quadrant, gouged wall, frame materials
│   │   ├── PostProcess/         # GPU VHS, Old TV, Glitch, and NoSignal post-process assets
│   │   ├── Props/               # Fixed barred cage, exit gate, wall photo frame, keypad, masks
│   │   └── Textures/            # Gouged glyph atlas, normal maps, grime, photo textures
│   ├── Behaviour_AI/            # AI controller / asset directory cooked for standalone builds
│   ├── Blueprint/               # Thin BP wrappers (BP_Enemy, BP_LockedCage, BP_ExitGate, BP_PhotoFrameHub, ...)
│   ├── FirstPerson/             # Player BP wrapper & Enhanced Input assets (IMC_Default, IA_*)
│   ├── Movies/                  # Startup movie (intro.mp4 only)
│   ├── Sound/                   # Routed SFX/Music waves + Mix/ (SC_SFX, SC_Music, SM_BackroomsMaster)
│   ├── UI/                      # Thin WBP wrappers + Fonts/ (F_VCROSDMono)
│   └── Backrooms.umap           # Primary game map (GameDefaultMap & EditorStartupMap)
├── Source/MyProject2/           # All C++ gameplay, AI, horror director, audio, save, and UI classes
├── MyProject2.uproject          # UE 5.4 project descriptor (Runtime module: MyProject2)
└── .gitignore                   # Excludes Builds/, Binaries/, Intermediate/, Saved/, DerivedDataCache/
```

---

## Requirements

- **Unreal Engine 5.4.4** (`EngineAssociation: "5.4"`)
- **Windows 64-bit**
- **Visual Studio 2022** (or Build Tools) with **MSVC 14.38** toolchain and Windows 10/11 SDK

---

## Build & Package (Windows)

### Generate Project Files & Build Editor
```powershell
& "D:\Program Files\Epic Games\UE_5.4\Engine\Build\BatchFiles\Build.bat" MyProject2Editor Win64 Development -Project="$PWD\MyProject2.uproject" -WaitMutex -FromMsBuild
```

### Package Win64 Shipping Build
```powershell
& "D:\Program Files\Epic Games\UE_5.4\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun `
  -project="$PWD\MyProject2.uproject" `
  -noP4 -platform=Win64 -clientconfig=Shipping -target=MyProject2 `
  -build -cook -map=/Game/Backrooms -stage -pak -prereqs -archive `
  -archivedirectory="$PWD\Builds\Win64_Shipping"
```

- Shipping builds are configured for **Oodle Kraken** IoStore pak compression, `bCookMapsOnly=True` (`/Game/Backrooms` + explicit `+DirectoriesToAlwaysCook`), and `intro.mp4` as the sole startup movie.
- Packaged output (`Builds/Win64_Shipping/`), binaries, caches, and logs are excluded via `.gitignore`.
- Non-shipping debug console helpers in C++ are guarded behind `#if !UE_BUILD_SHIPPING`.
