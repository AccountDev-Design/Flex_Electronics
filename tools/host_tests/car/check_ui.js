/**
 * check_ui.js - Pruebas del panel web (robot_car_s3/web_ui.h) en el PC.
 *
 * Saca el HTML del literal de C++, lo comprueba, y despues EJECUTA de
 * verdad su JavaScript sobre un DOM de mentira minimo. Asi se detectan
 * cosas que leyendo no se ven: un getElementById a un id que no existe, un
 * comando mal escrito, o que soltar un boton no mande la parada.
 *
 * Lo que NO comprueba: como se ve. Eso hay que mirarlo en un movil.
 *
 * Uso:  node check_ui.js
 */
"use strict";
const fs = require("fs");
const path = require("path");
const vm = require("vm");

let fails = 0, runs = 0;
function check(cond, what) {
  runs++;
  if (!cond) { fails++; console.log("   FALLO: " + what); }
}

/* ---------- 1. extraer el HTML del literal de C++ ---------- */
const src = fs.readFileSync(
  path.join(__dirname, "../../../robot_car_s3/web_ui.h"), "utf8");
const m = src.match(/R"rawliteral\(([\s\S]*)\)rawliteral";/);
if (!m) { console.log("   FALLO: no encuentro el literal del panel"); process.exit(1); }
const html = m[1];

check(html.includes("<!DOCTYPE html>"), "el panel es un documento HTML completo");
check(!html.includes(')rawliteral"'),
      "el HTML no contiene el delimitador que cerraria el literal de C++");

/* ---------- 2. nada de recursos externos ---------- */
/* El carrito crea su propia red y no tiene Internet: si el panel pidiera
 * algo de fuera, se quedaria a medias. La unica URL absoluta permitida es
 * la del video, que se monta con location.hostname. */
const urls = html.match(/(?:src|href)\s*=\s*["'](https?:)?\/\/[^"']+/gi) || [];
check(urls.length === 0, "el panel no carga nada de Internet: " + urls.join(" "));
check(!/@import|fonts\.googleapis/i.test(html), "no hay tipografias externas");

/* ---------- 3. DOM de mentira ---------- */
const registry = new Map();
const sent = [];          /* comandos que el panel manda al carrito */

function parseIds(fragment) {
  const re = /id\s*=\s*["']([A-Za-z0-9_]+)["']/g;
  let x;
  while ((x = re.exec(fragment)) !== null) mkEl(x[1]);
}

function mkEl(id) {
  if (registry.has(id)) return registry.get(id);
  const el = {
    id, dataset: {}, style: {}, textContent: "", value: "", className: "",
    options: [], _h: {},
    addEventListener(t, f) { (this._h[t] = this._h[t] || []).push(f); },
    removeEventListener() {},
    setPointerCapture() {}, releasePointerCapture() {},
    fire(t, ev) {
      (this._h[t] || []).forEach(f => f.call(this, Object.assign(
        { preventDefault() {}, pointerId: 1 }, ev || {})));
    },
    set innerHTML(v) { this._html = v; parseIds(v);
      this.options = (v.match(/<option/g) || []).map(() => ({})); },
    get innerHTML() { return this._html || ""; },
  };
  registry.set(id, el);
  return el;
}
parseIds(html);

/* Ids que el propio panel crea al vuelo (las 4 ruedas). */
const dynamic = [];
for (let i = 0; i < 4; i++) { dynamic.push("w" + i, "ow" + i); }

const padButtons = ["F", "L", "B", "R"].map(d => {
  const b = mkEl("__pad_" + d);
  b.dataset.dir = d;
  return b;
});

const missing = [];
const document_ = {
  hidden: false,
  activeElement: null,
  getElementById(id) {
    if (!registry.has(id)) missing.push(id);
    return mkEl(id);
  },
  querySelectorAll(sel) {
    if (sel.indexOf("[data-dir]") >= 0) return padButtons;
    return [];
  },
  addEventListener(t, f) { (this._h = this._h || {}); (this._h[t] = this._h[t] || []).push(f); },
  fire(t, ev) { ((this._h || {})[t] || []).forEach(f => f(Object.assign(
      { preventDefault() {} }, ev || {}))); },
};

const timers = { intervals: [], timeouts: [] };
const sandbox = {
  document: document_,
  window: { addEventListener(t, f) { (this._h = this._h || {})[t] = f; },
            fire(t) { ((this._h || {})[t] || function () {})(); } },
  location: { hostname: "192.168.4.1" },
  console,
  Date,
  Math,
  Number,
  JSON,
  setInterval: (f, ms) => { timers.intervals.push({ f, ms }); return timers.intervals.length; },
  setTimeout:  (f, ms) => { timers.timeouts.push({ f, ms });  return timers.timeouts.length; },
  fetch: (url) => {
    const q = url.indexOf("c=");
    if (q >= 0) sent.push(decodeURIComponent(url.slice(q + 2)));
    /* Nunca resuelve: el panel no debe depender de la respuesta para
     * seguir mandando ordenes. */
    return { then: () => ({ then: () => ({ catch: () => {} }) }) };
  },
  WebSocket: function () { this.readyState = 0; this.close = function () {}; },
};
sandbox.globalThis = sandbox;

/* ---------- 4. ejecutar el JavaScript del panel ---------- */
const js = (html.match(/<script>([\s\S]*?)<\/script>/) || [])[1];
check(!!js, "el panel trae su JavaScript embebido");

try {
  new vm.Script(js);
  check(true, "el JavaScript del panel no tiene errores de sintaxis");
} catch (e) {
  check(false, "sintaxis del JavaScript: " + e.message);
  console.log("   " + runs + " comprobaciones, " + fails + " fallos");
  process.exit(1);
}

try {
  vm.createContext(sandbox);
  new vm.Script(js).runInContext(sandbox);
  check(true, "el panel arranca sin lanzar excepciones");
} catch (e) {
  check(false, "al arrancar el panel: " + e.message);
}

const unknown = missing.filter(id => dynamic.indexOf(id) < 0);
check(unknown.length === 0,
      "todos los id que busca el JavaScript existen en el HTML: " + unknown.join(", "));

/* ---------- 5. conducir ---------- */
sent.length = 0;
padButtons[0].fire("pointerdown");                       /* mantener adelante */
check(sent[sent.length - 1] === "M,F", "pulsar adelante manda M,F");

/* El latido reenvia la orden mientras el dedo siga puesto. */
const hb = timers.intervals.find(t => t.ms === 200);
check(!!hb, "hay un latido de 200 ms mientras se conduce");
sent.length = 0; hb.f();
check(sent[0] === "M,F", "el latido reenvia la orden activa");

padButtons[0].fire("pointerup");                         /* soltar */
check(sent[sent.length - 1] === "M,S", "soltar manda la parada");
sent.length = 0; hb.f();
check(sent.length === 0, "con el carrito parado el latido no manda nada");

/* Teclado y dedo comparten la misma lista: no pueden contradecirse. */
sent.length = 0;
document_.fire("keydown", { key: "ArrowUp" });
check(sent[sent.length - 1] === "M,F", "la tecla arriba manda M,F");
padButtons[1].fire("pointerdown");                       /* izquierda con el dedo */
check(sent[sent.length - 1] === "M,L", "el dedo manda sobre lo ultimo pulsado");
document_.fire("keyup", { key: "ArrowUp" });
check(sent[sent.length - 1] === "M,L",
      "soltar la tecla no para el carrito si el dedo sigue puesto");
padButtons[1].fire("pointerup");
check(sent[sent.length - 1] === "M,S", "al soltarlo todo, se para");

/* Perder el foco no puede dejar un boton 'pulsado'. */
sent.length = 0;
padButtons[0].fire("pointerdown");
sandbox.window.fire("blur");
check(sent[sent.length - 1] === "M,S", "perder el foco para el carrito");

/* ---------- 6. resto de controles ---------- */
function slider(id, value, evt) {
  const el = registry.get(id);
  el.value = value;
  el.fire(evt);
  return sent[sent.length - 1];
}
check(slider("spd", "200", "change") === "V,200", "el slider de velocidad manda V,<duty>");
check(slider("fric", "900", "change") === "F,900", "el slider de frenada manda F,<duty/s>");
check(slider("gh", "70", "change") === "G,70", "la altura global manda G,<pct>");
check(slider("fr", "30", "change") === "A,30,-1", "el eje delantero manda A,<del>,-1");
check(slider("rr", "80", "change") === "A,-1,80", "el eje trasero manda A,-1,<tra>");
check(slider("w2", "40", "change") === "W,2,40", "una rueda suelta manda W,<idx>,<pct>");
check(registry.get("w0").value === "30", "mover el eje arrastra sus dos ruedas");

registry.get("bIner").fire("click");
check(sent[sent.length - 1] === "B,I", "el selector de inercia manda B,I");
registry.get("bFric").fire("click");
check(sent[sent.length - 1] === "B,F", "el selector de friccion manda B,F");
registry.get("sReset").fire("click");
check(sent[sent.length - 1] === "Z", "restablecer la suspension manda Z");
registry.get("bstop").fire("click");
check(sent[sent.length - 1] === "M,S" && sent.indexOf("X") >= 0,
      "la parada de emergencia manda X y suelta los controles");
registry.get("bstop").fire("click");
check(sent.indexOf("R") >= 0, "volver a pulsarla manda R (reanudar)");

/* ---------- 7. telemetria ---------- */
check(typeof sandbox.apply === "function", "apply() queda accesible");
if (typeof sandbox.apply === "function") {
  let threw = null;
  try {
    sandbox.apply({
      fw: "1.0.0", up: 42,
      drv: { cmd: "F", l: 120, r: 120, lim: 160, mode: "F", fric: 700,
             stop: "ok", estop: false, age: 30, pwm: true },
      sus: { ok: true, err: 0, t: [50, 50, 50, 50], c: [50, 50, 50, 50],
             us: [1500, 1500, 1500, 1500] },
      cam: { ok: true, sen: "OV5640", w: 640, h: 480, fs: 8, fsmax: 9,
             live: true, fps10: 123, err: 0 },
      net: { ap: true, sta: 1, ws: 1 }, sys: { heap: 200000, psram: 8000000 }
    });
  } catch (e) { threw = e.message; }
  check(threw === null, "apply() digiere la telemetria real: " + threw);
  check(registry.get("xRes").textContent === "640x480", "la resolucion se muestra");
  check(registry.get("xFps").textContent.indexOf("12.3") >= 0,
        "los fps medidos se muestran tal cual llegan");
  check(registry.get("res").options.length > 0,
        "el selector de resolucion se rellena con lo que admite el sensor");

  /* Un fallo de hardware tiene que verse, no esconderse. */
  sandbox.apply({
    fw: "1.0.0", up: 9,
    drv: { cmd: "S", l: 0, r: 0, lim: 0, mode: "F", fric: 700,
           stop: "sin_enlace", estop: false, age: 900, pwm: false },
    sus: { ok: false, err: 3, t: [50, 50, 50, 50], c: [50, 50, 50, 50],
           us: [0, 0, 0, 0] },
    cam: { ok: false, sen: "-", w: 0, h: 0, fs: 8, fsmax: 9, live: false,
           fps10: 0, err: 2 },
    net: { ap: true, sta: 0, ws: 0 }, sys: { heap: 100, psram: 0 }
  });
  const err = registry.get("err").textContent;
  check(err.indexOf("Camara") >= 0 && err.indexOf("PCA9685") >= 0 &&
        err.indexOf("comunicacion") >= 0,
        "los fallos de camara, PCA9685 y enlace se avisan en el panel");
}
console.log("   " + runs + " comprobaciones, " + fails + " fallos");
process.exit(fails ? 1 : 0);
