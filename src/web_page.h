/**
 * web_page.h - Panel de control (HTML + CSS + JS en un solo archivo).
 *
 * Todo va embebido en el firmware: NO hay CDN, ni fuentes externas, ni una
 * sola peticion a Internet. Tiene que funcionar con el movil conectado
 * directamente al AP del robot, sin router y sin datos.
 *
 * Transporte: WebSocket cuando esta disponible (telemetria y joystick en
 * tiempo real) y, si el WebSocket se cae, el mismo panel sigue funcionando
 * por HTTP normal contra las rutas /api.
 */
#pragma once

#include <Arduino.h>

static const char INDEX_HTML[] PROGMEM = R"HTMLPAGE(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>Robot IA</title>
<style>
:root{
  --bg:#0d1117; --card:#161b22; --card2:#1c2330; --line:#2b3444;
  --fg:#e6edf3; --dim:#8b98a8; --accent:#2dd4bf; --accent2:#f59e0b;
  --danger:#ef4444; --ok:#22c55e;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;padding:0}
body{
  background:var(--bg);color:var(--fg);
  font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;
  padding:10px 10px 28px;font-size:15px;
  overscroll-behavior:none;touch-action:manipulation;
}
h1{font-size:20px;margin:0;letter-spacing:.5px}
.top{display:flex;align-items:center;gap:10px;margin-bottom:12px}
.dot{width:10px;height:10px;border-radius:50%;background:var(--danger);
     box-shadow:0 0 8px currentColor;transition:.2s}
.dot.on{background:var(--ok)}
.sub{color:var(--dim);font-size:12px;margin-left:auto;text-align:right;line-height:1.3}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;
      padding:12px;margin-bottom:12px}
.card h2{font-size:12px;text-transform:uppercase;letter-spacing:1.2px;
         color:var(--dim);margin:0 0 10px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(96px,1fr));gap:8px}
.stat{background:var(--card2);border-radius:10px;padding:8px 10px;min-width:0}
.stat .k{font-size:10px;color:var(--dim);text-transform:uppercase;letter-spacing:.8px}
.stat .v{font-size:17px;font-weight:650;margin-top:3px;
         white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.stat .v small{font-size:11px;color:var(--dim);font-weight:400}

/* ---------- modos ---------- */
.modes{display:grid;grid-template-columns:1fr 1fr;gap:10px}
button{font-family:inherit;font-size:15px;color:var(--fg);background:var(--card2);
       border:1px solid var(--line);border-radius:12px;padding:14px 8px;
       font-weight:600;cursor:pointer;transition:.12s;user-select:none}
button:active{transform:scale(.96)}
button.sel{background:var(--accent);color:#06231f;border-color:var(--accent)}
button.warn{background:var(--danger);color:#fff;border-color:var(--danger)}

/* ---------- joystick ---------- */
.joywrap{display:flex;justify-content:center}
#joy{width:200px;height:200px;border-radius:50%;position:relative;
     background:radial-gradient(circle at 50% 50%,#1e2733 0%,#141a24 70%);
     border:2px solid var(--line);touch-action:none}
#joy .cross{position:absolute;inset:0;pointer-events:none}
#joy .cross:before,#joy .cross:after{content:"";position:absolute;background:var(--line)}
#joy .cross:before{left:50%;top:8%;bottom:8%;width:1px;transform:translateX(-50%)}
#joy .cross:after{top:50%;left:8%;right:8%;height:1px;transform:translateY(-50%)}
#knob{position:absolute;width:66px;height:66px;border-radius:50%;
      left:50%;top:50%;transform:translate(-50%,-50%);
      background:var(--accent);box-shadow:0 3px 14px rgba(45,212,191,.45);
      pointer-events:none;transition:background .15s}
#knob.act{background:var(--accent2);box-shadow:0 3px 14px rgba(245,158,11,.5)}
.joyval{text-align:center;color:var(--dim);font-size:12px;margin-top:8px;
        font-variant-numeric:tabular-nums}

/* ---------- direccionales ---------- */
.dpad{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;
      max-width:280px;margin:0 auto}
.dpad button{height:62px;font-size:22px}
.dpad .stop{background:var(--danger);color:#fff;border-color:var(--danger);font-size:15px}
.sp1{grid-column:1}.sp3{grid-column:3}

/* ---------- slider ---------- */
input[type=range]{width:100%;height:38px;-webkit-appearance:none;background:transparent}
input[type=range]::-webkit-slider-runnable-track{height:10px;border-radius:5px;background:var(--card2);border:1px solid var(--line)}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:32px;height:32px;
  border-radius:50%;background:var(--accent);margin-top:-12px;box-shadow:0 2px 8px rgba(0,0,0,.5)}
input[type=range]::-moz-range-track{height:10px;border-radius:5px;background:var(--card2)}
input[type=range]::-moz-range-thumb{width:32px;height:32px;border:0;border-radius:50%;background:var(--accent)}
.spdrow{display:flex;align-items:center;gap:12px}
.spdval{font-size:22px;font-weight:700;min-width:64px;text-align:right;
        font-variant-numeric:tabular-nums;color:var(--accent)}

.actions{display:grid;grid-template-columns:repeat(2,1fr);gap:9px}
.actions button{font-size:13px;padding:13px 6px}
#cam{width:100%;border-radius:10px;display:none;background:#000;min-height:60px}
.hint{color:var(--dim);font-size:11px;margin-top:8px;line-height:1.45}
.bad{color:var(--danger)}
</style>
</head>
<body>

<div class="top">
  <div class="dot" id="dot"></div>
  <h1>ROBOT IA</h1>
  <div class="sub"><span id="conn">conectando...</span><br><span id="up"></span></div>
</div>

<div class="card">
  <h2>Estado</h2>
  <div class="grid">
    <div class="stat"><div class="k">Modo</div><div class="v" id="mode">-</div></div>
    <div class="stat"><div class="k">Estado</div><div class="v" id="state">-</div></div>
    <div class="stat"><div class="k">Objeto</div><div class="v" id="obj">-</div></div>
    <div class="stat"><div class="k">Color</div><div class="v" id="color">-</div></div>
    <div class="stat"><div class="k">Temperatura</div><div class="v" id="temp">-</div></div>
    <div class="stat"><div class="k">Humedad</div><div class="v" id="hum">-</div></div>
    <div class="stat"><div class="k">Frente</div><div class="v" id="df">-</div></div>
    <div class="stat"><div class="k">Atr&aacute;s</div><div class="v" id="dr">-</div></div>
    <div class="stat"><div class="k">Cuello</div><div class="v" id="neck">-</div></div>
    <div class="stat"><div class="k">Velocidad</div><div class="v" id="spdv">-</div></div>
  </div>
</div>

<div class="card">
  <h2>Modo de trabajo</h2>
  <div class="modes">
    <button id="bMan" onclick="send('D,M')">MANUAL</button>
    <button id="bAut" onclick="send('D,A')">AUT&Oacute;NOMO</button>
  </div>
</div>

<div class="card">
  <h2>Joystick del cuello (Pan / Tilt)</h2>
  <div class="joywrap">
    <div id="joy"><div class="cross"></div><div id="knob"></div></div>
  </div>
  <div class="joyval">X <span id="jx">0</span> &nbsp;&nbsp; Y <span id="jy">0</span></div>
</div>

<div class="card">
  <h2>Movimiento</h2>
  <div class="dpad">
    <div></div>
    <button class="mv" data-c="F">&#9650;</button>
    <div></div>
    <button class="mv sp1" data-c="L">&#9664;</button>
    <button class="stop" onclick="stopNow()">STOP</button>
    <button class="mv sp3" data-c="R">&#9654;</button>
    <div></div>
    <button class="mv" data-c="B">&#9660;</button>
    <div></div>
  </div>
</div>

<div class="card">
  <h2>Velocidad</h2>
  <div class="spdrow">
    <input type="range" id="spd" min="0" max="100" value="60">
    <div class="spdval" id="spdlbl">60%</div>
  </div>
</div>

<div class="card">
  <h2>Acciones</h2>
  <div class="actions">
    <button onclick="send('C')">CENTRAR CUELLO</button>
    <button onclick="send('K')">LEER COLOR</button>
    <button onclick="send('T')">TEMPERATURA</button>
    <button onclick="send('H')">HUMEDAD</button>
    <button onclick="toggleCam()" id="bCam">VER C&Aacute;MARA</button>
    <button class="warn" onclick="stopAll()">DETENER TODO</button>
  </div>
  <img id="cam" alt="">
  <div class="hint" id="hint"></div>
</div>

<script>
"use strict";
var ws=null, wsOk=false, lastSpd=60, camOn=false, tmr=null;

/* ---------------- transporte ---------------- */
function connect(){
  try{
    ws=new WebSocket("ws://"+location.host+"/ws");
    ws.onopen=function(){ wsOk=true; setConn(true,"WebSocket"); };
    ws.onclose=function(){ wsOk=false; setConn(false,"reconectando..."); setTimeout(connect,1500); };
    ws.onerror=function(){ try{ws.close();}catch(e){} };
    ws.onmessage=function(e){ try{ paint(JSON.parse(e.data)); }catch(err){} };
  }catch(e){ wsOk=false; setConn(false,"sondeo HTTP"); setTimeout(connect,2500); }
}
/* Si el WebSocket no va, el panel sigue vivo por HTTP. */
function poll(){
  if(wsOk) return;
  fetch("/api/telemetry",{cache:"no-store"})
    .then(function(r){return r.json();})
    .then(function(j){ setConn(true,"HTTP"); paint(j); })
    .catch(function(){ setConn(false,"sin conexión"); });
}
function send(cmd){
  if(wsOk && ws && ws.readyState===1){ ws.send(cmd); return; }
  fetch("/api/cmd?c="+encodeURIComponent(cmd),{cache:"no-store"}).catch(function(){});
}
function setConn(ok,txt){
  document.getElementById("dot").className = ok?"dot on":"dot";
  document.getElementById("conn").textContent = txt;
}

/* ---------------- pintado ---------------- */
function f1(v){ return (v===null||v===undefined||isNaN(v))?"--":(Math.round(v*10)/10); }
function paint(d){
  var g=function(id){return document.getElementById(id);};
  g("mode").textContent  = d.mode;
  g("state").textContent = d.state;
  g("obj").innerHTML     = (d.obj && d.obj!=="none")
      ? d.objn+" <small>"+Math.round(d.conf*100)+"%</small>" : "&mdash;";
  g("color").textContent = d.color;
  g("temp").innerHTML    = d.env? f1(d.t)+" <small>°C</small>" : "&mdash;";
  g("hum").innerHTML     = d.env? Math.round(d.h)+" <small>%</small>" : "&mdash;";
  g("df").innerHTML      = (d.df<0)?"<span class='bad'>--</span>":f1(d.df)+" <small>cm</small>";
  g("dr").innerHTML      = (d.dr<0)?"<span class='bad'>--</span>":f1(d.dr)+" <small>cm</small>";
  g("neck").innerHTML    = d.pan+"° / "+d.tilt+"°"+(d.neckuser?" <small>(tú)</small>":"");
  g("spdv").innerHTML    = d.applied+"<small>%</small>";
  g("up").textContent    = "activo "+d.up+" s";

  g("bMan").className = (d.mode==="MANUAL")?"sel":"";
  g("bAut").className = (d.mode==="MANUAL")?"":"sel";

  if(document.activeElement!==g("spd") && !sliding){
    g("spd").value=d.speed; g("spdlbl").textContent=d.speed+"%";
  }

  var h=[];
  if(!d.health.cam)   h.push("cámara no disponible");
  if(!d.health.env)   h.push("DHT11 sin lectura");
  if(!d.health.color) h.push("sensor de color sin lectura");
  if(!d.health.oled)  h.push("OLED no detectada");
  if(!d.health.usf)   h.push("HC-SR04 frontal sin eco");
  if(!d.health.usr)   h.push("HC-SR04 trasero sin eco");
  if(d.stop) h.push("PARADA DE EMERGENCIA ACTIVA");
  g("hint").innerHTML = h.length? "⚠ "+h.join(" · ")
                                : "Visión: "+d.backend+" · "+(d.fps/10).toFixed(1)+" fps";
}

/* ---------------- joystick proporcional ---------------- */
var joy=document.getElementById("joy"), knob=document.getElementById("knob");
var jActive=false, jx=0, jy=0, lastSent=0;

function joyFromEvent(ev){
  var r=joy.getBoundingClientRect();
  var cx=r.left+r.width/2, cy=r.top+r.height/2;
  var p=(ev.touches&&ev.touches[0])?ev.touches[0]:ev;
  var dx=p.clientX-cx, dy=p.clientY-cy;
  var rad=r.width/2-33;
  var dist=Math.sqrt(dx*dx+dy*dy);
  if(dist>rad){ dx=dx/dist*rad; dy=dy/dist*rad; }
  knob.style.left=(r.width/2+dx)+"px";
  knob.style.top =(r.height/2+dy)+"px";
  /* -100..+100 en cada eje por separado: por eso una diagonal mueve
     los dos servos a la vez, y no es un pad de 8 direcciones. */
  jx=Math.round(dx/rad*100);
  jy=Math.round(-dy/rad*100);
  document.getElementById("jx").textContent=jx;
  document.getElementById("jy").textContent=jy;
}
function joyStart(ev){ jActive=true; knob.classList.add("act"); joyFromEvent(ev); ev.preventDefault(); }
function joyMove(ev){ if(!jActive)return; joyFromEvent(ev); ev.preventDefault(); }
function joyEnd(){
  if(!jActive)return;
  jActive=false; knob.classList.remove("act");
  jx=0; jy=0;
  knob.style.left="50%"; knob.style.top="50%";
  document.getElementById("jx").textContent="0";
  document.getElementById("jy").textContent="0";
  send("J,0,0");
}
joy.addEventListener("touchstart",joyStart,{passive:false});
joy.addEventListener("touchmove", joyMove ,{passive:false});
joy.addEventListener("touchend",  joyEnd);
joy.addEventListener("touchcancel",joyEnd);
joy.addEventListener("mousedown", joyStart);
window.addEventListener("mousemove",joyMove);
window.addEventListener("mouseup",  joyEnd);

/* Se envia a ritmo fijo: mas suave para el servo y menos trafico. */
setInterval(function(){
  if(jActive) send("J,"+jx+","+jy);
},80);

/* ---------------- botones de movimiento ---------------- */
/* Se repite el comando mientras el dedo siga puesto. Si el navegador se
   calla, el robot lo detecta y para solo (failsafe en el firmware). */
var mvTimer=null, mvCmd=null;
function mvStart(c){
  mvCmd=c; send("M,"+c);
  if(mvTimer) clearInterval(mvTimer);
  mvTimer=setInterval(function(){ if(mvCmd) send("M,"+mvCmd); },250);
}
function mvStop(){
  mvCmd=null;
  if(mvTimer){ clearInterval(mvTimer); mvTimer=null; }
  send("M,S");
}
Array.prototype.forEach.call(document.querySelectorAll(".mv"),function(b){
  var c=b.getAttribute("data-c");
  b.addEventListener("touchstart",function(e){mvStart(c);e.preventDefault();},{passive:false});
  b.addEventListener("touchend",  function(e){mvStop();e.preventDefault();});
  b.addEventListener("touchcancel",mvStop);
  b.addEventListener("mousedown", function(){mvStart(c);});
  b.addEventListener("mouseup",   mvStop);
  b.addEventListener("mouseleave",function(){ if(mvCmd===c) mvStop(); });
});
function stopNow(){ mvStop(); send("M,S"); }
function stopAll(){ mvStop(); send("X"); }

/* ---------------- velocidad ---------------- */
var sliding=false, spd=document.getElementById("spd");
spd.addEventListener("input",function(){
  sliding=true;
  document.getElementById("spdlbl").textContent=spd.value+"%";
  if(Date.now()-lastSent>90){ lastSent=Date.now(); send("S,"+spd.value); }
});
spd.addEventListener("change",function(){ sliding=false; send("S,"+spd.value); });

/* ---------------- camara ---------------- */
function toggleCam(){
  camOn=!camOn;
  var img=document.getElementById("cam");
  if(camOn){
    img.src="http://"+location.hostname+":81/stream";
    img.style.display="block";
    document.getElementById("bCam").textContent="OCULTAR CÁMARA";
  }else{
    img.src=""; img.style.display="none";
    document.getElementById("bCam").textContent="VER CÁMARA";
  }
}

connect();
setInterval(poll,600);
poll();
</script>
</body>
</html>
)HTMLPAGE";
