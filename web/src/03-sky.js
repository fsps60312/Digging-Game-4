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
    ground_far_z: -90.0,
    seed: 1.37,
    sun_sphere: [707.0, 484.0, -2600.0, 0.0],
    sun_pose: [0.0, 0.0, 0.0, 0.0],
    sun_eyes: [0.0, 0.0, 0.0, 0.0],
    sun_face: [0.15, 0.0, 0.0, 0.15]
  };
  updateTimeOfDay(s, 15.0);
  return s;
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

  const sunVis = smoothStep(5.1, 5.7, hours) * (1.0 - smoothStep(18.3, 18.9, hours));
  const sx = -1000.0 * sCos;
  const sy = s.surface_y + 395.0 + (sSin >= 0.0 ? 160.0 * sSin : 620.0 * sSin);
  s.sun_sphere = [sx, sy, -2600.0, 128.0 * sunVis];

  const mh = (hours + 12.0) % 24.0;
  const tm = (mh - 6.0) / 12.0 * PI;
  s.moon_dir = v3SafeNorm([-0.55 * Math.cos(tm), 0.21 * Math.sin(tm), -0.95], [0, 0.20, -1]);
  const moonGate = smoothStep(-0.02, 0.05, s.moon_dir[1]);
  s.moon_color = [0.11 * moonGate, 0.15 * moonGate, 0.26 * moonGate];

  s.night = (hours < 12.0) ? (1.0 - smoothStep(4.9, 6.1, hours)) : smoothStep(18.2, 19.6, hours);
}

function skySurfaceFactor(s, y) {
  return smoothStep(s.surface_y - 9.0, s.surface_y + 0.5, y);
}

function skyPcg32(v) {
  const s = (Math.imul(v >>> 0, 747796405) + 2891336453) >>> 0;
  const w = Math.imul(((s >>> ((s >>> 28) + 4)) ^ s) >>> 0, 277803737) >>> 0;
  return ((w >>> 22) ^ w) >>> 0;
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
    rng_state: 0x51A7F00D,
    yaw: 0.0, pitch: 0.0, roll: 0.0,
    gaze_x: 0.0, gaze_y: 0.0, blink_l: 0.0, blink_r: 0.0,
    mouth_smile: 0.15, mouth_o: 0.0, brow_asym: 0.0, blush_perk: 0.15
  };
}

function updateCuteSun(ctrl, sky, dt, podPos, podVel, excitingEvent) {
  const nextUnit = () => {
    ctrl.rng_state = skyPcg32((ctrl.rng_state + 0x9E3779B9) >>> 0);
    return ctrl.rng_state / 4294967296.0;
  };
  const step = clamp(dt, 0.0, 0.1);
  ctrl.anim_time += step;
  ctrl.mode_timer -= step;
  ctrl.blink_timer -= step;
  ctrl.react_cooldown = Math.max(0.0, ctrl.react_cooldown - step);
  if (ctrl.blink_phase > 0.0) ctrl.blink_phase = Math.max(0.0, ctrl.blink_phase - step);

  if (ctrl.blink_timer <= 0.0) {
    ctrl.blink_phase = 0.18;
    ctrl.blink_timer = 2.6 + 2.6 * nextUnit();
  }

  const speed = Math.hypot(podVel[0], podVel[1], podVel[2] || 0);
  const excited = (podPos[1] > sky.surface_y + 11.0) || (speed > 15.0) || excitingEvent;
  if (excited && ctrl.react_cooldown <= 0.0 && ctrl.mode === 0) {
    ctrl.mode = nextUnit() < 0.60 ? 5 : 1;
    ctrl.reacting_to_pod = true;
    ctrl.tilt_sign = nextUnit() < 0.5 ? -1.0 : 1.0;
    ctrl.mode_timer = 2.0 + 1.2 * nextUnit();
    ctrl.react_cooldown = 4.5;
  }

  if (ctrl.mode_timer <= 0.0) {
    ctrl.reacting_to_pod = false;
    if (ctrl.mode !== 0) {
      ctrl.mode = 0;
      ctrl.mode_timer = 2.6 + 2.6 * nextUnit();
    } else {
      ctrl.mode = 1 + (Math.floor(nextUnit() * 5.0) % 5);
      ctrl.tilt_sign = nextUnit() < 0.5 ? -1.0 : 1.0;
      ctrl.look_x = (nextUnit() * 2.0 - 1.0) * 0.85;
      ctrl.look_y = (nextUnit() * 2.0 - 1.0) * 0.55;
      ctrl.mode_timer = 1.7 + 1.7 * nextUnit();
    }
  }

  // Calm ambient baseline (independent of pod position unless actively reacting to the pod)
  let tGx = 0.0;
  let tGy = -0.05;
  let tYaw = 0.04 * Math.sin(ctrl.anim_time * 0.35);
  let tPitch = 0.02 * Math.sin(ctrl.anim_time * 0.25);
  let tRoll = 0.04 * Math.sin(ctrl.anim_time * 0.7);
  let tBl = 0.0, tBr = 0.0, tSmile = 0.15, tMo = 0.0, tBrow = 0.0, tBlush = 0.15;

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
  }

  // Only turn face & eyes toward the pod when actively reacting to it
  if (ctrl.reacting_to_pod) {
    const sp = sky.sun_sphere;
    const baseFwd = v3SafeNorm([0.0 - sp[0], sky.surface_y + 10.0 - sp[1], 40.0 - sp[2]], [0, 0, 1]);
    const baseRight = v3SafeNorm(v3Cross([0, 1, 0], baseFwd), [1, 0, 0]);
    const baseUp = v3Cross(baseFwd, baseRight);
    const toPod = v3SafeNorm([podPos[0] - sp[0], podPos[1] - sp[1], (podPos[2] || 0) - sp[2]], baseFwd);
    const px = v3Dot(toPod, baseRight);
    const py = v3Dot(toPod, baseUp);
    const pz = Math.max(v3Dot(toPod, baseFwd), 0.1);
    tYaw   = clamp(Math.atan2(px, pz) * 3.5, -0.45, 0.45);
    tPitch = clamp(Math.atan2(py, pz) * 3.5 - 0.06, -0.35, 0.28);
    tGx    = clamp(px * 8.0, -0.85, 0.85);
    tGy    = clamp(py * 8.0 - 0.15, -0.75, 0.55);
  }

  if (ctrl.blink_phase > 0.0) {
    const u = 1.0 - (ctrl.blink_phase / 0.18);
    const bAmt = Math.sin(u * PI);
    if (tBl >= 0.0) tBl = Math.max(tBl, bAmt);
    if (tBr >= 0.0) tBr = Math.max(tBr, bAmt);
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
  const id = clamp(presetId | 0, 0, 5);
  if (id === 0)      { sky.sun_pose = [0.0, 0.0, 0.0, 0.5];       sky.sun_eyes = [0.0, -0.1, 0.0, 0.0];    sky.sun_face = [0.42, 0.0, 0.0, 0.35]; }
  else if (id === 1) { sky.sun_pose = [0.10, 0.04, 0.24, 1.2];    sky.sun_eyes = [0.35, -0.25, 0.0, 0.0];  sky.sun_face = [0.0, 0.62, 0.95, 0.50]; }
  else if (id === 2) { sky.sun_pose = [-0.06, 0.02, -0.14, 2.0];  sky.sun_eyes = [0.0, -0.05, -1.0, 0.0];  sky.sun_face = [0.90, 0.0, 0.0, 0.90]; }
  else if (id === 3) { sky.sun_pose = [0.0, 0.06, 0.06, 2.6];     sky.sun_eyes = [0.0, 0.0, -1.0, -1.0];    sky.sun_face = [1.0, 0.0, -0.35, 1.0]; }
  else if (id === 4) { sky.sun_pose = [-0.22, 0.10, 0.10, 3.1];   sky.sun_eyes = [-0.75, 0.30, 0.0, 0.0];  sky.sun_face = [0.0, 0.0, -0.55, 0.20]; }
  else               { sky.sun_pose = [0.0, 0.10, 0.06, 3.8];     sky.sun_eyes = [0.0, 0.15, 0.0, 0.0];    sky.sun_face = [0.0, 1.0, -1.0, 0.72]; }
}

function formatTimeOfDay(hours) {
  const mins = Math.floor(((hours % 24) + 24) % 24 * 60) % (24 * 60);
  const hh = String(Math.floor(mins / 60)).padStart(2, "0");
  const mm = String(mins % 60).padStart(2, "0");
  return `${hh}:${mm}`;
}
