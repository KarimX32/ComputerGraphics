// Global tuning constants shared by client and server.
export const GAME_NAME = 'BoomGL';
export const VERSION = '0.1.0';

export const TICK_RATE = 60;
export const DT = 1 / TICK_RATE;
export const SNAPSHOT_EVERY = 2; // 30 Hz snapshots
export const INTERP_DELAY = 0.1; // seconds remote players are rendered in the past
export const MAX_REWIND = 0.4; // lag compensation cap (s): covers the 100 ms interpolation plus ~250 ms ping
export const HISTORY_TICKS = TICK_RATE; // 1s of hitbox history

export const MAX_PLAYERS = 6;
export const TEAM_SIZE = 3;
export const ROOM_CODE_LEN = 5;
export const ROOM_CODE_CHARS = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';

export const SELECT_TIME = 40;
export const SELECT_READY_TIME = 3;
export const SPAWN_PROTECTION = 1;
// health regeneration: after REGEN_DELAY seconds without taking damage or shooting, heal REGEN_RATE hp/s
export const REGEN_DELAY = 7;
export const REGEN_RATE = 20;
export const RECONNECT_GRACE = 60;

// Physics
export const PLAYER_RADIUS = 0.3; // half width of the player box
export const PLAYER_HEIGHT = 1.8;
export const PLAYER_CROUCH_HEIGHT = 1.2;
export const EYE_HEIGHT = 1.6;
export const EYE_CROUCH_HEIGHT = 1.05;
export const WALK_SPEED = 5.6;
export const ADS_SPEED_MULT = 0.6;
export const CROUCH_SPEED_MULT = 0.5;
export const SPRINT_MULT = 1.3; // hold Shift: forward only, not while aiming, firing or crouched
export const JUMP_SPEED = 7.2; // apex ~1.23m: crates (1.1m) are climbable
export const GRAVITY = 21;
export const STEP_HEIGHT = 0.45;
export const GROUND_ACCEL = 70;
export const AIR_ACCEL = 14;
export const FRICTION = 10;
export const SLIDE_TIME = 0.65;
export const SLIDE_BOOST = 1.45;
export const SLIDE_FRICTION = 1.6;
export const LADDER_SPEED = 4.2;
export const ZIP_SPEED = 12; // m/s riding a zipline (a bit faster downhill, slower uphill)
export const ZIP_HANG = 2.05; // feet hang this far below the cable
export const ZIP_REACH = 1.35; // how close the hands must be to the cable to grab it
export const KILL_Y = -25;

// Input button bitmask
export const BTN = {
  FWD: 1 << 0,
  BACK: 1 << 1,
  LEFT: 1 << 2,
  RIGHT: 1 << 3,
  JUMP: 1 << 4,
  CROUCH: 1 << 5,
  FIRE: 1 << 6,
  ADS: 1 << 7,
  RELOAD: 1 << 8,
  ABILITY: 1 << 9,
  GADGET: 1 << 10,
  INTERACT: 1 << 11,
  TRANSFORM: 1 << 12,
  WHISTLE: 1 << 13,
  LOCKROT: 1 << 14,
  SPRINT: 1 << 15,
};

export const TEAM = { A: 0, B: 1, NONE: 2 };
export const TEAM_NAMES = ['ALPHA', 'BRAVO', 'SOLO'];
export const TEAM_COLORS = ['#22d3ee', '#fb923c', '#e5e7eb'];

// Hit zones
export const HITZONE = { HEAD: 0, BODY: 1, LEGS: 2 };
export const ZONE_MULT = [2.0, 1.0, 0.75];
