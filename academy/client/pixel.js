// pixel: the drawing basics. Everything is made of rectangles on a small
// canvas; g is its 2D context. FONT has a 3 by 5 letter per character, one
// octal digit per row. BIG has the 5 by 7 letters of the sign.
const FONT = {A:"25755",B:"65656",C:"34443",D:"65556",E:"74647",F:"74644",G:"34553",H:"55755",I:"72227",J:"11152",K:"55655",L:"44447",M:"57755",N:"65555",O:"25552",P:"65644",Q:"25563",R:"65655",S:"34216",T:"72222",U:"55557",V:"55552",W:"55775",X:"55255",Y:"55222",Z:"71247",
0:"75557",1:"26227",2:"71747",3:"71717",4:"55711",5:"74717",6:"74757",7:"71244",8:"75757",9:"75717",".":"00002",":":"02020","-":"00700","+":"02720","=":"07070","/":"11244","!":"22202","?":"71202","#":"57575",'"':"55000","[":"64446","]":"31113","(":"24442",")":"21112",",":"00024",">":"42124","<":"12421","%":"51245","*":"05250","'":"22000","_":"00007"};
const BIG = {M:"1,1b,15,15,11,11,11",O:"e,11,11,11,11,11,e",N:"11,19,15,13,11,11,11",R:"1e,11,11,1e,14,12,11",A:"e,11,11,1f,11,11,11",X:"11,11,a,4,a,11,11",C:"e,11,10,10,10,11,e",D:"1e,11,11,11,11,11,1e",E:"1f,10,10,1e,10,10,1f",Y:"11,11,a,4,4,4,4"};
BIG.M = "11,1b,15,15,11,11,11";

const calm = matchMedia("(prefers-reduced-motion: reduce)").matches;

function box(g, x, y, w, h, color) {
  g.fillStyle = color;
  g.fillRect(Math.round(x), Math.round(y), Math.round(w), Math.round(h));
}
function write(g, words, x, y, color) {
  g.fillStyle = color;
  let at = Math.round(x);
  const top = Math.round(y);
  for (const ch of String(words).toUpperCase()) {
    const rows = FONT[ch];
    if (rows) for (let r = 0; r < 5; r++) for (let c = 0; c < 3; c++)
      if (rows[r] >> (2 - c) & 1) g.fillRect(at + c, top + r, 1, 1);
    at += 4;
  }
}
const wide = words => String(words).length * 4 - 1;
const center = (g, words, x, y, color) => write(g, words, x - wide(words) / 2, y, color);

function disc(g, x, y, r, color) {
  g.fillStyle = color;
  for (let dy = -r; dy <= r; dy++) {
    const half = Math.round(Math.sqrt(r * r + r * .8 - dy * dy));
    g.fillRect(Math.round(x) - half, Math.round(y) + dy, half * 2 + 1, 1);
  }
}
function line(g, x0, y0, x1, y1, color, size = 1) {
  const steps = Math.max(1, Math.ceil(Math.max(Math.abs(x1 - x0), Math.abs(y1 - y0))));
  for (let i = 0; i <= steps; i++)
    box(g, x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps, size, size, color);
}
// A frame with a light top edge and a dark bottom one.
function panel(g, x, y, w, h, color, light, dark) {
  box(g, x, y, w, h, color);
  box(g, x, y, w, 1, light);
  box(g, x, y, 1, h, light);
  box(g, x, y + h - 1, w, 1, dark);
  box(g, x + w - 1, y, 1, h, dark);
}
function lamp(g, x, y, on, color = "#5dfb78") {
  if (on) {
    g.globalAlpha = .25;
    disc(g, x, y, 4, color);
    g.globalAlpha = 1;
  }
  disc(g, x, y, 2, "#1c130d");
  disc(g, x, y, 1, on ? color : "#4d4032");
  if (on) box(g, x, y - 1, 1, 1, "#fff");
}
function reel(g, x, y, r, angle, color = "#d9cba8") {
  disc(g, x, y, r, "#1d1611");
  disc(g, x, y, r - 1, color);
  for (let k = 0; k < 3; k++) {
    const a = angle + k * Math.PI * 2 / 3;
    disc(g, x + Math.cos(a) * r * .55, y + Math.sin(a) * r * .55, Math.max(1, Math.round(r / 4)), "#2a1d14");
  }
  disc(g, x, y, 1, "#1d1611");
}

// Sparks, smoke and paper: little squares that fly and fade.
const bits = [];
function burst(kind, x, y, many) {
  if (calm) many = Math.ceil(many / 5);
  for (let k = 0; k < many; k++) {
    const a = Math.random() * Math.PI * 2, v = 15 + Math.random() * 50;
    bits.push(kind === "smoke"
      ? {kind, x: x + Math.random() * 10 - 5, y, vx: Math.random() * 8 - 4, vy: -8 - Math.random() * 12, life: 1.4 + Math.random()}
      : {kind, x, y, vx: Math.cos(a) * v, vy: Math.sin(a) * v - 25, life: .5 + Math.random() * .7, color: ["#fff3b0", "#ffc44d", "#ff8a3c"][k % 3]});
  }
}
function flyBits(g, dt) {
  for (let k = bits.length - 1; k >= 0; k--) {
    const b = bits[k];
    b.life -= dt;
    if (b.life <= 0) { bits.splice(k, 1); continue; }
    b.x += b.vx * dt;
    b.y += b.vy * dt;
    if (b.kind === "spark") b.vy += 110 * dt;
    const smoke = b.kind === "smoke";
    g.globalAlpha = Math.min(1, b.life) * (smoke ? .45 : 1);
    const size = smoke ? 3 + Math.floor((2.4 - b.life) * 2) : 1;
    box(g, b.x, b.y, size, size, smoke ? "#a89a8a" : b.color);
    g.globalAlpha = 1;
  }
}

(function sign() {
  const g = document.getElementById("sign").getContext("2d");
  let x = 1;
  for (const ch of "MONORAX ACADEMY") {
    if (ch === " ") { x += 5; continue; }
    BIG[ch].split(",").forEach((row, r) => {
      for (let c = 0; c < 5; c++) if (parseInt(row, 16) >> (4 - c) & 1) {
        box(g, x + c + 1, 3 + r + 1, 1, 1, "#8a3812");
        box(g, x + c, 3 + r, 1, 1, r < 3 ? "#f3c65a" : r < 5 ? "#e88a35" : "#d4622b");
      }
    });
    x += 10;
  }
})();
