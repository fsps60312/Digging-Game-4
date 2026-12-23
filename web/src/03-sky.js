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
    seed: 1.37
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
  s.sun_dir = v3SafeNorm([-Math.cos(th), Math.sin(th), 0.32], [0, 1, 0]);
  const sunGate = smoothStep(-0.02, 0.08, s.sun_dir[1]);
  const sd = mix3(a.sun, b.sun, t);
  s.sun_color = [sd[0] * sunGate, sd[1] * sunGate, sd[2] * sunGate];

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

function formatTimeOfDay(hours) {
  const mins = Math.floor(((hours % 24) + 24) % 24 * 60) % (24 * 60);
  const hh = String(Math.floor(mins / 60)).padStart(2, "0");
  const mm = String(mins % 60).padStart(2, "0");
  return `${hh}:${mm}`;
}
