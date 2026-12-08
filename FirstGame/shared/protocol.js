// Binary wire protocol (msgpack). Messages are objects with a short `t` type field.
import { Packr, FLOAT32_OPTIONS } from 'msgpackr';

const packr = new Packr({ useFloat32: FLOAT32_OPTIONS.DECIMAL_FIT, structuredClone: false, useRecords: false });

export const encode = (msg) => packr.pack(msg);
export const decode = (buf) => packr.unpack(buf instanceof ArrayBuffer ? new Uint8Array(buf) : buf);

// Room phases
export const PHASE = {
  LOBBY: 'lobby',
  ROLL: 'roll',
  SELECT: 'select',
  LOADING: 'loading',
  MATCH: 'match',
  RESULTS: 'results',
};

// player flag bits in snapshots
export const PF = {
  ALIVE: 1,
  CROUCH: 2,
  GROUND: 4,
  ADS: 8,
  PROTECT: 16,
  CLOAK: 32,
  RELOAD: 64,
  REVEALED: 128,
  PROP: 256,
  EXTRACT: 512,
  GRAPPLE: 1024,
  SLIDE: 2048,
  LIGHT: 4096,
  SPECTATE: 8192,
  COOK: 16384,
};
