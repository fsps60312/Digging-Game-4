// ============================================================================
// Day / Night Cycle & Sky State (exact port of src/render/sky_model.cpp)
// ============================================================================
const SKY_KEYS = [
  { h: 0.0,  zenith: [0.014, 0.026, 0.072], horizon: [0.048, 0.076, 0.148], sun: [0.0,  0.0,  0.0],  tint: [0.0,  0.0,  0.0],  amb: [0.20, 0.24, 0.38], cloud: [0.09, 0.12, 0.20] },
  { h: 4.6,  zenith: [0.014, 0.026, 0.072], horizon: [0.048, 0.076, 0.148], sun: [0.0,  0.0,  0.0],  tint: [0.0,  0.0,  0.0],  amb: [0.20, 0.24, 0.38], cloud: [0.09, 0.12, 0.20] },
  { h: 5.5,  zenith: [0.08,  0.10,  0.26],  horizon: [0.55,  0.36,  0.44],  sun: [0.0,  0.0,  0.0],  tint: [0.65, 0.35, 0.32], amb: [0.32, 0.30, 0.42], cloud: [0.58, 0.42, 0.48] },
  { h: 6.4,  zenith: [0.20,  0.36,  0.68],  horizon: [0.98,  0.72,  0.62],  sun: [0.80, 0.56, 0.38], tint: [1.0,  0.72, 0.50], amb: [0.50, 0.48, 0.56], cloud: [1.0,  0.84, 0.78] },
  { h: 8.5,  zenith: [0.20,  0.47,  0.86],  horizon: [0.70,  0.85,  0.97],  sun: [0.94, 0.89, 0.78], tint: [1.0,  0.92, 0.76], amb: [0.64, 0.68, 0.78], cloud: [0.98, 0.98, 1.0] },
  { h: 12.0, zenith: [0.15,  0.42,  0.88],  horizon: [0.64,  0.82,  0.98],  sun: [1.0,  0.97, 0.92], tint: [1.0,  0.96, 0.86], amb: [0.68, 0.72, 0.82], cloud: [1.0,  1.0,  1.0] },
  { h: 15.5, zenith: [0.18,  0.41,  0.82],  horizon: [0.78,  0.82,  0.88],  sun: [0.96, 0.86, 0.68], tint: [1.0,  0.86, 0.60], amb: [0.64, 0.64, 0.70], cloud: [1.0,  0.96, 0.89] },
  { h: 17.6, zenith: [0.20,  0.20,  0.48],  horizon: [1.0,   0.48,  0.20],  sun: [0.82, 0.40, 0.16], tint: [1.0,  0.50, 0.18], amb: [0.48, 0.38, 0.42], cloud: [1.0,  0.60, 0.36] },
  { h: 18.5, zenith: [0.08,  0.08,  0.25],  horizon: [0.52,  0.22,  0.28],  sun: [0.0,  0.0,  0.0],  tint: [0.45, 0.16, 0.12], amb: [0.30, 0.26, 0.38], cloud: [0.42, 0.22, 0.28] },
  { h: 19.6, zenith: [0.014, 0.026, 0.072], horizon: [0.048, 0.076, 0.148], sun: [0.0,  0.0,  0.0],  tint: [0.0,  0.0,  0.0],  amb: [0.20, 0.24, 0.38], cloud: [0.09, 0.12, 0.20] },
  { h: 24.0, zenith: [0.014, 0.026, 0.072], horizon: [0.048, 0.076, 0.148], sun: [0.0,  0.0,  0.0],  tint: [0.0,  0.0,  0.0],  amb: [0.20, 0.24, 0.38], cloud: [0.09, 0.12, 0.20] }
];

function createSkyState() {
  const s = {
    enabled: true,
    time_of_day: 15.0,
    sun_dir: [-0.5, 0.8, 0.3],
    sun_color: [0.96, 0.86, 0.68],
    sun_tint: [1.0, 0.86, 0.60],
    moon_dir: [0.0, 0.20, -1.0],
    moon_color: [0.0, 0.0, 0.0],
    ambient: [0.64, 0.64, 0.70],
    zenith: [0.18, 0.41, 0.82],
    horizon: [0.78, 0.82, 0.88],
    cloud_color: [1.0, 0.96, 0.89],
    night: 0.0,
    cloud_time: 0.0,
    surface_y: -24.0,
    slab_back_z: -2.5,
    ground_far_z: -36.0,
    seed: 42.17,
    sun_sphere: [536.0, 423.0, -1970.0, 100.0],
    sun_pose: [0.0, 0.0, 0.0, 0.0],
    sun_eyes: [0.0, 0.0, 0.0, 0.0],
    sun_face: [0.15, 0.0, 0.0, 0.15],
    sky_event_a: [0.0, 0.0, -1600.0, 0.0],
    sky_event_b: [0.0, 1.0, 0.0, 0.0]
  };
  updateTimeOfDay(s, 15.0);
  return s;
}

const SKY_SEA_LEVEL_OFFSET   = -4.0;
const SKY_OCEAN_CYL_RADIUS   = 6371000.0;
const SKY_SUN_ALTITUDE_M     = 149600000000.0;
const SKY_SUN_ORBIT_RADIUS_M = SKY_OCEAN_CYL_RADIUS + SKY_SUN_ALTITUDE_M;
const SKY_SUN_ORBIT_HALF_DEG = 14.5;
const SKY_SUN_RADIUS_M       = 7177528027.0;
const SKY_SUN_GPU_RADIUS     = 100.0;
const SKY_SUN_ORBIT_GPU      = 2084.372;
const SKY_EARTH_GPU          = (SKY_OCEAN_CYL_RADIUS / SKY_SUN_RADIUS_M) * SKY_SUN_GPU_RADIUS;

function evalSunCylinderUnit(hours) {
  hours = hours % 24.0;
  if (hours < 0.0) hours += 24.0;
  const halfAngle = SKY_SUN_ORBIT_HALF_DEG * (PI / 180.0);
  const th = (hours - 6.0) / 12.0 * PI;
  const phi = halfAngle * Math.sin(th);
  const xOverR = -halfAngle * Math.cos(th);
  return [xOverR, Math.sin(phi), -Math.cos(phi)];
}

function computeSunDirection(hours) {
  return v3SafeNorm(evalSunCylinderUnit(hours), [0.0, 0.0, -1.0]);
}

function computeSunPosition(surfaceY, hours) {
  const cyl = evalSunCylinderUnit(hours);
  const seaY = surfaceY + SKY_SEA_LEVEL_OFFSET;
  return [
    cyl[0] * SKY_SUN_ORBIT_RADIUS_M,
    (seaY - SKY_OCEAN_CYL_RADIUS) + cyl[1] * SKY_SUN_ORBIT_RADIUS_M,
    cyl[2] * SKY_SUN_ORBIT_RADIUS_M
  ];
}

function updateTimeOfDay(s, hours) {
  hours = hours % 24.0;
  if (hours < 0.0) hours += 24.0;
  s.time_of_day = hours;

  let k = 0;
  while (k + 2 < SKY_KEYS.length && hours >= SKY_KEYS[k + 1].h) k++;
  const a = SKY_KEYS[k];
  const b = SKY_KEYS[k + 1];
  const t = smoothStep(0.0, 1.0, clamp((hours - a.h) / Math.max(b.h - a.h, 1e-4), 0.0, 1.0));

  s.zenith = mix3(a.zenith, b.zenith, t);
  s.horizon = mix3(a.horizon, b.horizon, t);
  s.sun_tint = mix3(a.tint, b.tint, t);
  s.ambient = mix3(a.amb, b.amb, t);
  s.cloud_color = mix3(a.cloud, b.cloud, t);

  const th = (hours - 6.0) / 12.0 * PI;
  const sSin = Math.sin(th);
  const sCos = Math.cos(th);
  s.sun_dir = v3SafeNorm([-sCos, sSin, 0.32], [0, 1, 0]);
  const sunGate = smoothStep(-0.02, 0.08, s.sun_dir[1]);
  const sd = mix3(a.sun, b.sun, t);
  s.sun_color = [sd[0] * sunGate, sd[1] * sunGate, sd[2] * sunGate];

  // Cute 3D sun orbits concentrically at fixed 1 AU above the 6,371 km ocean cylinder (constant w=100),
  // following a symmetric 1:1 circle bent parallel on the cylinder (-14.5..+14.5 deg) for 50/50 day/night.
  const sunCyl = evalSunCylinderUnit(hours);
  s.sun_sphere = [
    sunCyl[0] * SKY_SUN_ORBIT_GPU,
    sunCyl[1] * SKY_SUN_ORBIT_GPU - SKY_EARTH_GPU,
    sunCyl[2] * SKY_SUN_ORBIT_GPU,
    SKY_SUN_GPU_RADIUS
  ];

  const mh = (hours + 12.0) % 24.0;
  const tm = (mh - 6.0) / 12.0 * PI;
  s.moon_dir = v3SafeNorm([-0.55 * Math.cos(tm), 0.21 * Math.sin(tm), -0.95], [0, 0.20, -1]);
  const moonGate = smoothStep(-0.02, 0.05, s.moon_dir[1]);
  s.moon_color = [0.11 * moonGate, 0.15 * moonGate, 0.26 * moonGate];

  s.night = (hours < 12.0) ? (1.0 - smoothStep(4.9, 6.1, hours)) : smoothStep(18.2, 19.6, hours);
}

function skySurfaceFactor(s, p) {
  if (p[2] < s.slab_back_z - 0.5) return 1.0;
  return smoothStep(s.surface_y - 9.0, s.surface_y + 0.5, p[1]);
}

function skyPcg32(v) {
  const s = (Math.imul(v >>> 0, 747796405) + 2891336453) >>> 0;
  const w = Math.imul(((s >>> ((s >>> 28) + 4)) ^ s) >>> 0, 277803737) >>> 0;
  return ((w >>> 22) ^ w) >>> 0;
}

function createSkyEventController() {
  return {
    kind: 0, age: 0.0, duration: 0.0, cooldown: 10.0,
    start_pos: [0, 0, -1600], end_pos: [0, 0, -1600],
    seed: 1.0, reaction_notified: false, rng_state: 0x2468ACE1
  };
}

function triggerSkyEvent(ev, kind, surfaceY, sunX) {
  const nextUnit = () => {
    ev.rng_state = skyPcg32((ev.rng_state + 0x9E3779B9) >>> 0);
    return ev.rng_state / 4294967296.0;
  };
  ev.kind = kind | 0;
  ev.age = 0.0;
  ev.reaction_notified = false;
  ev.seed = 1.0 + 10.0 * nextUnit();
  const side = sunX >= 0.0 ? -1.0 : 1.0;
  if (ev.kind === 1) {
    ev.duration = 6.5;
    ev.start_pos = [side * (340.0 + 140.0 * nextUnit()), surfaceY + 115.0, -1600.0];
    ev.end_pos   = [ev.start_pos[0] - side * (160.0 + 80.0 * nextUnit()), surfaceY + 520.0, -1600.0];
  } else if (ev.kind === 2) {
    ev.duration = 4.6;
    ev.end_pos   = [side * (300.0 + 120.0 * nextUnit()), surfaceY + 315.0 + 40.0 * nextUnit(), -1500.0];
    ev.start_pos = [ev.end_pos[0] + (nextUnit() * 2.0 - 1.0) * 60.0, surfaceY + 85.0, -1500.0];
  } else if (ev.kind === 3) {
    ev.duration = 2.6;
    ev.start_pos = [side * (680.0 + 140.0 * nextUnit()), surfaceY + 560.0, -1800.0];
    ev.end_pos   = [side * (110.0 + 90.0 * nextUnit()), surfaceY + 260.0, -1800.0];
  } else {
    ev.duration = 0.0;
  }
}

function updateSkyEvent(ev, dt, surfaceY, sunX) {
  const nextUnit = () => {
    ev.rng_state = skyPcg32((ev.rng_state + 0x9E3779B9) >>> 0);
    return ev.rng_state / 4294967296.0;
  };
  const step = clamp(dt, 0.0, 0.1);
  if (ev.kind === 0) {
    ev.cooldown -= step;
    if (ev.cooldown <= 0.0) {
      triggerSkyEvent(ev, 1 + (Math.floor(nextUnit() * 3.0) % 3), surfaceY, sunX);
      ev.cooldown = 16.0 + 18.0 * nextUnit();
    }
    return false;
  }
  ev.age += step;
  const u = ev.duration > 1e-4 ? ev.age / ev.duration : 1.0;
  let fired = false;
  if (!ev.reaction_notified) {
    if (ev.kind === 2) {
      if (u >= 0.35) { ev.reaction_notified = true; fired = true; }
    } else if (u >= 0.04) {
      ev.reaction_notified = true; fired = true;
    }
  }
  if (ev.age >= ev.duration) {
    ev.kind = 0; ev.age = 0.0; ev.duration = 0.0; ev.reaction_notified = false;
  }
  return fired;
}

function syncSkyEventToSky(ev, sky) {
  if (ev.kind === 0 || ev.duration <= 1e-4) {
    sky.sky_event_a = [0.0, 0.0, -1600.0, 0.0];
    sky.sky_event_b = [0.0, 1.0, 0.0, 0.0];
    return [0.0, 0.0, -1600.0];
  }
  const u = clamp(ev.age / ev.duration, 0.0, 1.0);
  const dx = ev.end_pos[0] - ev.start_pos[0];
  const dy = ev.end_pos[1] - ev.start_pos[1];
  if (ev.kind === 2) {
    sky.sky_event_a = [ev.end_pos[0], ev.end_pos[1], ev.end_pos[2], u];
    sky.sky_event_b = [dx, dy, 2.0, ev.seed];
    const au = clamp(u / 0.35, 0.0, 1.0);
    return [ev.start_pos[0] + dx * au, ev.start_pos[1] + dy * au, ev.end_pos[2]];
  }
  const head = [ev.start_pos[0] + dx * u, ev.start_pos[1] + dy * u, ev.start_pos[2] + (ev.end_pos[2] - ev.start_pos[2]) * u];
  sky.sky_event_a = [head[0], head[1], head[2], u];
  sky.sky_event_b = [dx, dy, ev.kind, ev.seed];
  return head;
}

function createCuteSunController() {
  return {
    anim_time: 0.0,
    mode: 0,
    mode_timer: 3.2,
    blink_timer: 2.8,
    blink_phase: 0.0,
    react_cooldown: 0.0,
    tilt_sign: 1.0,
    look_x: 0.0,
    look_y: 0.0,
    reacting_to_pod: false,
    has_pending: false,
    pending_delay: 0.0,
    pending_mode: 0,
    pending_duration: 2.4,
    pending_target_kind: 0,
    target_kind: 0,
    reaction_elapsed: 0.0,
    underground_time: 0.0,
    prev_time_of_day: -1.0,
    active_event_kind: 0,
    rng_state: 0x51A7F00D,
    yaw: 0.0, pitch: 0.0, roll: 0.0,
    gaze_x: 0.0, gaze_y: 0.0, blink_l: 0.0, blink_r: 0.0,
    mouth_smile: 0.15, mouth_o: 0.0, brow_asym: 0.0, blush_perk: 0.15
  };
}

function updateCuteSun(ctrl, sky, dt, podPos, podVel, excitingEvent, extra) {
  const nextUnit = () => {
    ctrl.rng_state = skyPcg32((ctrl.rng_state + 0x9E3779B9) >>> 0);
    return ctrl.rng_state / 4294967296.0;
  };
  const step = clamp(dt, 0.0, 0.1);
  ctrl.anim_time += step;
  ctrl.mode_timer -= step;
  ctrl.blink_timer -= step;
  ctrl.reaction_elapsed += step;
  ctrl.react_cooldown = Math.max(0.0, ctrl.react_cooldown - step);
  if (ctrl.blink_phase > 0.0) ctrl.blink_phase = Math.max(0.0, ctrl.blink_phase - step);

  const schedule = (mode, delay, duration, targetKind, priority) => {
    const idleOk = (ctrl.mode === 0) || (ctrl.mode === 4) || (ctrl.mode === 7);
    if (priority || (!ctrl.has_pending && idleOk)) {
      ctrl.has_pending = true;
      ctrl.pending_delay = delay;
      ctrl.pending_mode = mode;
      ctrl.pending_duration = duration;
      ctrl.pending_target_kind = targetKind;
      ctrl.tilt_sign = nextUnit() < 0.5 ? -1.0 : 1.0;
    }
  };

  if (ctrl.blink_timer <= 0.0) {
    ctrl.blink_phase = 0.18;
    ctrl.blink_timer = 2.6 + 2.6 * nextUnit();
  }

  let timeDeltaH = 0.0;
  if (ctrl.prev_time_of_day >= 0.0) {
    timeDeltaH = sky.time_of_day - ctrl.prev_time_of_day;
    if (timeDeltaH > 12.0) timeDeltaH -= 24.0;
    if (timeDeltaH < -12.0) timeDeltaH += 24.0;
  }
  ctrl.prev_time_of_day = sky.time_of_day;
  if (step > 1e-4 && Math.abs(timeDeltaH) > 1.2 * step && ctrl.react_cooldown <= 0.0) {
    schedule(5, 0.15, 1.4, 0, true);
    ctrl.react_cooldown = 1.8;
  }

  const emergedFromDeep = (ctrl.underground_time > 4.0) && (podPos[1] > sky.surface_y - 1.0);
  if (podPos[1] < sky.surface_y - 10.0) ctrl.underground_time += step;
  else if (podPos[1] > sky.surface_y - 1.0) ctrl.underground_time = 0.0;

  const hardImpact = (extra && extra.hardImpact) || 0.0;
  const evActive = !!(extra && extra.evActive);
  const evKind = (extra && extra.evKind) || 0;
  const evPos = (extra && extra.evPos) || [0, 0, -1600];
  const evJust = !!(extra && extra.evJust);

  if (evJust) {
    ctrl.active_event_kind = evKind;
    if (evKind === 1) schedule(1, 0.55, 4.6, 2, true);
    else if (evKind === 2) schedule(5, 0.40, 3.2, 2, true);
    else if (evKind === 3) schedule(5, 0.30, 2.3, 2, true);
  }
  if (ctrl.target_kind === 2 && ctrl.active_event_kind === 2 && ctrl.mode === 5 && ctrl.reaction_elapsed > 1.25) {
    ctrl.mode = 3;
  }
  if (ctrl.target_kind === 2 && ctrl.active_event_kind === 1 && ctrl.mode === 1 && ctrl.reaction_elapsed > 1.8) {
    ctrl.mode = 5;
  }

  if (hardImpact > 12.0 && podPos[1] > sky.surface_y - 4.0 && ctrl.react_cooldown <= 0.0) {
    schedule(6, 0.25, 1.9, 1, true);
    ctrl.react_cooldown = 3.0;
  } else if (emergedFromDeep) {
    schedule(nextUnit() < 0.5 ? 2 : 3, 0.45, 2.6, 1, true);
    ctrl.react_cooldown = 3.5;
  } else {
    const speed = Math.hypot(podVel[0], podVel[1], podVel[2] || 0);
    const excited = (podPos[1] > sky.surface_y + 4.5) || (speed > 6.5) || excitingEvent;
    if (excited && ctrl.react_cooldown <= 0.0 && !ctrl.has_pending && (ctrl.mode === 0 || ctrl.mode === 4)) {
      schedule(nextUnit() < 0.55 ? 5 : 1, 0.40, 2.5 + 1.0 * nextUnit(), 1, false);
      ctrl.react_cooldown = 3.5;
    }
  }

  if (ctrl.has_pending) {
    ctrl.pending_delay -= step;
    if (ctrl.pending_delay <= 0.0) {
      ctrl.has_pending = false;
      ctrl.mode = ctrl.pending_mode;
      ctrl.mode_timer = ctrl.pending_duration;
      ctrl.target_kind = ctrl.pending_target_kind;
      ctrl.reacting_to_pod = (ctrl.target_kind === 1);
      ctrl.reaction_elapsed = 0.0;
      ctrl.look_x = (nextUnit() * 2.0 - 1.0) * 0.85;
      ctrl.look_y = (nextUnit() * 2.0 - 1.0) * 0.55;
    }
  }

  const isCozy = (sky.time_of_day >= 5.6 && sky.time_of_day <= 6.5) || (sky.time_of_day >= 17.2 && sky.time_of_day <= 18.3);
  if (!ctrl.has_pending && ctrl.mode_timer <= 0.0) {
    ctrl.target_kind = 0;
    ctrl.reacting_to_pod = false;
    ctrl.active_event_kind = 0;
    if (ctrl.mode !== 0) {
      ctrl.mode = 0;
      ctrl.mode_timer = 2.6 + 2.6 * nextUnit();
    } else {
      ctrl.mode = (isCozy && nextUnit() < 0.35) ? 7 : (1 + (Math.floor(nextUnit() * 6.0) % 6));
      ctrl.tilt_sign = nextUnit() < 0.5 ? -1.0 : 1.0;
      ctrl.look_x = (nextUnit() * 2.0 - 1.0) * 0.85;
      ctrl.look_y = (nextUnit() * 2.0 - 1.0) * 0.55;
      ctrl.mode_timer = 1.7 + 1.7 * nextUnit();
    }
  }

  let tGx = 0.0, tGy = -0.05;
  let tYaw = 0.04 * Math.sin(ctrl.anim_time * 0.35);
  let tPitch = 0.02 * Math.sin(ctrl.anim_time * 0.25);
  let tRoll = 0.04 * Math.sin(ctrl.anim_time * 0.7);
  let tBl = isCozy ? 0.30 : 0.0, tBr = isCozy ? 0.30 : 0.0;
  let tSmile = 0.15, tMo = 0.0, tBrow = 0.0, tBlush = isCozy ? 0.42 : 0.15;

  if (ctrl.mode === 1) {
    tRoll = 0.24 * ctrl.tilt_sign; tYaw = 0.12 * ctrl.tilt_sign;
    tSmile = 0.0; tMo = 0.62; tBrow = 0.90 * ctrl.tilt_sign; tBlush = 0.45;
  } else if (ctrl.mode === 2) {
    tRoll = -0.14 * ctrl.tilt_sign;
    tBl = ctrl.tilt_sign > 0.0 ? -1.0 : 0.0;
    tBr = ctrl.tilt_sign > 0.0 ? 0.0 : -1.0;
    tSmile = 0.85; tBlush = 0.85;
  } else if (ctrl.mode === 3) {
    tRoll = 0.08 * Math.sin(ctrl.anim_time * 3.0); tPitch = 0.08;
    tBl = -1.0; tBr = -1.0; tSmile = 1.0; tBlush = 1.0;
  } else if (ctrl.mode === 4) {
    tGx = ctrl.look_x; tGy = ctrl.look_y;
    tYaw = ctrl.look_x * 0.26; tPitch = ctrl.look_y * 0.16;
    tRoll = 0.10 * ctrl.tilt_sign; tBrow = -0.55; tSmile = 0.0;
  } else if (ctrl.mode === 5) {
    tPitch = 0.12; tRoll = 0.08 * ctrl.tilt_sign;
    tSmile = 0.0; tMo = 1.0; tBrow = -1.0; tBlush = 0.70;
  } else if (ctrl.mode === 6) {
    tPitch = ctrl.target_kind === 1 ? -0.05 : 0.14;
    tRoll = 0.16 * ctrl.tilt_sign;
    tBl = 1.95; tBr = 1.95;
    tSmile = 0.0; tMo = 0.65; tBrow = -0.8; tBlush = 0.95;
  } else if (ctrl.mode === 7) {
    tPitch = -0.08 + 0.04 * Math.sin(ctrl.anim_time * 1.4);
    tRoll = 0.12 * Math.sin(ctrl.anim_time * 0.6);
    tBl = 0.68; tBr = 0.68;
    tSmile = 0.0; tMo = 0.80; tBrow = -0.25; tBlush = 0.55;
  }

  if (ctrl.target_kind === 1) {
    const sp = computeSunPosition(sky.surface_y, sky.time_of_day);
    const toPod = v3SafeNorm([podPos[0] - sp[0], podPos[1] - sp[1], (podPos[2] || 0) - sp[2]], [0, 0, 1]);
    tYaw   = Math.atan2(toPod[0], Math.max(toPod[2], 1e-4));
    tPitch = Math.asin(clamp(toPod[1], -0.95, 0.95));
    tGx    = clamp((tYaw - ctrl.yaw) * 2.5, -0.75, 0.75);
    tGy    = clamp((tPitch - ctrl.pitch) * 2.5, -0.65, 0.65);
  } else if (ctrl.target_kind === 2 && evActive) {
    const su = computeSunDirection(sky.time_of_day);
    const toEv = v3SafeNorm([evPos[0] - su[0] * 1600.0, (evPos[1] - sky.surface_y) - su[1] * 1600.0, 1600.0], [0, 0, 1]);
    tYaw   = clamp(Math.atan2(toEv[0], Math.max(toEv[2], 1e-4)), -0.62, 0.62);
    tPitch = clamp(Math.asin(clamp(toEv[1], -0.95, 0.95)), -0.46, 0.42);
    tGx    = clamp((tYaw - ctrl.yaw) * 2.8, -0.82, 0.82);
    tGy    = clamp((tPitch - ctrl.pitch) * 2.8, -0.65, 0.65);
  }

  if (ctrl.blink_phase > 0.0) {
    const u = 1.0 - (ctrl.blink_phase / 0.18);
    const bAmt = Math.sin(u * PI);
    if (tBl >= 0.0 && tBl < 1.0) tBl = Math.max(tBl, bAmt);
    if (tBr >= 0.0 && tBr < 1.0) tBr = Math.max(tBr, bAmt);
  }

  const kPose = 1.0 - Math.exp(-step * 5.0);
  const kEye  = 1.0 - Math.exp(-step * 18.0);
  const kFace = 1.0 - Math.exp(-step * 9.0);
  ctrl.yaw         = mixNum(ctrl.yaw, tYaw, kPose);
  ctrl.pitch       = mixNum(ctrl.pitch, tPitch, kPose);
  ctrl.roll        = mixNum(ctrl.roll, tRoll, kPose);
  ctrl.gaze_x      = mixNum(ctrl.gaze_x, tGx, kEye);
  ctrl.gaze_y      = mixNum(ctrl.gaze_y, tGy, kEye);
  ctrl.blink_l     = mixNum(ctrl.blink_l, tBl, kEye);
  ctrl.blink_r     = mixNum(ctrl.blink_r, tBr, kEye);
  ctrl.mouth_smile = mixNum(ctrl.mouth_smile, tSmile, kFace);
  ctrl.mouth_o     = mixNum(ctrl.mouth_o, tMo, kFace);
  ctrl.brow_asym   = mixNum(ctrl.brow_asym, tBrow, kFace);
  ctrl.blush_perk  = mixNum(ctrl.blush_perk, tBlush, kFace);

  sky.sun_pose = [ctrl.yaw, ctrl.pitch, ctrl.roll, ctrl.anim_time];
  sky.sun_eyes = [ctrl.gaze_x, ctrl.gaze_y, ctrl.blink_l, ctrl.blink_r];
  sky.sun_face = [ctrl.mouth_smile, ctrl.mouth_o, ctrl.brow_asym, ctrl.blush_perk];
}

function applyCuteSunPreset(sky, presetId) {
  const id = clamp(presetId | 0, 0, 7);
  if (id === 0)      { sky.sun_pose = [0.0, 0.0, 0.0, 0.5];       sky.sun_eyes = [0.0, -0.1, 0.0, 0.0];    sky.sun_face = [0.42, 0.0, 0.0, 0.35]; }
  else if (id === 1) { sky.sun_pose = [0.10, 0.04, 0.24, 1.2];    sky.sun_eyes = [0.35, -0.25, 0.0, 0.0];  sky.sun_face = [0.0, 0.62, 0.95, 0.50]; }
  else if (id === 2) { sky.sun_pose = [-0.06, 0.02, -0.14, 2.0];  sky.sun_eyes = [0.0, -0.05, -1.0, 0.0];  sky.sun_face = [0.90, 0.0, 0.0, 0.90]; }
  else if (id === 3) { sky.sun_pose = [0.0, 0.06, 0.06, 2.6];     sky.sun_eyes = [0.0, 0.0, -1.0, -1.0];    sky.sun_face = [1.0, 0.0, -0.35, 1.0]; }
  else if (id === 4) { sky.sun_pose = [-0.22, 0.10, 0.10, 3.1];   sky.sun_eyes = [-0.75, 0.30, 0.0, 0.0];  sky.sun_face = [0.0, 0.0, -0.55, 0.20]; }
  else if (id === 5) { sky.sun_pose = [0.0, 0.10, 0.06, 3.8];     sky.sun_eyes = [0.0, 0.15, 0.0, 0.0];    sky.sun_face = [0.0, 1.0, -1.0, 0.72]; }
  else if (id === 6) { sky.sun_pose = [0.0, 0.10, 0.16, 4.2];     sky.sun_eyes = [0.0, 0.0, 1.95, 1.95];    sky.sun_face = [0.0, 0.65, -0.80, 0.95]; }
  else               { sky.sun_pose = [0.0, -0.06, 0.10, 4.8];    sky.sun_eyes = [0.0, -0.15, 0.68, 0.68]; sky.sun_face = [0.0, 0.80, -0.25, 0.55]; }
}

function formatTimeOfDay(hours) {
  const mins = Math.floor(((hours % 24) + 24) % 24 * 60) % (24 * 60);
  const hh = String(Math.floor(mins / 60)).padStart(2, "0");
  const mm = String(mins % 60).padStart(2, "0");
  return `${hh}:${mm}`;
}
