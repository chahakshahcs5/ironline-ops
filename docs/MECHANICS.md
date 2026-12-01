# Advanced Game Mechanics

All values below are data-driven from `assets/config/movement.json` where applicable.

## Movement

| Mechanic | Trigger | Behaviour |
|---|---|---|
| Lean | `Q` / `E` | Camera lateral offset, collision-clamped (already in `PlayerCameraRig`). |
| Slide | Sprint + `Ctrl`/`C` | Low capsule, momentum-preserving slide. |
| Slide-hop | `Space` during slide | Retains and boosts speed; chains up to `slideHopMaxChains` with diminishing returns. |
| Mantle / vault | Hold forward into a ledge `0.30–1.35 m` high | Contextual climb with forward+up impulse and headroom check. |
| Wall run | Airborne, moving forward, near a side wall | Momentum projected onto wall plane, reduced gravity, duration-limited. |
| Wall jump | `Space` while wall running | Pushes away from wall, retains forward momentum. |
| Prone | `U` | Third capsule stance, lower eye height, slower movement, `0.62x` weapon spread. |
| Sprint cancel | Fire / reload / cook grenade | Tactical sprint is cancelled automatically. |

## Combat

- **Downed state**: in team modes (except round-based S&D), lethal damage knocks a player down instead of killing them. They bleed out after 12 seconds; extra damage accelerates bleed-out.
- **Revive**: a teammate holding `F` within 2.2 m accumulates revive progress. Bots revive downed squadmates too.
- **Suppression**: incoming damage and near-misses apply a 0..1 suppression envelope that widens weapon spread up to `2.6x`, shakes the view, and makes bots crouch, break contact, and reacquire slowly.
- **Melee / finisher**: `J` strikes an enemy within 2.7 m in front. Hitting from behind deals `3.5x` damage ("TAKEDOWN"); hitting a suppressed target adds `0.75x`.
- **Accuracy modifiers** compose multiplicatively: suppression × prone × wall-run × mantle.

## Match logic

- **Overtime**: a tied team match at time expiration gets one 60-second sudden-death extension.
- **Supply drop**: at the match midpoint, two cash/supply pickups spawn near the arena centre with an on-screen banner.

## Networking

`NetActorState` replicates prone and downed via status flags bits 6 and 7. `ActorSnapshot` additionally exposes wall-running, mantling, suppression, revive progress and bleed-out time for the local HUD and remote presentation.

## Operator abilities & role synergies (`K`)

Configured per operator in `assets/config/operators.json`.

| Operator | Ability | Effect | Synergy |
|---|---|---|---|
| Vanguard | Field Medic | 8s fast-revive window + +20 HP revive heal | `1.35x` revive speed, `1.20x` suppression resist |
| Trooper | Tactical Dash | Forward momentum burst | high mobility |
| Enforcer | Shield Wall | Deploys a 130 HP ballistic shield for 6s | `1.30x` suppression resist, blast resistance |
| Hazmat | Corrosive Cloud | Deploys armor-stripping toxic hazard cloud | hazard immunity, `1.15x` suppression resist |
| Wraith | Active Cloak | Optical camouflage hidden from UAVs, sentries, & AI | marksman headshot bonus |
| Ronin | Holo-Decoy Dash | Forward dash leaving a synthetic gunfire decoy | silent crouching/prone/wall-run movement |
| Striker | Breach Charge | Directional concussive blast shattering doors, cover & shields | boosted gadget damage |

## Phase 1–6 Gameplay Systems

- **Modes (16 total in `assets/config/game_modes.json`)**: Adds **Infection**, **Extraction** (Intel Core carry + rotating Exfil zone), and **One in the Chamber** (3 lives, 1-shot lethal pistol, +1 round on kill), plus **Tactical Economy** (loss-streak credits, survivor weapon/armor carryover, 3s pre-round freeze) and **Wave Survival** archetypes (Rusher, Heavy Riot, Marksman, Wave-5 Juggernaut Boss, wave restocks).
- **Weapons & Deployable Gadgets (29 weapons in `assets/config/weapons.json`)**: Adds `sniper_crossbow` and `pistol_akimbo`, selective fire mode cycling (Auto / Burst / Semi via `.`), stationary crouch/prone **Bipod Bracing**, ground weapon drops (`,`) & `[F]` weapon swapping with preserved ammo, **Claymore Mine** (directional proximity blast), and **Motion Sensor** (periodic radar reveal pulse).
- **Dynamic Arenas & Traversal**: Breachable **Bunker Doors** (resist light <70 HP gunfire; shatter on heavy ordnance / C4 / Breach Charge) and soft **Breach Panels**, **Jump Pads**, **Ziplines** (`[F]`), **Power Switch Blackout** events (18s arena power cut dimming scene lighting and bot vision), and automatic mid-match **Weather Squalls** (Desert Sandstorm / Arctic Blizzard / Storm Squall).
- **Tactical AI & Squad Orders**: Bots spawn across 5 archetypes (`Balanced`, `Breacher`, `Support`, `Marksman`, `Medic`) with archetype weapons and operator abilities, insert spare Armor Plates in cover, deploy offensive grenades on memory targets and Smoke when screening/rescuing downed teammates, and navigate ladders and Jump Pads.
- **Competitive & Meta Progression**: Rolling 5.5s **Play of the Game (POTG)** multi-kill highlight replay button in Match Summary, timed mid-match **Field Bounties** (+$450 claim / +$250 survival), selectable **Firing Range Timed Drills** (`F6` Flick 30s, `F7` Strafe Tracking 30s, `F8` Precision 45s) with persisted personal bests, **Ranked Divisions** (`Bronze` through `Apex`), and rotating **Daily / Weekly Contracts** across offline profiles and the NestJS backend (`NetProtocol v9`).

## Controls

- `U` — toggle prone
- `J` — melee / finisher
- `K` — operator active ability
- `F` — interact (revive downed teammate, swap dropped weapon, zipline, power switch, blast door, detonate C4)
- `,` — drop equipped weapon
- `.` — cycle fire mode (`Auto` / `Burst` / `Semi`)
- `L` / `N` — toggle flashlight / thermal optics during blackouts
- `F6` / `F7` / `F8` — start Firing Range drills (`Flick 30s`, `Strafe Tracking 30s`, `Precision 45s`)
