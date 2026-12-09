# BoomGL

Playable at: https://karimamr.me

A fast multiplayer browser FPS: hero abilities, quick objective modes and crisp gunplay. Up to 3v3
rooms with invite codes. Built on **raw WebGL2** with our own engine in `client/src/gl/` (no Three.js or other
graphics library: math, scene graph, mesh generation, GLSL PBR lighting, shadow maps and post
processing are all hand-written) and an
**authoritative Node.js server**. Every model, texture, sound and piece of music is generated in code,
so there are no downloaded assets.

## Quick start

Requirements: Node 20+ (22 recommended).

```bash
npm install
npm run dev          # game server on :3000 + Vite client on http://localhost:5173
```

Open http://localhost:5173, pick a name and hit **Play** to create a room. Share the `#CODE` link, or
open a second tab and **Join** with the code.

| Script | What it does |
|---|---|
| `npm run dev` | Server (auto-restarts on `server/` and `shared/` changes) plus Vite with hot reload |
| `npm run dev:lag` | Same, with 120 ± 30 ms simulated lag to exercise prediction and lag compensation |
| `npm test` | Vitest suite: rules, room codes, movement determinism, raycasts, map reachability |
| `npm run build` | Production client build into `client/dist/` |
| `npm start` | Production server: serves `client/dist` and the WebSocket on one port (`SERVER_PORT`/`PORT`, default 3000) |
| `npm run bots -- --n=3 --mode=ffa --shoot` | Headless test clients. They create a room and start, or use `--room=CODE` to join yours. `--fill=hard` also fills the room with AI bots |
| `node server/tools/simMatch.js --mode=relic --map=dusthaven --diff=normal` | Plays a whole AI-only match in-process, faster than real time, and prints the timeline, tick cost and per-bot stats. Set `BOTDEBUG=<character id>` to trace one bot |

Deployment to a Pterodactyl VPS behind nginx on `karimamr.me`: see
[deploy/pterodactyl.md](deploy/pterodactyl.md) and [deploy/nginx-karimamr.me.conf](deploy/nginx-karimamr.me.conf).

## The game

**Match flow:** lobby (teams, host controls, mode settings) → map carousel → 40 s character + loadout
select (drops to 3 s once everyone is ready) → match → results → back to the same lobby.
If you refresh or drop mid-match, you rejoin automatically.

**AI bots:** the host can click **+ Add bot** on any open slot or **Fill empty slots** (up to 3v3, or 6 in
free-for-all modes) and set **Easy / Normal / Hard**. Bots run on the server, pick their own character and
loadout, and play every mode: they fight, extract relics, shoot targets, hide or seek, and disguise as props.
A human joining a full lobby replaces a bot. Bots navigate a walkable grid graph with A* and react to what
they can actually see or hear (smoke, cloak and walls block them; gunshots and whistles give you away).

### Modes

| Mode | Summary |
|---|---|
| **Team Showdown** | Rounds, no respawns. First to 4 rounds; at 3–3 the target becomes 5 |
| **Relic Rush** | Extract gold relics from vaults (hold E, 1.3 s). 3–5 vaults are open at once and keep reappearing; any coin left untouched for 30 s vanishes. Host-set timer (3–5 min): most relics wins, a tie goes to sudden death (next relic wins). Holding 6+ with the lead for 10 s wins early. Dead players drop their coins |
| **Free For All** | 3–7 min, most kills wins, spawns picked far from enemies |
| **Target Range** | Booths facing a giant LED wall. Pop-up targets speed up over time; gold +3, red decoys −1. The first hit wins each target |
| **Hide & Seek** | Hollow Manor. One seeker, caged during the hide phase, hunts with a one-shot pistol and a flashlight |
| **Prop Hunt** | Disguise as any map prop (F), lock rotation (R), whistle (Z). Props die in 2 hits; hunters lose 10 HP per decoy shot. Two rounds, sides swap |

Spawn protection lasts 1 s (firing cancels it). Out of combat for 7 s (no damage taken, no shots fired) your health regenerates at 20 HP/s, except in Hide & Seek and Prop Hunt.

### Maps and interactive objects

| Map | Highlights |
|---|---|
| **Dusthaven** | Desert village: grand arch gates with walkable tops, fountain plaza, columned arcade (jump pad up), domed roof shrines, battlemented city wall, roof-to-roof zipline across mid, water-tower ziplines |
| **Harborline** | Dockyard: container maze with a jump pad onto the stacks, crane catwalk → pier zipline, crane → warehouse-roof ziplines, walkable warehouse roof, fuel tanks |
| **Frostpeak** | Snow outpost: smooth ridge ramps, jump pads up the radio tower, tower → bunker-roof ziplines, radar dome on the frozen lake, silos, bunker tunnels |

- **Jump pads** (glowing rings): step on one to be launched to where its chevrons point. Bots use them too.
- **Ziplines**: press **E** under a cable to grab it, ride it the way you are looking; **Space** jumps off, **C** drops.
- **Doors**: press **E** facing a door to open/close it. They block bullets and can't be shut on someone standing in the doorway. Bots open them.
- **Explosive barrels** (red/yellow): shoot one (35 HP) to blow it up — 95 damage, 5.5 m radius, chains into other barrels and claymores. They come back 40 s later.

Curved shapes (arches, domes, columns, tanks, pitched roofs, smooth ramps) are real meshes on the client; collision stays simple boxes. The map tests fire every jump pad and ride every zipline both ways to make sure nothing blocks them.

### Characters (Q ability)

| | Ability |
|---|---|
| **Blitz** | Dash: 2 charges |
| **Warden** | Barrier: deployable energy wall, 125 HP tank |
| **Echo** | Pulse Dart: reveals enemies through walls |
| **Nova** | Mend Field: healing orb |
| **Phantom** | Cloak: refraction invisibility, broken by firing |
| **Rook** | Shock Slug: explosive round, rocket-jumpable |
| **Kite** | Grapple: hook and zip |

**Weapons:** 10 primaries (Striker, Lancer, Tempest, Viper, Hornet, Thumper, Scatter, Ranger, Longshot, Hammer),
4 secondaries (Pip, Magnum, Buzz, Snub) and the Knife. Attachments are sights (iron, red dot, holo, ACOG, scope)
and muzzles (suppressor, compensator). Gadgets are Frag Grenade, Smoke, Stun and Claymore.

**Maps:** Dusthaven, Harborline, Frostpeak, plus the special maps The Range and Hollow Manor.

### Default controls

All rebindable in Settings → Controls.

| Key | Action | Key | Action |
|---|---|---|---|
| WASD | Move | Mouse 1 / 2 | Fire / aim |
| Space | Jump | Shift | Sprint (forward, not while aiming or firing) |
| C / Ctrl | Crouch, slide while sprinting | | |
| R | Reload (props: lock rotation) | 1 / 2 / 3 / wheel | Primary / secondary / knife |
| Q | Ability | G | Gadget (hold to cook / aim) |
| E | Extract relic / doors / ziplines | F | Transform (props) / flashlight |
| Z | Whistle (props) | Tab | Scoreboard |
| Enter | Chat | Esc | Menu |

## Architecture

```
shared/   ESM code used by BOTH client and server
  constants.js protocol.js (msgpack) rng.js math.js
  data/      characters, weapons, attachments, gadgets, modes, props
  physics/   world.js (grid-accelerated AABB world + raycast), movement.js (deterministic player movement)
  sim/       player.js (weapons, abilities, gadgets per tick), hitbox.js, weapons.js
  maps/      dsl.js (box/stairs/ramp/ladder/house prefabs) + one file per map
server/   index.js (http + sirv + ws), RoomManager.js, Room.js (lobby state machine), Match.js (60 Hz sim)
  modes/     BaseMode + TeamShowdown, RelicRush, FreeForAll, TargetRange, HideSeek, PropHunt
  bots/      NavGraph.js (walkable grid + A*), BotBrain.js (perception, aim, per-mode behaviour)
  tools/     botClients.js (headless test clients), simMatch.js (accelerated AI match)
client/   Vite app
  src/engine Renderer (post FX, viewmodel pass), MapBuilder (merged meshes), textures (Canvas2D noise),
             Character/Weapon/Prop factories, Effects, GLSL shaders
  src/game   Game.js (prediction, interpolation, camera, HUD glue), Viewmodel, Input, settings
  src/audio  AudioEngine: synthesised SFX via OfflineAudioContext, HRTF panning, occlusion, music
  src/ui     Screens (menu, lobby, carousel, select, results), HUD, settings, icons
tests/    vitest
```

**Netcode**
- **Server:** authoritative 60 Hz simulation, sending 30 Hz snapshots.
- **Local player:** each client predicts its own movement with the same `shared/` code. When a snapshot
  arrives it reconciles by replaying the inputs the server hasn't acknowledged yet.
- **Remote players:** interpolated slightly in the past.
- **Hit detection:** shots are lag-compensated by rewinding hitboxes to the shooter's render tick (capped at 200 ms).
- **Spread:** seeded, so client tracers match the server's result.

**Graphics showcase (GLSL)**
- Sky
- Water
- Smoke volumes
- Phantom's refraction cloak
- Echo's x-ray outlines
- Warden's hex barrier
- Scope lens
- Laser beams and tracers
- Target pop-in and dissolve
- Spawn shimmer
- Relic glow
- Flickering lights
- Post pass (flash white-out, damage vignette, low-HP desaturate)
