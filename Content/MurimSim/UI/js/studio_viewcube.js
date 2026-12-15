/* ============================================================================
   MurimSim — Interactive 3D Human-in-ViewCube Camera Orientation Gizmo
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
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

  global.MurimViewCube = {
    create: function (getPose, setPose, onStudioSync) {
      const card = document.createElement("div");
      card.className = "viewcube-card";

      const canvas = document.createElement("canvas");
      canvas.className = "viewcube-canvas";
      const dpr = Math.min(global.devicePixelRatio || 2, 2);
      canvas.width = W * dpr;
      canvas.height = H * dpr;
      card.appendChild(canvas);

      const metaBar = document.createElement("div");
      metaBar.className = "viewcube-meta-bar";
      const angleBadge = document.createElement("span");
      angleBadge.className = "viewcube-angle-badge";
      const panBtn = document.createElement("button");
      panBtn.type = "button";
      panBtn.className = "viewcube-pan-pill";
      panBtn.textContent = "Center Pan";
      panBtn.style.display = "none";
      panBtn.onclick = async () => {
        const s = await Core.callBridge("resetcamerapan");
        if (s) {
          if (onStudioSync) onStudioSync(s);
          const p = getPose();
          setPose({ ...p, panX: 0, panY: 0 });
          draw();
        }
      };
      metaBar.appendChild(angleBadge);
      metaBar.appendChild(panBtn);
      card.appendChild(metaBar);

      const hints = document.createElement("div");
      hints.className = "viewcube-hints";
      hints.innerHTML = `<b>RMB</b> Orbit · <b>MMB</b> Drag Pan · <b>Wheel</b> Zoom`;
      card.appendChild(hints);

      const quickRow = document.createElement("div");
      quickRow.className = "viewcube-quick-row";
      QUICK_VIEWS.forEach((q) => {
        const qb = document.createElement("button");
        qb.type = "button";
        qb.className = "mini-pill viewcube-quick-btn";
        qb.textContent = q.lbl;
        qb.onclick = async () => {
          const cur = getPose();
          const ty = q.yaw !== null ? q.yaw : cur.yaw;
          setPose({ ...cur, yaw: ty, pitch: q.pitch });
          draw();
          await Core.callBridge("setcameraorbit", ty, q.pitch);
        };
        quickRow.appendChild(qb);
      });
      card.appendChild(quickRow);

      const ctx = canvas.getContext("2d");
      let hoveredFaceId = null;
      let isDragging = false;
      let didDragMove = false;
      let lastPtrX = 0, lastPtrY = 0;
      let projectedFrontFaces = [];

      function draw() {
        const pose = getPose();
        const yaw = pose.yaw || 0;
        const pitch = pose.pitch || 0;

        ctx.save();
        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.clearRect(0, 0, W, H);

        const rv = CUBE_VERTS.map((v) => rotPt(v, yaw, pitch));
        const pv = rv.map(projPt);

        const facesEval = CUBE_FACES.map((f) => {
          const rn = rotPt(f.n, yaw, pitch);
          const qPts = f.verts.map((vi) => pv[vi]);
          const avgZ = f.verts.reduce((acc, vi) => acc + rv[vi][2], 0) / 4;
          const center = {
            x: qPts.reduce((a, p) => a + p.x, 0) / 4,
            y: qPts.reduce((a, p) => a + p.y, 0) / 4
          };
          return { ...f, nz: rn[2], avgZ, qPts, center };
        });

        const backFaces = facesEval.filter((f) => f.nz <= 0).sort((a, b) => a.avgZ - b.avgZ);
        const frontFaces = facesEval.filter((f) => f.nz > 0).sort((a, b) => a.avgZ - b.avgZ);
        projectedFrontFaces = frontFaces;

        // Back interior walls
        backFaces.forEach((f) => {
          ctx.beginPath();
          ctx.moveTo(f.qPts[0].x, f.qPts[0].y);
          for (let i = 1; i < 4; i++) ctx.lineTo(f.qPts[i].x, f.qPts[i].y);
          ctx.closePath();
          ctx.fillStyle = f.id === "bottom" ? "rgba(201, 166, 107, 0.08)" : "rgba(18, 22, 30, 0.42)";
          ctx.fill();
          ctx.strokeStyle = "rgba(201, 166, 107, 0.16)";
          ctx.lineWidth = 1;
          ctx.stroke();
        });

        // Floor orientation crosshair
        const f0 = projPt(rotPt([0, -0.94, 0], yaw, pitch));
        const fFwd = projPt(rotPt([0, -0.94, 0.68], yaw, pitch));
        const fL = projPt(rotPt([0.45, -0.94, 0], yaw, pitch));
        const fR = projPt(rotPt([-0.45, -0.94, 0], yaw, pitch));
        ctx.beginPath();
        ctx.moveTo(fL.x, fL.y); ctx.lineTo(fR.x, fR.y);
        ctx.strokeStyle = "rgba(201, 166, 107, 0.22)";
        ctx.lineWidth = 1;
        ctx.stroke();
        ctx.beginPath();
        ctx.moveTo(f0.x, f0.y); ctx.lineTo(fFwd.x, fFwd.y);
        ctx.strokeStyle = "rgba(235, 198, 128, 0.65)";
        ctx.lineWidth = 1.6;
        ctx.stroke();

        // Z-sorted 3D volumetric mannequin
        const drawItems = MANNEQUIN_LIMBS.map((item) => {
          if (item.type === "sph") {
            const rp = rotPt(item.p, yaw, pitch);
            const pp = projPt(rp);
            return { type: "sph", z: rp[2], pp, r: item.r * pp.s, col: item.col };
          }
          const ra = rotPt(item.a, yaw, pitch), rb = rotPt(item.b, yaw, pitch);
          const pa = projPt(ra), pb = projPt(rb);
          return { type: "cap", z: (ra[2] + rb[2]) * 0.5, pa, pb, r: item.r * ((pa.s + pb.s) * 0.5), col: item.col };
        }).sort((a, b) => a.z - b.z);

        drawItems.forEach((it) => {
          const depthShade = 0.72 + Math.max(0, Math.min(1, (it.z + 0.8) / 1.6)) * 0.42;
          if (it.type === "cap") {
            ctx.beginPath(); ctx.moveTo(it.pa.x, it.pa.y); ctx.lineTo(it.pb.x, it.pb.y);
            ctx.lineCap = "round"; ctx.lineWidth = it.r * 2 + 1.6; ctx.strokeStyle = "rgba(18, 14, 10, 0.55)"; ctx.stroke();
            ctx.beginPath(); ctx.moveTo(it.pa.x, it.pa.y); ctx.lineTo(it.pb.x, it.pb.y);
            ctx.lineWidth = it.r * 2; ctx.strokeStyle = shadeHex(it.col, depthShade); ctx.stroke();
            ctx.beginPath();
            ctx.moveTo(it.pa.x - it.r * 0.25, it.pa.y - it.r * 0.25);
            ctx.lineTo(it.pb.x - it.r * 0.25, it.pb.y - it.r * 0.25);
            ctx.lineWidth = Math.max(1, it.r * 0.52); ctx.strokeStyle = "rgba(255, 245, 218, 0.28)"; ctx.stroke();
          } else {
            const grad = ctx.createRadialGradient(
              it.pp.x - it.r * 0.32, it.pp.y - it.r * 0.35, it.r * 0.12,
              it.pp.x, it.pp.y, it.r
            );
            grad.addColorStop(0, shadeHex(it.col, depthShade * 1.18));
            grad.addColorStop(0.7, shadeHex(it.col, depthShade * 0.92));
            grad.addColorStop(1, shadeHex(it.col, depthShade * 0.55));
            ctx.beginPath(); ctx.arc(it.pp.x, it.pp.y, Math.max(1.5, it.r), 0, Math.PI * 2);
            ctx.fillStyle = grad; ctx.fill();
            ctx.strokeStyle = "rgba(18, 14, 10, 0.50)"; ctx.lineWidth = 0.8; ctx.stroke();
          }
        });

        // Front translucent faces + edge labels
        frontFaces.forEach((f) => {
          const isHov = hoveredFaceId === f.id && !isDragging;
          ctx.beginPath();
          ctx.moveTo(f.qPts[0].x, f.qPts[0].y);
          for (let i = 1; i < 4; i++) ctx.lineTo(f.qPts[i].x, f.qPts[i].y);
          ctx.closePath();
          ctx.fillStyle = isHov ? "rgba(229, 200, 142, 0.22)" : `rgba(201, 166, 107, ${(0.03 + f.nz * 0.045).toFixed(3)})`;
          ctx.fill();
          ctx.strokeStyle = isHov ? "rgba(245, 218, 160, 0.92)" : "rgba(201, 166, 107, 0.44)";
          ctx.lineWidth = isHov ? 1.6 : 1.05;
          ctx.stroke();

          if (f.nz > 0.24) {
            const alpha = Math.min(1, (f.nz - 0.22) / 0.45);
            ctx.font = `700 ${isHov ? 10.0 : 9.0}px "Segoe UI", sans-serif`;
            ctx.textAlign = "center"; ctx.textBaseline = "middle";
            const topMidX = (f.qPts[2].x + f.qPts[3].x) * 0.5;
            const topMidY = (f.qPts[2].y + f.qPts[3].y) * 0.5;
            const lx = f.center.x * 0.24 + topMidX * 0.76;
            const ly = f.center.y * 0.24 + topMidY * 0.76;
            ctx.fillStyle = "rgba(10, 12, 16, 0.78)"; ctx.fillText(f.label, lx + 0.8, ly + 0.8);
            ctx.fillStyle = isHov ? `rgba(255, 240, 200, ${alpha.toFixed(2)})` : `rgba(229, 200, 142, ${(alpha * 0.90).toFixed(2)})`;
            ctx.fillText(f.label, lx, ly);
          }
        });

        CUBE_EDGES.forEach(([a, b]) => {
          if (rv[a][2] > -0.1 || rv[b][2] > -0.1) {
            ctx.beginPath(); ctx.moveTo(pv[a].x, pv[a].y); ctx.lineTo(pv[b].x, pv[b].y);
            ctx.strokeStyle = "rgba(229, 200, 142, 0.30)"; ctx.lineWidth = 0.9; ctx.stroke();
          }
        });

        ctx.restore();
        angleBadge.textContent = describeAngle(yaw, pitch);
        panBtn.style.display = Math.hypot(pose.panX || 0, pose.panY || 0) > 2.5 ? "inline-flex" : "none";
      }

      function hitFace(clientX, clientY) {
        const r = canvas.getBoundingClientRect();
        const px = (clientX - r.left) * (W / (r.width || W));
        const py = (clientY - r.top) * (H / (r.height || H));
        for (let i = projectedFrontFaces.length - 1; i >= 0; i--) {
          if (pointInQuad(px, py, projectedFrontFaces[i].qPts)) return projectedFrontFaces[i];
        }
        return null;
      }

      canvas.onpointerdown = (ev) => {
        if (ev.button !== 0) return;
        isDragging = true; didDragMove = false;
        lastPtrX = ev.clientX; lastPtrY = ev.clientY;
        canvas.setPointerCapture(ev.pointerId);
        canvas.classList.add("is-dragging");
      };

      canvas.onpointermove = (ev) => {
        if (isDragging) {
          const dx = ev.clientX - lastPtrX, dy = ev.clientY - lastPtrY;
          if (Math.hypot(dx, dy) > 1.5) didDragMove = true;
          lastPtrX = ev.clientX; lastPtrY = ev.clientY;
          const dYaw = -dx * 0.85, dPitch = dy * 0.65;
          const cur = getPose();
          setPose({
            ...cur,
            yaw: ((cur.yaw + dYaw + 180) % 360 + 360) % 360 - 180,
            pitch: Math.max(-38, Math.min(70, cur.pitch + dPitch))
          });
          draw();
          Core.callBridge("orbitcameradelta", dYaw, dPitch);
        } else {
          const f = hitFace(ev.clientX, ev.clientY);
          const nextId = f ? f.id : null;
          if (nextId !== hoveredFaceId) {
            hoveredFaceId = nextId;
            canvas.classList.toggle("is-hover-face", !!hoveredFaceId);
            draw();
          }
        }
      };

      canvas.onpointerup = async (ev) => {
        if (!isDragging) return;
        isDragging = false;
        canvas.classList.remove("is-dragging");
        try { canvas.releasePointerCapture(ev.pointerId); } catch (_) {}
        if (!didDragMove) {
          const f = hitFace(ev.clientX, ev.clientY);
          if (f) {
            const cur = getPose();
            const targetYaw = f.yaw !== null ? f.yaw : cur.yaw;
            setPose({ ...cur, yaw: targetYaw, pitch: f.pitch });
            draw();
            await Core.callBridge("setcameraorbit", targetYaw, f.pitch);
          }
        }
      };

      canvas.onpointerleave = () => {
        if (!isDragging && hoveredFaceId !== null) {
          hoveredFaceId = null;
          canvas.classList.remove("is-hover-face");
          draw();
        }
      };

      canvas.ondblclick = async () => {
        setPose({ yaw: 0, pitch: 0, panX: 0, panY: 0 });
        draw();
        await Core.callBridge("setcamerapreset", "reset");
      };

      draw();
      return { element: card, redraw: draw };
    }
  };
})(window);
