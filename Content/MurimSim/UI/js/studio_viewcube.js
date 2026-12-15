/* ============================================================================
   MurimSim — Interactive 3D Human-in-ViewCube Camera Orientation Gizmo
   ============================================================================ */

(function (global) {
  "use strict";

  const Core = global.MurimCore;
  const M = global.MurimViewCubeMath;

  global.MurimViewCube = {
    create: function (getPose, setPose, onStudioSync) {
      const card = document.createElement("div");
      card.className = "viewcube-card";

      const canvas = document.createElement("canvas");
      canvas.className = "viewcube-canvas";
      const dpr = Math.min(global.devicePixelRatio || 2, 2);
      canvas.width = M.W * dpr;
      canvas.height = M.H * dpr;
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
      M.QUICK_VIEWS.forEach((q) => {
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
        ctx.clearRect(0, 0, M.W, M.H);

        const rv = M.CUBE_VERTS.map((v) => M.rotPt(v, yaw, pitch));
        const pv = rv.map(M.projPt);

        const facesEval = M.CUBE_FACES.map((f) => {
          const rn = M.rotPt(f.n, yaw, pitch);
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

        const f0 = M.projPt(M.rotPt([0, -0.94, 0], yaw, pitch));
        const fFwd = M.projPt(M.rotPt([0, -0.94, 0.68], yaw, pitch));
        const fL = M.projPt(M.rotPt([0.45, -0.94, 0], yaw, pitch));
        const fR = M.projPt(M.rotPt([-0.45, -0.94, 0], yaw, pitch));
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

        const drawItems = M.MANNEQUIN_LIMBS.map((item) => {
          if (item.type === "sph") {
            const rp = M.rotPt(item.p, yaw, pitch);
            const pp = M.projPt(rp);
            return { type: "sph", z: rp[2], pp, r: item.r * pp.s, col: item.col };
          }
          const ra = M.rotPt(item.a, yaw, pitch), rb = M.rotPt(item.b, yaw, pitch);
          const pa = M.projPt(ra), pb = M.projPt(rb);
          return { type: "cap", z: (ra[2] + rb[2]) * 0.5, pa, pb, r: item.r * ((pa.s + pb.s) * 0.5), col: item.col };
        }).sort((a, b) => a.z - b.z);

        drawItems.forEach((it) => {
          const depthShade = 0.72 + Math.max(0, Math.min(1, (it.z + 0.8) / 1.6)) * 0.42;
          if (it.type === "cap") {
            ctx.beginPath(); ctx.moveTo(it.pa.x, it.pa.y); ctx.lineTo(it.pb.x, it.pb.y);
            ctx.lineCap = "round"; ctx.lineWidth = it.r * 2 + 1.6; ctx.strokeStyle = "rgba(18, 14, 10, 0.55)"; ctx.stroke();
            ctx.beginPath(); ctx.moveTo(it.pa.x, it.pa.y); ctx.lineTo(it.pb.x, it.pb.y);
            ctx.lineWidth = it.r * 2; ctx.strokeStyle = M.shadeHex(it.col, depthShade); ctx.stroke();
            ctx.beginPath();
            ctx.moveTo(it.pa.x - it.r * 0.25, it.pa.y - it.r * 0.25);
            ctx.lineTo(it.pb.x - it.r * 0.25, it.pb.y - it.r * 0.25);
            ctx.lineWidth = Math.max(1, it.r * 0.52); ctx.strokeStyle = "rgba(255, 245, 218, 0.28)"; ctx.stroke();
          } else {
            const grad = ctx.createRadialGradient(
              it.pp.x - it.r * 0.32, it.pp.y - it.r * 0.35, it.r * 0.12,
              it.pp.x, it.pp.y, it.r
            );
            grad.addColorStop(0, M.shadeHex(it.col, depthShade * 1.18));
            grad.addColorStop(0.7, M.shadeHex(it.col, depthShade * 0.92));
            grad.addColorStop(1, M.shadeHex(it.col, depthShade * 0.55));
            ctx.beginPath(); ctx.arc(it.pp.x, it.pp.y, Math.max(1.5, it.r), 0, Math.PI * 2);
            ctx.fillStyle = grad; ctx.fill();
            ctx.strokeStyle = "rgba(18, 14, 10, 0.50)"; ctx.lineWidth = 0.8; ctx.stroke();
          }
        });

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

        M.CUBE_EDGES.forEach(([a, b]) => {
          if (rv[a][2] > -0.1 || rv[b][2] > -0.1) {
            ctx.beginPath(); ctx.moveTo(pv[a].x, pv[a].y); ctx.lineTo(pv[b].x, pv[b].y);
            ctx.strokeStyle = "rgba(229, 200, 142, 0.30)"; ctx.lineWidth = 0.9; ctx.stroke();
          }
        });

        ctx.restore();
        angleBadge.textContent = M.describeAngle(yaw, pitch);
        panBtn.style.display = Math.hypot(pose.panX || 0, pose.panY || 0) > 2.5 ? "inline-flex" : "none";
      }

      function hitFace(clientX, clientY) {
        const r = canvas.getBoundingClientRect();
        const px = (clientX - r.left) * (M.W / (r.width || M.W));
        const py = (clientY - r.top) * (M.H / (r.height || M.H));
        for (let i = projectedFrontFaces.length - 1; i >= 0; i--) {
          if (M.pointInQuad(px, py, projectedFrontFaces[i].qPts)) return projectedFrontFaces[i];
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
