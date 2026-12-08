// Room: lobby, map roll, character/loadout select, loading, match and results.
import crypto from 'node:crypto';
import { PHASE } from '../shared/protocol.js';
import { MAX_PLAYERS, TEAM_SIZE, TEAM, SELECT_TIME, SELECT_READY_TIME, RECONNECT_GRACE, TICK_RATE } from '../shared/constants.js';
import { MODES, defaultSettings, sanitizeSettings, isTeamMode } from '../shared/data/modes.js';
import { CHARACTERS, CHARACTER_IDS, sanitizeLoadout, defaultLoadout } from '../shared/data/characters.js';
import { MAP_INFO } from '../shared/maps/index.js';
import { Match } from './Match.js';
import { botName, DIFFICULTY } from './bots/BotBrain.js';
import { WEAPONS } from '../shared/data/weapons.js';

let nextBotId = 900001;
const pickRandom = (a) => a[Math.floor(Math.random() * a.length)];

const ROLL_TIME = 5.2;
const LOAD_TIMEOUT = 12;
const RESULTS_TIME = 20;

/** Applies the select-phase ready rule: when everyone is ready, jump to 3s unless already lower. */
export function readyTimer(remaining, allReady) {
  if (allReady && remaining > SELECT_READY_TIME) return SELECT_READY_TIME;
  return remaining;
}

export class Room {
  constructor(code, mgr) {
    this.code = code;
    this.mgr = mgr;
    this.members = new Map();
    this.hostId = 0;
    this.mode = 'showdown';
    this.settings = defaultSettings('showdown');
    this.phase = PHASE.LOBBY;
    this.timer = 0; // seconds left in current timed phase
    this.mapId = null;
    this.rollSeed = 0;
    this.match = null;
    this.results = null;
    this.chat = [];
    this.emptySince = 0;
    this.botDifficulty = 'normal';
    this.dirty = true;
  }

  // ------------------------------------------------------------------ bots
  humans() { return [...this.members.values()].filter((m) => !m.bot); }
  bots() { return [...this.members.values()].filter((m) => m.bot); }

  addBot(team) {
    if (this.members.size >= MAX_PLAYERS) return false;
    const teamMode = isTeamMode(this.mode, this.settings);
    if (teamMode) {
      if (team !== TEAM.A && team !== TEAM.B) team = this.smallerTeam();
      if (team === TEAM.NONE || this.teamCount(team) >= TEAM_SIZE) return false;
    } else team = TEAM.NONE;
    const id = nextBotId++;
    const name = botName(new Set([...this.members.values()].map((m) => m.name)));
    const client = { id, name, rtt: 0, room: this, bot: true, send() {} };
    this.members.set(id, {
      id, client, name, token: null, team, char: null, loadout: null, ready: false, connected: true,
      disconnectAt: 0, loaded: true, spectator: false, bot: { difficulty: this.botDifficulty, pickAt: 0 },
    });
    this.dirty = true;
    return true;
  }

  removeBot(m) {
    this.members.delete(m.id);
    if (this.match) this.match.removePlayer(m.id);
    this.dirty = true;
  }

  /** Top up empty slots (3v3 in team modes, 6 in solo modes). */
  fillBots() {
    const teamMode = isTeamMode(this.mode, this.settings);
    let added = 0;
    if (teamMode) {
      while (this.members.size < MAX_PLAYERS && (this.teamCount(TEAM.A) < TEAM_SIZE || this.teamCount(TEAM.B) < TEAM_SIZE)) {
        if (!this.addBot(this.smallerTeam())) break;
        added++;
      }
    } else {
      while (this.members.size < MAX_PLAYERS && this.addBot(TEAM.NONE)) added++;
    }
    if (added) this.system(`Added ${added} bot${added > 1 ? 's' : ''} (${this.botDifficulty})`);
  }

  /** Bots choose a character and a random legal loadout, then ready up. */
  botPick(m) {
    const free = CHARACTER_IDS.filter((c) => !this.charTaken(c, m));
    const id = pickRandom(free.length ? free : CHARACTER_IDS);
    const c = CHARACTERS[id];
    const primary = pickRandom(c.primaries), secondary = pickRandom(c.secondaries);
    m.char = id;
    m.loadout = sanitizeLoadout(id, {
      primary, secondary, gadget: pickRandom(c.gadgets),
      pSight: pickRandom(WEAPONS[primary].sights), pMuzzle: pickRandom(WEAPONS[primary].muzzles),
      sSight: pickRandom(WEAPONS[secondary].sights), sMuzzle: 'none',
    });
    m.ready = true;
    this.dirty = true;
  }

  // ------------------------------------------------------------------ membership
  canJoin() {
    const active = [...this.members.values()].filter((m) => m.connected || this.phase !== PHASE.LOBBY);
    if (active.length >= MAX_PLAYERS && !(this.phase === PHASE.LOBBY && this.bots().length)) return 'Room is full (6/6)';
    return null;
  }

  join(client) {
    if (this.members.size >= MAX_PLAYERS && this.phase === PHASE.LOBBY) {
      // make room by removing a bot, preferring the bigger team
      const bots = this.bots().sort((a, b) => this.teamCount(b.team) - this.teamCount(a.team));
      if (bots[0]) this.removeBot(bots[0]);
    }
    const teamMode = isTeamMode(this.mode, this.settings);
    const m = {
      id: client.id, client, name: client.name, token: client.token,
      team: teamMode ? this.smallerTeam() : TEAM.NONE,
      char: null, loadout: null, ready: false, connected: true, disconnectAt: 0, loaded: false,
      spectator: this.phase !== PHASE.LOBBY && this.phase !== PHASE.RESULTS,
    };
    this.members.set(client.id, m);
    client.room = this;
    if (!this.hostId || !this.members.get(this.hostId)?.connected || this.members.get(this.hostId)?.bot) this.hostId = client.id;
    client.send({ t: 'joined', code: this.code, id: client.id, token: client.token });
    this.system(`${m.name} joined`);
    this.dirty = true;
    if (this.match && m.spectator) this.match.addSpectator(m);
  }

  tryReconnect(client, token) {
    for (const m of this.members.values()) {
      if (m.token === token && !m.connected) {
        // re-key the member to the new client id
        this.members.delete(m.id);
        const oldId = m.id;
        m.client = client;
        m.connected = true;
        m.name = client.name || m.name;
        client.room = this;
        // keep old id so match references remain valid
        client.id = oldId;
        client.token = token;
        this.members.set(oldId, m);
        if (!this.members.get(this.hostId)?.connected) this.hostId = oldId;
        client.send({ t: 'joined', code: this.code, id: oldId, token, reconnect: true });
        this.system(`${m.name} reconnected`);
        this.dirty = true;
        if (this.match) this.match.onReconnect(m);
        return true;
      }
    }
    return false;
  }

  leave(client) {
    const m = this.members.get(client.id);
    client.room = null;
    if (!m) return;
    this.members.delete(client.id);
    if (this.match) this.match.removePlayer(m.id);
    this.system(`${m.name} left`);
    this.reassignHost();
    this.dirty = true;
  }

  onDisconnect(client) {
    const m = this.members.get(client.id);
    if (!m || m.client !== client) return;
    if (this.phase === PHASE.LOBBY || this.phase === PHASE.RESULTS) {
      this.leave(client);
      return;
    }
    m.connected = false;
    m.disconnectAt = Date.now();
    this.system(`${m.name} disconnected`);
    this.reassignHost();
    this.dirty = true;
  }

  onRename(client) {
    const m = this.members.get(client.id);
    if (m) { m.name = client.name; this.dirty = true; }
  }

  reassignHost() {
    const cur = this.members.get(this.hostId);
    if (cur?.connected && !cur.bot) return;
    const next = [...this.members.values()].find((m) => m.connected && !m.bot);
    this.hostId = next ? next.id : 0;
    if (next) this.system(`${next.name} is now the host`);
  }

  smallerTeam() {
    const a = this.teamCount(TEAM.A), b = this.teamCount(TEAM.B);
    if (a >= TEAM_SIZE && b >= TEAM_SIZE) return TEAM.NONE;
    return a <= b ? TEAM.A : TEAM.B;
  }

  teamCount(t) {
    let n = 0;
    for (const m of this.members.values()) if (m.team === t) n++;
    return n;
  }

  isDead() {
    const anyone = [...this.members.values()].some((m) => m.connected && !m.bot);
    if (anyone) { this.emptySince = 0; return false; }
    if (!this.emptySince) this.emptySince = Date.now();
    return Date.now() - this.emptySince > 30000;
  }

  dispose() {
    if (this.match) this.match.dispose();
    this.match = null;
  }

  // ------------------------------------------------------------------ messaging
  broadcast(msg, except = null) {
    for (const m of this.members.values()) if (m.connected && m.client !== except) m.client.send(msg);
  }

  system(text) {
    this.chat.push({ s: 1, text });
    if (this.chat.length > 30) this.chat.shift();
    this.broadcast({ t: 'chat', s: 1, text });
  }

  state() {
    return {
      t: 'room',
      code: this.code,
      host: this.hostId,
      phase: this.phase,
      mode: this.mode,
      settings: this.settings,
      botDiff: this.botDifficulty,
      mapId: this.mapId,
      rollSeed: this.rollSeed,
      timer: Math.max(0, this.timer),
      results: this.phase === PHASE.RESULTS ? this.results : null,
      players: [...this.members.values()].map((m) => ({
        id: m.id, name: m.name, team: m.team, char: m.char, ready: m.ready, connected: m.connected,
        loaded: m.loaded, spectator: m.spectator, lo: m.loadout, bot: m.bot ? 1 : 0,
      })),
    };
  }

  // ------------------------------------------------------------------ input
  onMessage(client, msg) {
    const m = this.members.get(client.id);
    if (!m) return;
    const isHost = client.id === this.hostId;
    switch (msg.t) {
      case 'chat': {
        const text = String(msg.text || '').slice(0, 140).trim();
        if (!text) return;
        const entry = { id: m.id, name: m.name, team: m.team, text };
        this.chat.push(entry);
        if (this.chat.length > 30) this.chat.shift();
        this.broadcast({ t: 'chat', ...entry });
        return;
      }
      case 'team': {
        if (this.phase !== PHASE.LOBBY) return;
        const team = Number(msg.team);
        if (![TEAM.A, TEAM.B, TEAM.NONE].includes(team)) return;
        if (team !== TEAM.NONE && this.teamCount(team) >= TEAM_SIZE && m.team !== team) return client.send({ t: 'err', msg: 'That team is full' });
        m.team = team;
        this.dirty = true;
        return;
      }
      case 'move': {
        if (!isHost || this.phase !== PHASE.LOBBY) return;
        const target = this.members.get(Number(msg.id));
        const team = Number(msg.team);
        if (!target || ![TEAM.A, TEAM.B, TEAM.NONE].includes(team)) return;
        if (team !== TEAM.NONE && this.teamCount(team) >= TEAM_SIZE && target.team !== team) return client.send({ t: 'err', msg: 'That team is full' });
        target.team = team;
        this.dirty = true;
        return;
      }
      case 'shuffle': {
        if (!isHost || this.phase !== PHASE.LOBBY) return;
        const list = [...this.members.values()].sort(() => Math.random() - 0.5);
        list.forEach((mm, i) => { mm.team = i % 2 === 0 ? TEAM.A : TEAM.B; });
        this.dirty = true;
        return;
      }
      case 'addbot': {
        if (!isHost || this.phase !== PHASE.LOBBY) return;
        if (!this.addBot(Number(msg.team))) client.send({ t: 'err', msg: 'No free slot for a bot' });
        return;
      }
      case 'fillbots':
        if (!isHost || this.phase !== PHASE.LOBBY) return;
        this.fillBots();
        return;
      case 'clearbots':
        if (!isHost || this.phase !== PHASE.LOBBY) return;
        for (const b of this.bots()) this.removeBot(b);
        return;
      case 'botdiff': {
        if (!isHost || !DIFFICULTY[msg.d]) return;
        this.botDifficulty = msg.d;
        for (const b of this.bots()) b.bot.difficulty = msg.d;
        this.dirty = true;
        return;
      }
      case 'kick': {
        if (!isHost) return;
        const target = this.members.get(Number(msg.id));
        if (!target || target.id === m.id) return;
        if (target.bot) { this.removeBot(target); return; }
        target.client.send({ t: 'kicked' });
        this.leave(target.client);
        return;
      }
      case 'host': {
        if (!isHost) return;
        const target = this.members.get(Number(msg.id));
        if (!target || !target.connected || target.bot) return;
        this.hostId = target.id;
        this.system(`${target.name} is now the host`);
        this.dirty = true;
        return;
      }
      case 'mode': {
        if (!isHost || this.phase !== PHASE.LOBBY) return;
        if (msg.mode && MODES[msg.mode] && msg.mode !== this.mode) {
          this.mode = msg.mode;
          this.settings = defaultSettings(this.mode);
        }
        if (msg.settings) {
          const seeker = Number(msg.settings.seeker) || 0;
          this.settings = { ...sanitizeSettings(this.mode, msg.settings) };
          if (this.mode === 'hideseek') this.settings.seeker = seeker;
        }
        // keep team assignments sane when switching between team / solo modes
        const teamMode = isTeamMode(this.mode, this.settings);
        for (const mm of this.members.values()) {
          if (teamMode && mm.team === TEAM.NONE) mm.team = this.smallerTeam();
        }
        this.dirty = true;
        return;
      }
      case 'start':
        if (!isHost || this.phase !== PHASE.LOBBY) return;
        this.startRoll(client);
        return;
      case 'char': {
        if (this.phase !== PHASE.SELECT) return;
        const id = String(msg.char);
        if (!CHARACTERS[id]) return;
        const holder = this.charHolder(id, m);
        if (holder?.bot) { holder.char = null; holder.ready = false; holder.bot.pickAt = 0; }
        else if (holder) return client.send({ t: 'err', msg: `${CHARACTERS[id].name} is taken by a teammate` });
        m.char = id;
        m.loadout = sanitizeLoadout(id, msg.loadout || m.loadout || {});
        m.ready = false;
        this.dirty = true;
        return;
      }
      case 'loadout': {
        if (!m.char) return;
        m.loadout = sanitizeLoadout(m.char, msg.loadout || {});
        if (this.match) this.match.onLoadoutChange(m);
        this.dirty = true;
        return;
      }
      case 'ready': {
        if (this.phase !== PHASE.SELECT || !m.char) return;
        m.ready = !!msg.ready;
        this.dirty = true;
        return;
      }
      case 'loaded':
        if (this.phase === PHASE.LOADING || this.phase === PHASE.MATCH) {
          m.loaded = true;
          this.dirty = true;
        }
        return;
      case 'lobby':
        if (!isHost || this.phase !== PHASE.RESULTS) return;
        this.toLobby();
        return;
      case 'abort':
        if (!isHost || this.phase === PHASE.LOBBY) return;
        this.system('Host ended the match');
        this.toLobby();
        return;
      default:
        if (this.match) this.match.onMessage(m, msg);
    }
  }

  charTaken(id, m) { return !!this.charHolder(id, m); }

  charHolder(id, m) {
    if (!isTeamMode(this.mode, this.settings) || this.mode === 'hideseek') return null;
    for (const o of this.members.values()) if (o !== m && o.team === m.team && o.char === id && !o.spectator) return o;
    return null;
  }

  // ------------------------------------------------------------------ phases
  startRoll(client) {
    const players = [...this.members.values()].filter((m) => m.connected);
    const minPlayers = this.mode === 'hideseek' || this.mode === 'prophunt' ? 2 : 1;
    if (players.length < minPlayers) return client?.send({ t: 'err', msg: `${MODES[this.mode].name} needs at least ${minPlayers} players` });
    const teamMode = isTeamMode(this.mode, this.settings);
    for (const m of this.members.values()) {
      m.spectator = !m.connected;
      m.ready = false;
      m.loaded = false;
      if (teamMode && m.team === TEAM.NONE) m.team = this.smallerTeam();
      if (!teamMode) m.team = TEAM.NONE;
      if (m.char && this.charTaken(m.char, m)) m.char = null;
    }
    const pool = MODES[this.mode].maps;
    this.mapId = pool[Math.floor(Math.random() * pool.length)];
    this.rollSeed = Math.floor(Math.random() * 1e9);
    this.phase = PHASE.ROLL;
    this.timer = pool.length > 1 ? ROLL_TIME : 2.2;
    this.system(`Rolling map for ${MODES[this.mode].name}...`);
    this.dirty = true;
  }

  startSelect() {
    this.phase = PHASE.SELECT;
    this.timer = SELECT_TIME;
    for (const m of this.members.values()) {
      m.ready = false;
      if (m.bot) { m.char = null; m.bot.pickAt = SELECT_TIME - (2 + Math.random() * 6); }
      if (m.char) m.loadout = sanitizeLoadout(m.char, m.loadout || {});
    }
    this.dirty = true;
  }

  finalizeSelection() {
    for (const m of this.members.values()) {
      if (m.spectator) continue;
      if (!m.char || this.charTaken(m.char, m)) {
        const free = CHARACTER_IDS.filter((c) => !this.charTaken(c, m));
        m.char = free[Math.floor(Math.random() * free.length)] || 'blitz';
      }
      m.loadout = sanitizeLoadout(m.char, m.loadout || defaultLoadout(m.char));
    }
  }

  startLoading() {
    this.finalizeSelection();
    this.phase = PHASE.LOADING;
    this.timer = LOAD_TIMEOUT;
    const participants = [...this.members.values()].filter((m) => !m.spectator);
    this.match = new Match(this, this.mode, this.settings, this.mapId, participants);
    for (const m of this.members.values()) {
      m.loaded = !!m.bot;
      if (m.connected && !m.bot) m.client.send(this.match.initMessage(m));
    }
    this.dirty = true;
  }

  startMatch() {
    this.phase = PHASE.MATCH;
    this.timer = 0;
    this.match.begin();
    this.dirty = true;
  }

  endMatch(results) {
    this.results = results;
    this.phase = PHASE.RESULTS;
    this.timer = RESULTS_TIME;
    this.broadcast({ t: 'results', results });
    if (this.match) this.match.dispose();
    this.match = null;
    this.dirty = true;
  }

  toLobby() {
    if (this.match) this.match.dispose();
    this.match = null;
    this.phase = PHASE.LOBBY;
    this.timer = 0;
    this.mapId = null;
    for (const [id, m] of this.members) {
      if (!m.connected) { this.members.delete(id); continue; }
      m.ready = false; m.loaded = !!m.bot; m.spectator = false;
    }
    this.reassignHost();
    this.dirty = true;
  }

  // ------------------------------------------------------------------ tick
  update() {
    const dt = 1 / TICK_RATE;
    // drop members whose reconnect grace expired
    for (const m of [...this.members.values()]) {
      if (!m.connected && Date.now() - m.disconnectAt > RECONNECT_GRACE * 1000) {
        this.members.delete(m.id);
        if (this.match) this.match.removePlayer(m.id);
        this.dirty = true;
      }
    }

    if (this.timer > 0) {
      const before = Math.ceil(this.timer);
      this.timer -= dt;
      if (Math.ceil(this.timer) !== before) this.dirty = this.dirty || this.phase === PHASE.SELECT;
    }

    switch (this.phase) {
      case PHASE.ROLL:
        if (this.timer <= 0) this.startSelect();
        break;
      case PHASE.SELECT: {
        const humansReady = this.humans().filter((m) => !m.spectator && m.connected).every((m) => m.ready && m.char);
        for (const b of this.bots()) {
          if (!b.char && (this.timer <= b.bot.pickAt || humansReady)) this.botPick(b);
        }
        const active = [...this.members.values()].filter((m) => !m.spectator && m.connected);
        const allReady = active.length > 0 && active.every((m) => m.ready && m.char);
        const t = readyTimer(this.timer, allReady);
        if (t !== this.timer) { this.timer = t; this.dirty = true; }
        if (this.timer <= 0) this.startLoading();
        break;
      }
      case PHASE.LOADING: {
        const waiting = [...this.members.values()].filter((m) => !m.spectator && m.connected && !m.loaded);
        if (waiting.length === 0 || this.timer <= 0) this.startMatch();
        break;
      }
      case PHASE.MATCH:
        if (this.match) {
          this.match.update();
          if (this.match.finished) this.endMatch(this.match.results());
        }
        break;
      case PHASE.RESULTS:
        if (this.timer <= 0) this.toLobby();
        break;
    }

    if (this.dirty) {
      this.dirty = false;
      this.broadcast(this.state());
    }
  }
}

export { MAP_INFO, crypto };
