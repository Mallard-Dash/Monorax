// room: the mainframe room around the machine, and the loop that draws it.
// The room is 320 by 200; a wider window shows more wall on both sides.
const show = {machine: "boot", mode: "idle", since: 0, input: [], output: [], typed: -9, begun: -9, cheer: -9};
const now = () => performance.now() / 1000;
function setScene(mode, input, output) {
  show.mode = mode;
  show.since = now();
  if (input !== undefined) show.input = input.split("\n");
  if (output !== undefined) show.output = output.trimEnd().split("\n");
  if (mode === "work") show.begun = now();
  if (mode === "pass") {
    show.cheer = now();
    for (let k = 0; k < 4; k++) setTimeout(() => burst("spark", 205 + k * 33, 62 + k % 2 * 40, 22), k * 160);
  }
  if (mode === "fail") burst("smoke", 256, 80, 14);
}

// drawRoom(t, dt) paints the room as it is at t seconds.
const drawRoom = (function room() {
  const canvas = document.getElementById("room"), g = canvas.getContext("2d");
  let W = 320, last = now();
  const flakes = Array.from({length: 26}, (_, k) => [k * 37 % 44, k * 53 % 40, 4 + k % 4 * 2]);

  function fit() {
    const dots = devicePixelRatio || 1, shop = document.getElementById("window").parentElement;
    const inside = getComputedStyle(shop), room = shop.clientWidth - parseFloat(inside.paddingLeft) * 2 - 12;
    let scale = room * dots / 312;
    scale = Math.min(scale, innerWidth > 900 ? innerHeight * .56 * dots / 200 : scale);
    if (scale >= 2) scale = Math.floor(scale);
    W = Math.min(460, Math.floor(room * dots / scale));
    canvas.width = W;
    canvas.height = 200;
    canvas.style.width = W * scale / dots + "px";
    canvas.style.height = 200 * scale / dots + "px";
    document.getElementById("window").style.width = canvas.style.width;
    g.imageSmoothingEnabled = false;
  }
  new ResizeObserver(fit).observe(document.getElementById("window").parentElement);
  addEventListener("resize", fit);
  fit();

  function walls(L, R) {
    box(g, L, 0, R - L, 150, "#c79a5e");
    for (let x = L - (L % 24) - 24; x < R; x += 24) box(g, x, 0, 1, 104, "#bd8f53");
    // The stripes every 1970s wall had to have.
    [["#8c3a1a", 80], ["#d4622b", 86], ["#e8b04a", 92]].forEach(([c, y]) => box(g, L, y, R - L, 6, c));
    box(g, L, 104, R - L, 46, "#6d4226");
    box(g, L, 104, R - L, 2, "#8f5c36");
    for (let x = L - (L % 16) - 16; x < R; x += 16) box(g, x, 106, 1, 42, "#5a341c");
    box(g, L, 148, R - L, 3, "#3d2212");
    for (let y = 0; y < 5; y++) for (let x = Math.floor(L / 20) - 1; x < R / 20 + 1; x++)
      box(g, x * 20 + (y % 2) * 10, 151 + y * 10, 10, 10, "#9a6a44");
    g.globalAlpha = .55; box(g, L, 151, R - L, 49, "#7a4c2e"); g.globalAlpha = 1;
  }

  function nightWindow(t) {
    box(g, 14, 30, 50, 44, "#5d3b1a");
    box(g, 17, 33, 44, 38, "#182244");
    disc(g, 50, 42, 4, "#f7edc8"); disc(g, 52, 41, 3, "#182244");
    [[17,16,10],[27,22,8],[35,12,9],[44,19,7],[51,14,10]].forEach(([x, h, w], k) => {
      box(g, x, 71 - h, w, h, "#0d142b");
      for (let y = 73 - h; y < 69; y += 4) for (let i = 1; i < w - 1; i += 3) if ((x + y * i + k) % 3) box(g, x + i, y, 1, 2, "#e8b04a");
    });
    for (const [x, y, v] of flakes) {
      const fy = (y + (calm ? 0 : t * v)) % 38, fx = (x + Math.sin(t + y) * 2 + 44) % 44;
      box(g, 17 + fx, 33 + fy, 1, 1, "#e9eefc");
    }
    box(g, 38, 33, 2, 38, "#5d3b1a"); box(g, 17, 51, 44, 2, "#5d3b1a");
    box(g, 12, 74, 54, 3, "#8f6236");
  }

  function wallClock() {
    const d = new Date();
    disc(g, 98, 36, 10, "#4a2c12"); disc(g, 98, 36, 8, "#f6ecd0");
    const hand = (a, r, c) => line(g, 98, 36, 98 + Math.sin(a) * r, 36 - Math.cos(a) * r, c);
    hand((d.getHours() % 12 + d.getMinutes() / 60) / 12 * Math.PI * 2, 4, "#2a1a10");
    hand(d.getMinutes() / 60 * Math.PI * 2, 6, "#2a1a10");
    hand(d.getSeconds() / 60 * Math.PI * 2, 6, "#c2301a");
  }

  function tapeDrive(x, t, busy, phase) {
    slab(g, x, 58, 28, 92, ["#6f8f8a", "#9dbab2", "#3f5a56"]);
    box(g, x + 3, 62, 22, 42, "#22302e");
    const a = busy ? t * 8 + phase : t * .7 + phase;
    reel(g, x + 14, 72, 8, a); reel(g, x + 14, 92, 8, busy ? -a : a);
    for (let k = 0; k < 4; k++) box(g, x + 5 + k * 5, 109, 3, 2, Math.sin(t * (busy ? 13 : 2) + k * 2 + phase) > .2 ? ["#ffb04d", "#6bff86"][k % 2] : "#33443f");
    slab(g, x + 4, 116, 20, 26, ["#5f7d78", "#7f9d97", "#3f5a56"]);
    box(g, x + 18, 126, 3, 7, "#22302e");
  }

  function cat(t, awake) {
    // Asleep on the warm tape drive; looks up when something works.
    const breath = Math.sin(t * 1.6) > 0 ? 1 : 0;
    box(g, 142, 51 - breath, 20, 7 + breath, "#3a2a24"); box(g, 144, 50 - breath, 16, 1, "#3a2a24");
    const up = awake ? 5 : 0;
    box(g, 158, 49 - up, 9, 8, "#3a2a24");
    box(g, 158, 47 - up, 2, 2, "#3a2a24"); box(g, 165, 47 - up, 2, 2, "#3a2a24");
    box(g, 160, 52 - up, 2, awake ? 2 : 1, awake ? "#c8f060" : "#0f0a08"); box(g, 164, 52 - up, 2, awake ? 2 : 1, awake ? "#c8f060" : "#0f0a08");
    const flick = Math.sin(t * .9) > .8 ? 2 : 0;
    box(g, 138, 55, 5, 3, "#3a2a24"); box(g, 137, 55 + (flick ? -2 : 3), 2, 5, "#3a2a24");
  }

  function programmer(t, typing, happy) {
    // Desk
    box(g, 62, 122, 72, 4, "#a8713c"); box(g, 62, 126, 72, 2, "#6b4527");
    box(g, 118, 128, 13, 26, "#8a5a2e"); box(g, 120, 131, 9, 7, "#a8713c"); box(g, 120, 141, 9, 7, "#a8713c");
    box(g, 66, 128, 4, 26, "#6b4527");
    // Terminal: seen from the side, glowing at the player's hero.
    slab(g, 92, 94, 26, 24, cream);
    box(g, 89, 96, 4, 20, "#a08d62"); box(g, 88, 98, 2, 16, "#9dffb0");
    box(g, 98, 118, 14, 4, "#a08d62");
    for (let k = 0; k < 4; k++) box(g, 104, 99 + k * 4, 10, 1, "#a08d62");
    slab(g, 76, 119, 15, 3, steel);
    g.globalAlpha = .1 + Math.sin(t * 9) * .015;
    for (let x = 0; x < 26; x++) box(g, 88 - x, 100 - x * .5, 1, 14 + x, "#9dffb0");
    g.globalAlpha = 1;
    // Mug and paper
    box(g, 122, 116, 6, 6, "#d4622b"); box(g, 128, 117, 2, 3, "#d4622b");
    for (let k = 0; k < 3; k++) { g.globalAlpha = .5 - k * .14; box(g, 124 + Math.sin(t * 2 + k) * 1.5, 112 - k * 4 - t * 3 % 3, 1, 2, "#fff"); }
    g.globalAlpha = 1;
    // Chair
    box(g, 32, 112, 4, 28, "#b34f1f"); box(g, 32, 136, 26, 5, "#b34f1f"); box(g, 43, 141, 4, 9, "#3b3a32"); box(g, 34, 150, 22, 3, "#3b3a32");
    // Legs, body, head
    box(g, 42, 130, 26, 7, "#3c4f6b"); box(g, 62, 137, 6, 13, "#3c4f6b"); box(g, 61, 149, 11, 4, "#2a1a10");
    box(g, 38, 108, 16, 24, "#7c8c3b"); box(g, 38, 114, 16, 3, "#e8b04a"); box(g, 38, 120, 16, 3, "#d4622b");
    const nod = happy ? (Math.sin(t * 14) > 0 ? 2 : 0) : Math.sin(t * 1.3) > .6 ? 1 : 0;
    const y = 88 - nod;
    box(g, 43, y + 16, 7, 5, "#c98f62");
    box(g, 40, y + 2, 15, 15, "#dba677"); box(g, 55, y + 9, 2, 3, "#dba677");
    box(g, 38, y - 2, 16, 6, "#4a2817"); box(g, 37, y, 7, 17, "#4a2817"); box(g, 52, y - 1, 4, 3, "#4a2817");
    box(g, 49, y + 7, 6, 5, "#2a1a10"); box(g, 50, y + 8, 4, 3, "#bfffd0"); box(g, 44, y + 8, 5, 1, "#2a1a10");
    if (t % 4.1 < .14) box(g, 50, y + 8, 4, 3, "#dba677"); else box(g, 52, y + 9, 1, 1, "#2a1a10");
    box(g, 51, y + 14, 4, 1, happy ? "#8a3a1c" : "#a8683f");
    if (happy) {
      line(g, 48, 112, 60, 101, "#6b7a30", 5); box(g, 61, 92 - nod, 4, 9, "#dba677"); box(g, 60, 89 - nod, 6, 4, "#dba677");
    } else {
      const tap = typing && Math.floor(t * 16) % 2;
      box(g, 48, 113, 7, 6, "#6b7a30"); box(g, 53, 116, 18, 5, "#6b7a30"); box(g, 71, 115 + (tap ? 1 : 0), 6, 4, "#dba677");
      box(g, 74, 117 - (tap ? 1 : 0), 4, 3, "#c98f62");
    }
  }

  function tube(t) {
    // The pneumatic post: up from the desk, along the ceiling, to the machine.
    const pipe = [[112, 94], [112, 12], [256, 12], [256, 46]];
    g.globalAlpha = .55;
    box(g, 108, 8, 9, 86, "#bcd6cf"); box(g, 108, 8, 153, 9, "#bcd6cf"); box(g, 252, 8, 9, 38, "#bcd6cf");
    g.globalAlpha = .8;
    box(g, 110, 17, 1, 77, "#fff"); box(g, 110, 10, 148, 1, "#fff"); box(g, 254, 17, 1, 29, "#fff");
    g.globalAlpha = 1;
    [[106, 30, 13, 3], [106, 66, 13, 3], [150, 6, 3, 13], [212, 6, 3, 13], [250, 30, 13, 3]].forEach(b => box(g, ...b, "#a07a35"));
    const p = (t - show.begun) / .9;
    if (p >= 0 && p <= 1) {
      let far = p * 260;
      for (let k = 0; k < 3; k++) {
        const [a, b] = [pipe[k], pipe[k + 1]], length = Math.abs(a[0] - b[0]) + Math.abs(a[1] - b[1]);
        if (far <= length) {
          const x = a[0] + (b[0] - a[0]) * far / length, y = a[1] + (b[1] - a[1]) * far / length;
          disc(g, x, y, 3, "#d4622b"); box(g, x - 1, y - 1, 3, 3, "#ffe9b8");
          break;
        }
        far -= length;
      }
    }
  }

  function extras(t) {
    // Only seen in a wide window.
    box(g, -42, 132, 18, 20, "#d4622b"); box(g, -44, 130, 22, 4, "#b34f1f");
    [[-34,130,-52,98],[-33,130,-40,84],[-32,130,-24,92],[-32,130,-14,106],[-34,130,-56,114]].forEach(([a, b, c, d]) => {
      line(g, a, b, c, d, "#4c6b2a", 2); disc(g, c, d, 4, "#6f8f3a"); disc(g, (a + c) / 2, (b + d) / 2, 3, "#5d7d30");
    });
    slab(g, 330, 88, 34, 64, olive);
    for (let k = 0; k < 3; k++) { slab(g, 333, 92 + k * 19, 28, 16, olive); box(g, 343, 98 + k * 19, 8, 2, "#2c3315"); }
    disc(g, 347, 80, 8, "#3f7f8f"); box(g, 345, 72, 4, 1, "#8fd0d8"); box(g, 343, 86, 9, 2, "#8b601a");
  }

  function lampLight(t) {
    box(g, 160, 17, 1, 12, "#2a1a10");
    box(g, 153, 29, 15, 5, "#d4622b"); box(g, 156, 27, 9, 2, "#d4622b"); box(g, 157, 34, 7, 2, "#fff0b8");
    g.globalAlpha = .05;
    for (let k = 0; k < 3; k++) for (let y = 36; y < 150; y += 2) box(g, 160 - (y - 30) * (.25 + k * .12), y, (y - 30) * (.5 + k * .24), 2, "#ffe08a");
    g.globalAlpha = 1;
  }

  function frame() {
    requestAnimationFrame(frame);
    const t = now(), dt = Math.min(.05, t - last);
    // 30 frames a second is plenty for a room this cozy.
    if (t - last < 1 / 32) return;
    last = t;
    draw(t, dt);
  }
  function draw(t, dt) {
    // In a narrow window the bare wall on the left goes first.
    const off = W < 320 ? W - 318 : Math.floor((W - 320) / 2), busy = show.mode === "work", happy = t - show.cheer < 2.4 && show.mode === "pass";
    g.setTransform(1, 0, 0, 1, off, 0);
    walls(-off, W - off);
    nightWindow(t);
    wallClock();
    lampLight(t);
    extras(t);
    tapeDrive(138, t, busy, 0); tapeDrive(167, t, busy, 2);
    cat(t, happy || busy);
    g.globalAlpha = .3; box(g, 198, 149, 118, 4, "#1c0f08"); box(g, 30, 152, 104, 3, "#1c0f08"); g.globalAlpha = 1;
    const jolt = show.mode === "fail" && t - show.since < .4 && !calm ? Math.round(Math.sin(t * 70) * 2) : 0;
    g.setTransform(1, 0, 0, 1, off + 196 + jolt, 46);
    const s = {mode: show.mode, t: t - show.since, clock: t, input: show.input, output: show.output};
    MACHINES[show.machine](g, s);
    g.setTransform(1, 0, 0, 1, off, 0);
    tube(t);
    programmer(t, t - show.typed < .5 || busy, happy);
    if (show.mode === "pass" && !calm && Math.random() < .02) burst("spark", 200 + Math.random() * 110, 60 + Math.random() * 60, 4);
    flyBits(g, dt);
  }
  requestAnimationFrame(frame);
  return draw;
})();
