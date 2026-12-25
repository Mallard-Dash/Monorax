// game: shifts, running code, and what the console says about it.
let state = {levels: [], done: [], open: 1, rank: ""}, level = null, tab = "mission", hintsSeen = {}, running = false, turn = 0;

// Drafts live in the browser; finished shifts live in the server's scroll.
const drafts = {
  get(n) { try { return localStorage.getItem("academy.draft." + n); } catch { return null; } },
  set(n, code) { try { code === null ? localStorage.removeItem("academy.draft." + n) : localStorage.setItem("academy.draft." + n, code); } catch {} },
};

const sound = {
  on: true, at: null,
  play(notes, shape = "square", length = .09) {
    if (!this.on) return;
    try {
      this.at = this.at || new AudioContext();
      notes.forEach((hz, k) => {
        const o = this.at.createOscillator(), v = this.at.createGain(), t = this.at.currentTime + k * length;
        o.type = shape; o.frequency.value = hz;
        v.gain.setValueAtTime(.04, t); v.gain.exponentialRampToValueAtTime(.0004, t + length * 1.6);
        o.connect(v).connect(this.at.destination); o.start(t); o.stop(t + length * 1.7);
      });
    } catch {}
  },
};

// Every request carries the header that shows it comes from this page.
async function ask(where, body) {
  const answer = await fetch(where, body === undefined ? {} : {method: "POST", body, headers: {"X-Academy": "1", "Content-Type": "text/plain"}});
  return answer.json();
}

const prose = t => plainText(t.trim()).replace(/`([^`]+)`/g, "<code>$1</code>");
const block = t => `<pre>${t.trim() ? plainText(t.trimEnd()) : "(nothing)"}</pre>`;

function drawCards() {
  $("rank").textContent = state.rank;
  $("count").textContent = `${state.done.length}/12`;
  $("cards").replaceChildren(...state.levels.map(l => {
    const b = document.createElement("button"), done = state.done.includes(l.n);
    b.className = "card" + (done ? " done" : "") + (level && l.n === level.n ? " now" : "");
    b.disabled = l.n > state.open && !done;
    if (level && l.n === level.n) b.setAttribute("aria-current", "true");
    b.innerHTML = `<b>${String(l.n).padStart(2, "0")}</b><small>${done ? "done" : b.disabled ? "locked" : "open"}</small><span>${plainText(l.title)}</span>`;
    b.onclick = () => enter(l.n);
    return b;
  }));
}

function drawSheet() {
  document.querySelectorAll("[data-tab]").forEach(b => b.setAttribute("aria-selected", b.dataset.tab === tab));
  const sheet = $("sheet"), seen = hintsSeen[level.n] || 0;
  if (tab === "mission") sheet.innerHTML = `<p>${prose(level.brief)}</p><h3>Your job</h3><p>${prose(level.goal)}</p>`;
  if (tab === "notes") sheet.innerHTML = `<pre>${colorPaper(level.notes.trimEnd())}</pre>`;
  if (tab === "sample") sheet.innerHTML = `<div class="pair"><div><h3>The program reads</h3>${block(level.input)}</div><div><h3>It must print</h3>${block(level.expected)}</div></div>`;
  if (tab === "hint") {
    sheet.innerHTML = level.hints.slice(0, seen).map(h => `<p>${prose(h)}</p>`).join("");
    if (seen < level.hints.length) {
      const b = document.createElement("button");
      b.className = "key";
      b.textContent = seen ? "Another hint" : "Show a hint";
      b.onclick = () => { hintsSeen[level.n] = seen + 1; drawSheet(); };
      sheet.append(b);
    }
  }
}
// On paper only the comments and keywords stand out.
const colorPaper = code => colorCode(code, 0, false).out
  .replace(/class="k"/g, 'style="font-weight:700"').replace(/class="c"/g, 'style="color:#7a5a34"').replace(/class="[tsnf]"/g, "");

const tell = html => { $("console").innerHTML = html; $("console").scrollTop = 0; };
const led = mode => { $("led").className = "led " + mode; };

function enter(n) {
  if (running) return;
  level = state.levels[n - 1];
  tab = "mission";
  turn++;
  $("title").textContent = `${n}. ${level.title}`;
  editor.set(drafts.get(n) ?? level.starter);
  show.machine = level.machine;
  setScene("idle", level.input, "");
  show.cheer = -9;
  led("");
  $("next").hidden = !(state.done.includes(n) && n < 12);
  $("drive").hidden = !(n === 12 && state.done.includes(12));
  tell(`<p class="dim">Terminal ready. Write your code, then press COMPILE &amp; RUN.</p>`);
  drawCards();
  drawSheet();
}

function rows(t) { return t.trimEnd().split("\n"); }
function compare(got, want) {
  const a = rows(got), b = rows(want);
  let first = 0;
  while (first < Math.max(a.length, b.length) && a[first]?.trimEnd() === b[first]?.trimEnd()) first++;
  const side = (list, name) => `<div><p class="dim">${name}</p><pre>${list.map((l, k) => k === first ? `<span class="off">${plainText(l) || " "}</span>` : plainText(l)).join("\n")}${first >= list.length ? '\n<span class="off">(line missing)</span>' : ""}</pre></div>`;
  return `<div class="diff">${side(a, "Your program printed")}${side(b, "It should print")}</div>`;
}

function report(r) {
  const time = `<p class="dim">compiled in ${r.compile_ms} ms${r.test ? `, ran in ${r.run_ms} ms` : ""}</p>`;
  if (r.passed) {
    const first = !state.done.includes(level.n), last = level.n === 12;
    return time + `<p class="good">${r.tests} of ${r.tests} tests passed. ${last ? "Your own language drives a rover!" : "Shift complete."}</p>` +
      (first && r.rank !== state.rank ? `<p class="good">Promoted to ${plainText(r.rank)}.</p>` : "") +
      (last ? `<p>Type a script below and your interpreter will run it on this map.</p>` : "") +
      `<pre>${plainText(r.output)}</pre>`;
  }
  let text = r.test ? time : `<p class="dim">${r.compile_ms ? `the compiler stopped after ${r.compile_ms} ms` : ""}</p>`;
  if (r.error) text += `<p class="err">${plainText(r.error)}</p>`;
  if (r.test && !/^The output is right/.test(r.error)) {
    text += `<p>Test ${r.test} of ${r.tests} failed.</p>` + compare(r.output, r.expected);
    if (r.input.trim()) text += `<p class="dim">The input was</p><pre>${plainText(r.input.trimEnd())}</pre>`;
  }
  return text;
}

async function run() {
  if (running || !level) return;
  running = true;
  $("run").disabled = true;
  const mine = ++turn;
  editor.mark(0);
  led("work");
  tell(`<p class="dim">compiling...</p>`);
  setScene("work", level.input, "");
  sound.play([220, 330], "triangle", .12);
  const landed = new Promise(ok => setTimeout(ok, 900));
  let r;
  try {
    r = await ask("/run?level=" + level.n, $("source").value.replace(/\r/g, ""));
  } catch {
    r = {passed: false, output: "", error: "The mainframe doesn't answer. Is ./academy still running?", compile_ms: 0, test: 0, input: "", expected: ""};
  }
  tell(report(r));
  // A line in a fetched file ends in "on ln 3 in math.rax]"; that isn't ours.
  const line = r.error.match(/ on ln (\d+)\]/);
  if (line) editor.mark(+line[1]);
  await landed;
  running = false;
  $("run").disabled = false;
  if (mine !== turn) return;
  if (r.done) Object.assign(state, {done: r.done, open: r.open, rank: r.rank});
  led(r.passed ? "pass" : "fail");
  setScene(r.passed ? "pass" : "fail", r.input || level.input, r.output);
  sound.play(r.passed ? [523, 659, 784, 1047] : [150, 110], r.passed ? "square" : "sawtooth");
  if (r.passed) {
    $("next").hidden = level.n === 12;
    $("drive").hidden = level.n !== 12;
  }
  drawCards();
}

async function driveRover(e) {
  e.preventDefault();
  if (running) return;
  running = true;
  led("work");
  setScene("work");
  const landed = new Promise(ok => setTimeout(ok, 900));
  let r;
  try { r = await ask("/drive", $("script").value + "\n"); }
  catch { r = {passed: false, output: "", input: "", error: "The mainframe doesn't answer. Is ./academy still running?"}; }
  await landed;
  running = false;
  tell((r.error ? `<p class="err">${plainText(r.error)}</p>` : `<p class="${r.passed ? "good" : "dim"}">${r.passed ? "The rover found the flag." : "The rover stopped before the flag."}</p>`) + `<pre>${plainText(r.output)}</pre>`);
  led(r.passed ? "pass" : "fail");
  setScene(r.passed ? "pass" : "fail", r.input || undefined, r.output);
  sound.play(r.passed ? [523, 659, 784, 1047] : [150, 110], r.passed ? "square" : "sawtooth");
}

$("source").addEventListener("input", () => {
  show.typed = now();
  editor.bad = 0;
  editor.paint();
  drafts.set(level.n, $("source").value);
});
$("run").onclick = run;
$("drive").onsubmit = driveRover;
$("next").onclick = () => enter(level.n + 1);
$("restore").onclick = () => {
  if ($("source").value !== level.starter && !confirm("Replace your code with the starter code?")) return;
  drafts.set(level.n, null);
  editor.set(level.starter);
};
$("sound").onclick = () => {
  sound.on = !sound.on;
  $("sound").textContent = sound.on ? "Sound on" : "Sound off";
  $("sound").setAttribute("aria-pressed", sound.on);
};
$("wipe").onclick = async () => {
  if (!confirm("Forget all finished shifts and your code, and start over?")) return;
  Object.assign(state, await ask("/reset", ""));
  for (let n = 1; n <= 12; n++) drafts.set(n, null);
  hintsSeen = {};
  enter(1);
};
document.querySelectorAll("[data-tab]").forEach(b => b.onclick = () => { tab = b.dataset.tab; drawSheet(); });
addEventListener("keydown", e => { if ((e.ctrlKey || e.metaKey) && e.key === "Enter") { e.preventDefault(); run(); } });

ask("/state").then(s => {
  state = s;
  const next = s.levels.find(l => !s.done.includes(l.n) && l.n <= s.open);
  enter(next ? next.n : 12);
}).catch(() => tell(`<p class="err">The mainframe doesn't answer. Is ./academy still running?</p>`));
