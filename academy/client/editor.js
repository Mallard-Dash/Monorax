// editor: a textarea with colored code painted right behind it.
const $ = id => document.getElementById(id);
const plainText = t => t.replace(/[&<>"]/g, c => ({"&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;"}[c]));

const WORDS = {
  k: "cell extern return if else route chase repeat in by stop skip print emit scan rev fetch Orbit latch hold dump Args shape enum wrap".split(" "),
  t: "i8 i16 i32 i64 u8 u16 u32 u64 f8 f16 f32 f64 flag text array trail atlas scroll".split(" "),
};
const paintAs = (kind, t) => `<span class="${kind}">${plainText(t)}</span>`;

// Colors code from `at` on; with `inner` it stops at the } that ends a ${...}.
function colorCode(code, at, inner) {
  let out = "", deep = 0;
  while (at < code.length) {
    const rest = code.slice(at, at + 200);
    let m;
    if (inner && rest[0] === "}" && deep === 0) break;
    if (rest[0] === "{") deep++;
    if (rest[0] === "}") deep--;
    if (rest.startsWith("##")) {
      let end = code.indexOf("\n", at);
      if (end < 0) end = code.length;
      out += paintAs("c", code.slice(at, end));
      at = end;
    } else if (rest[0] === '"') {
      let from = at++;
      while (at < code.length && code[at] !== '"' && code[at] !== "\n") {
        if (code[at] === "\\") at += 2;
        else if (code.startsWith("${", at)) {
          out += paintAs("s", code.slice(from, at)) + paintAs("k", "${");
          const part = colorCode(code, at + 2, true);
          out += part.out;
          from = at = part.at;
        } else at++;
      }
      if (code[at] === '"') at++;
      out += paintAs("s", code.slice(from, at));
    } else if ((m = rest.match(/^[A-Za-z_]\w*/))) {
      const w = m[0], kind = WORDS.k.includes(w) ? "k" : WORDS.t.includes(w) ? "t" : rest[w.length] === "(" ? "f" : "";
      out += kind ? paintAs(kind, w) : w;
      at += w.length;
    } else if ((m = rest.match(/^\d[\w]*(\.\d+)?/))) {
      out += paintAs("n", m[0]);
      at += m[0].length;
    } else {
      if (rest[0] === "\n" && inner) break;
      out += plainText(rest[0]);
      at++;
    }
  }
  return {out, at};
}

const editor = {
  bad: 0,
  paint() {
    const code = $("source").value;
    const rows = colorCode(code, 0, false).out.split("\n");
    if (this.bad) rows[this.bad - 1] = `<span class="bad">${rows[this.bad - 1] || " "}</span>`;
    $("paint").innerHTML = rows.join("\n") + "\n";
    $("gutter").innerHTML = rows.map((_, k) => k + 1 === this.bad ? `<span class="bad">${k + 1}</span>` : k + 1).join("\n") + "\n\n\n";
    this.follow();
  },
  follow() {
    const s = $("source");
    $("paint").style.transform = `translate(${-s.scrollLeft}px, ${-s.scrollTop}px)`;
    $("gutter").scrollTop = s.scrollTop;
  },
  mark(n) {
    this.bad = n;
    this.paint();
    if (n) {
      const s = $("source"), y = (n - 1) * 20;
      if (y < s.scrollTop || y > s.scrollTop + s.clientHeight - 40) s.scrollTop = Math.max(0, y - s.clientHeight / 2);
    }
  },
  set(code) {
    $("source").value = code;
    $("source").scrollTop = $("source").scrollLeft = 0;
    this.mark(0);
  },
  // execCommand keeps the browser's own undo working.
  insert(t) {
    if (!document.execCommand("insertText", false, t)) {
      const s = $("source");
      s.setRangeText(t, s.selectionStart, s.selectionEnd, "end");
      s.dispatchEvent(new Event("input"));
    }
  },
};
$("source").addEventListener("scroll", () => editor.follow());
$("source").addEventListener("keydown", e => {
  const s = $("source"), upTo = s.value.slice(0, s.selectionStart), row = upTo.slice(upTo.lastIndexOf("\n") + 1);
  if (e.key === "Escape") { e.preventDefault(); $("run").focus(); }
  else if (e.ctrlKey || e.metaKey || e.altKey) return;
  else if (e.key === "Tab" && !e.shiftKey && s.selectionStart === s.selectionEnd) {
    e.preventDefault();
    editor.insert(" ".repeat(4 - row.length % 4));
  } else if (e.key === "Enter") {
    e.preventDefault();
    const code = row.replace(/##.*/, "").trimEnd();
    editor.insert("\n" + row.match(/^ */)[0] + (code.endsWith("{") ? "    " : ""));
  } else if (e.key === "}" && /^ {4,}$/.test(row) && s.selectionStart === s.selectionEnd) {
    e.preventDefault();
    s.setSelectionRange(s.selectionStart - 4, s.selectionStart);
    editor.insert("}");
  }
});
