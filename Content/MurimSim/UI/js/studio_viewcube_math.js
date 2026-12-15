/* ============================================================================
   MurimSim — 3D ViewCube Geometry, Mannequin & Projection Math
   ============================================================================ */

(function (global) {
  "use strict";

  const W = 196;
  const H = 184;
  const S = 1.18;

  const CUBE_VERTS = [
    [-S, -S,  S], [ S, -S,  S], [ S,  S,  S], [-S,  S,  S], // front (+Z)
    [-S, -S, -S], [ S, -S, -S], [ S,  S, -S], [-S,  S, -S]  // back  (-Z)
  ];

  const CUBE_FACES = [
    { id: "front",  label: "FRONT",  verts: [0, 1, 2, 3], n: [ 0,  0,  1], yaw: 0,    pitch: 0   },
    { id: "back",   label: "BACK",   verts: [5, 4, 7, 6], n: [ 0,  0, -1], yaw: 180,  pitch: 0   },
    { id: "side_l", label: "LEFT",   verts: [1, 5, 6, 2], n: [ 1,  0,  0], yaw: 90,   pitch: 0   },
    { id: "side_r", label: "RIGHT",  verts: [4, 0, 3, 7], n: [-1,  0,  0], yaw: -90,  pitch: 0   },
    { id: "top",    label: "TOP",    verts: [3, 2, 6, 7], n: [ 0,  1,  0], yaw: null, pitch: 58  },
    { id: "bottom", label: "BOTTOM", verts: [4, 5, 1, 0], n: [ 0, -1,  0], yaw: null, pitch: -30 }
  ];

  const CUBE_EDGES = [
    [0,1],[1,2],[2,3],[3,0], [4,5],[5,6],[6,7],[7,4], [0,4],[1,5],[2,6],[3,7]
  ];

  const QUICK_VIEWS = [
    { id: "front",  lbl: "Frt", yaw: 0,    pitch: 0   },
    { id: "side_l", lbl: "Lft", yaw: 90,   pitch: 0   },
    { id: "side_r", lbl: "Rgt", yaw: -90,  pitch: 0   },
    { id: "back",   lbl: "Bck", yaw: 180,  pitch: 0   },
    { id: "top",    lbl: "Top", yaw: null, pitch: 58  },
    { id: "bottom", lbl: "Bot", yaw: null, pitch: -30 }
  ];

  const MANNEQUIN_LIMBS = [
    { type: "cap", a: [ 0.00,  0.46,  0.00], b: [ 0.00,  0.22,  0.01], r: 0.165, col: "#cfa96d" },
    { type: "cap", a: [ 0.00,  0.22,  0.00], b: [ 0.00, -0.02,  0.00], r: 0.135, col: "#bf975b" },
    { type: "cap", a: [-0.07, -0.05,  0.00], b: [ 0.07, -0.05,  0.00], r: 0.135, col: "#b48c52" },
    { type: "cap", a: [-0.23,  0.47,  0.00], b: [ 0.23,  0.47,  0.00], r: 0.088, col: "#d5b076" },
    { type: "cap", a: [ 0.00,  0.54,  0.00], b: [ 0.00,  0.64,  0.00], r: 0.068, col: "#d2ae74" },
    { type: "sph", p: [ 0.00,  0.76,  0.01], r: 0.145, col: "#e6c78d" },
    { type: "sph", p: [ 0.00,  0.75,  0.155], r: 0.036, col: "#fff0cb" },
    { type: "cap", a: [-0.06,  0.42,  0.145], b: [ 0.06,  0.42,  0.145], r: 0.028, col: "#f7dfa8" },
    { type: "cap", a: [-0.24,  0.45,  0.00], b: [-0.36,  0.18,  0.00], r: 0.062, col: "#c7a065" },
    { type: "cap", a: [-0.36,  0.18,  0.00], b: [-0.46, -0.09,  0.04], r: 0.050, col: "#bc955b" },
    { type: "sph", p: [-0.49, -0.14,  0.06], r: 0.046, col: "#dfb97e" },
    { type: "cap", a: [ 0.24,  0.45,  0.00], b: [ 0.36,  0.18,  0.00], r: 0.062, col: "#c7a065" },
    { type: "cap", a: [ 0.36,  0.18,  0.00], b: [ 0.46, -0.09,  0.04], r: 0.050, col: "#bc955b" },
    { type: "sph", p: [ 0.49, -0.14,  0.06], r: 0.046, col: "#dfb97e" },
    { type: "cap", a: [-0.11, -0.10,  0.00], b: [-0.13, -0.48,  0.01], r: 0.080, col: "#b89056" },
    { type: "cap", a: [-0.13, -0.48,  0.01], b: [-0.14, -0.84, -0.02], r: 0.060, col: "#a9824b" },
    { type: "cap", a: [-0.14, -0.88, -0.02], b: [-0.14, -0.89,  0.10], r: 0.046, col: "#d5b076" },
    { type: "cap", a: [ 0.11, -0.10,  0.00], b: [ 0.13, -0.48,  0.01], r: 0.080, col: "#b89056" },
    { type: "cap", a: [ 0.13, -0.48,  0.01], b: [ 0.14, -0.84, -0.02], r: 0.060, col: "#a9824b" },
    { type: "cap", a: [ 0.14, -0.88, -0.02], b: [ 0.14, -0.89,  0.10], r: 0.046, col: "#d5b076" }
  ];

  function rotPt(p, yawDeg, pitchDeg) {
    const yr = -yawDeg * Math.PI / 180;
    const pr = pitchDeg * Math.PI / 180;
    const cy = Math.cos(yr), sy = Math.sin(yr);
    const cp = Math.cos(pr), sp = Math.sin(pr);
    const x1 = p[0] * cy + p[2] * sy;
    const z1 = -p[0] * sy + p[2] * cy;
    const y2 = p[1] * cp - z1 * sp;
    const z2 = p[1] * sp + z1 * cp;
    return [x1, y2, z2];
  }

  function projPt(r) {
    const s = 220 / (4.9 - r[2]);
    return { x: W * 0.5 + r[0] * s, y: H * 0.5 + 2 - r[1] * s, z: r[2], s };
  }

  function pointInQuad(px, py, pts) {
    let inside = false;
    for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
      const xi = pts[i].x, yi = pts[i].y, xj = pts[j].x, yj = pts[j].y;
      const intersect = ((yi > py) !== (yj > py)) && (px < (xj - xi) * (py - yi) / ((yj - yi) || 1e-6) + xi);
      if (intersect) inside = !inside;
    }
    return inside;
  }

  function shadeHex(hex, factor) {
    const n = parseInt(hex.slice(1), 16);
    const r = Math.min(255, Math.max(0, Math.round(((n >> 16) & 255) * factor)));
    const g = Math.min(255, Math.max(0, Math.round(((n >> 8) & 255) * factor)));
    const b = Math.min(255, Math.max(0, Math.round((n & 255) * factor)));
    return `rgb(${r},${g},${b})`;
  }

  function describeAngle(yaw, pitch) {
    if (pitch > 36) return `TOP · ${Math.round(pitch)}°`;
    if (pitch < -20) return `BOTTOM · ${Math.round(pitch)}°`;
    const y = ((yaw + 180) % 360 + 360) % 360 - 180;
    const ay = Math.abs(y);
    let dir = "FRONT";
    if (ay < 22) dir = "FRONT";
    else if (ay > 158) dir = "BACK";
    else if (y > 68 && y < 112) dir = "LEFT";
    else if (y < -68 && y > -112) dir = "RIGHT";
    else if (y >= 22 && y <= 68) dir = "FRONT-L";
    else if (y <= -22 && y >= -68) dir = "FRONT-R";
    else if (y >= 112) dir = "BACK-L";
    else dir = "BACK-R";
    return `${dir} · ${Math.round(y)}°`;
  }

  global.MurimViewCubeMath = {
    W, H, CUBE_VERTS, CUBE_FACES, CUBE_EDGES, QUICK_VIEWS, MANNEQUIN_LIMBS,
    rotPt, projPt, pointInQuad, shadeHex, describeAngle
  };
})(window);
