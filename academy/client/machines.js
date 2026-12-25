// machines: what stands on the workshop floor, one per shift. Each draws in
// a space 120 wide and 112 high, whose floor is at 104. s says what goes on:
//   mode   "idle", "work" (a capsule is on its way), "pass" or "fail"
//   t      seconds since that began;  clock  seconds since the page opened
//   input, output   the lines the player's program really read and printed
const FLOOR = 104;
const steel = ["#8c8a78", "#b5b29a", "#57564a"], rust = ["#c8642c", "#ea8d47", "#83390f"],
      gold = ["#d29a34", "#f1c765", "#8b601a"], olive = ["#6f7f39", "#98a857", "#434e1e"], cream = ["#ddcba0", "#f5e8c5", "#a08d62"];
const slab = (g, x, y, w, h, c) => panel(g, x, y, w, h, c[0], c[1], c[2]);
// Which of n things is being shown, one every `every` seconds, over and over.
const turnOf = (s, n, every) => n ? Math.floor(s.t / every) % n : 0;
const part = (s, every) => s.t / every % 1;

const MACHINES = {
  boot(g, s) {
    slab(g, 8, 10, 104, 94, olive);
    slab(g, 14, 16, 92, 20, ["#132019", "#0a120d", "#2d4436"]);
    const lit = s.mode === "pass";
    const words = lit ? s.output : [];
    const row = lit ? turnOf(s, words.length, 1.1) : 0;
    write(g, lit ? (words[row] || "").slice(0, 22) : s.mode === "work" ? "LOADING" : "OFF", 18, 23, lit ? "#8dffa0" : "#4f7a5e");
    for (let r = 0; r < 5; r++) for (let c = 0; c < 11; c++) {
      const wave = lit && s.t * 14 > r * 3 + c;
      const on = wave ? Math.sin(s.clock * 5 + r * 2.1 + c * 1.7) > -.5 : s.mode === "work" && Math.random() < .12;
      box(g, 16 + c * 8, 43 + r * 7, 4, 3, on ? (r % 2 ? "#ffc44d" : "#6bff86") : "#38411c");
    }
    for (let c = 0; c < 8; c++) {
      box(g, 18 + c * 11, 84, 5, 9, "#2c3315");
      box(g, 19 + c * 11, lit && s.t * 8 > c ? 84 : 89, 3, 4, "#f0a03c");
    }
  },

  dial(g, s) {
    slab(g, 12, 14, 96, 90, rust);
    const found = s.output.find(l => l.startsWith("dial "));
    const end = found ? parseInt(found.slice(5)) : 120;
    let value = 120;
    if (s.mode === "pass") {
      const way = ((end - 120) % 256 + 256) % 256 + 256;
      const step = 120 + way * Math.min(1, s.t / 2.2);
      value = ((step + 128) % 256 + 256) % 256 - 128;
    } else if (s.mode === "fail") value = 126 + Math.random() * 2;
    disc(g, 60, 54, 34, "#2a1a10");
    disc(g, 60, 54, 32, "#f2e6c4");
    for (let k = -128; k <= 128; k += 32) {
      const a = Math.PI / 2 + (k + 128) / 256 * Math.PI * 2;
      line(g, 60 + Math.cos(a) * 27, 54 + Math.sin(a) * 27, 60 + Math.cos(a) * 30, 54 + Math.sin(a) * 30, k > 90 || k < -90 ? "#c2301a" : "#3a2a1c");
    }
    center(g, "0", 60, 30, "#3a2a1c");
    center(g, "I8", 60, 40, "#9a7a4c");
    const a = Math.PI / 2 + (value + 128) / 256 * Math.PI * 2;
    line(g, 60, 54, 60 + Math.cos(a) * 24, 54 + Math.sin(a) * 24, "#c2301a", 2);
    disc(g, 60, 54, 3, "#2a1a10");
    slab(g, 40, 91, 40, 10, ["#132019", "#0a120d", "#2d4436"]);
    center(g, Math.round(value), 60, 93, s.mode === "pass" ? "#8dffa0" : "#ffb04d");
    lamp(g, 98, 24, s.mode === "pass");
    lamp(g, 22, 24, s.mode === "fail", "#ff5a3c");
  },

  mail(g, s) {
    const names = ["LOCAL", "REGIONAL", "DIRECTOR", "RETURN"], short = ["LOC", "REG", "DIR", "RET"];
    const paints = [olive, gold, rust, steel];
    slab(g, 6, 30, 108, 12, cream);
    names.forEach((n, k) => {
      box(g, 12 + k * 26, 42, 18, 32, "#1f150f");
      box(g, 13 + k * 26, 42, 16, 32, "#4a3a2b");
      slab(g, 8 + k * 26, 74, 26, 30, paints[k]);
      box(g, 12 + k * 26, 78, 18, 5, "#1f150f");
      center(g, short[k], 21 + k * 26, 90, "#20140c");
    });
    box(g, 54, 0, 12, 30, "#c8d8c8");
    box(g, 56, 0, 3, 30, "#eef8ee");
    if (s.mode === "pass" && s.output.length) {
      const k = turnOf(s, s.output.length, 1.3), p = part(s, 1.3);
      const [code, where] = s.output[k].split(" ");
      const lane = Math.max(0, names.indexOf(where)), to = 21 + lane * 26;
      const x = p < .3 ? 60 : p < .6 ? 60 + (to - 60) * (p - .3) / .3 : to;
      const y = p < .3 ? p / .3 * 34 : p < .6 ? 34 : 34 + (p - .6) / .4 * 44;
      if (y < 74) { disc(g, x, y, 4, "#8a2f12"); disc(g, x, y, 3, "#f08040"); box(g, x - 1, y - 2, 2, 4, "#ffe9b8"); }
      lamp(g, to, 70, p > .8);
      center(g, code, 60, 48 - 13, "#20140c");
    } else center(g, "SORTER", 60, 34, "#6b573a");
  },

  belt(g, s) {
    const items = (s.input[0] || "A.B..C!DE.").padEnd(10, ".").slice(0, 10);
    const jam = items.indexOf("!");
    const last = jam < 0 ? 10 : jam;
    const at = s.mode === "pass" ? Math.min(last, s.t * 2.5 % (last + 4)) : 0;
    const shift = at * 20;
    box(g, 0, 78, 120, 3, "#2a1f18");
    slab(g, 0, 81, 120, 8, steel);
    for (let k = 0; k < 8; k++) reel(g, 8 + k * 15, 89, 4, shift / 4, "#77756a");
    box(g, 8, 94, 5, 10, "#3b3a32");
    box(g, 107, 94, 5, 10, "#3b3a32");
    g.save();
    g.beginPath(); g.rect(0, 0, 120, 90); g.clip();
    for (let k = 0; k < 10; k++) {
      const x = 52 + k * 20 - shift, c = items[k];
      if (c === ".") continue;
      if (c === "!") { slab(g, x, 60, 16, 18, ["#c2301a", "#f06a4c", "#6d1508"]); center(g, "!", x + 8.5, 67, "#ffe9b8"); continue; }
      slab(g, x, 62, 16, 16, ["#c49a5c", "#e6c088", "#7d5a2a"]);
      box(g, x + 7, 62, 2, 16, "#a87b3e");
      write(g, c, x + 2, 71, "#3c260f");
    }
    g.restore();
    slab(g, 44, 14, 32, 22, olive);
    box(g, 38, 14, 4, 64, "#434e1e"); box(g, 78, 14, 4, 64, "#434e1e");
    box(g, 38, 12, 44, 3, "#98a857");
    slab(g, 48, 18, 24, 9, ["#132019", "#0a120d", "#2d4436"]);
    const seen = [...items.slice(0, Math.ceil(at))].filter(c => c !== "." && c !== "!").length;
    center(g, s.mode === "pass" ? seen : "--", 60, 20, "#8dffa0");
    if (s.mode === "pass" || s.mode === "work") {
      g.globalAlpha = .35 + Math.random() * .2;
      for (let y = 36; y < 78; y++) box(g, 60 - (y - 36) / 5, y, (y - 36) / 2.5 + 1, 1, "#ff6a4c");
      g.globalAlpha = 1;
    }
    lamp(g, 53, 31, s.mode === "pass" && at < last);
    lamp(g, 67, 31, s.mode === "fail" || (s.mode === "pass" && jam >= 0 && at >= last), "#ff5a3c");
  },

  reactor(g, s) {
    const start = parseInt(s.input[0]) || 1000, goal = parseInt(s.input[1]) || 600;
    const heats = [start, ...s.output.filter(l => l.startsWith("tick")).map(l => parseInt(l.split(": ")[1]))];
    let heat = start;
    if (s.mode === "pass") {
      const p = Math.min(heats.length - 1, s.t * 1.5), k = Math.floor(p);
      heat = heats[k] + ((heats[k + 1] ?? heats[k]) - heats[k]) * (p - k);
    }
    const hot = Math.max(0, Math.min(1, (heat - 300) / 700));
    const color = `rgb(${Math.round(90 + 165 * hot)},${Math.round(210 - 110 * hot)},${Math.round(150 - 110 * hot)})`;
    slab(g, 8, 84, 104, 20, steel);
    slab(g, 24, 12, 50, 10, steel);
    box(g, 28, 22, 42, 62, "#20302c");
    g.globalAlpha = .75 + Math.sin(s.clock * 4) * .15;
    box(g, 30, 22, 38, 62, color);
    g.globalAlpha = 1;
    for (let k = 0; k < 4; k++) box(g, 34 + k * 9, 22, 3, 40 + (s.mode === "pass" ? Math.min(20, s.t * 14) : 0), "#3a3128");
    for (let k = 0; k < 9; k++) {
      const y = 84 - (s.clock * (8 + hot * 30) + k * 7.3) % 60;
      box(g, 32 + k * 23 % 34, y, 1 + k % 2, 1 + k % 2, "#fff6d8");
    }
    box(g, 26, 22, 2, 62, "#b5b29a"); box(g, 70, 22, 2, 62, "#57564a");
    slab(g, 86, 14, 18, 70, cream);
    box(g, 93, 19, 4, 56, "#5a4a36");
    const tall = Math.round(54 * Math.min(1, heat / 1100));
    box(g, 94, 74 - tall, 2, tall, "#d63a1c");
    box(g, 89, 74 - Math.round(54 * Math.min(1, goal / 1100)), 12, 1, "#3f7a2c");
    disc(g, 95, 77, 3, "#d63a1c");
    center(g, Math.round(heat), 50, 91, "#20140c");
    lamp(g, 18, 94, s.mode === "pass" && heat <= goal);
    lamp(g, 102, 94, s.mode === "fail" || (hot > .5 && Math.floor(s.clock * 3) % 2 === 0), "#ff5a3c");
  },

  blueprint(g, s) {
    line(g, 24, 80, 14, FLOOR, "#6b4527", 3); line(g, 94, 80, 104, FLOOR, "#6b4527", 3);
    slab(g, 6, 10, 108, 76, ["#8f6236", "#b98850", "#5d3b1a"]);
    box(g, 11, 15, 98, 66, "#1f4f7d");
    for (let x = 17; x < 109; x += 8) box(g, x, 15, 1, 66, "#2a5f90");
    for (let y = 21; y < 81; y += 8) box(g, 11, y, 98, 1, "#2a5f90");
    const ink = "#dcecff", told = (s.output[0] || "").match(/name: "(.*?)", watts: (-?\d+), count: (-?\d+)/);
    const lines = [[35,30,35,62],[35,62,65,62],[65,62,65,30],[65,30,35,30],[41,62,41,70],[50,62,50,70],[59,62,59,70],[42,36,42,56],[46,36,46,56],[42,36,46,36],[42,56,46,56],[52,40,60,46],[60,46,52,52],[52,52,60,58]];
    const drawn = s.mode === "pass" ? s.t * 7 : s.mode === "work" ? 1 : 0;
    lines.forEach((l, k) => {
      const p = Math.min(1, drawn - k);
      if (p > 0) line(g, l[0], l[1], l[0] + (l[2] - l[0]) * p, l[1] + (l[3] - l[1]) * p, ink);
    });
    if (told && s.mode === "pass" && s.t > 1.2) {
      write(g, told[1].slice(0, 12), 14, 18, ink);
      write(g, told[2] + " W", 74, 40, ink);
      write(g, "X " + told[3], 74, 50, ink);
    }
    if (s.mode !== "pass") center(g, "NO DRAWING", 60, 46, "#6f9cc8");
    if (s.mode === "pass" && s.t > 2.2) {
      box(g, 72, 60, 33, 13, "#d4622b"); box(g, 73, 61, 31, 11, "#1f4f7d");
      center(g, "FILED", 88.5, 64, "#ff9a5c");
    }
    slab(g, 6, 84, 108, 4, gold);
  },

  shelf(g, s) {
    const stock = [...(s.output[0] || "").matchAll(/"([^"]*)": (-?\d+)/g)].map(m => [m[1], +m[2]]).slice(0, 4);
    box(g, 8, 8, 4, 96, "#5d3b1a"); box(g, 108, 8, 4, 96, "#5d3b1a");
    const paints = [rust, gold, olive, steel];
    for (let k = 0; k < 4; k++) {
      const y = 28 + k * 24;
      box(g, 8, y, 104, 3, "#8f6236"); box(g, 8, y + 3, 104, 1, "#4a2c12");
      const item = s.mode === "pass" ? stock[k] : null;
      if (!item) { box(g, 16, y - 5, 18, 5, "#4a3423"); continue; }
      const boxes = Math.min(9, Math.ceil(item[1] / 5)), here = Math.min(boxes, Math.floor((s.t - k * .35) * 7));
      for (let b = 0; b < here; b++) slab(g, 14 + b * 7, y - 8, 7, 8, paints[k]);
      const low = item[1] < 10;
      if (s.t > k * .35) {
        write(g, item[0].slice(0, 6), 14, y - 15, "#f6e4bd");
        write(g, item[1], 86, y - 7, low ? "#ffb04d" : "#f6e4bd");
      }
      lamp(g, 103, y - 5, s.t > 1.4, low ? (Math.floor(s.clock * 3) % 2 ? "#ff5a3c" : "#7a2a18") : "#5dfb78");
    }
    if (s.mode !== "pass") center(g, "LEDGER EMPTY", 60, 12, "#d9c29c");
  },

  recorder(g, s) {
    slab(g, 6, 18, 108, 86, rust);
    box(g, 11, 23, 98, 50, "#2a1a10");
    const spin = s.mode === "pass" ? s.clock * 3 : s.mode === "work" ? -s.clock * 9 : 0;
    reel(g, 35, 45, 18, spin); reel(g, 85, 45, 18, spin);
    line(g, 35, 63, 54, 70, "#7a5636"); line(g, 85, 63, 66, 70, "#7a5636");
    slab(g, 53, 65, 14, 8, steel);
    slab(g, 12, 78, 60, 20, ["#132019", "#0a120d", "#2d4436"]);
    if (s.mode === "pass") {
      const rows = s.output.filter(l => l.includes("ALERT"));
      const k = turnOf(s, Math.max(1, rows.length), 1.4);
      write(g, (rows[k] || "ALL QUIET").slice(0, 14), 15, 81, "#ffb04d");
      for (let x = 0; x < 54; x++) {
        const loud = rows.length ? 3 : 1;
        box(g, 15 + x, 92 + Math.round(Math.sin(x * .7 + s.clock * 8) * loud * Math.sin(x * .13 + s.clock)), 1, 1, "#8dffa0");
      }
    } else write(g, s.mode === "work" ? "REWINDING" : "NO TAPE", 15, 85, "#4f7a5e");
    lamp(g, 82, 88, s.mode === "pass");
    lamp(g, 94, 88, s.mode === "fail" || (s.mode === "pass" && Math.floor(s.clock * 2) % 2 === 0), "#ff5a3c");
    box(g, 102, 82, 7, 12, "#83390f");
  },

  scope(g, s) {
    slab(g, 6, 12, 108, 92, cream);
    slab(g, 13, 19, 94, 58, ["#0f2a20", "#07140f", "#a08d62"]);
    for (let x = 23; x < 107; x += 12) box(g, x, 20, 1, 56, "#1b4334");
    for (let y = 27; y < 77; y += 10) box(g, 14, y, 92, 1, "#1b4334");
    const v = s.output.map(Number).filter(n => !isNaN(n));
    if (s.mode === "pass" && v.length) {
      const upto = Math.min(90, s.t * 60);
      let before = null;
      for (let x = 0; x < upto; x++) {
        // Two sweeps next to each other, moving slowly to the left.
        const at = ((x / 45 + (upto < 90 ? 0 : (s.t - 1.5) * .25)) % 1) * v.length;
        const y = 48 - v[Math.floor(at) % v.length] * 20;
        line(g, 15 + x, before === null ? y : before, 15 + x, y, "#7dffa0");
        before = y;
      }
    } else line(g, 15, 48, 104, 48, s.mode === "work" ? "#7dffa0" : "#2f6b50");
    [20, 40, 60].forEach((x, k) => { disc(g, x, 90, 6, "#5a4a36"); disc(g, x, 90, 5, "#8f7a55"); const a = s.mode === "pass" ? s.t + k : k; line(g, x, 90, x + Math.cos(a) * 4, 90 + Math.sin(a) * 4, "#f5e8c5"); });
    lamp(g, 82, 90, s.mode === "pass"); lamp(g, 96, 90, s.mode === "fail", "#ff5a3c");
  },

  cutter(g, s) {
    const p = part(s, .8), k = turnOf(s, 1e9, .8);
    const words = s.output.join(" ").match(/"[^"]*"/g)?.map(w => w.slice(1, -1)) || [];
    const chop = s.mode === "pass" && p < .25 ? 14 : 0;
    slab(g, 4, 74, 112, 30, olive);
    box(g, 4, 70, 112, 4, "#434e1e");
    box(g, 0, 62, 52, 8, "#f6ecd0");
    for (let x = 2; x < 50; x += 5) box(g, x + (s.mode === "pass" ? s.clock * 10 % 5 : 0), 65, 2, 1, "#9a8a66");
    box(g, 42, 14, 4, 56, "#57564a"); box(g, 66, 14, 4, 56, "#57564a");
    slab(g, 38, 8, 36, 10, steel);
    slab(g, 46, 24 + chop, 20, 18, steel);
    for (let x = 0; x < 20; x++) box(g, 46 + x, 42 + chop, 1, 2 + x / 3, "#e8e6d4");
    if (s.mode === "pass" && words.length) {
      for (let back = 0; back < 2; back++) {
        const word = words[(k - back + words.length * 9) % words.length];
        if (k - back < 0) continue;
        const x = 70 + (p + back) * 28, w = wide(word) + 5;
        box(g, x, 60, w, 10, "#f6ecd0"); box(g, x, 69, w, 1, "#b8a67c");
        write(g, word, x + 3, 62, /\d/.test(word) ? "#b5421a" : "#2b4a1a");
      }
      center(g, words.length + " TOKENS", 60, 86, "#14190a");
    } else center(g, "TOKEN CUTTER", 60, 86, "#14190a");
    lamp(g, 14, 88, s.mode === "pass"); lamp(g, 106, 88, s.mode === "fail", "#ff5a3c");
  },

  stack(g, s) {
    slab(g, 14, 92, 60, 12, steel);
    box(g, 42, 20, 4, 72, "#57564a");
    let pile = [], word = "", result = "";
    if (s.mode === "pass") {
      const words = [];
      s.input.forEach((l, row) => { l.split(" ").forEach(w => words.push([w, row])); words.push(["=", row]); });
      const step = Math.floor(s.t / .45) % (words.length + 3);
      for (let k = 0; k <= step && k < words.length; k++) {
        const [w, row] = words[k];
        if (k === 0 || words[k - 1][0] === "=") { pile = []; result = ""; }
        const n = words[k + 1];
        if (w === "PUSH" && n) { pile.push(+n[0]); k++; }
        else if (["ADD", "SUB", "MUL"].includes(w)) { const b = pile.pop(), a = pile.pop(); pile.push(w === "ADD" ? a + b : w === "SUB" ? a - b : a * b); }
        else if (w === "=") result = (s.output.filter(l => l.startsWith("="))[row] || "").slice(2);
        word = w === "PUSH" && n ? "PUSH " + n[0] : w;
      }
    }
    pile.forEach((n, k) => {
      const w = 50 - k * 4;
      slab(g, 44 - w / 2, 80 - k * 12, w, 12, [rust, gold, olive, cream][k % 4]);
      center(g, n, 44, 84 - k * 12, "#20140c");
    });
    slab(g, 80, 24, 36, 80, cream);
    slab(g, 83, 28, 30, 11, ["#132019", "#0a120d", "#2d4436"]);
    center(g, word.slice(0, 7), 98, 31, "#ffb04d");
    slab(g, 83, 44, 30, 11, ["#132019", "#0a120d", "#2d4436"]);
    center(g, result ? "= " + result : "--", 98, 47, "#8dffa0");
    for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) slab(g, 84 + c * 10, 62 + r * 9, 7, 6, r === 2 && c === 2 ? rust : steel);
    lamp(g, 90, 96, s.mode === "pass"); lamp(g, 105, 96, s.mode === "fail", "#ff5a3c");
  },

  rover(g, s) {
    const map = [];
    for (const l of s.input) { if (!l) break; map.push(l); }
    const size = Math.floor(Math.min(114 / (map[0]?.length || 13), 82 / (map.length || 9)));
    const w = (map[0]?.length || 13) * size, h = map.length * size, left = Math.round(60 - w / 2), top = Math.round(50 - h / 2);
    box(g, 20, 50, 4, 42, "#8b601a"); box(g, 96, 50, 4, 42, "#8b601a");
    slab(g, 8, 90, 104, 14, olive);
    slab(g, left - 3, top - 3, w + 6, h + 6, gold);
    map.forEach((l, y) => [...l].forEach((c, x) => {
      const X = left + x * size, Y = top + y * size;
      box(g, X, Y, size, size, (x + y) % 2 ? "#c96f42" : "#c06639");
      if (c === "#") { slab(g, X, Y, size, size, ["#6d3a2a", "#94553d", "#42200f"]); box(g, X + 2, Y + 3, 2, 1, "#94553d"); }
      else if ((x * 7 + y * 5) % 4 === 0) box(g, X + 3, Y + 5, 1, 1, "#a04f28");
      if (c === "G") {
        box(g, X + 2, Y + 1, 1, size - 2, "#fff3cf");
        box(g, X + 3, Y + 1 + (Math.floor(s.clock * 3) % 2), 4, 3, "#58e06f");
      }
    }));
    // The rover goes wherever the program's own AT lines say it went.
    const path = s.output.map(l => l.match(/^AT (-?\d+) (-?\d+) ([NESW])/)).filter(Boolean).map(m => [+m[1], +m[2], m[3]]);
    let spot = null;
    if (path.length && s.mode !== "idle" && s.mode !== "work") {
      const p = Math.min(path.length - 1, s.t * 5), k = Math.floor(p), a = path[k], b = path[k + 1] || a;
      for (let q = 1; q <= k; q++) box(g, left + path[q][0] * size + size / 2, top + path[q][1] * size + size / 2, 1, 1, "#ffe1a0");
      spot = [a[0] + (b[0] - a[0]) * (p - k), a[1] + (b[1] - a[1]) * (p - k), p - k > .5 ? b[2] : a[2]];
      s.arrived = p >= path.length - 1;
    } else {
      map.forEach((l, y) => { const x = l.indexOf("S"); if (x >= 0) spot = [x, y, "E"]; });
      s.arrived = false;
    }
    if (spot) {
      const X = Math.round(left + spot[0] * size + size / 2) - 3, Y = Math.round(top + spot[1] * size + size / 2) - 3;
      const flat = spot[2] === "E" || spot[2] === "W";
      box(g, flat ? X : X - 1, flat ? Y - 1 : Y, flat ? 6 : 8, flat ? 8 : 6, "#22180f");
      box(g, X, Y, 6, 6, "#f3ead0");
      box(g, X + 1, Y + 1, 4, 4, "#4f8fb0");
      const eye = {N: [2, 0], S: [2, 5], E: [5, 2], W: [0, 2]}[spot[2]];
      box(g, X + eye[0], Y + eye[1], flat ? 1 : 2, flat ? 2 : 1, "#ff5a3c");
    }
    const home = s.arrived && s.output.includes("GOAL");
    center(g, home ? "GOAL REACHED" : s.arrived ? "ROVER LOST" : spot && path.length ? "DRIVING" : "MARS YARD", 60, 95, "#14190a");
    lamp(g, 16, 97, home); lamp(g, 104, 97, s.arrived && !home || (s.mode === "fail" && !path.length), "#ff5a3c");
  },
};
