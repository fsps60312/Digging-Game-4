// ============================================================================
// Day / Night Cycle & Sky State (compiled from src/render/sky_model.{hpp,cpp})
// ============================================================================
const SKY_KEYS = CPP_SKY_KEYS;
const SKY_SEA_LEVEL_OFFSET = CPP_SKY_CONSTANTS.kSeaLevelOffset;
const SKY_OCEAN_CYL_RADIUS = CPP_SKY_CONSTANTS.kOceanCylinderRadius;
const SKY_SUN_GPU_RADIUS   = CPP_SKY_CONSTANTS.kSunGpuRadius;
const SKY_SUN_ORBIT_GPU    = CPP_SKY_CONSTANTS.kSunOrbitInGpuUnits;
const SKY_EARTH_GPU        = (SKY_OCEAN_CYL_RADIUS / CPP_SKY_CONSTANTS.kSunRadiusMeters) * SKY_SUN_GPU_RADIUS;

const evalSunCylinderUnit       = cppEvalSunCylinderUnit;
const computeSunDirection       = cppComputeSunDirection;
const computeSunPosition        = cppComputeSunPositionD;
const computeVirtualSunPosition = cppComputeVirtualSunPosition;
const updateTimeOfDay           = cppUpdateTimeOfDay;
const skySurfaceFactor          = cppSkySurfaceFactor;
const applyCuteSunPreset        = cppApplyCuteSunPreset;

function createSkyState() {
  const s = {
    enabled: true, time_of_day: 15.0,
    sun_dir: [-0.5, 0.8, 0.3], sun_color: [0.96, 0.86, 0.68], sun_tint: [1.0, 0.86, 0.60],
    moon_dir: [0.0, 0.20, -1.0], moon_color: [0.0, 0.0, 0.0],
    ambient: [0.64, 0.64, 0.70], zenith: [0.18, 0.41, 0.82], horizon: [0.78, 0.82, 0.88],
    cloud_color: [1.0, 0.96, 0.89], night: 0.0, cloud_time: 0.0,
    surface_y: -24.0, slab_back_z: -2.5, ground_far_z: -36.0, seed: 42.17,
    sun_sphere: [536.0, 423.0, -1970.0, 100.0], sun_pose: [0, 0, 0, 0],
    sun_eyes: [0, 0, 0, 0], sun_face: [0.15, 0, 0, 0.15],
    sky_event_a: [0, 0, -1600, 0], sky_event_b: [0, 1, 0, 0]
  };
  updateTimeOfDay(s, 15.0);
  return s;
}
function createSkyEventController() {
  return {
    kind: 0, age: 0, duration: 0, cooldown: 10.0,
    start_pos: [0, 0, -1600], end_pos: [0, 0, -1600],
    seed: 1.0, reaction_notified: false, rng_state: 0x2468ACE1
  };
}
function triggerSkyEvent(ev, kind, surfaceY, sunX, anchorX = 0.0) {
  const rng = { v: ev.rng_state >>> 0 };
  cppTriggerSkyEvent(ev, kind, surfaceY, sunX, rng, anchorX);
  ev.rng_state = rng.v;
}
function updateSkyEvent(ev, dt, surfaceY, sunX, anchorX = 0.0) {
  const rng = { v: ev.rng_state >>> 0 }, fired = { v: false };
  cppUpdateSkyEvent(ev, dt, surfaceY, sunX, rng, fired, anchorX);
  ev.rng_state = rng.v;
  return fired.v;
}
function syncSkyEventToSky(ev, sky) {
  if (ev.kind === 0 || ev.duration <= 1e-4) {
    cppSyncSkyEventToSky(ev, sky, null);
    return [0.0, 0.0, -1600.0];
  }
  const tgt = { v: [0, 0, -1600] };
  cppSyncSkyEventToSky(ev, sky, tgt);
  return tgt.v;
}
function createCuteSunController() {
  return {
    anim_time: 0, mode: 0, mode_timer: 3.2, blink_timer: 2.8, blink_phase: 0,
    react_cooldown: 0, tilt_sign: 1, look_x: 0, look_y: 0, reacting_to_pod: false,
    has_pending: false, pending_delay: 0, pending_mode: 0, pending_duration: 2.4,
    pending_target_kind: 0, target_kind: 0, reaction_elapsed: 0, underground_time: 0,
    prev_time_of_day: -1, active_event_kind: 0, rng_state: 0x51A7F00D,
    yaw: 0, pitch: 0, roll: 0, gaze_x: 0, gaze_y: 0, blink_l: 0, blink_r: 0,
    mouth_smile: 0.15, mouth_o: 0, brow_asym: 0, blush_perk: 0.15
  };
}
function updateCuteSun(ctrl, sky, dt, podPos, podVel, excitingEvent, extra) {
  const rng = { v: ctrl.rng_state >>> 0 };
  const podP = [podPos[0], podPos[1], podPos[2] || 0.0];
  const hasCam = !!(extra && extra.camPos);
  cppUpdateCuteSun(ctrl, dt, {
    time_of_day: sky.time_of_day, surface_y: sky.surface_y,
    pod_pos: podP, pod_vel: [podVel[0], podVel[1], podVel[2] || 0.0],
    cam_pos: hasCam ? extra.camPos : podP, has_cam_pos: hasCam,
    sun_pos: cppComputeSunPositionD(sky.surface_y, sky.time_of_day),
    pod_hard_impact: (extra && extra.hardImpact) || 0.0,
    pod_digging_surface: !!excitingEvent,
    sky_event_active: !!(extra && extra.evActive),
    sky_event_kind: (extra && extra.evKind) || 0,
    sky_event_just_happened: !!(extra && extra.evJust),
    sky_event_pos: (extra && extra.evPos) || [0, 0, -1600]
  }, rng);
  ctrl.rng_state = rng.v;
  sky.sun_pose = [ctrl.yaw, ctrl.pitch, ctrl.roll, ctrl.anim_time];
  sky.sun_eyes = [ctrl.gaze_x, ctrl.gaze_y, ctrl.blink_l, ctrl.blink_r];
  sky.sun_face = [ctrl.mouth_smile, ctrl.mouth_o, ctrl.brow_asym, ctrl.blush_perk];
}
function formatTimeOfDay(hours) {
  const mins = Math.floor(((hours % 24) + 24) % 24 * 60) % (24 * 60);
  return `${String(Math.floor(mins / 60)).padStart(2, "0")}:${String(mins % 60).padStart(2, "0")}`;
}
