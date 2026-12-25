// ============================================================================
// Full-Perimeter 2D Collision Solvers (port of src/physics/collision2d.cpp)
// ============================================================================
function intersectCircleAabb(cx, cy, radius, bminX, bminY, bmaxX, bmaxY) {
  if (bminX >= bmaxX || bminY >= bmaxY || radius <= 0) return null;
  const qx = clamp(cx, bminX, bmaxX);
  const qy = clamp(cy, bminY, bmaxY);
  const dx = cx - qx, dy = cy - qy;
  const distSq = dx * dx + dy * dy;
  if (distSq >= radius * radius) return null;
  const clampedX = (cx < bminX || cx > bmaxX);
  const clampedY = (cy < bminY || cy > bmaxY);
  if (distSq > 1e-18) {
    const dist = Math.sqrt(distSq);
    return {
      nx: dx / dist, ny: dy / dist,
      px: qx, py: qy,
      pen: radius - dist,
      isCorner: clampedX && clampedY
    };
  }
  const dL = cx - bminX, dR = bmaxX - cx, dB = cy - bminY, dT = bmaxY - cy;
  let best = dL, nx = -1, ny = 0, px = bminX, py = cy;
  if (dR < best) { best = dR; nx = 1; ny = 0; px = bmaxX; py = cy; }
  if (dB < best) { best = dB; nx = 0; ny = -1; px = cx; py = bminY; }
  if (dT < best) { best = dT; nx = 0; ny = 1; px = cx; py = bmaxY; }
  return { nx, ny, px, py, pen: best + radius, isCorner: false };
}

function intersectRoundedTopBodyAabb(bcx, bcy, radius, theta, bminX, bminY, bmaxX, bmaxY, blockedMask) {
  if (bminX >= bmaxX || bminY >= bmaxY || radius <= 0) return null;
  const boxCX = 0.5 * (bminX + bmaxX), boxCY = 0.5 * (bminY + bmaxY);
  const boxHX = 0.5 * (bmaxX - bminX), boxHY = 0.5 * (bmaxY - bminY);
  const c = Math.cos(theta), s = Math.sin(theta);
  const ux = c, uy = s, vx = -s, vy = c;

  const bodyMaxExt = (ax, ay) => {
    const lax = ax * ux + ay * uy;
    const lay = ax * vx + ay * vy;
    return (lay >= 0) ? radius : radius * (Math.abs(lax) - lay);
  };

  const cands = [];
  const testAxis = (ax, ay, kind, blockNeg, blockPos) => {
    const cProj = bcx * ax + bcy * ay;
    const bProj = boxCX * ax + boxCY * ay;
    const rBox = Math.abs(ax) * boxHX + Math.abs(ay) * boxHY;
    const dMax = cProj + bodyMaxExt(ax, ay);
    const dMin = cProj - bodyMaxExt(-ax, -ay);
    const ovPos = (bProj + rBox) - dMin;
    const ovNeg = dMax - (bProj - rBox);
    if (ovPos <= 0 || ovNeg <= 0) return false;
    cands.push({ nx:  ax, ny:  ay, ov: ovPos, kind, blocked: blockPos });
    cands.push({ nx: -ax, ny: -ay, ov: ovNeg, kind, blocked: blockNeg });
    return true;
  };

  if (!testAxis(1, 0, 0, (blockedMask & 1) !== 0, (blockedMask & 2) !== 0)) return null;
  if (!testAxis(0, 1, 1, (blockedMask & 4) !== 0, (blockedMask & 8) !== 0)) return null;
  if (!testAxis(ux, uy, 2, false, false)) return null;
  if (!testAxis(vx, vy, 3, false, false)) return null;

  const qx = clamp(bcx, bminX, bmaxX), qy = clamp(bcy, bminY, bmaxY);
  const dx = bcx - qx, dy = bcy - qy;
  const distSq = dx * dx + dy * dy;
  const clampX = (bcx < bminX || bcx > bmaxX);
  const clampY = (bcy < bminY || bcy > bmaxY);

  if (distSq > 1e-18) {
    const invD = 1.0 / Math.sqrt(distSq);
    const ax = dx * invD, ay = dy * invD;
    let cBlocked = false;
    if (clampX) cBlocked = cBlocked || ((dx < 0) ? ((blockedMask & 1) !== 0) : ((blockedMask & 2) !== 0));
    if (clampY) cBlocked = cBlocked || ((dy < 0) ? ((blockedMask & 4) !== 0) : ((blockedMask & 8) !== 0));
    const cProj = bcx * ax + bcy * ay;
    const bProj = boxCX * ax + boxCY * ay;
    const rBox = Math.abs(ax) * boxHX + Math.abs(ay) * boxHY;
    const ovPos = (bProj + rBox) - (cProj - bodyMaxExt(-ax, -ay));
    const ovNeg = (cProj + bodyMaxExt(ax, ay)) - (bProj - rBox);
    if (ovPos <= 0 || ovNeg <= 0) return null;
    if (clampX && clampY && (-ax * vx - ay * vy) > 1e-6) {
      cands.push({ nx: ax, ny: ay, ov: ovPos, kind: 4, blocked: cBlocked });
    }
  }

  let best = null, bestEff = Infinity;
  for (let i = 0; i < cands.length; i++) {
    if (cands[i].blocked) continue;
    const eff = cands[i].kind >= 2 ? cands[i].ov + 1e-6 : cands[i].ov;
    if (eff < bestEff) { bestEff = eff; best = cands[i]; }
  }
  if (!best) {
    for (let i = 0; i < cands.length; i++) {
      if (cands[i].ov < bestEff) { bestEff = cands[i].ov; best = cands[i]; }
    }
  }

  const nx = best.nx, ny = best.ny;
  let px = qx, py = qy, isCorner = true;
  if (best.kind === 4) {
    px = qx; py = qy; isCorner = true;
  } else if (best.kind < 2) {
    isCorner = false;
    const sign = (best.kind === 0 ? nx : ny) > 0 ? 1 : -1;
    const faceCoord = sign > 0 ? (best.kind === 0 ? bmaxX : bmaxY) : (best.kind === 0 ? bminX : bminY);
    const dotDV = (-nx) * vx + (-ny) * vy;
    if (dotDV > 1e-4) {
      // Semicircular dome touching flat block ceiling/wall -> zero lever arm!
      px = bcx - nx * radius;
      py = bcy - ny * radius;
      if (best.kind === 0) { px = faceCoord; py = clamp(py, bminY, bmaxY); }
      else { py = faceCoord; px = clamp(px, bminX, bmaxX); }
    } else {
      const verts = [
        [bcx - ux * radius - vx * radius, bcy - uy * radius - vy * radius],
        [bcx + ux * radius - vx * radius, bcy + uy * radius - vy * radius],
        [bcx + ux * radius, bcy + uy * radius],
        [bcx - ux * radius, bcy - uy * radius]
      ];
      let minP = Infinity;
      for (let i = 0; i < 4; i++) {
        const pr = verts[i][0] * nx + verts[i][1] * ny;
        if (pr < minP) minP = pr;
      }
      const deep = [];
      for (let i = 0; i < 4 && deep.length < 2; i++) {
        if (verts[i][0] * nx + verts[i][1] * ny <= minP + 1e-4) deep.push(verts[i]);
      }
      if (deep.length === 2) {
        if (best.kind === 0) {
          px = faceCoord;
          py = 0.5 * (clamp(deep[0][1], bminY, bmaxY) + clamp(deep[1][1], bminY, bmaxY));
        } else {
          py = faceCoord;
          px = 0.5 * (clamp(deep[0][0], bminX, bmaxX) + clamp(deep[1][0], bminX, bmaxX));
        }
      } else {
        if (best.kind === 0) { px = faceCoord; py = clamp(deep[0][1], bminY, bmaxY); }
        else { py = faceCoord; px = clamp(deep[0][0], bminX, bmaxX); }
      }
    }
  } else {
    const bcs = [[bminX, bminY], [bmaxX, bminY], [bmaxX, bmaxY], [bminX, bmaxY]];
    let maxP = -Infinity;
    for (let i = 0; i < 4; i++) {
      const pr = bcs[i][0] * nx + bcs[i][1] * ny;
      if (pr > maxP) maxP = pr;
    }
    const deep = [];
    for (let i = 0; i < 4 && deep.length < 2; i++) {
      if (bcs[i][0] * nx + bcs[i][1] * ny >= maxP - 1e-4) deep.push(bcs[i]);
    }
    if (deep.length === 2) {
      const tdx = best.kind === 2 ? vx : ux, tdy = best.kind === 2 ? vy : uy;
      const tMin = best.kind === 2 ? -radius : -radius;
      const tMax = best.kind === 2 ? 0 : radius;
      const t0 = clamp((deep[0][0] - bcx) * tdx + (deep[0][1] - bcy) * tdy, tMin, tMax);
      const t1 = clamp((deep[1][0] - bcx) * tdx + (deep[1][1] - bcy) * tdy, tMin, tMax);
      const tMid = 0.5 * (t0 + t1);
      const nOff = 0.5 * (((deep[0][0] - bcx) * nx + (deep[0][1] - bcy) * ny) +
                          ((deep[1][0] - bcx) * nx + (deep[1][1] - bcy) * ny));
      px = bcx + tdx * tMid + nx * nOff;
      py = bcy + tdy * tMid + ny * nOff;
    } else {
      px = deep[0][0]; py = deep[0][1];
    }
  }
  return { nx, ny, px, py, pen: best.ov, isCorner };
}

// ============================================================================
// RigidBody (double-precision 4-phase adaptive integrator)
// ============================================================================
class RigidBody {
  constructor() {
    this.mass = 1.0;
    this.moment_of_inertia = 1.0;
    this.position = [0, 0, 0];
    this.prev_position = [0, 0, 0];
    this.velocity = [0, 0, 0];
    this.prev_velocity = [0, 0, 0];
    this.force = [0, 0, 0];
    this.theta = 0.0;
    this.prev_theta = 0.0;
    this.omega = 0.0;
    this.prev_omega = 0.0;
    this.alpha = 0.0;
  }
  resetForces() {
    this.force[0] = 0; this.force[1] = 0; this.force[2] = 0;
    this.alpha = 0;
  }
  getVelocityAt(rel) {
    const c = Math.cos(this.theta), s = Math.sin(this.theta);
    const rx = c * rel[0] - s * rel[1];
    const ry = s * rel[0] + c * rel[1];
    return [this.velocity[0] - ry * this.omega, this.velocity[1] + rx * this.omega, this.velocity[2]];
  }
  getMaxSafeDt(maxDt, maxDis) {
    const vLen = v3Len(this.velocity);
    const aLen = v3Len(this.force) / Math.max(this.mass, 1e-12);
    if (vLen * maxDt + 0.5 * aLen * maxDt * maxDt <= maxDis) return maxDt;
    let dt = maxDt;
    if (aLen > 1e-12) dt = (-vLen + Math.sqrt(vLen * vLen + 2.0 * aLen * maxDis)) / aLen;
    else if (vLen > 1e-12) dt = maxDis / vLen;
    return Math.min(maxDt, dt);
  }
  updateVelocity(dt) {
    this.prev_velocity[0] = this.velocity[0]; this.prev_velocity[1] = this.velocity[1]; this.prev_velocity[2] = this.velocity[2];
    this.prev_omega = this.omega;
    const invM = 1.0 / this.mass;
    this.velocity[0] += this.force[0] * invM * dt;
    this.velocity[1] += this.force[1] * invM * dt;
    this.velocity[2] += this.force[2] * invM * dt;
    this.omega += (this.alpha / this.moment_of_inertia) * dt;
  }
  updatePosition(dt) {
    this.prev_position[0] = this.position[0]; this.prev_position[1] = this.position[1]; this.prev_position[2] = this.position[2];
    this.prev_theta = this.theta;
    this.position[0] += 0.5 * (this.prev_velocity[0] + this.velocity[0]) * dt;
    this.position[1] += 0.5 * (this.prev_velocity[1] + this.velocity[1]) * dt;
    this.position[2] += 0.5 * (this.prev_velocity[2] + this.velocity[2]) * dt;
    this.theta = fmod(this.theta + 0.5 * (this.prev_omega + this.omega) * dt, TWO_PI);
  }
}

// ============================================================================
// Digging Game 2 Depth-Stratified World Generator + Chunked WorldGrid
// ============================================================================
class DiggingGame2WorldGenerator {
  constructor(seed = 0x20261223CAFEBABEn) {
    this.seed = BigInt(seed) & MASK64;
    const specs = [
      [16, 0.50, 0.00, 0.0],
      [15, 1.00, 0.20, 500.0],
      [1,  0.50, 1000000.0, 2000.0],
      [2,  0.20, 0.20, 500.0],
      [3,  0.30, 0.18, 400.0],
      [4,  0.40, 0.16, 350.0],
      [5,  0.50, 0.14, 300.0],
      [6,  0.60, 0.12, 250.0],
      [7,  0.70, 0.10, 200.0],
      [8,  0.75, 0.09, 150.0],
      [9,  0.80, 0.08, 100.0],
      [10, 0.85, 0.07, 70.0],
      [11, 0.90, 0.06, 50.0],
      [12, 0.95, 0.05, 35.0],
      [13, 1.00, 0.04, 20.0],
      [14, 1.00, 0.15, 500.0]
    ];
    const H = CONST.world_height;
    const dists = new Array(17).fill(null);
    for (let i = 0; i < specs.length; i++) {
      const [id, avgNorm, stdNorm, targetRatio] = specs[i];
      const avg = avgNorm * H;
      const sd = stdNorm * H;
      let ratio = targetRatio;
      if (sd > 0) {
        let area = 0;
        const invDen = 1.0 / (sd * Math.sqrt(TWO_PI));
        for (let k = 0; k <= H; k++) {
          const df = (k + 0.5) - avg;
          area += Math.exp(-(df * df) / (2.0 * sd * sd)) * invDen;
        }
        ratio = area > 0 ? targetRatio / area : 0;
      }
      dists[id] = { avg, sd, ratio };
    }
    this.cdfs = new Array(H);
    for (let d = 0; d < H; d++) {
      const yMid = d + 0.5;
      const row = new Float64Array(17);
      let acc = 0;
      for (let b = 1; b < 17; b++) {
        const dist = dists[b];
        let w = 0;
        if (dist) {
          if (dist.sd === 0) w = (yMid >= dist.avg - 0.5 && yMid <= dist.avg + 0.5) ? dist.ratio : 0;
          else {
            const df = yMid - dist.avg;
            w = dist.ratio * Math.exp(-(df * df) / (2.0 * dist.sd * dist.sd)) / (dist.sd * Math.sqrt(TWO_PI));
          }
        }
        acc += w;
        row[b] = acc;
      }
      this.cdfs[d] = row;
    }
  }
  sample(gx, gy) {
    const depth = CONST.surface_cell_y - gy;
    if (depth < 0) return 0;
    if (gx < CONST.world_min_x || gx > CONST.world_max_x || depth >= CONST.world_height) return 16; // Ground
    if (depth === 0) {
      for (let i = 0; i < CONST.station_xs.length; i++) {
        if (gx === CONST.station_xs[i]) return 16; // Ground foundation under station
      }
      return 1; // Soil
    }
    const coordKey = ((BigInt(gx >>> 0) << 32n) | BigInt(gy >>> 0)) & MASK64;
    const h1 = splitMix64(this.seed ^ ((coordKey * 0x9E3779B97F4A7C15n) & MASK64));
    const h2 = splitMix64(h1 ^ 0xD1B54A32D192ED03n);
    if (u64ToUnitDouble(h1) <= CONST.cave_probability) return 0;
    const row = this.cdfs[depth];
    const pick = row[16] * u64ToUnitDouble(h2);
    for (let b = 1; b < 17; b++) {
      if (row[b] >= pick) return b;
    }
    return 1;
  }
}

class WorldGrid {
  constructor(seed = 0x20261223CAFEBABEn) {
    this.anchor = [0, 0, -CONST.block_depth * 0.5];
    this.generator = new DiggingGame2WorldGenerator(seed);
    this.cells = new Map();
    this.frontMtlIds = new Int32Array(17);
    this.sideMtlIds = new Int32Array(17);
    this.soilFrontMtl = 0;
  }
  registerMaterials(mtlMgr) {
    this.soilFrontMtl = mtlMgr.register("block_soil_front", {
      ambient: [0.30, 0.30, 0.30], diffuse: [1, 1, 1], specular: [0.08, 0.08, 0.08], specular_exp: 8.0, tex_id: 0, alpha: 1.0
    });
    for (let id = 1; id < BLOCK_DEFS.length; id++) {
      const def = BLOCK_DEFS[id];
      const tileId = id - 1;
      const frontId = mtlMgr.register("block_" + def.name + "_front", {
        ambient: [0.30, 0.30, 0.30], diffuse: [1, 1, 1], specular: [0.16, 0.16, 0.16], specular_exp: 18.0, tex_id: tileId, alpha: 1.0
      });
      this.frontMtlIds[id] = frontId;
      this.sideMtlIds[id] = (id === 1) ? frontId : this.soilFrontMtl;
    }
  }
  clear(seed) {
    this.cells.clear();
    if (seed !== undefined) this.generator = new DiggingGame2WorldGenerator(seed);
  }
  _key(gx, gy) { return gx + "," + gy; }
  getCell(gx, gy) {
    const k = this._key(gx, gy);
    let c = this.cells.get(k);
    if (!c) {
      c = { type: this.generator.sample(gx, gy), dig_dir: 0, dig_progress: 0.0 };
      this.cells.set(k, c);
    }
    return c;
  }
  worldToCell(wx, wy) {
    return [
      floorDiv(wx - this.anchor[0], CONST.block_width),
      floorDiv(wy - this.anchor[1], CONST.block_height)
    ];
  }
  cellCenter(gx, gy) {
    return [
      this.anchor[0] + (gx + 0.5) * CONST.block_width,
      this.anchor[1] + (gy + 0.5) * CONST.block_height,
      0.0
    ];
  }
  isCollidable(wx, wy) {
    const [gx, gy] = this.worldToCell(wx, wy);
    const c = this.getCell(gx, gy);
    if (c.type === 0) return false;
    const dx = wx - (gx * CONST.block_width + this.anchor[0]);
    const dy = wy - (gy * CONST.block_height + this.anchor[1]);
    if (c.dig_dir === 0) return dy <= CONST.block_height * (1.0 - c.dig_progress); // Down
    if (c.dig_dir === 1) return dx <= CONST.block_width * (1.0 - c.dig_progress);  // Left
    if (c.dig_dir === 2) return dx >= CONST.block_width * c.dig_progress;          // Right
    return true;
  }
  hasBlock(gx, gy) {
    return this.getCell(gx, gy).type !== 0;
  }
  isDrillable(gx, gy) {
    const t = this.getCell(gx, gy).type;
    return t > 0 && t < BLOCK_DEFS.length && BLOCK_DEFS[t].drillable;
  }
  getBlockSolidBounds(gx, gy) {
    const c = this.getCell(gx, gy);
    if (c.type === 0) return null;
    const p = c.dig_progress;
    if (p >= 1.0 - 1e-9) return null;
    let minX = this.anchor[0] + CONST.block_width * gx;
    let minY = this.anchor[1] + CONST.block_height * gy;
    let maxX = minX + CONST.block_width;
    let maxY = minY + CONST.block_height;
    if (p > 0) {
      if (c.dig_dir === 0) maxY -= CONST.block_height * p;      // down
      else if (c.dig_dir === 1) maxX -= CONST.block_width * p;  // left
      else if (c.dig_dir === 2) minX += CONST.block_width * p;  // right
    }
    return [minX, minY, maxX, maxY];
  }
  setBlockDigState(gx, gy, dir, progress) {
    const c = this.getCell(gx, gy);
    if (c.type === 0) return false;
    c.dig_dir = dir;
    c.dig_progress = clamp(progress, 0.0, 1.0);
    return true;
  }
  destroyBlock(gx, gy) {
    const c = this.getCell(gx, gy);
    if (c.type === 0) return 0;
    const prev = c.type;
    c.type = 0;
    c.dig_progress = 0;
    return prev;
  }
  emitVisibleTriangles(dst, bounds) {
    const gx0 = floorDiv(bounds.xMin - this.anchor[0], CONST.block_width) - 1;
    const gx1 = floorDiv(bounds.xMax - this.anchor[0], CONST.block_width) + 1;
    const gy0 = floorDiv(bounds.yMin - this.anchor[1], CONST.block_height) - 1;
    const gy1 = floorDiv(bounds.yMax - this.anchor[1], CONST.block_height) + 1;
    const fw = CONST.block_width - CONST.block_gap;
    const fh = CONST.block_height - CONST.block_gap;
    const fd = CONST.block_depth;

    for (let gy = gy0; gy <= gy1; gy++) {
      for (let gx = gx0; gx <= gx1; gx++) {
        const cell = this.getCell(gx, gy);
        if (cell.type === 0 || cell.dig_progress >= 1.0 - 1e-9) continue;
        const p = cell.dig_progress;
        let sx = fw, sy = fh, ox = 0;
        if (p > 0) {
          if (cell.dig_dir === 0) sy = fh * (1.0 - p);
          else if (cell.dig_dir === 1) sx = fw * (1.0 - p);
          else if (cell.dig_dir === 2) { sx = fw * (1.0 - p); ox = fw * p; }
        }
        const bx = this.anchor[0] + CONST.block_width * gx + ox + sx * 0.5;
        const by = this.anchor[1] + CONST.block_height * gy + sy * 0.5;
        const xform = mat4Translate([bx, by, 0.0]);
        const frontMtl = this.frontMtlIds[cell.type];
        const sideMtl = this.sideMtlIds[cell.type];
        const tris = makeCubeTriangles([sx * 0.5, sy * 0.5, fd * 0.5], sideMtl);
        tris[2].material_id = frontMtl;
        tris[3].material_id = frontMtl;

        if (p > 0) {
          if (cell.dig_dir === 0) {
            for (const i of [2, 3, 4, 5, 8, 9, 10, 11]) {
              for (const u of [tris[i].uv0, tris[i].uv1, tris[i].uv2]) {
                if (u[1] === 0) u[1] = p;
              }
            }
          } else if (cell.dig_dir === 1) {
            for (const i of [0, 1, 2, 3, 6, 7]) {
              for (const u of [tris[i].uv0, tris[i].uv1, tris[i].uv2]) {
                if (u[0] === 1) u[0] = 1 - p;
              }
            }
            for (const i of [10, 11]) {
              for (const u of [tris[i].uv0, tris[i].uv1, tris[i].uv2]) {
                if (u[0] === 0) u[0] = p;
              }
            }
          } else if (cell.dig_dir === 2) {
            for (const i of [0, 1, 2, 3, 6, 7]) {
              for (const u of [tris[i].uv0, tris[i].uv1, tris[i].uv2]) {
                if (u[0] === 0) u[0] = p;
              }
            }
            for (const i of [10, 11]) {
              for (const u of [tris[i].uv0, tris[i].uv1, tris[i].uv2]) {
                if (u[0] === 1) u[0] = 1 - p;
              }
            }
          }
        }
        emitTransformedTriangles(dst, tris, xform);
      }
    }
  }
}

// ============================================================================
// Genuine 3D Gravel & Translucent 3D Fume Particle Systems
// ============================================================================
class GravelSystem {
  constructor() {
    this.items = [];
    this.mtlId = 0;
  }
  registerMaterials(mtlMgr) {
    this.mtlId = mtlMgr.register("gravel_3d", {
      ambient: [0.35, 0.20, 0.10], diffuse: [0.58, 0.34, 0.18], specular: [0.10, 0.10, 0.10], specular_exp: 8.0, tex_id: -1, alpha: 1.0
    });
  }
  clear() { this.items.length = 0; }
  spawn(pos, vel, rng) {
    if (this.items.length >= 260) return;
    const axis = v3SafeNorm([rng.nextDouble() - 0.5, rng.nextDouble() - 0.5, rng.nextDouble() - 0.5], [0, 1, 0]);
    const r = rng.range(0.16, 0.34);
    this.items.push({
      pos: [pos[0], pos[1], pos[2]],
      vel: [vel[0], vel[1], vel[2]],
      axis,
      theta: rng.range(0, TWO_PI),
      omega: rng.range(3.0, 12.0),
      half: [r, r * rng.range(0.6, 1.1), r * rng.range(0.6, 1.1)],
      age: 0,
      life: rng.range(1.5, 2.8)
    });
  }
  update(dt, bounds) {
    for (let i = this.items.length - 1; i >= 0; i--) {
      const g = this.items[i];
      g.age += dt;
      g.vel[1] -= CONST.gravity * dt;
      g.pos[0] += g.vel[0] * dt;
      g.pos[1] += g.vel[1] * dt;
      g.pos[2] += g.vel[2] * dt;
      g.theta += g.omega * dt;
      if (g.age >= g.life || g.pos[1] < bounds.yMin - 20) {
        this.items[i] = this.items[this.items.length - 1];
        this.items.pop();
      }
    }
  }
  emitTriangles(dst) {
    for (let i = 0; i < this.items.length; i++) {
      const g = this.items[i];
      const m = mat4Mul(mat4Translate(g.pos), mat4Rotate(g.axis, g.theta));
      emitTransformedTriangles(dst, makeCubeTriangles(g.half, this.mtlId), m);
    }
  }
}

class FumeSystem {
  constructor() {
    this.items = [];
    this.mtlId = 0;
    const tet = [
      [ 1,  1,  1], [ 1, -1, -1], [-1,  1, -1], [-1, -1,  1]
    ].map(p => v3Scale(v3Norm(p), 1.0));
    this.tetTris = [
      new Triangle(tet[0], tet[2], tet[1], 0),
      new Triangle(tet[0], tet[1], tet[3], 0),
      new Triangle(tet[0], tet[3], tet[2], 0),
      new Triangle(tet[1], tet[2], tet[3], 0)
    ];
  }
  registerMaterials(mtlMgr) {
    this.mtlId = mtlMgr.register("fume_3d", {
      ambient: [0.35, 0.36, 0.38], diffuse: [0.80, 0.82, 0.86], specular: [0.05, 0.05, 0.05], specular_exp: 4.0, tex_id: -1, alpha: 1.0
    });
  }
  clear() { this.items.length = 0; }
  spawn(pos, vel, sizeStart, sizeEnd, alphaStart, life, rng) {
    if (this.items.length >= 160) return;
    const axis = v3SafeNorm([rng.nextDouble() - 0.5, rng.nextDouble() - 0.5, rng.nextDouble() - 0.5], [0, 1, 0]);
    this.items.push({
      pos: [pos[0], pos[1], pos[2]],
      vel: [vel[0], vel[1], vel[2]],
      axis,
      theta: rng.range(0, TWO_PI),
      omega: rng.range(1.0, 4.0),
      sizeStart, sizeEnd, alphaStart, life, age: 0
    });
  }
  update(dt) {
    for (let i = this.items.length - 1; i >= 0; i--) {
      const f = this.items[i];
      f.age += dt;
      if (f.age >= f.life) {
        this.items[i] = this.items[this.items.length - 1];
        this.items.pop();
        continue;
      }
      f.pos[0] += f.vel[0] * dt;
      f.pos[1] += f.vel[1] * dt;
      f.pos[2] += f.vel[2] * dt;
      f.theta += f.omega * dt;
    }
  }
  emitTriangles(dst) {
    for (let i = 0; i < this.items.length; i++) {
      const f = this.items[i];
      const t = clamp(f.age / f.life, 0, 1);
      const sz = f.sizeStart + (f.sizeEnd - f.sizeStart) * t;
      const alpha = f.alphaStart * (1.0 - t);
      if (alpha <= 0.01) continue;
      const m = mat4Mul(mat4Translate(f.pos), mat4Mul(mat4Rotate(f.axis, f.theta), mat4Scale([sz, sz, sz])));
      emitTransformedTriangles(dst, this.tetTris, m, this.mtlId, alpha);
    }
  }
}

// ============================================================================
// Articulated Round-Roof 3D Pod (matching src/world/pod/)
// ============================================================================
const K_HL_X = 0.65, K_HL_Y = 0.73, K_HL_Z = 1.16, K_HL_BULB = 0.14;

function buildSpotlightConeLocal() {
  const segs = 16, R = 0.20, L = 0.42;
  const edges = [], outN = [];
  for (let i = 0; i < segs; i++) {
    const a = TWO_PI * i / segs;
    const ct = Math.cos(a), st = Math.sin(a);
    edges.push([ct * R, st * R, L]);
    outN.push(v3Norm([L * ct, L * st, -R]));
  }
  const xf = mat4Rotate([0, 1, 0], HALF_PI);
  const out = [];
  for (let i = 0; i < segs; i++) {
    const nx = (i + 1) % segs;
    const ma = TWO_PI * (i + 0.5) / segs;
    const mn = v3Norm([L * Math.cos(ma), L * Math.sin(ma), -R]);
    const inner = new Triangle(edges[i], edges[nx], [0, 0, 0], 5);
    inner.setNormals(v3Scale(outN[i], -1), v3Scale(outN[nx], -1), v3Scale(mn, -1));
    out.push(inner.transformed(xf));
    const outer = new Triangle(edges[nx], edges[i], [0, 0, 0], 4);
    outer.setNormals(outN[nx], outN[i], mn);
    out.push(outer.transformed(xf));
  }
  return out;
}

function buildPodBodyLocal(r) {
  const archSegs = 20;
  const ring = [[-r, -r], [r, -r]];
  for (let i = 0; i <= archSegs; i++) {
    const a = PI * i / archSegs;
    ring.push([r * Math.cos(a), r * Math.sin(a)]);
  }
  const sideUV = (x, y) => [(x + r) / (2 * r), (r - y) / (2 * r)];
  const uvc = sideUV(0, 0);
  const tris = [];
  for (let i = 0; i < ring.length; i++) {
    const p0 = ring[i], p1 = ring[(i + 1) % ring.length];
    const f0 = [p0[0], p0[1],  r], f1 = [p1[0], p1[1],  r];
    const b0 = [p0[0], p0[1], -r], b1 = [p1[0], p1[1], -r];
    const u0 = sideUV(p0[0], p0[1]), u1 = sideUV(p1[0], p1[1]);
    tris.push(new Triangle([0, 0,  r], f0, f1, 0, uvc, u0, u1));
    tris.push(new Triangle([0, 0, -r], b1, b0, 1, uvc, u1, u0));
    if (i >= 2 && i < 2 + archSegs) {
      const ru0 = 1.0 - (i - 2) / archSegs;
      const ru1 = 1.0 - (i - 1) / archSegs;
      const n0 = v3Norm([p0[0], p0[1], 0]);
      const n1 = v3Norm([p1[0], p1[1], 0]);
      tris.push(new Triangle(f0, b0, b1, 2, [ru0, 1], [ru0, 0], [ru1, 0]).setNormals(n0, n0, n1));
      tris.push(new Triangle(f0, b1, f1, 2, [ru0, 1], [ru1, 0], [ru1, 1]).setNormals(n0, n1, n1));
    } else {
      tris.push(new Triangle(f0, b0, b1, 3));
      tris.push(new Triangle(f0, b1, f1, 3));
    }
  }
  const cone = buildSpotlightConeLocal();
  const sx = r * K_HL_X, sy = r * K_HL_Y, sz = r * K_HL_Z;
  emitTransformedTriangles(tris, cone, mat4Translate([sx, sy, -sz]));
  emitTransformedTriangles(tris, cone, mat4Translate([sx, sy,  sz]));
  const strut = makeCubeTriangles([0.08, 0.07, 0.5 * (sz - r) + 0.04], 3);
  emitTransformedTriangles(tris, strut, mat4Translate([sx + 0.04, sy, -0.5 * (sz + r)]));
  emitTransformedTriangles(tris, strut, mat4Translate([sx + 0.04, sy,  0.5 * (sz + r)]));
  // Exhaust pipe on rear-upper arch shoulder
  const exSegs = 12, exR = 0.13, exL = 0.24;
  const exXf = mat4Mul(mat4Translate([-r * 0.64, r * 0.56, 0]), mat4Rotate([0, 0, 1], 48 * DEG_TO_RAD));
  for (let i = 0; i < exSegs; i++) {
    const a0 = TWO_PI * i / exSegs, a1 = TWO_PI * (i + 1) / exSegs;
    const n0 = [Math.cos(a0), 0, Math.sin(a0)], n1 = [Math.cos(a1), 0, Math.sin(a1)];
    const b0 = [n0[0] * exR, 0, n0[2] * exR], b1 = [n1[0] * exR, 0, n1[2] * exR];
    const t0 = [n0[0] * exR, exL, n0[2] * exR], t1 = [n1[0] * exR, exL, n1[2] * exR];
    tris.push(new Triangle(b0, t0, t1, 3).setNormals(n0, n0, n1).transformed(exXf));
    tris.push(new Triangle(b0, t1, b1, 3).setNormals(n0, n1, n1).transformed(exXf));
  }
  return tris;
}

function buildTrackGearLocalTris(radius) {
  const segs = 10, pts = [];
  for (let i = 0; i < segs; i++) {
    const a = TWO_PI * i / segs;
    pts.push([radius * Math.cos(a), radius * Math.sin(a), 0]);
  }
  const gtris = [];
  for (let i = 2; i < segs; i++) {
    if (i === 5) continue; // notch so gear rotation is clearly visible (matches CSRT)
    gtris.push(new Triangle(pts[0], pts[i - 1], pts[i], 0));
    gtris.push(new Triangle(pts[i], pts[i - 1], pts[0], 0));
  }
  return gtris;
}

class PodTrack {
  constructor(offset, initialPose) {
    const kHeight = 1.0, kLengthUp = 4.0, kLengthDown = 2.5;
    const specs = [
      { rel: [offset[0] - kLengthUp / 2.0,                         offset[1] - kHeight / 2.0 + 0.4, offset[2]], r: 0.4, h:  7.0, m: 0.020 },
      { rel: [offset[0] + (kLengthDown * 1 - kLengthUp * 3) / 8.0, offset[1] - kHeight / 2.0 + 0.2, offset[2]], r: 0.2, h: 10.0, m: 0.025 },
      { rel: [offset[0] + (kLengthDown * 2 - kLengthUp * 2) / 8.0, offset[1] - kHeight / 2.0 + 0.2, offset[2]], r: 0.2, h: 10.0, m: 0.030 },
      { rel: [offset[0] + (kLengthDown * 3 - kLengthUp * 1) / 8.0, offset[1] - kHeight / 2.0 + 0.2, offset[2]], r: 0.2, h: 20.0, m: 0.030 },
      { rel: [offset[0] + kLengthDown / 2.0,                       offset[1] - kHeight / 2.0 + 0.5, offset[2]], r: 0.5, h: 15.0, m: 0.045 },
      { rel: [offset[0] + kLengthUp / 2.0,                         offset[1] + kHeight / 2.0,       offset[2]], r: 0.2, h: 10.0, m: 0.010 },
      { rel: [offset[0] - kLengthUp / 10.0,                        offset[1] + kHeight / 2.0,       offset[2]], r: 0.3, h: 10.0, m: 0.010 }
    ];
    this.gears = specs.map(sp => {
      const rb = new RigidBody();
      rb.mass = sp.m;
      const g = {
        rel: sp.rel, r: sp.r, h: sp.h, mass: sp.m, rb,
        preMatrixY: new Float64Array(initialPose.matY),
        onGroundCountdown: 0.0,
        backToTrackDv: 0.0,
        collidedCell: null,
        localTris: buildTrackGearLocalTris(sp.r)
      };
      rb.position = this.getGearDefaultPos(g, initialPose);
      rb.prev_position = [...rb.position];
      return g;
    });
    this.groundGearIndices = [3, 4];
    this.frontGearIndex = 5;
    this.trackCycleSpeed = 0.0;
    this.trackCyclePosition = 0.0;
    const initLen = PodTrack.computeChainLength(this.gears, initialPose.matY);
    this.toothCount = Math.max(1, Math.floor(initLen / 0.3));
    this.toothTris = makeCubeTriangles([0.1, 0.1, 0.1], 0);
  }

  getGearDefaultPos(g, pose) {
    const m = mat4Mul(pose.matT, mat4Mul(pose.matZ, pose.matY));
    return mat4MulPoint(m, g.rel);
  }

  getGearReactForce(g, pose) {
    const defPos = this.getGearDefaultPos(g, pose);
    const onPodVel = pose.rb.getVelocityAt(mat4MulDir(pose.matY, g.rel));
    const ex = g.h * (g.rb.position[0] - defPos[0]);
    const ey = g.h * (g.rb.position[1] - defPos[1]);
    const ez = g.h * (g.rb.position[2] - defPos[2]);
    return [
      ex - 0.5 * (onPodVel[0] - g.rb.velocity[0]),
      ey - 0.5 * (onPodVel[1] - g.rb.velocity[1]),
      ez - 0.5 * (onPodVel[2] - g.rb.velocity[2])
    ];
  }

  resetToPose(pose, initialVel) {
    this.trackCycleSpeed = 0.0;
    this.trackCyclePosition = 0.0;
    for (const g of this.gears) {
      g.rb.resetForces();
      g.rb.position = this.getGearDefaultPos(g, pose);
      g.rb.prev_position = [...g.rb.position];
      g.rb.velocity = [initialVel[0], initialVel[1], initialVel[2]];
      g.rb.prev_velocity = [...g.rb.velocity];
      g.rb.theta = 0.0; g.rb.prev_theta = 0.0;
      g.rb.omega = 0.0; g.rb.prev_omega = 0.0;
      g.preMatrixY = new Float64Array(pose.matY);
      g.onGroundCountdown = 0.0;
      g.backToTrackDv = 0.0;
      g.collidedCell = null;
    }
  }

  resetForces() {
    for (const g of this.gears) {
      g.rb.resetForces();
      g.backToTrackDv = 0.0;
    }
  }

  computeForces(pose) {
    for (const g of this.gears) {
      const f = this.getGearReactForce(g, pose);
      if (f[0] * f[0] + f[1] * f[1] > 1e-9) {
        const defPos = this.getGearDefaultPos(g, pose);
        const ax = defPos[0] - pose.rb.position[0];
        const ay = defPos[1] - pose.rb.position[1];
        pose.rb.alpha += ax * f[1] - ay * f[0];
      }
      pose.rb.force[0] += f[0]; pose.rb.force[1] += f[1]; pose.rb.force[2] += f[2];
      g.rb.force[0] -= f[0]; g.rb.force[1] -= f[1] + g.rb.mass * CONST.gravity; g.rb.force[2] -= f[2];
    }
  }

  getMaxSafeDt(maxDt) {
    let dt = maxDt;
    for (const g of this.gears) {
      dt = Math.min(dt, g.rb.getMaxSafeDt(Math.min(dt, 1e-3), g.r / 5.0));
    }
    return dt;
  }

  isAnyGearOnGround() {
    for (const g of this.gears) if (g.onGroundCountdown > 0.0) return true;
    return false;
  }

  isOnGround() {
    for (const idx of this.groundGearIndices) {
      if (this.gears[idx].onGroundCountdown <= 0.0) return false;
    }
    return true;
  }

  getTotalReactForce(pose) {
    const sum = [0, 0, 0];
    for (const g of this.gears) {
      const f = this.getGearReactForce(g, pose);
      sum[0] += f[0]; sum[1] += f[1]; sum[2] += f[2];
    }
    return sum;
  }

  collideFrontCell() {
    return this.gears[this.frontGearIndex].collidedCell;
  }

  updateVelocity(dt, input, stats) {
    const decel = ((input.left && input.right) || (input.brake && !input.thrust))
      ? stats.track_brake_decel : stats.track_coast_decel;
    const drive = this.isAnyGearOnGround() && (input.left !== input.right);
    if (!drive && Math.abs(this.trackCycleSpeed) <= decel * dt) {
      this.trackCycleSpeed = 0.0;
    } else {
      let accel = (this.trackCycleSpeed > 0.0) ? -decel : decel;
      if (drive) accel += stats.track_drive_accel;
      this.trackCycleSpeed += accel * dt;
    }
    for (const g of this.gears) g.rb.updateVelocity(dt);
  }

  resolveGearCollisions(g, pose, grid) {
    if (grid.isCollidable(g.rb.position[0], g.rb.position[1])) return;
    const kBounce = 0.1, kFriction = 0.5;
    const invY = mat4InverseRigid(pose.matY);
    const [c0x, c0y] = grid.worldToCell(g.rb.position[0] - g.r, g.rb.position[1] - g.r);
    const [c1x, c1y] = grid.worldToCell(g.rb.position[0] + g.r, g.rb.position[1] + g.r);
    let bestFrontNx = -1.0, hadContact = false;

    const applyContact = (cx, cy, c) => {
      let nx = c.nx, ny = c.ny;
      if (c.isCorner) {
        let nb;
        if (nx < -1e-6 && (nb = grid.getBlockSolidBounds(cx - 1, cy)) && c.py >= nb[1] - 1e-6 && c.py <= nb[3] + 1e-6) nx = 0;
        else if (nx > 1e-6 && (nb = grid.getBlockSolidBounds(cx + 1, cy)) && c.py >= nb[1] - 1e-6 && c.py <= nb[3] + 1e-6) nx = 0;
        if (ny < -1e-6 && (nb = grid.getBlockSolidBounds(cx, cy - 1)) && c.px >= nb[0] - 1e-6 && c.px <= nb[2] + 1e-6) ny = 0;
        else if (ny > 1e-6 && (nb = grid.getBlockSolidBounds(cx, cy + 1)) && c.px >= nb[0] - 1e-6 && c.px <= nb[2] + 1e-6) ny = 0;
        const nlen = Math.hypot(nx, ny);
        if (nlen < 1e-9) return;
        nx /= nlen; ny /= nlen;
      }

      const absNx = Math.abs(nx);
      if (!hadContact || absNx > bestFrontNx) {
        g.collidedCell = [cx, cy];
        bestFrontNx = absNx;
        hadContact = true;
      }

      g.rb.position[0] += nx * c.pen;
      g.rb.position[1] += ny * c.pen;

      const inX = -nx, inY = -ny;
      const vn = g.rb.velocity[0] * inX + g.rb.velocity[1] * inY;
      if (vn > 0.0) {
        if (ny > 0.5) g.onGroundCountdown = 0.1;
        const dv = (1.0 + kBounce) * vn;
        g.rb.velocity[0] -= inX * dv;
        g.rb.velocity[1] -= inY * dv;

        const tx = inY, ty = -inX; // cross((inX, inY, 0), (0, 0, 1))
        const belt = mat4MulDir(pose.matY, [tx, ty, 0]);
        const sx = g.rb.velocity[0] + belt[0] * this.trackCycleSpeed;
        const sy = g.rb.velocity[1] + belt[1] * this.trackCycleSpeed;
        const tProj = tx * sx + ty * sy;
        const tvx = tx * tProj, tvy = ty * tProj;
        const slipLen = Math.hypot(tvx, tvy);
        if (slipLen > 1e-12) {
          let fx = -(tvx / slipLen) * dv * kFriction;
          let fy = -(tvy / slipLen) * dv * kFriction;
          if (Math.hypot(fx, fy) > slipLen) { fx = -tvx; fy = -tvy; }
          g.rb.velocity[0] += fx;
          g.rb.velocity[1] += fy;
          const ld = mat4MulDir(invY, [fx, fy, 0]);
          g.backToTrackDv += ld[0] * tx + ld[1] * ty;
        }
      } else if (ny > 0.5) {
        g.onGroundCountdown = 0.1;
      }
    };

    // Pass 1: flat face contacts; Pass 2: exposed corner contacts
    for (let pass = 0; pass < 2; pass++) {
      for (let cy = c0y; cy <= c1y; cy++) {
        for (let cx = c0x; cx <= c1x; cx++) {
          const b = grid.getBlockSolidBounds(cx, cy);
          if (!b) continue;
          const c = intersectCircleAabb(g.rb.position[0], g.rb.position[1], g.r, b[0], b[1], b[2], b[3]);
          if (c && ((pass === 0 && !c.isCorner) || (pass === 1 && c.isCorner))) {
            applyContact(cx, cy, c);
          }
        }
      }
    }
  }

  updatePosition(dt, pose, grid) {
    let totalMass = 0.0, weightedDv = 0.0;
    const tz = mat4Mul(pose.matT, pose.matZ);
    const curFull = mat4Mul(tz, pose.matY);

    for (const g of this.gears) {
      g.rb.theta += (dt * this.trackCycleSpeed) / g.r;

      // Rotate gear position cleanly around pod Y-turn (no snap/yank when reversing)
      const prevFull = mat4Mul(tz, g.preMatrixY);
      g.rb.position = mat4MulPoint(mat4Mul(curFull, mat4InverseRigid(prevFull)), g.rb.position);
      g.preMatrixY = new Float64Array(pose.matY);

      g.collidedCell = null;
      g.rb.updatePosition(dt);
      g.onGroundCountdown -= dt;
      this.resolveGearCollisions(g, pose, grid);

      totalMass += g.mass;
      weightedDv += g.mass * g.backToTrackDv;
    }

    if (totalMass > 0.0) this.trackCycleSpeed += weightedDv / totalMass;
    const chainLen = PodTrack.computeChainLength(this.gears, pose.matY);
    if (chainLen > 1e-9) {
      this.trackCyclePosition -= dt * this.trackCycleSpeed / chainLen;
      this.trackCyclePosition = ((this.trackCyclePosition % 1.0) + 1.0) % 1.0;
    }
  }

  applyTranslate(dx, dy, pose) {
    for (const g of this.gears) {
      g.rb.position[0] += dx;
      g.rb.position[1] += dy;
      g.rb.theta += Math.abs(dx) / g.r;
    }
    const chainLen = PodTrack.computeChainLength(this.gears, pose.matY);
    if (chainLen > 1e-9) {
      this.trackCyclePosition = (((this.trackCyclePosition - Math.abs(dx) / chainLen) % 1.0) + 1.0) % 1.0;
    }
  }

  static gearToSubchainVector(a, b, matY) {
    const dist = v3Dist(a.rb.position, b.rb.position);
    if (dist <= 1e-12) return [0, 0, 0];
    const cosVal = (a.r - b.r) / dist;
    if (cosVal < -1.0 || cosVal > 1.0) return [0, 0, 0];
    const angle = HALF_PI - Math.acos(cosVal);
    const zAxis = mat4MulDir(matY, [0, 0, 1]);
    const rot = mat4Rotate(zAxis, angle);
    return v3SafeNorm(mat4MulDir(rot, v3Cross(v3Sub(b.rb.position, a.rb.position), zAxis)), [0, 0, 0]);
  }

  static computeChainLength(gears, matY) {
    let ans = 0.0;
    const n = gears.length;
    for (let i = 0; i < n; i++) {
      const a = gears[i], b = gears[(i + 1) % n], c = gears[(i + 2) % n];
      const t1 = PodTrack.gearToSubchainVector(a, b, matY);
      const t2 = PodTrack.gearToSubchainVector(b, c, matY);
      const d = v3Dist(a.rb.position, b.rb.position);
      const dr = b.r - a.r;
      const t = d * d - dr * dr;
      if (t > 0.0) ans += Math.sqrt(t);
      if (v3LenSq(t1) > 1e-12 && v3LenSq(t2) > 1e-12) ans += angleBetween(t1, t2) * b.r;
    }
    return ans;
  }

  static computeToothPosition(gears, matY, ratio) {
    const chainLen = PodTrack.computeChainLength(gears, matY);
    const target = chainLen * ratio;
    let cur = 0.0;
    const n = gears.length;
    const zAxis = mat4MulDir(matY, [0, 0, 1]);
    for (let i = 0; i < n; i++) {
      const a = gears[i], b = gears[(i + 1) % n], c = gears[(i + 2) % n];
      const t1 = PodTrack.gearToSubchainVector(a, b, matY);
      const t2 = PodTrack.gearToSubchainVector(b, c, matY);
      const d = v3Dist(a.rb.position, b.rb.position);
      const dr = b.r - a.r;
      const t = d * d - dr * dr;
      if (t > 0.0) {
        const l = Math.sqrt(t);
        if (cur + l <= target) cur += l;
        else {
          const r = (target - cur) / l;
          const p0 = v3Add(a.rb.position, v3Scale(t1, a.r));
          const p1 = v3Add(b.rb.position, v3Scale(t1, b.r));
          return v3Add(v3Scale(p0, 1.0 - r), v3Scale(p1, r));
        }
      }
      if (v3LenSq(t1) > 1e-12 && v3LenSq(t2) > 1e-12) {
        const ang = angleBetween(t1, t2);
        const l = ang * b.r;
        if (cur + l <= target) cur += l;
        else {
          const r = (target - cur) / l;
          const rot = mat4Rotate(zAxis, ang * r);
          return v3Add(b.rb.position, v3Scale(mat4MulDir(rot, t1), b.r));
        }
      }
    }
    return [...gears[0].rb.position];
  }

  emitTriangles(dst, pose, mtls) {
    for (const g of this.gears) {
      const xf = mat4Mul(mat4Translate(g.rb.position), mat4Mul(pose.matY, mat4Rotate([0, 0, -1], g.rb.theta)));
      emitTransformedTriangles(dst, g.localTris, xf, mtls.gear);
    }
    for (let i = 0; i < this.toothCount; i++) {
      const ratio = ((i / this.toothCount + this.trackCyclePosition) % 1.0 + 1.0) % 1.0;
      const pos = PodTrack.computeToothPosition(this.gears, pose.matY, ratio);
      emitTransformedTriangles(dst, this.toothTris, mat4Translate(pos), mtls.tooth);
    }
  }
}

class PodTracks {
  constructor(offset, initialPose) {
    const hz = (2.5 + 1.0) * 0.5; // +/- 1.75 matching native PodTracks
    this.leftTrack  = new PodTrack([offset[0], offset[1], offset[2] - hz], initialPose);
    this.rightTrack = new PodTrack([offset[0], offset[1], offset[2] + hz], initialPose);
  }
  allGears() { return this.leftTrack.gears.concat(this.rightTrack.gears); }
  resetToPose(pose, vel) { this.leftTrack.resetToPose(pose, vel); this.rightTrack.resetToPose(pose, vel); }
  resetForces() { this.leftTrack.resetForces(); this.rightTrack.resetForces(); }
  computeForces(pose) { this.leftTrack.computeForces(pose); this.rightTrack.computeForces(pose); }
  getMaxSafeDt(maxDt) { return Math.min(this.leftTrack.getMaxSafeDt(maxDt), this.rightTrack.getMaxSafeDt(maxDt)); }
  updateVelocity(dt, input, stats) {
    this.leftTrack.updateVelocity(dt, input, stats);
    this.rightTrack.updateVelocity(dt, input, stats);
  }
  updatePosition(dt, pose, grid) {
    this.leftTrack.updatePosition(dt, pose, grid);
    this.rightTrack.updatePosition(dt, pose, grid);
  }
  applyTranslate(dx, dy, pose) {
    this.leftTrack.applyTranslate(dx, dy, pose);
    this.rightTrack.applyTranslate(dx, dy, pose);
  }
  isOnGround() { return this.leftTrack.isOnGround() && this.rightTrack.isOnGround(); }
  getTotalReactForce(pose) {
    const l = this.leftTrack.getTotalReactForce(pose);
    const r = this.rightTrack.getTotalReactForce(pose);
    return [l[0] + r[0], l[1] + r[1], l[2] + r[2]];
  }
  collideFrontCell() {
    const l = this.leftTrack.collideFrontCell();
    const r = this.rightTrack.collideFrontCell();
    if (l && r && l[0] === r[0] && l[1] === r[1]) return r;
    return null;
  }
  emitTriangles(dst, pose, mtls) {
    this.leftTrack.emitTriangles(dst, pose, mtls);
    this.rightTrack.emitTriangles(dst, pose, mtls);
  }
}

class Pod {
  constructor() {
    this.stats = {
      body_mass: 0.8, body_radius: 1.5,
      propeller_friction: 1.0, propeller_max_power: 50.0, propeller_max_torque: 20.0, propeller_folding_time: 0.5,
      dig_speed: 1.0, track_drive_accel: 25.0, track_brake_decel: 50.0, track_coast_decel: 10.0
    };
    this.rb = new RigidBody();
    this.rb.mass = this.stats.body_mass;
    this.rotationY = 0;
    this.desiredRotationY = 0;
    this.onGroundCounter = 0;
    this.liveryIndex = 0;
    this.liveryTextures = generatePodLiveryTextures(0, 256);
    this.liveryVersion = 1;
    this.mtls = { sidePos: 0, sideNeg: 0, roof: 0, chassis: 0, hlHousing: 0, hlRefl: 0, propBlade: 0, propPole: 0, drillBlade: 0, drillSup: 0, gear: 0, tooth: 0 };

    this.bodyLocalTris = buildPodBodyLocal(this.stats.body_radius);

    // Propeller (2 counter-rotating 3-blade tiers)
    this.propOmega = 0;
    this.propFold = 0;
    this.propDefaultFold = true;
    this.propMount = mat4Mul(mat4Translate([0, this.stats.body_radius, 0]), mat4Rotate([1, 0, 0], -HALF_PI));
    this.propSets = [
      { radius: 2.0, rev: false, height: 1.0, theta: 0 },
      { radius: 2.0, rev: true,  height: 0.5, theta: 0 }
    ];
    this.propBladeTris = (rev) => {
      const vs = [fromAngular(0, 0), fromAngular(2.0, 0), fromAngular(1.8, -7 * DEG_TO_RAD), fromAngular(0.4, -40 * DEG_TO_RAD)];
      if (rev) { for (const v of vs) v[1] = -v[1]; vs.reverse(); }
      return [
        new Triangle(vs[3], vs[2], vs[0], 0), new Triangle(vs[0], vs[2], vs[3], 0),
        new Triangle(vs[2], vs[1], vs[0], 0), new Triangle(vs[0], vs[1], vs[2], 0)
      ];
    };
    this.propBladesPos = this.propBladeTris(false);
    this.propBladesNeg = this.propBladeTris(true);
    this.propPoleTris = makeCubeTriangles([0.05, 0.05, 0.75], 0);

    // 50-blade iris-folding drill
    this.drillFold = 1.0;
    this.drillTarget = 1.0;
    this.drillCount = 50;
    this.drillMount = mat4Mul(mat4Translate([this.stats.body_radius, 0, 0]), mat4Rotate([0, 1, 0], HALF_PI));
    const dr = this.stats.body_radius / Math.cos(30 * DEG_TO_RAD);
    this.drillR = dr;
    this.drillBladeTris = [
      new Triangle([0, 0, 0], [dr, 0, 0], [dr, dr / 7, 0], 0),
      new Triangle([0, 0, 0], [dr, dr / 7, 0], [0, dr / 30, 0], 0),
      new Triangle([dr, dr / 7, 0], [dr, 0, 0], [0, 0, 0], 0),
      new Triangle([0, dr / 30, 0], [dr, dr / 7, 0], [0, 0, 0], 0)
    ];
    this.drillSupTris = makeCubeTriangles([dr / 4, dr / 100, dr / 100], 0);

    // Dual independent 7-gear sprung tracks matching src/world/pod/pod_tracks.cpp 1:1
    this.tracks = new PodTracks([0, -this.stats.body_radius, 0], this.currentPose());

    this.diggingCell = null;
    this.digDir = 0;
    this.gravelAccum = 0;
    this.fumeAccum = 0;
    this.resetPose([9.0, -21.0, 0.0]); // drillable Soil right beside MaintenancePlant
  }

  get gears() { return this.tracks.allGears(); }

  currentPose() {
    return {
      rb: this.rb,
      matT: mat4Translate(this.rb.position),
      matZ: mat4Rotate([0, 0, 1], this.rb.theta),
      matY: mat4Rotate([0, -1, 0], this.rotationY)
    };
  }

  registerMaterials(mtlMgr) {
    this.setLivery(mtlMgr, this.liveryIndex);
  }

  setLivery(mtlMgr, idx) {
    this.liveryIndex = ((idx | 0) % POD_LIVERIES.length + POD_LIVERIES.length) % POD_LIVERIES.length;
    this.liveryTextures = generatePodLiveryTextures(this.liveryIndex, 256);
    this.liveryVersion++;
    const p = this.liveryTextures.pal;
    const solid = (name, diff, spec, exp, amb = 0.45) => mtlMgr.register(name, {
      ambient: v3Scale(diff, amb), diffuse: diff, specular: [spec, spec, spec], specular_exp: exp, tex_id: -1, alpha: 1.0
    });
    this.mtls.sidePos    = mtlMgr.register("pod_side_pos", { ambient: [0.45, 0.45, 0.45], diffuse: [1, 1, 1], specular: [0.42, 0.42, 0.42], specular_exp: 44, tex_id: 16, alpha: 1.0 });
    this.mtls.sideNeg    = mtlMgr.register("pod_side_neg", { ambient: [0.45, 0.45, 0.45], diffuse: [1, 1, 1], specular: [0.42, 0.42, 0.42], specular_exp: 44, tex_id: 17, alpha: 1.0 });
    this.mtls.roof       = mtlMgr.register("pod_roof",     { ambient: [0.45, 0.45, 0.45], diffuse: [1, 1, 1], specular: [0.48, 0.48, 0.48], specular_exp: 52, tex_id: 18, alpha: 1.0 });
    this.mtls.chassis    = solid("pod_chassis", p.chassis_dark, 0.34, 32);
    this.mtls.hlHousing  = solid("pod_hl_housing", v3Scale(p.chassis_dark, 1.15), 0.58, 64);
    this.mtls.hlRefl     = solid("pod_hl_refl", [0.96, 0.94, 0.86], 0.90, 96, 0.70);
    this.mtls.propBlade  = solid("pod_prop_blade", p.propeller_blade, 0.45, 36);
    this.mtls.propPole   = solid("pod_prop_pole", v3Scale(p.chassis_dark, 1.5), 0.55, 48);
    this.mtls.drillBlade = solid("pod_drill_blade", p.drill_blade, 0.62, 52);
    this.mtls.drillSup   = solid("pod_drill_sup", p.drill_support, 0.55, 44);
    this.mtls.gear       = solid("pod_gear", p.track_gear, 0.50, 42);
    this.mtls.tooth      = solid("pod_tooth", p.track_tooth, 0.25, 20);
  }

  bodyXform() {
    const p = this.currentPose();
    return mat4Mul(p.matT, mat4Mul(p.matZ, p.matY));
  }

  resetPose(pos, facingLeft = false) {
    this.rb.resetForces();
    this.rb.mass = this.stats.body_mass;
    this.rb.position = [pos[0], pos[1], 0];
    this.rb.prev_position = [pos[0], pos[1], 0];
    this.rb.velocity = [0, 0, 0];
    this.rb.prev_velocity = [0, 0, 0];
    this.rb.theta = 0; this.rb.prev_theta = 0;
    this.rb.omega = 0; this.rb.prev_omega = 0;
    this.rotationY = facingLeft ? PI : 0;
    this.desiredRotationY = this.rotationY;
    this.onGroundCounter = 0;
    this.propOmega = 0; this.propFold = 0;
    this.drillFold = 1.0; this.drillTarget = 1.0;
    this.diggingCell = null; this.gravelAccum = 0; this.fumeAccum = 0;
    this.tracks.resetToPose(this.currentPose(), this.rb.velocity);
  }

  isOnGround() { return this.tracks.isOnGround(); }

  getBodyExternalForce() {
    const lift = this.getLiftForce();
    return [
      -Math.sin(this.rb.theta) * lift,
      -this.rb.mass * CONST.gravity + Math.cos(this.rb.theta) * lift,
      0.0
    ];
  }

  totalForce() {
    const ext = this.getBodyExternalForce();
    const tr = this.tracks.getTotalReactForce(this.currentPose());
    return [ext[0] + tr[0], ext[1] + tr[1], ext[2] + tr[2]];
  }

  isStableOnGround() {
    if (!this.isOnGround()) return false;
    if (v3Len(this.totalForce()) > 2.0) return false;
    if (v3Len(this.rb.velocity) > 1.0) return false;
    return true;
  }

  getLiftForce() {
    const downV = this.rb.velocity[0] * (-Math.sin(this.rb.theta)) + this.rb.velocity[1] * Math.cos(this.rb.theta);
    return (this.propOmega - downV * 0.05) * (1.0 - this.propFold) * 5.0;
  }

  getCorrectiveAlpha() {
    const t = -10.0 * this.rb.theta - this.rb.omega;
    return Math.abs(t) * t - Math.abs(this.rb.omega) * this.rb.omega - this.rb.omega;
  }

  resetForces() {
    this.rb.resetForces();
    this.tracks.resetForces();
  }

  computeForces(input) {
    if (this.isOnGround()) this.onGroundCounter = 0.5;
    this.propDefaultFold = this.onGroundCounter > 0;
    if (input.left && !input.right) this.desiredRotationY = PI;
    if (input.right && !input.left) this.desiredRotationY = 0;
    if (!this.isOnGround()) {
      this.rb.alpha += this.getCorrectiveAlpha();
      if (input.left) this.rb.alpha += 5.0;
      if (input.right) this.rb.alpha -= 5.0;
    }
    this.rb.position[2] = 0;
    this.rb.velocity[2] = 0;
    const ext = this.getBodyExternalForce();
    this.rb.force[0] += ext[0];
    this.rb.force[1] += ext[1];
    this.tracks.computeForces(this.currentPose());
  }

  getMaxSafeDt(maxDt) {
    let dt = Math.min(maxDt, 1e-3);
    dt = this.rb.getMaxSafeDt(dt, this.stats.body_radius / 5.0);
    dt = this.tracks.getMaxSafeDt(dt);
    return dt;
  }

  updateVelocity(dt, input) {
    this.rb.updateVelocity(dt);
    this.rb.velocity[2] = 0;

    // Propeller velocity
    let torque = 0, fric = 0;
    if (input.brake) {
      const mag = Math.min(this.stats.propeller_max_torque, this.propOmega !== 0 ? this.stats.propeller_max_power / Math.abs(this.propOmega) : 1e9);
      fric += (this.propOmega > 0 ? -1 : 1) * mag;
    } else if (input.thrust) {
      const mag = Math.min(this.stats.propeller_max_torque, this.propOmega > 0 ? this.stats.propeller_max_power / this.propOmega : 1e9);
      torque += mag;
    }
    torque -= this.getLiftForce() / 5.0 * 2.0;
    const airF = 0.5 * this.propOmega * this.propOmega + 0.01 * Math.abs(this.propOmega);
    fric += (this.propOmega > 0 ? -1 : 1) * (this.stats.propeller_friction + airF);
    if ((torque > 0) !== (torque + fric > 0)) {
      if (this.propOmega > 0) fric = Math.max(fric, -torque - this.propOmega / dt);
      else fric = Math.min(fric, -torque - this.propOmega / dt);
    }
    this.propOmega += dt * (torque + fric);

    this.tracks.updateVelocity(dt, input, this.stats);
  }

  _applyTranslate(dx, dy) {
    this.rb.position[0] += dx;
    this.rb.position[1] += dy;
    this.tracks.applyTranslate(dx, dy, this.currentPose());
  }

  updatePosition(dt, input, grid, gravels, fumes, rng) {
    // 1. Digging state machine
    if (!this.diggingCell) {
      let intent = -1;
      if (!this.isStableOnGround()) {
        this.drillTarget = this.onGroundCounter > 0 ? 1.0 : 0.0;
      } else if (input.left && !input.right) {
        this.drillTarget = 1.0; if (this.drillFold === 1.0) intent = 1;
      } else if (input.right && !input.left) {
        this.drillTarget = 1.0; if (this.drillFold === 1.0) intent = 2;
      } else if (input.brake && !input.thrust) {
        this.drillTarget = -1.0; if (this.drillFold === -1.0) intent = 0;
      } else {
        this.drillTarget = this.isOnGround() ? 1.0 : 0.0;
      }
      const faceX = Math.cos(this.rotationY);
      if ((intent === 1 && faceX < 0) || (intent === 2 && faceX > 0)) {
        const front = this.tracks.collideFrontCell();
        if (front && grid.isDrillable(front[0], front[1])) {
          this.diggingCell = [front[0], front[1]];
          this.digDir = intent;
          grid.setBlockDigState(front[0], front[1], intent, 0);
        }
      } else if (intent === 0) {
        const down = grid.worldToCell(this.rb.position[0], this.rb.position[1] - CONST.block_height);
        if (grid.isDrillable(down[0], down[1])) {
          this.diggingCell = down;
          this.digDir = 0;
          grid.setBlockDigState(down[0], down[1], 0, 0);
        }
      }
    } else {
      const [cx, cy] = this.diggingCell;
      if (!grid.hasBlock(cx, cy)) {
        this.diggingCell = null;
      } else {
        const cell = grid.getCell(cx, cy);
        const prevP = cell.dig_progress;
        const nextP = Math.min(1.0, prevP + dt * this.stats.dig_speed);
        const dp = nextP - prevP;
        grid.setBlockDigState(cx, cy, this.digDir, nextP);
        this.gravelAccum += dt * 50.0;
        const r = this.stats.body_radius;
        if (this.digDir === 0) {
          while (this.gravelAccum >= 1) {
            this.gravelAccum -= 1;
            gravels.spawn([this.rb.position[0], this.rb.position[1] - r, 0],
              [(rng.nextDouble() * 2 - 1) * 10, 5 + 5 * rng.nextDouble(), (rng.nextDouble() * 2 - 1) * 5], rng);
          }
          const tx = grid.cellCenter(cx, cy)[0];
          const nx = smoothToVal(this.rb.position[0], tx, dt, 0.06);
          this._applyTranslate(nx - this.rb.position[0], -CONST.block_height * dp);
        } else {
          const sgn = this.digDir === 1 ? -1 : 1;
          while (this.gravelAccum >= 1) {
            this.gravelAccum -= 1;
            gravels.spawn([this.rb.position[0] + sgn * r, this.rb.position[1], 0],
              [-sgn * rng.nextDouble() * 10, 5 + 5 * rng.nextDouble(), (rng.nextDouble() * 2 - 1) * 5], rng);
          }
          this._applyTranslate(sgn * CONST.block_width * dp, 0);
        }
        if (nextP >= 1.0) {
          grid.destroyBlock(cx, cy);
          this.diggingCell = null;
        }
      }
    }

    // 2. Genuine 3D exhaust fumes
    this.fumeAccum += dt * 45.0;
    const r = this.stats.body_radius;
    const ex = -r * Math.cos(40 * DEG_TO_RAD), ey = r * Math.sin(40 * DEG_TO_RAD);
    const xf = this.bodyXform();
    const my = mat4Rotate([0, -1, 0], this.rotationY);
    while (this.fumeAccum >= 1.0) {
      this.fumeAccum -= 1.0;
      const lp = [ex, ey, rng.nextDouble() - 0.5];
      const lv = [-rng.nextDouble() * 0.5 - 0.1, 1.0 + rng.nextDouble() * 0.5, 0];
      fumes.spawn(mat4MulPoint(xf, lp), mat4MulDir(my, lv), 0.12, 1.45, 0.13, 2.8, rng);
    }

    // 3. Smooth yaw turn & body integrate + resolve collisions
    const turnTau = Math.max(Math.abs(this.desiredRotationY - this.rotationY) / PI, 0.2) * 0.2;
    this.rotationY = smoothToVal(this.rotationY, this.desiredRotationY, dt, turnTau);

    this.rb.updatePosition(dt);
    this.rb.position[2] = 0;

    if (!grid.isCollidable(this.rb.position[0], this.rb.position[1])) {
      for (let iter = 0; iter < 4; iter++) {
        const bcx = this.rb.position[0], bcy = this.rb.position[1];
        const ext = (Math.abs(Math.cos(this.rb.theta)) + Math.abs(Math.sin(this.rb.theta))) * r;
        const [c0x, c0y] = grid.worldToCell(bcx - ext, bcy - ext);
        const [c1x, c1y] = grid.worldToCell(bcx + ext, bcy + ext);
        let best = null, bestScore = -1;
        for (let cy = c0y; cy <= c1y; cy++) {
          for (let cx = c0x; cx <= c1x; cx++) {
            const b = grid.getBlockSolidBounds(cx, cy);
            if (!b) continue;
            let mask = 0, nb;
            if ((nb = grid.getBlockSolidBounds(cx - 1, cy)) && nb[2] >= b[0] - 1e-6 && nb[1] <= b[1] + 1e-6 && nb[3] >= b[3] - 1e-6) mask |= 1;
            if ((nb = grid.getBlockSolidBounds(cx + 1, cy)) && nb[0] <= b[2] + 1e-6 && nb[1] <= b[1] + 1e-6 && nb[3] >= b[3] - 1e-6) mask |= 2;
            if ((nb = grid.getBlockSolidBounds(cx, cy - 1)) && nb[3] >= b[1] - 1e-6 && nb[0] <= b[0] + 1e-6 && nb[2] >= b[2] - 1e-6) mask |= 4;
            if ((nb = grid.getBlockSolidBounds(cx, cy + 1)) && nb[1] <= b[3] + 1e-6 && nb[0] <= b[0] + 1e-6 && nb[2] >= b[2] - 1e-6) mask |= 8;
            const c = intersectRoundedTopBodyAabb(bcx, bcy, r, this.rb.theta, b[0], b[1], b[2], b[3], mask);
            if (!c) continue;
            const score = c.pen + (c.isCorner ? 0 : 1e-4);
            if (score > bestScore) { bestScore = score; best = c; }
          }
        }
        if (!best || best.pen <= 1e-9) break;
        this.rb.position[0] += best.nx * best.pen;
        this.rb.position[1] += best.ny * best.pen;
        const rx = best.px - this.rb.position[0], ry = best.py - this.rb.position[1];
        const vx = this.rb.velocity[0] - this.rb.omega * ry;
        const vy = this.rb.velocity[1] + this.rb.omega * rx;
        const vn = vx * best.nx + vy * best.ny;
        if (vn < 0) {
          const rcn = rx * best.ny - ry * best.nx;
          const invEff = (1.0 / this.rb.mass) + (rcn * rcn) / this.rb.moment_of_inertia;
          const j = -1.5 * vn / invEff;
          this.rb.velocity[0] += (j * best.nx) / this.rb.mass;
          this.rb.velocity[1] += (j * best.ny) / this.rb.mass;
          this.rb.omega += (j * rcn) / this.rb.moment_of_inertia;
        }
      }
    }

    this.onGroundCounter = Math.max(0, this.onGroundCounter - dt);

    // 4. Propeller, drill, and dual tracks (exact C++ order using updated pose)
    let wantFold = false;
    if (input.thrust) wantFold = false;
    else if (input.brake && Math.abs(this.propOmega) <= PI / 10) wantFold = true;
    else if (!input.thrust && !input.brake) wantFold = this.propDefaultFold;
    this.propFold = clamp(this.propFold + (wantFold ? 1 : -1) * dt / this.stats.propeller_folding_time, 0, 1);
    const bOmega = this.propOmega + Math.abs(this.getCorrectiveAlpha()) / 3.0;
    for (const s of this.propSets) s.theta = (s.theta + (s.rev ? -1 : 1) * dt * 5.0 * bOmega) % TWO_PI;

    if (this.drillTarget > this.drillFold) this.drillFold = Math.min(this.drillTarget, this.drillFold + 2.0 * dt);
    else this.drillFold = Math.max(this.drillTarget, this.drillFold - 2.0 * dt);

    this.tracks.updatePosition(dt, this.currentPose(), grid);
  }

  emitTriangles(dst) {
    const pose = this.currentPose();
    const xf = mat4Mul(pose.matT, mat4Mul(pose.matZ, pose.matY));
    const slotMap = [
      this.mtls.sidePos, this.mtls.sideNeg, this.mtls.roof,
      this.mtls.chassis, this.mtls.hlHousing, this.mtls.hlRefl
    ];
    for (let i = 0; i < this.bodyLocalTris.length; i++) {
      const lt = this.bodyLocalTris[i];
      dst.push(lt.transformed(xf, slotMap[lt.material_id] ?? this.mtls.chassis));
    }

    // Propeller
    const maxH = 1.5, baseH = 1.0;
    let bladeFold = 0, propLocal;
    if (this.propFold < 0.7) {
      bladeFold = this.propFold / 0.7;
      propLocal = mat4Mul(this.propMount, mat4Translate([0, 0, Math.sin(bladeFold * HALF_PI) * (maxH - baseH)]));
    } else {
      const h = (1.0 - this.propFold) / 0.3;
      bladeFold = 1.0;
      propLocal = mat4Mul(this.propMount, mat4Translate([0, 0, -baseH + h * maxH]));
    }
    const propWorld = mat4Mul(xf, propLocal);
    emitTransformedTriangles(dst, this.propPoleTris, mat4Mul(propWorld, mat4Translate([0, 0, -0.25])), this.mtls.propPole);
    const rotFold = mat4Rotate([0, 1, 0], HALF_PI * bladeFold);
    for (const s of this.propSets) {
      const setW = mat4Mul(propWorld, mat4Mul(mat4Translate([0, 0, s.height]), mat4Rotate([0, 0, 1], s.theta)));
      const bTris = s.rev ? this.propBladesNeg : this.propBladesPos;
      for (let i = 0; i < 3; i++) {
        const ca = (s.rev ? -1 : 1) * TWO_PI * i / 3;
        const td = (s.rev ? -1 : 1) * 20 * DEG_TO_RAD;
        const bw = mat4Mul(setW, mat4Mul(mat4Rotate([0, 0, 1], ca), mat4Mul(rotFold, mat4Rotate([1, 0, 0], td))));
        emitTransformedTriangles(dst, bTris, bw, this.mtls.propBlade);
      }
    }

    // 50-blade iris-folding drill
    const kRatio = 0.3;
    const dirXf = this.drillFold > 0 ? mat4Identity() : mat4Rotate([0, 0, 1], -HALF_PI);
    let dFold = 0, drillLocal;
    if ((1 - Math.abs(this.drillFold)) < kRatio) {
      dFold = (1 - Math.abs(this.drillFold)) / kRatio;
      drillLocal = mat4Mul(dirXf, this.drillMount);
    } else {
      const f = ((1 - Math.abs(this.drillFold)) - kRatio) / (1 - kRatio);
      dFold = 1.0;
      drillLocal = mat4Mul(dirXf, mat4Mul(this.drillMount, mat4Translate([0, 0, -f * this.drillR])));
    }
    const drillW = mat4Mul(xf, drillLocal);
    const coneA = 30 * DEG_TO_RAD;
    const ang = coneA + dFold * (HALF_PI - coneA);
    const r = this.drillR;
    const bladeLocal = mat4Mul(
      mat4Translate([0.5 * r * Math.cos(ang), 0, 0.5 * r * Math.sin(ang)]),
      mat4Mul(mat4Rotate([0, 1, 0], ang),
        mat4Mul(mat4Translate([-r * 0.5, 0, 0]), mat4Rotate([1, 0, 0], 10 * DEG_TO_RAD))));
    const supLocal = mat4Mul(mat4Rotate([0, 1, 0], -ang), mat4Translate([r * 0.25, 0, 0]));
    for (let i = 0; i < this.drillCount; i++) {
      const rz = mat4Mul(drillW, mat4Rotate([0, 0, 1], TWO_PI * i / this.drillCount));
      emitTransformedTriangles(dst, this.drillBladeTris, mat4Mul(rz, bladeLocal), this.mtls.drillBlade);
      emitTransformedTriangles(dst, this.drillSupTris, mat4Mul(rz, supLocal), this.mtls.drillSup);
    }

    // Dual 7-gear sprung tracks + exact outer tangent belt teeth
    this.tracks.emitTriangles(dst, pose, this.mtls);
  }

  emitLights(lights, fillScale = 1.0) {
    const xf = this.bodyXform();
    const r = this.stats.body_radius;
    const sx = r * K_HL_X + K_HL_BULB, sy = r * K_HL_Y, sz = r * K_HL_Z;
    const bp = this.rb.position;
    lights.push([bp[0] + CONST.block_width * 10, bp[1] + CONST.block_height * 8, 50, 3000.0 * fillScale]);
    lights.push([bp[0] - CONST.block_width *  8, bp[1] + CONST.block_height * 6, 20, 2000.0 * fillScale]);
    const hlL = mat4MulPoint(xf, [sx, sy, -sz]);
    const hlR = mat4MulPoint(xf, [sx, sy,  sz]);
    lights.push([hlL[0], hlL[1], hlL[2], 100.0]);
    lights.push([hlR[0], hlR[1], hlR[2], 100.0]);
  }
}

// ============================================================================
// World Orchestrator (Physics + 5 Stations + Day/Night + Camera)
// ============================================================================
const STATION_SPECS = [
  { label: "GasStation",        gx: -30, obj: "models/gas_station/GasStation.obj",               mtl: "models/gas_station/GasStation.mtl",               zOff: -7.5, rotY: HALF_PI },
  { label: "OreProcessingZone", gx: -15, obj: "models/ore_processing_zone/OreProcessingZone.obj",mtl: "models/ore_processing_zone/OreProcessingZone.mtl",zOff: -10.5, rotY: 0,
    chimneys: [[-2.2, 14.3, -1.8], [1.6, 16.1, -1.8], [5.6, 17.9, -1.8]] },
  { label: "MaintenancePlant",  gx:   0, obj: "models/maintenance_plant/MaintenancePlant.obj",   mtl: "models/maintenance_plant/MaintenancePlant.mtl",   zOff: -10.5, rotY: 0 },
  { label: "UpgradePlant",      gx:  15, obj: "models/upgrade_plant/UpgradePlant.obj",           mtl: "models/upgrade_plant/UpgradePlant.mtl",           zOff: -10.5, rotY: 0 },
  { label: "GroceryStore",      gx:  30, obj: "models/grocery_store/GroceryStore.obj",           mtl: "models/grocery_store/GroceryStore.mtl",           zOff: -10.5, rotY: 0 }
];

class CameraController {
  constructor() {
    this.position = [6.0, -14.0, 42.0];
    this.direction = [0, 0, -1];
    this.up = [0, 1, 0];
    this.fov = 60.0 * DEG_TO_RAD;
    this.manualOffset = [0, 0, 0];
  }
  reset() {
    this.manualOffset = [0, 0, 0];
    this.fov = 60.0 * DEG_TO_RAD;
  }
  applyManualInput(keys, dt) {
    const panSpeed = 24.0 * dt;
    if (keys.has("KeyF")) this.manualOffset[0] -= panSpeed;
    if (keys.has("KeyH")) this.manualOffset[0] += panSpeed;
    if (keys.has("KeyR")) this.manualOffset[1] += panSpeed;
    if (keys.has("KeyY")) this.manualOffset[1] -= panSpeed;
    if (keys.has("KeyT")) this.manualOffset[2] -= panSpeed;
    if (keys.has("KeyG")) this.manualOffset[2] += panSpeed;
    if (keys.has("KeyZ")) this.fov = clamp(this.fov - 0.5 * dt, 30 * DEG_TO_RAD, 110 * DEG_TO_RAD);
    if (keys.has("KeyX")) this.fov = clamp(this.fov + 0.5 * dt, 30 * DEG_TO_RAD, 110 * DEG_TO_RAD);
  }
  updateFollow(podPos, podVel, dt) {
    const base = [
      this.position[0] - this.manualOffset[0],
      this.position[1] - this.manualOffset[1],
      this.position[2] - this.manualOffset[2]
    ];
    const targetZ = clamp(32.0 + v3Len(podVel) * 0.45, 28.0, 52.0);
    const target = [podPos[0] + podVel[0] * 0.12, podPos[1] + 5.0 + podVel[1] * 0.08, targetZ];
    smoothToVec(base, target, dt, 0.22);
    this.position = [
      base[0] + this.manualOffset[0],
      base[1] + this.manualOffset[1],
      base[2] + this.manualOffset[2]
    ];
    const look = [podPos[0] + podVel[0] * 0.08 - this.position[0], podPos[1] + 2.0 - this.position[1], -this.position[2]];
    smoothToVec(this.direction, v3SafeNorm(look, [0, 0, -1]), dt, 0.20);
    this.direction = v3SafeNorm(this.direction, [0, 0, -1]);
  }
}

// ============================================================================
// Genuine 3D Background Terrain, Meadow Shelf & Soil Back Wall Mesh
// (eliminates terrain raymarching & analytic ground/wall cases in all shaders)
// ============================================================================
class FarLandscapeMesh {
  constructor(mtlMgr, surfaceY = -24.0, slabBackZ = -2.5, groundFarZ = -36.0, worldSeed = 0x20261223CAFEBABEn) {
    this.surfaceY = surfaceY;
    this.slabBackZ = slabBackZ;
    this.groundFarZ = groundFarZ;
    this.terrainFarZ = -1550.0;
    this.seaY0 = surfaceY - 4.0;
    this.earthR = 6371000.0;
    this.chunkWidth = 230.0;
    this.maxCachedChunks = 28;
    this.maxViewHalfX = 1600.0;
    this.frameCounter = 1;
    this.chunkCache = new Map();
    this.setSeed(worldSeed);

    const solid = (name, diff, spec = 0.04, exp = 8.0) => mtlMgr.register(name, {
      ambient: v3Scale(diff, 0.52), diffuse: diff, specular: [spec, spec, spec], specular_exp: exp, tex_id: -1, alpha: 1.0
    });
    this.mFoam      = solid("far_foam",      [0.90, 0.95, 0.99], 0.08, 12);
    this.mBeach     = solid("far_beach",     [0.74, 0.66, 0.48], 0.03, 6);
    this.mShore     = solid("far_shore",     [0.32, 0.30, 0.31], 0.03, 6);
    this.mCliff     = solid("far_cliff",     [0.46, 0.39, 0.32], 0.04, 8);
    this.mSteppe    = solid("far_steppe",    [0.30, 0.42, 0.18], 0.03, 6);
    this.mSoilEdge  = solid("far_soil_edge", [0.38, 0.27, 0.16], 0.02, 6);
    this.mMeadow    = solid("far_meadow",    [0.24, 0.40, 0.14], 0.03, 6);
    this.mMeadowAlt = solid("far_meadow_a",  [0.33, 0.44, 0.17], 0.03, 6);
    this.mForest    = solid("far_forest",    [0.14, 0.29, 0.15], 0.03, 6);
    this.mGranite   = solid("far_granite",   [0.35, 0.35, 0.40], 0.05, 10);
    this.mGraniteHi = solid("far_granite_h", [0.51, 0.48, 0.47], 0.05, 10);
    this.mSnow      = solid("far_snow",      [0.95, 0.97, 1.00], 0.08, 16);
    this.mSoilWall  = mtlMgr.register("far_soil_wall", {
      ambient: [0.5, 0.5, 0.5], diffuse: [0.52, 0.52, 0.52], specular: [0.02, 0.02, 0.02], specular_exp: 6.0, tex_id: 0, alpha: 1.0
    });

    this.zs = [this.slabBackZ, this.slabBackZ - 2.0, -14.0, this.groundFarZ];
    const tRows = 28;
    for (let r = 1; r <= tRows; r++) {
      const tv = r / tRows;
      this.zs.push(this.groundFarZ + (this.terrainFarZ - this.groundFarZ) * (0.35 * tv + 0.65 * tv * tv));
    }

    // Pre-warm initial 8 chunks spanning [-920, +920] around spawn.
    for (let ix = -4; ix <= 3; ix++) this.ensureChunk(ix);
  }

  setSeed(worldSeed) {
    const s = BigInt(worldSeed) ^ 0x81F33556F40E429Dn;
    this.worldSeed = BigInt(worldSeed);
    this.seedLo = Number(s & 0xFFFFFFFFn) >>> 0;
    this.seedHi = Number((s >> 32n) & 0xFFFFFFFFn) >>> 0;
    this.chunkCache.clear();
  }

  static hash2D(ix, iy, sLo, sHi, salt) {
    const ixLo = (ix | 0) >>> 0;
    const ixHi = (Math.floor(ix / 4294967296.0) | 0) >>> 0;
    const iyLo = (iy | 0) >>> 0;
    const iyHi = (Math.floor(iy / 4294967296.0) | 0) >>> 0;
    let h = skyPcg32((ixLo ^ (salt >>> 0)) >>> 0);
    h = skyPcg32((h ^ ixHi) >>> 0);
    h = skyPcg32((h ^ ((iyLo + 0x9E3779B9) >>> 0)) >>> 0);
    h = skyPcg32((h ^ iyHi) >>> 0);
    h = skyPcg32((h ^ sLo) >>> 0);
    h = skyPcg32((h ^ sHi) >>> 0);
    return h / 4294967296.0;
  }
  static noise2D(x, y, sLo, sHi, salt) {
    const ix = Math.floor(x), iy = Math.floor(y);
    const fx = x - ix, fy = y - iy;
    const ux = fx * fx * (3.0 - 2.0 * fx), uy = fy * fy * (3.0 - 2.0 * fy);
    const a = FarLandscapeMesh.hash2D(ix, iy, sLo, sHi, salt);
    const b = FarLandscapeMesh.hash2D(ix + 1, iy, sLo, sHi, salt);
    const c = FarLandscapeMesh.hash2D(ix, iy + 1, sLo, sHi, salt);
    const d = FarLandscapeMesh.hash2D(ix + 1, iy + 1, sLo, sHi, salt);
    const ab = a + (b - a) * ux;
    const cd = c + (d - c) * ux;
    return ab + (cd - ab) * uy;
  }
  static fbm2D(x, y, sLo, sHi, salt, oct) {
    let s = 0, a = 0.5, norm = 0;
    for (let o = 0; o < oct; o++) {
      s += a * FarLandscapeMesh.noise2D(x, y, sLo, sHi, (salt + o * 0x1003) >>> 0); norm += a;
      x = x * 2.02 + 13.7; y = y * 2.02 + 7.3; a *= 0.5;
    }
    return s / norm;
  }
  static ridge2D(x, y, sLo, sHi, salt, oct) {
    let s = 0, a = 0.5, norm = 0;
    for (let o = 0; o < oct; o++) {
      const r = 1.0 - Math.abs(FarLandscapeMesh.noise2D(x, y, sLo, sHi, (salt + o * 0x2017) >>> 0) * 2.0 - 1.0);
      s += a * r * r; norm += a;
      const nx = x * 1.95 - y * 0.45 + 11.3, ny = x * 0.45 + y * 1.95 + 5.7;
      x = nx; y = ny; a *= 0.5;
    }
    return s / norm;
  }
  static gauss(dx, dz, rx, rz) {
    const u = dx / rx, v = dz / rz;
    const q = u * u + v * v;
    if (q > 14.0) return 0.0;
    return Math.exp(-q);
  }

  evalHeight(x, z) {
    const sy = this.surfaceY, seaY = this.seaY0, sLo = this.seedLo, sHi = this.seedHi;
    const dt = Math.max(this.groundFarZ - z, 0.0);
    const ls = smoothStep(0.0, 55.0, dt);
    if (ls <= 0.0) return sy;
    const wx = x + 78.0 * (FarLandscapeMesh.fbm2D(x * 0.0024 + 3.1, z * 0.0024 + 7.4, sLo, sHi, 0x11, 2) - 0.5);
    const wz = z + 78.0 * (FarLandscapeMesh.fbm2D(x * 0.0024 + 19.7, z * 0.0024 + 2.3, sLo, sHi, 0x29, 2) - 0.5);

    const bayMacro = FarLandscapeMesh.fbm2D(wx * 0.0014 + 5.2, wz * 0.0012 + 1.7, sLo, sHi, 0x35, 2);
    const coveRaw = FarLandscapeMesh.fbm2D(wx * 0.00095 + 91.3, wz * 0.00075 + 14.2, sLo, sHi, 0x3D, 2);
    const coveInlet = smoothStep(0.68, 0.85, coveRaw);
    const coastDet = FarLandscapeMesh.fbm2D(wx * 0.0038 + 13.0, wz * 0.0038 + 9.0, sLo, sHi, 0x43, 3);
    const coastDist = 960.0 + (bayMacro - 0.5) * 420.0 - coveInlet * 540.0 + (coastDet - 0.5) * 180.0;
    const cf = 1.0 - smoothStep(coastDist - 180.0, coastDist + 200.0, dt);
    const bayOpen = Math.max(smoothStep(0.54, 0.26, bayMacro), coveInlet);

    const plainSlope = smoothStep(Math.max(110.0, coastDist * 0.26), coastDist + 40.0, dt);
    let baseH = sy + (seaY - 12.0 - sy) * plainSlope;
    const beachBand = (1.0 - Math.abs(smoothStep(seaY - 2.0, seaY + 6.0, baseH) * 2.0 - 1.0)) * (0.4 + 0.6 * bayOpen);
    baseH += beachBand * 1.8;

    const regHill = FarLandscapeMesh.fbm2D(wx * 0.0019 + 41.0, wz * 0.0022 + 12.0, sLo, sHi, 0x51, 2);
    const regPlat = FarLandscapeMesh.fbm2D(wx * 0.0021 + 73.0, wz * 0.0021 + 29.0, sLo, sHi, 0x57, 3);
    const regMtn = FarLandscapeMesh.fbm2D(wx * 0.0015 + 17.0, wz * 0.0016 + 61.0, sLo, sHi, 0x5D, 2);

    const hillN = FarLandscapeMesh.fbm2D(wx * 0.0068 + 11.0, wz * 0.0068 + 23.0, sLo, sHi, 0x61, 3);
    const hillEnv = smoothStep(50.0, 220.0, dt) * cf * (1.0 - 0.55 * bayOpen);
    const hills = (10.0 + 30.0 * smoothStep(0.28, 0.72, regHill)) * (hillN * hillN * 1.35) * hillEnv;

    const pRaw = smoothStep(0.52, 0.74, regPlat) * smoothStep(110.0, 290.0, dt) * cf * (1.0 - 0.75 * bayOpen);
    const pWall = smoothStep(0.14, 0.38, pRaw);
    const pBench = smoothStep(0.66, 0.84, pRaw);
    const plateau = (36.0 * pWall + 16.0 * pBench) * (0.90 + 0.10 * FarLandscapeMesh.fbm2D(wx * 0.014, wz * 0.014, sLo, sHi, 0x6B, 2));

    const evalBelt = (cellW, presentP, zMin, zSpan, rx0, rxS, rz0, rzS, amp0, ampS, saltBase, spurP) => {
      const bci = Math.floor(wx / cellW);
      let acc = 0.0;
      for (let dc = -2; dc <= 2; dc++) {
        const ci = bci + dc;
        if (FarLandscapeMesh.hash2D(ci, 0, sLo, sHi, saltBase + 1) >= presentP) continue;
        const hx = FarLandscapeMesh.hash2D(ci, 0, sLo, sHi, saltBase + 2);
        const hz = FarLandscapeMesh.hash2D(ci, 0, sLo, sHi, saltBase + 3);
        const hrx = FarLandscapeMesh.hash2D(ci, 0, sLo, sHi, saltBase + 4);
        const hrz = FarLandscapeMesh.hash2D(ci, 0, sLo, sHi, saltBase + 5);
        const hamp = FarLandscapeMesh.hash2D(ci, 0, sLo, sHi, saltBase + 6);
        const cx = (ci + 0.14 + 0.72 * hx) * cellW;
        const cz = -(zMin + zSpan * hz);
        const rx = rx0 + rxS * hrx;
        const rz = rz0 + rzS * hrz;
        const amp = amp0 + ampS * hamp;
        acc += amp * FarLandscapeMesh.gauss(wx - cx, wz - cz, rx, rz);
        if (FarLandscapeMesh.hash2D(ci, 0, sLo, sHi, saltBase + 7) < spurP) {
          const ang = FarLandscapeMesh.hash2D(ci, 0, sLo, sHi, saltBase + 8) * 6.283185307179586;
          const distS = 55.0 + 55.0 * FarLandscapeMesh.hash2D(ci, 0, sLo, sHi, saltBase + 9);
          const sdx = Math.cos(ang) * distS, sdz = Math.sin(ang) * distS * 0.75;
          acc += (0.68 * amp) * FarLandscapeMesh.gauss(wx - (cx + sdx), wz - (cz + sdz), rx * 0.74, rz * 0.76);
          if (FarLandscapeMesh.hash2D(ci, 0, sLo, sHi, saltBase + 10) < 0.55) {
            acc += (0.50 * amp) * FarLandscapeMesh.gauss(wx - (cx - sdx * 0.9), wz - (cz - sdz * 0.8), rx * 0.68, rz * 0.72);
          }
        }
      }
      return acc;
    };

    const beltMid = evalBelt(250.0, 0.74, 340.0, 260.0, 46.0, 32.0, 105.0, 50.0, 0.36, 0.44, 0xA00, 0.55);
    const beltFar = evalBelt(230.0, 0.84, 620.0, 380.0, 56.0, 40.0, 145.0, 70.0, 0.62, 0.48, 0xB00, 0.72);
    const ridgeChain = FarLandscapeMesh.ridge2D(wx * 0.0028 + 5.0, wz * 0.0028 + 17.0, sLo, sHi, 0x83, 4);
    const ridgeFine = FarLandscapeMesh.ridge2D(wx * 0.0115 + 31.0, wz * 0.0115 + 13.0, sLo, sHi, 0x97, 2);
    const baySuppress = 1.0 - 0.76 * bayOpen;
    const chainMask = smoothStep(0.46, 0.82, regMtn) * smoothStep(200.0, 540.0, dt) * baySuppress;
    const pm = Math.min(1.25, (beltMid + beltFar) * (0.40 + 0.60 * baySuppress) + 0.55 * chainMask);

    const alpine = 128.0 * (0.34 + 0.66 * ridgeChain) * Math.pow(pm, 1.10) * cf;
    const detail = 11.0 * (ridgeFine - 0.42) * Math.min(1.0, pm) * cf;
    const straitLow = (1.0 - Math.min(1.0, pm)) * bayOpen * smoothStep(160.0, 480.0, dt) * 10.0;

    const rawH = baseH + hills + plateau + alpine + detail - straitLow;
    const h = (seaY - 12.0) + (rawH - (seaY - 12.0)) * cf;
    return sy + (h - sy) * ls;
  }

  pickBiomeMtl(cx, cy, cz, ny) {
    const seaY = this.seaY0 - (cz * cz) / (2.0 * this.earthR);
    if (cz > this.groundFarZ) {
      if (cz > this.slabBackZ - 1.6) return this.mSoilEdge;
      return FarLandscapeMesh.fbm2D(cx * 0.055, cz * 0.055, this.seedLo, this.seedHi, 0x301, 2) > 0.54 ? this.mMeadowAlt : this.mMeadow;
    }
    const rel = cy - this.surfaceY, altSea = cy - seaY, slope = 1.0 - clamp(ny, 0.0, 1.0);
    if (altSea < 1.6) return this.mFoam;
    if (altSea < 6.5) return slope < 0.24 ? this.mBeach : this.mShore;
    const tn = FarLandscapeMesh.fbm2D(cx * 0.045, cz * 0.045 + 3.0, this.seedLo, this.seedHi, 0x401, 2);
    const snowElev = rel + (tn - 0.5) * 18.0 + ny * 16.0 - slope * 38.0;
    if (snowElev > 66.0 && rel > 46.0 && slope < 0.52) return this.mSnow;
    if (rel > 18.0 && rel < 62.0 && slope < 0.16) return this.mSteppe;
    if (rel > 10.0 && rel < 58.0 && slope > 0.34) return this.mCliff;
    if (rel + (tn - 0.5) * 16.0 > 46.0 || slope > 0.46) return tn > 0.52 ? this.mGraniteHi : this.mGranite;
    if (rel > 8.0 && slope < 0.52) return this.mForest;
    return tn > 0.52 ? this.mMeadowAlt : this.mMeadow;
  }

  emitClipped(dst, a, b, c) {
    const src = [a, b, c];
    let cnt = 0;
    for (let i = 0; i < 3; i++) if (src[i].hs >= 0) cnt++;
    if (cnt === 0) return;
    const emitTri = (p0, p1, p2) => {
      const e1 = [p1.p[0] - p0.p[0], p1.p[1] - p0.p[1], p1.p[2] - p0.p[2]];
      const e2 = [p2.p[0] - p0.p[0], p2.p[1] - p0.p[1], p2.p[2] - p0.p[2]];
      const cr = v3Cross(e1, e2);
      if (Math.hypot(cr[0], cr[1], cr[2]) < 1e-6) return;
      const v1 = cr[1] < 0 ? p2 : p1, v2 = cr[1] < 0 ? p1 : p2;
      const cx = (p0.p[0] + v1.p[0] + v2.p[0]) / 3.0;
      const cy = (p0.p[1] + v1.p[1] + v2.p[1]) / 3.0;
      const cz = (p0.p[2] + v1.p[2] + v2.p[2]) / 3.0;
      const ny = (p0.n[1] + v1.n[1] + v2.n[1]) / 3.0;
      const mtl = this.pickBiomeMtl(cx, cy, cz, ny);
      dst.push(new Triangle(p0.p, v1.p, v2.p, mtl).setNormals(p0.n, v1.n, v2.n));
    };
    if (cnt === 3) { emitTri(a, b, c); return; }
    const poly = [];
    for (let i = 0; i < 3; i++) {
      const cur = src[i], nxt = src[(i + 1) % 3];
      const ci = cur.hs >= 0, ni = nxt.hs >= 0;
      if (ci) poly.push(cur);
      if (ci !== ni) {
        const den = cur.hs - nxt.hs;
        const t = Math.abs(den) > 1e-6 ? clamp(cur.hs / den, 0, 1) : 0.5;
        poly.push({
          p: [cur.p[0] + (nxt.p[0] - cur.p[0]) * t, cur.p[1] + (nxt.p[1] - cur.p[1]) * t, cur.p[2] + (nxt.p[2] - cur.p[2]) * t],
          n: v3SafeNorm([cur.n[0] + (nxt.n[0] - cur.n[0]) * t, cur.n[1] + (nxt.n[1] - cur.n[1]) * t, cur.n[2] + (nxt.n[2] - cur.n[2]) * t], [0, 1, 0]),
          hs: 0.0
        });
      }
    }
    if (poly.length >= 3) emitTri(poly[0], poly[1], poly[2]);
    if (poly.length === 4) emitTri(poly[0], poly[2], poly[3]);
  }

  ensureChunk(chunkIx) {
    const cached = this.chunkCache.get(chunkIx);
    if (cached) {
      cached.lastUsed = this.frameCounter;
      return cached;
    }
    if (this.chunkCache.size >= this.maxCachedChunks) {
      let oldestKey = null, oldestUse = Infinity;
      for (const [k, v] of this.chunkCache.entries()) {
        if (v.lastUsed < oldestUse) { oldestUse = v.lastUsed; oldestKey = k; }
      }
      if (oldestKey !== null) this.chunkCache.delete(oldestKey);
    }

    const colsPerChunk = 10, cols = colsPerChunk + 1, rows = this.zs.length;
    const x0 = chunkIx * this.chunkWidth, x1 = (chunkIx + 1) * this.chunkWidth;
    const grid = new Array(cols * rows);
    for (let rz = 0; rz < rows; rz++) {
      const z = this.zs[rz], seaY = this.seaY0 - (z * z) / (2.0 * this.earthR), isShelf = rz <= 3;
      for (let cx = 0; cx < cols; cx++) {
        const x = (cx === colsPerChunk) ? x1 : (x0 + (x1 - x0) * (cx / colsPerChunk));
        if (isShelf) {
          grid[rz * cols + cx] = { p: [x, this.surfaceY, z], n: [0, 1, 0], hs: this.surfaceY - seaY };
        } else {
          const h = this.evalHeight(x, z);
          const epsX = 0.5 * (this.chunkWidth / colsPerChunk);
          const zPrev = this.zs[rz - 1];
          const zNext = (rz + 1 < rows) ? this.zs[rz + 1] : (z + (z - zPrev));
          const epsZ = Math.max(3.0, 0.25 * Math.abs(zPrev - zNext));
          const hl = this.evalHeight(x - epsX, z), hr = this.evalHeight(x + epsX, z);
          const hd = this.evalHeight(x, z - epsZ), hu = this.evalHeight(x, z + epsZ);
          grid[rz * cols + cx] = {
            p: [x, h, z],
            n: v3SafeNorm([(hl - hr) / (2.0 * epsX), 1.0, (hd - hu) / (2.0 * epsZ)], [0, 1, 0]),
            hs: h - seaY
          };
        }
      }
    }
    const tris = [];
    for (let rz = 0; rz < rows - 1; rz++) {
      for (let cx = 0; cx < colsPerChunk; cx++) {
        const v00 = grid[rz * cols + cx], v10 = grid[rz * cols + cx + 1];
        const v01 = grid[(rz + 1) * cols + cx], v11 = grid[(rz + 1) * cols + cx + 1];
        this.emitClipped(tris, v00, v01, v11);
        this.emitClipped(tris, v00, v11, v10);
      }
    }
    const entry = { lastUsed: this.frameCounter, tris };
    this.chunkCache.set(chunkIx, entry);
    return entry;
  }

  emitVisible(dst, bounds, cam) {
    this.frameCounter++;
    const distFar = Math.max(120.0, cam.position[2] - this.terrainFarZ);
    const halfX = Math.min(this.maxViewHalfX, Math.tan(cam.fov * 0.5) * distFar + 180.0);
    const ix0 = Math.floor((cam.position[0] - halfX) / this.chunkWidth);
    const ix1 = Math.floor((cam.position[0] + halfX) / this.chunkWidth);
    for (let ix = ix0; ix <= ix1; ix++) {
      const ts = this.ensureChunk(ix).tris;
      for (let k = 0; k < ts.length; k++) dst.push(ts[k]);
    }
    if (bounds.yMin < this.surfaceY) {
      const wz = this.slabBackZ - 0.02, tile = 6.0;
      const x0s = Math.floor((bounds.xMin - tile) / tile) * tile;
      const x1e = Math.ceil((bounds.xMax + tile) / tile) * tile;
      const y0s = Math.floor((bounds.yMin - tile) / tile) * tile;
      const yTop = this.surfaceY;
      for (let y0 = y0s; y0 < yTop - 1e-4; y0 += tile) {
        const y1 = Math.min(y0 + tile, yTop);
        const vt = 1.0 - (y1 - y0) / tile;
        for (let x0 = x0s; x0 < x1e - 1e-4; x0 += tile) {
          const x1 = x0 + tile;
          dst.push(new Triangle([x0, y0, wz], [x1, y0, wz], [x1, y1, wz], this.mSoilWall, [0, 1], [1, 1], [1, vt]).setNormals([0, 0, 1], [0, 0, 1], [0, 0, 1]));
          dst.push(new Triangle([x0, y0, wz], [x1, y1, wz], [x0, y1, wz], this.mSoilWall, [0, 1], [1, vt], [0, vt]).setNormals([0, 0, 1], [0, 0, 1], [0, 0, 1]));
        }
      }
    }
  }
}

class World {
  constructor(worldSeed = 0x20261223CAFEBABEn) {
    const seed = BigInt(worldSeed);
    this.worldSeed = seed;
    this.rng = new Rng(seed);
    this.materials = new MaterialManager();
    this.atlas = new BlockAtlas();
    this.grid = new WorldGrid(seed);
    this.pod = new Pod();
    this.gravels = new GravelSystem();
    this.fumes = new FumeSystem();
    this.camera = new CameraController();
    this.sky = createSkyState();
    this.bvh = new BVHBuilder();

    const sLo = Number(seed & 0xFFFFFFFFn) >>> 0;
    const sHi = Number((seed >> 32n) & 0xFFFFFFFFn) >>> 0;
    this.sky.seed = (skyPcg32((sLo ^ skyPcg32((sHi + 0x9E3779B9) >>> 0)) >>> 0) & 0x00FFFFFF) * (1024.0 / 16777216.0);

    this.grid.registerMaterials(this.materials);
    this.pod.registerMaterials(this.materials);
    this.gravels.registerMaterials(this.materials);
    this.fumes.registerMaterials(this.materials);
    this.farLandscape = new FarLandscapeMesh(this.materials, -24.0, -2.5, -36.0, seed);

    this.props = [];
    this.chimneys = [];
    this.chimneyAccum = 0;
    this.triangles = [];
    this.lights = [];
    this.width = 480;
    this.height = 270;
    this.timeOfDay = 15.0;
    this.dayCyclePaused = false;
    this.dayCycleSpeed = 24.0 / 240.0;
    this.cloudTime = 0;
    this.cuteSun = createCuteSunController();
    this.skyEvent = createSkyEventController();
    this.stationsLoaded = 0;
  }

  reset() {
    this.grid.clear(this.worldSeed);
    this.farLandscape.setSeed(this.worldSeed);
    this.gravels.clear();
    this.fumes.clear();
    this.chimneyAccum = 0;
    this.cuteSun = createCuteSunController();
    this.skyEvent = createSkyEventController();
    this.pod.resetPose([9.0, -21.0, 0.0]); // drillable Soil right beside MaintenancePlant
    this.camera.reset();
    this.camera.position = [6.0, -14.0, 42.0];
  }

  setTimeOfDay(hours) {
    this.timeOfDay = ((hours % 24) + 24) % 24;
    updateTimeOfDay(this.sky, this.timeOfDay);
  }

  setLivery(idx) {
    this.pod.setLivery(this.materials, idx);
  }

  loadAssetsAsync(loader, onUpdate) {
    // 1. Load all 16 50x50 block PNGs into the 4x4 atlas
    for (let id = 1; id < BLOCK_DEFS.length; id++) {
      const tileId = id - 1;
      const rel = "textures/blocks/" + BLOCK_DEFS[id].file;
      loader.loadImage(rel).then((img) => {
        if (img) {
          this.atlas.setTileFromImage(tileId, img);
          if (onUpdate) onUpdate();
        }
      });
    }
    // 2. Load all 5 3D surface stations (.obj + .mtl)
    const groundY = -4.0 * CONST.block_height;
    for (const sp of STATION_SPECS) {
      Promise.all([loader.fetchText(sp.obj), loader.fetchText(sp.mtl)]).then(([objTxt, mtlTxt]) => {
        if (!objTxt) return;
        const ox = (sp.gx + 0.5) * CONST.block_width;
        const origin = [ox, groundY, sp.zOff];
        const xf = sp.rotY !== 0 ? mat4Mul(mat4Translate(origin), mat4Rotate([0, 1, 0], sp.rotY)) : mat4Translate(origin);
        const parsed = parseObjModel(objTxt, mtlTxt, sp.label, xf, this.materials, true);
        if (parsed.tris.length > 0) {
          this.props.push({ label: sp.label, ...parsed });
          if (sp.chimneys) {
            for (const c of sp.chimneys) this.chimneys.push([origin[0] + c[0], origin[1] + c[1], origin[2] + c[2]]);
          }
          this.stationsLoaded++;
          if (onUpdate) onUpdate();
        }
      });
    }
  }

  computeVisibleBounds() {
    const cam = this.camera;
    const dist = Math.max(20.0, Math.abs(cam.position[2]));
    const halfH = Math.tan(cam.fov * 0.5) * dist * (this.height / Math.max(1, this.width)) + 24.0;
    const halfW = Math.tan(cam.fov * 0.5) * dist + 24.0;
    return {
      xMin: cam.position[0] - halfW,
      xMax: cam.position[0] + halfW,
      yMin: cam.position[1] - halfH,
      yMax: cam.position[1] + halfH
    };
  }

  advance(frameDt, input) {
    const clampedDt = Math.min(Math.max(frameDt, 0), 0.05);
    const bounds = this.computeVisibleBounds();
    let remaining = clampedDt;
    let peakDv = 0.0;
    while (remaining > 1e-9) {
      this.pod.resetForces();
      this.pod.computeForces(input);
      const safeDt = this.pod.getMaxSafeDt(remaining);
      const dt = Math.min(remaining, Math.max(safeDt, 1e-5));
      this.pod.updateVelocity(dt, input);
      const vx0 = this.pod.rb.velocity[0], vy0 = this.pod.rb.velocity[1];
      this.pod.updatePosition(dt, input, this.grid, this.gravels, this.fumes, this.rng);
      const dv = Math.hypot(this.pod.rb.velocity[0] - vx0, this.pod.rb.velocity[1] - vy0);
      if (dv > peakDv) peakDv = dv;
      this.gravels.update(dt, bounds);
      this.fumes.update(dt);
      remaining -= dt;
    }
    if (this.chimneys.length > 0) {
      this.chimneyAccum += clampedDt * 5.0;
      while (this.chimneyAccum >= 1.0) {
        this.chimneyAccum -= 1.0;
        const m = this.chimneys[this.rng.nextU32() % this.chimneys.length];
        if (m[0] >= bounds.xMin - 25 && m[0] <= bounds.xMax + 25 && m[1] >= bounds.yMin - 25 && m[1] <= bounds.yMax + 25) {
          this.fumes.spawn(m, [this.rng.range(0.4, 1.4), this.rng.range(2.4, 3.8), this.rng.range(-0.4, 0.4)], 0.65, 2.4, 0.24, 3.2, this.rng);
        }
      }
    }
    this.cloudTime += clampedDt;
    if (!this.dayCyclePaused) this.setTimeOfDay(this.timeOfDay + this.dayCycleSpeed * clampedDt);
    this.sky.cloud_time = this.cloudTime;
    let evJust = false;
    if (this.sky.enabled && this.pod.rb.position[1] > this.sky.surface_y - 12.0) {
      evJust = updateSkyEvent(this.skyEvent, clampedDt, this.sky.surface_y, this.sky.sun_sphere[0]);
    }
    const evPos = syncSkyEventToSky(this.skyEvent, this.sky);
    const diggingSurface = !!(this.pod.diggingCell && this.pod.diggingCell[1] >= -6);
    updateCuteSun(this.cuteSun, this.sky, clampedDt, this.pod.rb.position, this.pod.rb.velocity, diggingSurface, {
      hardImpact: peakDv,
      evActive: this.skyEvent.kind !== 0,
      evKind: this.skyEvent.kind,
      evPos,
      evJust
    });
    this.camera.updateFollow(this.pod.rb.position, this.pod.rb.velocity, clampedDt);
  }

  buildFrame(forWebGPU = false) {
    this.triangles.length = 0;
    this.lights.length = 0;
    const bounds = this.computeVisibleBounds();
    this.grid.emitVisibleTriangles(this.triangles, bounds);
    if (this.sky.enabled) {
      this.farLandscape.emitVisible(this.triangles, bounds, this.camera);
    }
    const margin = 20.0;
    for (let i = 0; i < this.props.length; i++) {
      const p = this.props[i];
      if (p.maxX >= bounds.xMin - margin && p.minX <= bounds.xMax + margin &&
          p.maxY >= bounds.yMin - margin && p.minY <= bounds.yMax + margin) {
        for (let k = 0; k < p.tris.length; k++) this.triangles.push(p.tris[k]);
      }
    }
    this.pod.emitTriangles(this.triangles);
    this.gravels.emitTriangles(this.triangles);
    this.fumes.emitTriangles(this.triangles);

    const sf = skySurfaceFactor(this.sky, this.pod.rb.position);
    const fillScale = this.sky.enabled ? (1.0 - 0.92 * sf) : 1.0;
    this.pod.emitLights(this.lights, fillScale);

    this.bvh.build(this.triangles, forWebGPU);
  }
}
