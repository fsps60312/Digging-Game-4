// ============================================================================
// Binned SAH BVH2 -> WebGL2 RGBA32F & WebGPU 64B Conservative FP16 SoA BVH4
// ============================================================================
class BVHBuilder {
  constructor() {
    this.maxNodes = 0;
    this.nodeCount = 0;
    this.node4Count = 0;
    this.triCount = 0;
    this.leafSize = 4;
    this.numBins = 12;

    // WebGL2 RGBA32F textures:
    //   bvhData:     2 texels/node (8 floats)
    //   triGeomData: 3 texels/tri  (12 floats: v0, e1, e2)
    //   triAttrData: 5 texels/tri  (20 floats: uv0.xy/uv1.xy, uv2.xy/mtl/alphaScale, n0.xyz/hasN, n1, n2)
    this.bvhData = new Float32Array(0);
    this.triGeomData = new Float32Array(0);
    this.triAttrData = new Float32Array(0);

    // WebGPU storage buffers (exact native Digging Game 4 binary ABI):
    //   bvh4Data:  16 u32/node (64 bytes: bx, by, bz, child)
    //   triGeom36:  9 f32/tri  (36 bytes: v0, e1, e2)
    //   triAttr80: 20 f32/tri  (80 bytes: uv0, uv1, uv2, mtl_i32, alphaScale, n0..n2)
    this.bvh4Raw = new ArrayBuffer(0);
    this.bvh4U32 = new Uint32Array(0);
    this.bvh4I32 = new Int32Array(0);
    this.triGeom36 = new Float32Array(0);
    this.triAttr80Raw = new ArrayBuffer(0);
    this.triAttr80F32 = new Float32Array(0);
    this.triAttr80I32 = new Int32Array(0);

    // Reusable build scratch
    this.indices = new Int32Array(0);
    this.triMinX = new Float32Array(0); this.triMinY = new Float32Array(0); this.triMinZ = new Float32Array(0);
    this.triMaxX = new Float32Array(0); this.triMaxY = new Float32Array(0); this.triMaxZ = new Float32Array(0);
    this.triCX = new Float32Array(0);   this.triCY = new Float32Array(0);   this.triCZ = new Float32Array(0);
    this.nodeMinX = new Float32Array(0); this.nodeMinY = new Float32Array(0); this.nodeMinZ = new Float32Array(0);
    this.nodeMaxX = new Float32Array(0); this.nodeMaxY = new Float32Array(0); this.nodeMaxZ = new Float32Array(0);
    this.nodeLeftFirst = new Int32Array(0);
    this.nodeTriCount = new Int32Array(0);

    this.binMinX = new Float32Array(12); this.binMinY = new Float32Array(12); this.binMinZ = new Float32Array(12);
    this.binMaxX = new Float32Array(12); this.binMaxY = new Float32Array(12); this.binMaxZ = new Float32Array(12);
    this.binCount = new Int32Array(12);
    this.leftArea = new Float32Array(11); this.leftCount = new Int32Array(11);
    this.stackNode = new Int32Array(128); this.stackStart = new Int32Array(128); this.stackEnd = new Int32Array(128);
    this.c4StackB4 = new Int32Array(256); this.c4StackB2 = new Int32Array(256);
    this.chList = new Int32Array(8);
  }

  ensureTriCap(n) {
    if (this.indices.length >= n) return;
    let cap = Math.max(256, this.indices.length);
    while (cap < n) cap *= 2;
    this.indices = new Int32Array(cap);
    this.triMinX = new Float32Array(cap); this.triMinY = new Float32Array(cap); this.triMinZ = new Float32Array(cap);
    this.triMaxX = new Float32Array(cap); this.triMaxY = new Float32Array(cap); this.triMaxZ = new Float32Array(cap);
    this.triCX = new Float32Array(cap);   this.triCY = new Float32Array(cap);   this.triCZ = new Float32Array(cap);
    this.triGeomData = new Float32Array(cap * 12);
    this.triAttrData = new Float32Array(cap * 20);
    this.triGeom36 = new Float32Array(cap * 9);
    this.triAttr80Raw = new ArrayBuffer(cap * 80);
    this.triAttr80F32 = new Float32Array(this.triAttr80Raw);
    this.triAttr80I32 = new Int32Array(this.triAttr80Raw);
  }

  ensureNodeCap(m) {
    if (this.maxNodes >= m) return;
    let cap = Math.max(256, this.maxNodes);
    while (cap < m) cap *= 2;
    this.maxNodes = cap;
    this.nodeMinX = new Float32Array(cap); this.nodeMinY = new Float32Array(cap); this.nodeMinZ = new Float32Array(cap);
    this.nodeMaxX = new Float32Array(cap); this.nodeMaxY = new Float32Array(cap); this.nodeMaxZ = new Float32Array(cap);
    this.nodeLeftFirst = new Int32Array(cap);
    this.nodeTriCount = new Int32Array(cap);
    this.bvhData = new Float32Array(cap * 8);
    this.bvh4Raw = new ArrayBuffer(cap * 64);
    this.bvh4U32 = new Uint32Array(this.bvh4Raw);
    this.bvh4I32 = new Int32Array(this.bvh4Raw);
  }

  build(tris, forWebGPU = false) {
    const n = tris.length;
    this.triCount = n;
    if (n === 0) {
      this.ensureNodeCap(2);
      this.nodeCount = 1;
      this.node4Count = 1;
      this.bvhData.fill(0, 0, 8);
      this.bvh4U32.fill(0, 0, 16);
      return;
    }

    this.ensureTriCap(n);
    this.ensureNodeCap(2 * n + 4);

    for (let i = 0; i < n; i++) {
      const t = tris[i];
      const a = t.v0, b = t.v1, c = t.v2;
      const mnx = Math.min(a[0], b[0], c[0]), mxx = Math.max(a[0], b[0], c[0]);
      const mny = Math.min(a[1], b[1], c[1]), mxy = Math.max(a[1], b[1], c[1]);
      const mnz = Math.min(a[2], b[2], c[2]), mxz = Math.max(a[2], b[2], c[2]);
      this.triMinX[i] = mnx; this.triMaxX[i] = mxx;
      this.triMinY[i] = mny; this.triMaxY[i] = mxy;
      this.triMinZ[i] = mnz; this.triMaxZ[i] = mxz;
      this.triCX[i] = (mnx + mxx) * 0.5;
      this.triCY[i] = (mny + mxy) * 0.5;
      this.triCZ[i] = (mnz + mxz) * 0.5;
      this.indices[i] = i;
    }

    // Iterative top-down Binned SAH BVH2 construction
    this.nodeCount = 1;
    let sp = 0;
    this.stackNode[sp] = 0; this.stackStart[sp] = 0; this.stackEnd[sp] = n; sp++;

    const B = this.numBins;
    const invB = 1.0 / B;

    while (sp > 0) {
      sp--;
      const nodeIdx = this.stackNode[sp];
      const start = this.stackStart[sp];
      const end = this.stackEnd[sp];
      const count = end - start;

      let mnx = Infinity, mny = Infinity, mnz = Infinity;
      let mxx = -Infinity, mxy = -Infinity, mxz = -Infinity;
      let cmnx = Infinity, cmny = Infinity, cmnz = Infinity;
      let cmxx = -Infinity, cmxy = -Infinity, cmxz = -Infinity;

      for (let i = start; i < end; i++) {
        const ti = this.indices[i];
        if (this.triMinX[ti] < mnx) mnx = this.triMinX[ti];
        if (this.triMinY[ti] < mny) mny = this.triMinY[ti];
        if (this.triMinZ[ti] < mnz) mnz = this.triMinZ[ti];
        if (this.triMaxX[ti] > mxx) mxx = this.triMaxX[ti];
        if (this.triMaxY[ti] > mxy) mxy = this.triMaxY[ti];
        if (this.triMaxZ[ti] > mxz) mxz = this.triMaxZ[ti];
        if (this.triCX[ti] < cmnx) cmnx = this.triCX[ti];
        if (this.triCY[ti] < cmny) cmny = this.triCY[ti];
        if (this.triCZ[ti] < cmnz) cmnz = this.triCZ[ti];
        if (this.triCX[ti] > cmxx) cmxx = this.triCX[ti];
        if (this.triCY[ti] > cmxy) cmxy = this.triCY[ti];
        if (this.triCZ[ti] > cmxz) cmxz = this.triCZ[ti];
      }

      this.nodeMinX[nodeIdx] = mnx; this.nodeMinY[nodeIdx] = mny; this.nodeMinZ[nodeIdx] = mnz;
      this.nodeMaxX[nodeIdx] = mxx; this.nodeMaxY[nodeIdx] = mxy; this.nodeMaxZ[nodeIdx] = mxz;

      if (count <= this.leafSize) {
        this.nodeLeftFirst[nodeIdx] = start;
        this.nodeTriCount[nodeIdx] = count;
        continue;
      }

      const dx = mxx - mnx, dy = mxy - mny, dz = mxz - mnz;
      const parentArea = dx * dy + dy * dz + dz * dx;
      let bestCost = count;
      let bestAxis = -1;
      let bestSplit = 0;

      for (let axis = 0; axis < 3; axis++) {
        const cmin = axis === 0 ? cmnx : (axis === 1 ? cmny : cmnz);
        const cmax = axis === 0 ? cmxx : (axis === 1 ? cmxy : cmxz);
        const ext = cmax - cmin;
        if (ext <= 1e-6) continue;
        const scale = B / ext;

        this.binCount.fill(0);
        for (let b = 0; b < B; b++) {
          this.binMinX[b] = Infinity;  this.binMinY[b] = Infinity;  this.binMinZ[b] = Infinity;
          this.binMaxX[b] = -Infinity; this.binMaxY[b] = -Infinity; this.binMaxZ[b] = -Infinity;
        }
        for (let i = start; i < end; i++) {
          const ti = this.indices[i];
          const cv = axis === 0 ? this.triCX[ti] : (axis === 1 ? this.triCY[ti] : this.triCZ[ti]);
          let bi = Math.floor((cv - cmin) * scale);
          if (bi >= B) bi = B - 1;
          if (bi < 0) bi = 0;
          this.binCount[bi]++;
          if (this.triMinX[ti] < this.binMinX[bi]) this.binMinX[bi] = this.triMinX[ti];
          if (this.triMinY[ti] < this.binMinY[bi]) this.binMinY[bi] = this.triMinY[ti];
          if (this.triMinZ[ti] < this.binMinZ[bi]) this.binMinZ[bi] = this.triMinZ[ti];
          if (this.triMaxX[ti] > this.binMaxX[bi]) this.binMaxX[bi] = this.triMaxX[ti];
          if (this.triMaxY[ti] > this.binMaxY[bi]) this.binMaxY[bi] = this.triMaxY[ti];
          if (this.triMaxZ[ti] > this.binMaxZ[bi]) this.binMaxZ[bi] = this.triMaxZ[ti];
        }

        let lmnx = Infinity, lmny = Infinity, lmnz = Infinity;
        let lmxx = -Infinity, lmxy = -Infinity, lmxz = -Infinity;
        let lcnt = 0;
        for (let b = 0; b < B - 1; b++) {
          if (this.binCount[b] > 0) {
            lcnt += this.binCount[b];
            if (this.binMinX[b] < lmnx) lmnx = this.binMinX[b];
            if (this.binMinY[b] < lmny) lmny = this.binMinY[b];
            if (this.binMinZ[b] < lmnz) lmnz = this.binMinZ[b];
            if (this.binMaxX[b] > lmxx) lmxx = this.binMaxX[b];
            if (this.binMaxY[b] > lmxy) lmxy = this.binMaxY[b];
            if (this.binMaxZ[b] > lmxz) lmxz = this.binMaxZ[b];
          }
          this.leftCount[b] = lcnt;
          this.leftArea[b] = lcnt > 0
            ? ((lmxx - lmnx) * (lmxy - lmny) + (lmxy - lmny) * (lmxz - lmnz) + (lmxz - lmnz) * (lmxx - lmnx))
            : 0;
        }

        let rmnx = Infinity, rmny = Infinity, rmnz = Infinity;
        let rmxx = -Infinity, rmxy = -Infinity, rmxz = -Infinity;
        let rcnt = 0;
        for (let b = B - 1; b > 0; b--) {
          if (this.binCount[b] > 0) {
            rcnt += this.binCount[b];
            if (this.binMinX[b] < rmnx) rmnx = this.binMinX[b];
            if (this.binMinY[b] < rmny) rmny = this.binMinY[b];
            if (this.binMinZ[b] < rmnz) rmnz = this.binMinZ[b];
            if (this.binMaxX[b] > rmxx) rmxx = this.binMaxX[b];
            if (this.binMaxY[b] > rmxy) rmxy = this.binMaxY[b];
            if (this.binMaxZ[b] > rmxz) rmxz = this.binMaxZ[b];
          }
          const lc = this.leftCount[b - 1];
          if (lc === 0 || rcnt === 0) continue;
          const ra = (rmxx - rmnx) * (rmxy - rmny) + (rmxy - rmny) * (rmxz - rmnz) + (rmxz - rmnz) * (rmxx - rmnx);
          const cost = 1.0 + (lc * this.leftArea[b - 1] + rcnt * ra) / Math.max(parentArea, 1e-12);
          if (cost < bestCost) {
            bestCost = cost;
            bestAxis = axis;
            bestSplit = cmin + ext * (b * invB);
          }
        }
      }

      if (bestAxis === -1) {
        this.nodeLeftFirst[nodeIdx] = start;
        this.nodeTriCount[nodeIdx] = count;
        continue;
      }

      let mid = start;
      let hi = end - 1;
      while (mid <= hi) {
        const ti = this.indices[mid];
        const cv = bestAxis === 0 ? this.triCX[ti] : (bestAxis === 1 ? this.triCY[ti] : this.triCZ[ti]);
        if (cv < bestSplit) {
          mid++;
        } else {
          this.indices[mid] = this.indices[hi];
          this.indices[hi] = ti;
          hi--;
        }
      }
      if (mid === start || mid === end) mid = start + (count >> 1);

      const leftIdx = this.nodeCount++;
      const rightIdx = this.nodeCount++;
      this.nodeLeftFirst[nodeIdx] = leftIdx;
      this.nodeTriCount[nodeIdx] = 0;

      this.stackNode[sp] = rightIdx; this.stackStart[sp] = mid;   this.stackEnd[sp] = end; sp++;
      this.stackNode[sp] = leftIdx;  this.stackStart[sp] = start; this.stackEnd[sp] = mid; sp++;
    }

    // Pack reordered triangle geometry & attributes (hot/cold split)
    if (!forWebGPU) {
      for (let i = 0; i < this.nodeCount; i++) {
        const o = i * 8;
        this.bvhData[o]     = this.nodeMinX[i];
        this.bvhData[o + 1] = this.nodeMinY[i];
        this.bvhData[o + 2] = this.nodeMinZ[i];
        this.bvhData[o + 3] = this.nodeLeftFirst[i];
        this.bvhData[o + 4] = this.nodeMaxX[i];
        this.bvhData[o + 5] = this.nodeMaxY[i];
        this.bvhData[o + 6] = this.nodeMaxZ[i];
        this.bvhData[o + 7] = this.nodeTriCount[i];
      }
      for (let i = 0; i < n; i++) {
        const t = tris[this.indices[i]];
        const v0 = t.v0, v1 = t.v1, v2 = t.v2;
        const go = i * 12;
        this.triGeomData[go]     = v0[0]; this.triGeomData[go + 1] = v0[1]; this.triGeomData[go + 2] = v0[2]; this.triGeomData[go + 3] = 0;
        this.triGeomData[go + 4] = v1[0] - v0[0]; this.triGeomData[go + 5] = v1[1] - v0[1]; this.triGeomData[go + 6] = v1[2] - v0[2]; this.triGeomData[go + 7] = 0;
        this.triGeomData[go + 8] = v2[0] - v0[0]; this.triGeomData[go + 9] = v2[1] - v0[1]; this.triGeomData[go + 10]= v2[2] - v0[2]; this.triGeomData[go + 11]= 0;

        const ao = i * 20;
        this.triAttrData[ao]     = t.uv0[0]; this.triAttrData[ao + 1] = t.uv0[1];
        this.triAttrData[ao + 2] = t.uv1[0]; this.triAttrData[ao + 3] = t.uv1[1];
        this.triAttrData[ao + 4] = t.uv2[0]; this.triAttrData[ao + 5] = t.uv2[1];
        this.triAttrData[ao + 6] = t.material_id;
        this.triAttrData[ao + 7] = t.alpha_scale;
        if (t.has_normals) {
          this.triAttrData[ao + 8]  = t.n0[0]; this.triAttrData[ao + 9]  = t.n0[1]; this.triAttrData[ao + 10] = t.n0[2]; this.triAttrData[ao + 11] = 1.0;
          this.triAttrData[ao + 12] = t.n1[0]; this.triAttrData[ao + 13] = t.n1[1]; this.triAttrData[ao + 14] = t.n1[2]; this.triAttrData[ao + 15] = 0.0;
          this.triAttrData[ao + 16] = t.n2[0]; this.triAttrData[ao + 17] = t.n2[1]; this.triAttrData[ao + 18] = t.n2[2]; this.triAttrData[ao + 19] = 0.0;
        } else {
          this.triAttrData[ao + 11] = 0.0;
        }
      }
    } else {
      for (let i = 0; i < n; i++) {
        const t = tris[this.indices[i]];
        const v0 = t.v0, v1 = t.v1, v2 = t.v2;
        const go = i * 9;
        this.triGeom36[go]     = v0[0]; this.triGeom36[go + 1] = v0[1]; this.triGeom36[go + 2] = v0[2];
        this.triGeom36[go + 3] = v1[0] - v0[0]; this.triGeom36[go + 4] = v1[1] - v0[1]; this.triGeom36[go + 5] = v1[2] - v0[2];
        this.triGeom36[go + 6] = v2[0] - v0[0]; this.triGeom36[go + 7] = v2[1] - v0[1]; this.triGeom36[go + 8] = v2[2] - v0[2];

        const ao = i * 20;
        this.triAttr80F32[ao]     = t.uv0[0]; this.triAttr80F32[ao + 1] = t.uv0[1];
        this.triAttr80F32[ao + 2] = t.uv1[0]; this.triAttr80F32[ao + 3] = t.uv1[1];
        this.triAttr80F32[ao + 4] = t.uv2[0]; this.triAttr80F32[ao + 5] = t.uv2[1];
        this.triAttr80I32[ao + 6] = t.material_id | 0;
        this.triAttr80F32[ao + 7] = t.alpha_scale;
        if (t.has_normals) {
          this.triAttr80F32[ao + 8]  = t.n0[0]; this.triAttr80F32[ao + 9]  = t.n0[1]; this.triAttr80F32[ao + 10] = t.n0[2]; this.triAttr80F32[ao + 11] = 1.0;
          this.triAttr80F32[ao + 12] = t.n1[0]; this.triAttr80F32[ao + 13] = t.n1[1]; this.triAttr80F32[ao + 14] = t.n1[2]; this.triAttr80F32[ao + 15] = 0.0;
          this.triAttr80F32[ao + 16] = t.n2[0]; this.triAttr80F32[ao + 17] = t.n2[1]; this.triAttr80F32[ao + 18] = t.n2[2]; this.triAttr80F32[ao + 19] = 0.0;
        } else {
          this.triAttr80F32[ao + 11] = 0.0;
        }
      }
      this.collapseToBVH4();
    }
  }

  collapseToBVH4() {
    // Collapse BVH2 top-down into 64B conservative FP16 SoA BVH4 nodes
    const encodeLeaf = (b2) => {
      const first = this.nodeLeftFirst[b2];
      const cnt = this.nodeTriCount[b2];
      return (~((cnt << 24) | first)) | 0;
    };
    const areaOf = (b2) => {
      const dx = this.nodeMaxX[b2] - this.nodeMinX[b2];
      const dy = this.nodeMaxY[b2] - this.nodeMinY[b2];
      const dz = this.nodeMaxZ[b2] - this.nodeMinZ[b2];
      return dx * dy + dy * dz + dz * dx;
    };

    if (this.nodeTriCount[0] > 0) {
      // Single-leaf root wrapped in a 1-child BVH4 root
      this.node4Count = 1;
      const u = this.bvh4U32, ci = this.bvh4I32;
      u.fill(0, 0, 16);
      const lx = floatToHalfConservative(this.nodeMinX[0], true);
      const hx = floatToHalfConservative(this.nodeMaxX[0], false);
      const ly = floatToHalfConservative(this.nodeMinY[0], true);
      const hy = floatToHalfConservative(this.nodeMaxY[0], false);
      const lz = floatToHalfConservative(this.nodeMinZ[0], true);
      const hz = floatToHalfConservative(this.nodeMaxZ[0], false);
      u[0] = lx; u[2] = hx; u[4] = ly; u[6] = hy; u[8] = lz; u[10] = hz;
      ci[12] = encodeLeaf(0);
      return;
    }

    this.node4Count = 1;
    let sp = 0;
    this.c4StackB4[sp] = 0;
    this.c4StackB2[sp] = 0;
    sp++;

    while (sp > 0) {
      sp--;
      const b4 = this.c4StackB4[sp];
      const b2 = this.c4StackB2[sp];
      const lf = this.nodeLeftFirst[b2];
      let cCount = 2;
      this.chList[0] = lf;
      this.chList[1] = lf + 1;

      // Expand largest-area internal child until up to 4 children
      while (cCount < 4) {
        let bestIdx = -1, bestArea = -1;
        for (let k = 0; k < cCount; k++) {
          const ch = this.chList[k];
          if (this.nodeTriCount[ch] === 0) {
            const a = areaOf(ch);
            if (a > bestArea) { bestArea = a; bestIdx = k; }
          }
        }
        if (bestIdx < 0) break;
        const expNode = this.chList[bestIdx];
        const elf = this.nodeLeftFirst[expNode];
        this.chList[bestIdx] = elf;
        this.chList[cCount++] = elf + 1;
      }

      const off = b4 * 16;
      const u = this.bvh4U32;
      const ci = this.bvh4I32;
      let mnx0 = 0, mnx1 = 0, mnx2 = 0, mnx3 = 0, mxx0 = 0, mxx1 = 0, mxx2 = 0, mxx3 = 0;
      let mny0 = 0, mny1 = 0, mny2 = 0, mny3 = 0, mxy0 = 0, mxy1 = 0, mxy2 = 0, mxy3 = 0;
      let mnz0 = 0, mnz1 = 0, mnz2 = 0, mnz3 = 0, mxz0 = 0, mxz1 = 0, mxz2 = 0, mxz3 = 0;
      ci[off + 12] = 0; ci[off + 13] = 0; ci[off + 14] = 0; ci[off + 15] = 0;

      for (let k = 0; k < cCount; k++) {
        const ch = this.chList[k];
        const lx = floatToHalfConservative(this.nodeMinX[ch], true);
        const hx = floatToHalfConservative(this.nodeMaxX[ch], false);
        const ly = floatToHalfConservative(this.nodeMinY[ch], true);
        const hy = floatToHalfConservative(this.nodeMaxY[ch], false);
        const lz = floatToHalfConservative(this.nodeMinZ[ch], true);
        const hz = floatToHalfConservative(this.nodeMaxZ[ch], false);
        if (k === 0) { mnx0 = lx; mxx0 = hx; mny0 = ly; mxy0 = hy; mnz0 = lz; mxz0 = hz; }
        else if (k === 1) { mnx1 = lx; mxx1 = hx; mny1 = ly; mxy1 = hy; mnz1 = lz; mxz1 = hz; }
        else if (k === 2) { mnx2 = lx; mxx2 = hx; mny2 = ly; mxy2 = hy; mnz2 = lz; mxz2 = hz; }
        else { mnx3 = lx; mxx3 = hx; mny3 = ly; mxy3 = hy; mnz3 = lz; mxz3 = hz; }

        if (this.nodeTriCount[ch] > 0) {
          ci[off + 12 + k] = encodeLeaf(ch);
        } else {
          const nextB4 = this.node4Count++;
          ci[off + 12 + k] = nextB4;
          this.c4StackB4[sp] = nextB4;
          this.c4StackB2[sp] = ch;
          sp++;
        }
      }

      u[off + 0] = (mnx0 | (mnx1 << 16)) >>> 0; u[off + 1] = (mnx2 | (mnx3 << 16)) >>> 0;
      u[off + 2] = (mxx0 | (mxx1 << 16)) >>> 0; u[off + 3] = (mxx2 | (mxx3 << 16)) >>> 0;
      u[off + 4] = (mny0 | (mny1 << 16)) >>> 0; u[off + 5] = (mny2 | (mny3 << 16)) >>> 0;
      u[off + 6] = (mxy0 | (mxy1 << 16)) >>> 0; u[off + 7] = (mxy2 | (mxy3 << 16)) >>> 0;
      u[off + 8] = (mnz0 | (mnz1 << 16)) >>> 0; u[off + 9] = (mnz2 | (mnz3 << 16)) >>> 0;
      u[off + 10]= (mxz0 | (mxz1 << 16)) >>> 0; u[off + 11]= (mxz2 | (mxz3 << 16)) >>> 0;
    }
  }
}
