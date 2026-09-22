/**
 * web_ui.h - Panel de control completo (HTML + CSS + JavaScript) embebido.
 *
 * Va dentro del firmware a proposito: el carrito crea su propia red y no
 * tiene salida a Internet, asi que NO se puede depender de ninguna fuente
 * externa (ni tipografias, ni iconos, ni librerias de CDN). Todo lo que se
 * ve aqui sale del propio ESP32-S3.
 *
 * El texto vive en flash (PROGMEM). En el ESP32 la flash esta mapeada en
 * memoria, asi que se puede enviar directamente sin copiarlo a RAM.
 */
#pragma once

#include <Arduino.h>

static const char CAR_WEB_UI[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no,viewport-fit=cover">
<title>Flex Car S3</title>
<style>
:root{
  --bg:#11151c; --panel:#1a2029; --panel2:#222a35; --line:#2e3846;
  --tx:#e7edf5; --dim:#8b97a8; --ok:#3ddc84; --warn:#ffb300; --bad:#ff5252;
  --acc:#4aa8ff;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;padding:0;background:var(--bg);color:var(--tx);
  font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;font-size:15px}
body{padding:8px 8px calc(8px + env(safe-area-inset-bottom))}
h1{font-size:15px;margin:0;letter-spacing:.5px}
header{display:flex;align-items:center;gap:10px;padding:6px 10px;margin-bottom:8px;
  background:var(--panel);border:1px solid var(--line);border-radius:10px}
.grid{display:grid;gap:8px;grid-template-columns:1fr}
@media(min-width:760px){.grid{grid-template-columns:1fr 1fr}
  .wide{grid-column:1/-1}}
.card{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:10px}
.card h2{font-size:12px;text-transform:uppercase;letter-spacing:1px;color:var(--dim);
  margin:0 0 8px}
/* ---- indicadores ---- */
.dot{width:9px;height:9px;border-radius:50%;background:var(--bad);display:inline-block;
  flex:0 0 auto}
.dot.on{background:var(--ok)}.dot.warn{background:var(--warn)}
.pill{display:inline-flex;align-items:center;gap:6px;background:var(--panel2);
  border:1px solid var(--line);border-radius:999px;padding:3px 9px;font-size:12px}
/* ---- video ---- */
#stage{position:relative;width:100%;aspect-ratio:4/3;background:#000;overflow:hidden;
  border-radius:10px;border:1px solid var(--line);display:flex;
  align-items:center;justify-content:center}
#cam{max-width:100%;max-height:100%;display:block;transform-origin:center center;
  transition:transform .12s linear}
#camoff{position:absolute;color:var(--dim);font-size:13px;text-align:center;padding:12px}
.vbar{display:flex;flex-wrap:wrap;gap:6px;margin-top:8px}
/* ---- botones ---- */
button,select{font:inherit;color:var(--tx);background:var(--panel2);
  border:1px solid var(--line);border-radius:9px;padding:8px 10px;cursor:pointer}
button:active{background:#33404f}
button.sm{padding:6px 9px;font-size:13px}
button[data-on="1"]{background:var(--acc);border-color:var(--acc);color:#04121f;
  font-weight:600}
/* ---- cruceta ---- */
#pad{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;touch-action:none;
  user-select:none;-webkit-user-select:none}
#pad button{height:64px;font-size:22px;font-weight:700}
#pad .empty{visibility:hidden}
#bstop{grid-column:1/-1;height:52px;background:#40161a;border-color:#7a2630;
  color:#ff8a8a;font-weight:700;letter-spacing:1px}
#bstop[data-on="1"]{background:var(--bad);color:#fff}
.hold{background:#2b3a4a}
/* ---- sliders ---- */
.row{display:flex;align-items:center;gap:8px;margin:7px 0}
.row label{flex:0 0 92px;font-size:12px;color:var(--dim)}
.row output{flex:0 0 56px;text-align:right;font-variant-numeric:tabular-nums;
  font-size:13px}
input[type=range]{flex:1;min-width:0;accent-color:var(--acc);height:26px}
/* ---- diagnostico ---- */
table{width:100%;border-collapse:collapse;font-size:13px}
td{padding:3px 0;border-bottom:1px solid var(--line)}
td:last-child{text-align:right;color:var(--dim)}
tr:last-child td{border-bottom:none}
.seg{display:flex;gap:6px}
.seg button{flex:1}
small{color:var(--dim);font-size:11px;line-height:1.4;display:block;margin-top:6px}
</style>
</head>
<body>

<header>
  <span class="dot" id="dLink"></span>
  <h1>FLEX CAR S3</h1>
  <span class="pill" id="pLink" style="margin-left:auto">conectando</span>
</header>

<div class="grid">

  <!-- ============ VIDEO ============ -->
  <section class="card">
    <h2>Camara</h2>
    <div id="stage">
      <img id="cam" alt="">
      <div id="camoff">Sin video</div>
    </div>
    <div class="vbar">
      <button class="sm" id="zin">Zoom +</button>
      <button class="sm" id="zout">Zoom -</button>
      <button class="sm" id="mir">Espejo</button>
      <button class="sm" id="flip">Voltear</button>
      <button class="sm" id="rot">Girar 90</button>
      <button class="sm" id="vreset">Restablecer</button>
      <select id="res" class="sm"></select>
    </div>
    <small>El zoom, el espejo, el volteo y el giro se hacen en el navegador
    (CSS): el ESP32-S3 no procesa ni un fotograma de mas. El zoom es digital
    sobre la imagen recibida, no optico.</small>
  </section>

  <!-- ============ CONDUCCION ============ -->
  <section class="card">
    <h2>Conduccion</h2>
    <div id="pad">
      <div class="empty"></div>
      <button data-dir="F">&#9650;</button>
      <div class="empty"></div>
      <button data-dir="L">&#9664;</button>
      <button data-dir="B">&#9660;</button>
      <button data-dir="R">&#9654;</button>
      <button id="bstop">PARADA DE EMERGENCIA</button>
    </div>

    <div class="row">
      <label for="spd">Velocidad</label>
      <input type="range" id="spd" min="0" max="255" value="160">
      <output id="oSpd">160</output>
    </div>

    <h2 style="margin-top:12px">Modo de frenado</h2>
    <div class="seg">
      <button id="bFric" data-on="1">Friccion simulada</button>
      <button id="bIner">Sin friccion / Inercia</button>
    </div>
    <div class="row" id="rowFric">
      <label for="fric">Frenada</label>
      <input type="range" id="fric" min="120" max="2000" step="20" value="700">
      <output id="oFric">700</output>
    </div>
    <small id="modeHelp"></small>

    <div class="vbar" style="margin-top:10px">
      <span class="pill"><span class="dot" id="dMot"></span><span id="tMot">motores</span></span>
      <span class="pill"><span class="dot" id="dCmd"></span><span id="tCmd">-</span></span>
      <span class="pill" id="pDuty">L 0 / R 0</span>
    </div>
  </section>

  <!-- ============ SUSPENSION ============ -->
  <section class="card">
    <h2>Suspension</h2>
    <div class="row">
      <label for="gh">Altura global</label>
      <input type="range" id="gh" min="0" max="100" value="50">
      <output id="oGh">50%</output>
    </div>
    <div class="row">
      <label for="fr">Eje delantero</label>
      <input type="range" id="fr" min="0" max="100" value="50">
      <output id="oFr">50%</output>
    </div>
    <div class="row">
      <label for="rr">Eje trasero</label>
      <input type="range" id="rr" min="0" max="100" value="50">
      <output id="oRr">50%</output>
    </div>
    <div id="wheels"></div>
    <div class="vbar">
      <button class="sm" id="sReset">Posicion de reposo</button>
      <span class="pill"><span class="dot" id="dPca"></span><span id="tPca">PCA9685</span></span>
    </div>
    <small>Recorrido y centro de cada servo se calibran en
    <code>car_config.h</code> (SUSP_CAL_*). Amplia el recorrido poco a poco
    comprobando que el brazo no hace tope.</small>
  </section>

  <!-- ============ DIAGNOSTICO ============ -->
  <section class="card">
    <h2>Diagnostico</h2>
    <table>
      <tr><td>Camara</td><td id="xCam">-</td></tr>
      <tr><td>Resolucion</td><td id="xRes">-</td></tr>
      <tr><td>Video</td><td id="xFps">-</td></tr>
      <tr><td>PCA9685</td><td id="xPca">-</td></tr>
      <tr><td>PWM motores</td><td id="xPwm">-</td></tr>
      <tr><td>Estado traccion</td><td id="xStop">-</td></tr>
      <tr><td>Modo de frenado</td><td id="xMode">-</td></tr>
      <tr><td>Ultima orden</td><td id="xAge">-</td></tr>
      <tr><td>Wi-Fi (equipos)</td><td id="xSta">-</td></tr>
      <tr><td>Enlace de control</td><td id="xWs">-</td></tr>
      <tr><td>Memoria libre</td><td id="xMem">-</td></tr>
      <tr><td>Firmware</td><td id="xFw">-</td></tr>
    </table>
    <small id="err"></small>
  </section>

</div>

<script>
"use strict";
var S={ws:null,link:0,held:[],cmd:"S",lastRx:0,estop:false,
        zoom:1,mir:1,flip:1,rot:0,camFail:0};
var $=function(id){return document.getElementById(id);};

/* ===================== transporte ===================== */
/* Los comandos no llevan caracteres que haya que escapar (solo letras,
   digitos y comas), asi que la URL del respaldo se monta tal cual. */
function httpSend(c){
  fetch("/api/cmd?c="+c).then(function(r){return r.json();})
    .then(apply).catch(function(){S.link=0;});
}
function send(c){
  if(S.ws && S.ws.readyState===1){ try{S.ws.send(c); return;}catch(e){} }
  httpSend(c);
}
function openWs(){
  try{
    S.ws=new WebSocket("ws://"+location.hostname+"/ws");
    S.ws.onmessage=function(ev){ try{apply(JSON.parse(ev.data));}catch(e){} };
    S.ws.onclose=function(){ S.ws=null; setTimeout(openWs,1500); };
    S.ws.onerror=function(){ if(S.ws) S.ws.close(); };
  }catch(e){ setTimeout(openWs,2000); }
}

/* ===================== conduccion ===================== */
function refreshPad(){
  var b=document.querySelectorAll("#pad button[data-dir]");
  for(var i=0;i<b.length;i++)
    b[i].className=(S.held.indexOf(b[i].dataset.dir)>=0)?"hold":"";
}
function press(d){
  if(S.held.indexOf(d)<0) S.held.push(d);
  S.cmd=d; send("M,"+d); refreshPad();
}
function release(d){
  var i=S.held.indexOf(d); if(i>=0) S.held.splice(i,1);
  /* Una sola fuente de verdad para el dedo y para el teclado: mientras
     quede algo pulsado se manda eso, y solo al quedar vacio se para. */
  S.cmd=S.held.length?S.held[S.held.length-1]:"S";
  send("M,"+S.cmd); refreshPad();
}
function releaseAll(){ S.held=[]; S.cmd="S"; send("M,S"); refreshPad(); }

(function(){
  var b=document.querySelectorAll("#pad button[data-dir]");
  for(var i=0;i<b.length;i++){
    (function(btn){
      var d=btn.dataset.dir;
      btn.addEventListener("pointerdown",function(e){
        e.preventDefault(); btn.setPointerCapture(e.pointerId); press(d);});
      btn.addEventListener("pointerup",function(e){e.preventDefault();release(d);});
      btn.addEventListener("pointercancel",function(){release(d);});
      btn.addEventListener("lostpointercapture",function(){release(d);});
      btn.addEventListener("contextmenu",function(e){e.preventDefault();});
    })(b[i]);
  }
})();

var KEYS={ArrowUp:"F",ArrowDown:"B",ArrowLeft:"L",ArrowRight:"R",
          w:"F",s:"B",a:"L",d:"R",W:"F",S:"B",A:"L",D:"R"};
document.addEventListener("keydown",function(e){
  var d=KEYS[e.key]; if(!d||e.repeat) return; e.preventDefault(); press(d);});
document.addEventListener("keyup",function(e){
  var d=KEYS[e.key]; if(!d) return; e.preventDefault(); release(d);});
/* Si la pagina deja de estar delante, no puede quedar un boton "pulsado". */
window.addEventListener("blur",releaseAll);
document.addEventListener("visibilitychange",function(){
  if(document.hidden) releaseAll();});

$("bstop").addEventListener("click",function(){
  S.estop=!S.estop; send(S.estop?"X":"R"); releaseAll();
  $("bstop").dataset.on=S.estop?"1":"0";
  $("bstop").textContent=S.estop?"REANUDAR":"PARADA DE EMERGENCIA";
});

/* Latido: mientras el dedo siga puesto se reenvia la orden. El firmware
   para solo si dejan de llegar (DRIVE_CMD_TIMEOUT_MS). */
setInterval(function(){ if(S.cmd!=="S") send("M,"+S.cmd); },200);
/* Sin WebSocket hay que pedir la telemetria a mano. */
setInterval(function(){
  if(!(S.ws&&S.ws.readyState===1))
    fetch("/api/state").then(function(r){return r.json();})
      .then(apply).catch(function(){S.link=0;});
},400);

/* ---- velocidad y frenado ---- */
var spd=$("spd"), fric=$("fric");
spd.addEventListener("input",function(){ $("oSpd").textContent=spd.value; });
spd.addEventListener("change",function(){ send("V,"+spd.value); });
fric.addEventListener("input",function(){ $("oFric").textContent=fric.value; });
fric.addEventListener("change",function(){ send("F,"+fric.value); });

function setMode(m){
  $("bFric").dataset.on=(m==="F")?"1":"0";
  $("bIner").dataset.on=(m==="I")?"1":"0";
  $("rowFric").style.display=(m==="F")?"":"none";
  $("modeHelp").textContent=(m==="F")
    ? "Al soltar, el PWM baja en rampa hasta parar. No es una simulacion del rozamiento real del terreno: es una rampa de PWM configurable."
    : "Al soltar, se corta el PWM y las ruedas siguen por inercia. La distancia depende del peso, las ruedas y el suelo.";
}
$("bFric").addEventListener("click",function(){setMode("F");send("B,F");});
$("bIner").addEventListener("click",function(){setMode("I");send("B,I");});

/* ===================== suspension ===================== */
var WN=["Del. izq.","Del. der.","Tras. izq.","Tras. der."];
(function(){
  var h="";
  for(var i=0;i<4;i++)
    h+='<div class="row"><label for="w'+i+'">'+WN[i]+'</label>'+
       '<input type="range" id="w'+i+'" min="0" max="100" value="50">'+
       '<output id="ow'+i+'">50%</output></div>';
  $("wheels").innerHTML=h;
  for(var j=0;j<4;j++)(function(k){
    var el=$("w"+k);
    el.addEventListener("input",function(){$("ow"+k).textContent=el.value+"%";});
    el.addEventListener("change",function(){send("W,"+k+","+el.value);});
  })(j);
})();

function axis(id,out,cmd,idxs){
  var el=$(id);
  el.addEventListener("input",function(){ $(out).textContent=el.value+"%"; });
  el.addEventListener("change",function(){
    send(cmd.replace("#",el.value));
    for(var i=0;i<idxs.length;i++){
      $("w"+idxs[i]).value=el.value; $("ow"+idxs[i]).textContent=el.value+"%";
    }
  });
}
axis("gh","oGh","G,#",[0,1,2,3]);
axis("fr","oFr","A,#,-1",[0,1]);
axis("rr","oRr","A,-1,#",[2,3]);
$("sReset").addEventListener("click",function(){ send("Z"); });

/* ===================== camara ===================== */
var FS={1:"QQVGA 160x120",5:"QVGA 320x240",6:"CIF 400x296",7:"HVGA 480x320",
        8:"VGA 640x480",9:"SVGA 800x600",10:"XGA 1024x768",11:"HD 1280x720",
        12:"SXGA 1280x1024",13:"UXGA 1600x1200"};
function paintCam(){
  $("cam").style.transform="rotate("+S.rot+"deg) scale("+
    (S.zoom*S.mir)+","+(S.zoom*S.flip)+")";
}
$("zin").addEventListener("click",function(){S.zoom=Math.min(4,S.zoom*1.25);paintCam();});
$("zout").addEventListener("click",function(){S.zoom=Math.max(1,S.zoom/1.25);paintCam();});
$("mir").addEventListener("click",function(){S.mir=-S.mir;paintCam();
  this.dataset.on=(S.mir<0)?"1":"0";});
$("flip").addEventListener("click",function(){S.flip=-S.flip;paintCam();
  this.dataset.on=(S.flip<0)?"1":"0";});
$("rot").addEventListener("click",function(){S.rot=(S.rot+90)%360;paintCam();
  this.dataset.on=S.rot?"1":"0";});
$("vreset").addEventListener("click",function(){
  S.zoom=1;S.mir=1;S.flip=1;S.rot=0;paintCam();
  $("mir").dataset.on=$("flip").dataset.on=$("rot").dataset.on="0";
  startCam();
});
$("res").addEventListener("change",function(){ send("C,"+this.value); });

function startCam(){
  $("cam").src="http://"+location.hostname+":81/stream?t="+Date.now();
}
$("cam").addEventListener("load",function(){ $("camoff").style.display="none"; });
$("cam").addEventListener("error",function(){
  $("camoff").style.display="";
  $("camoff").textContent="Sin video. Reintentando...";
  if(S.camFail++<100) setTimeout(startCam,2500);
});

/* ===================== telemetria ===================== */
var STOPTX={ok:"en marcha",parado:"parado",sin_enlace:"SIN ENLACE",
            emergencia:"EMERGENCIA"};
function dot(el,state){ $(el).className="dot"+(state===1?" on":state===2?" warn":""); }

function apply(j){
  if(!j||!j.drv) return;
  S.lastRx=Date.now(); S.link=1;

  var d=j.drv;
  $("pDuty").textContent="L "+d.l+" / R "+d.r;
  $("tCmd").textContent=({F:"adelante",B:"atras",L:"izquierda",R:"derecha",
                          S:"parado"})[d.cmd]||d.cmd;
  dot("dCmd", d.cmd==="S"?2:1);
  dot("dMot", d.pwm?1:0);
  $("tMot").textContent=d.pwm?"motores listos":"PWM NO";
  if(document.activeElement!==spd){ spd.value=d.lim; $("oSpd").textContent=d.lim; }
  if(document.activeElement!==fric){ fric.value=d.fric; $("oFric").textContent=d.fric; }
  setMode(d.mode);
  if(d.estop!==S.estop){
    S.estop=d.estop;
    $("bstop").dataset.on=S.estop?"1":"0";
    $("bstop").textContent=S.estop?"REANUDAR":"PARADA DE EMERGENCIA";
  }

  var s=j.sus;
  dot("dPca", s.ok?1:0);
  $("tPca").textContent=s.ok?"PCA9685 ok":"PCA9685 NO";
  for(var i=0;i<4;i++){
    var el=$("w"+i);
    if(document.activeElement!==el){
      el.value=s.t[i]; $("ow"+i).textContent=s.c[i]+"%";
    }
  }

  var c=j.cam;
  if($("res").options.length===0 && c.ok){
    var h="";
    for(var k in FS) if(Number(k)<=c.fsmax)
      h+='<option value="'+k+'"'+(Number(k)===c.fs?" selected":"")+'>'+FS[k]+'</option>';
    $("res").innerHTML=h;
    startCam();
  }
  $("xCam").textContent=c.ok?(c.sen):"no disponible";
  $("xRes").textContent=c.ok?(c.w+"x"+c.h):"-";
  $("xFps").textContent=c.live?((c.fps10/10).toFixed(1)+" fps medidos"):"sin espectador";
  $("xPca").textContent=s.ok?("ok, "+s.err+" errores"):"sin respuesta";
  $("xPwm").textContent=d.pwm?"ok":"fallo al iniciar";
  $("xStop").textContent=STOPTX[d.stop]||d.stop;
  $("xMode").textContent=(d.mode==="I")?"sin friccion / inercia":"friccion simulada";
  $("xAge").textContent=d.age+" ms";
  $("xSta").textContent=j.net.sta;
  $("xWs").textContent=(S.ws&&S.ws.readyState===1)?("WebSocket ("+j.net.ws+")")
                                                  :"respaldo HTTP";
  $("xMem").textContent=Math.round(j.sys.heap/1024)+" KB / PSRAM "+
                        Math.round(j.sys.psram/1024)+" KB";
  $("xFw").textContent=j.fw;

  var e=[];
  if(!c.ok) e.push("Camara no inicializada: revisa el cable plano y el mapa de pines.");
  if(!s.ok) e.push("PCA9685 sin respuesta en el bus I2C (SDA 21 / SCL 47).");
  if(!d.pwm) e.push("El LEDC no acepto la configuracion de PWM: sin traccion.");
  if(d.stop==="sin_enlace") e.push("Parada por perdida de comunicacion.");
  $("err").textContent=e.join(" ");
}

/* Indicador de enlace: si deja de llegar telemetria, se nota. */
setInterval(function(){
  var age=Date.now()-S.lastRx;
  var ok=(age<1200), warn=(age<3000);
  dot("dLink", ok?1:(warn?2:0));
  $("pLink").textContent=ok?((S.ws&&S.ws.readyState===1)?"WebSocket":"HTTP")
                          :(warn?"con retraso":"sin conexion");
},500);

openWs();
apply({drv:{cmd:"S",l:0,r:0,lim:160,mode:"F",fric:700,stop:"parado",
            estop:false,age:0,pwm:false},
       sus:{ok:false,err:0,t:[50,50,50,50],c:[50,50,50,50],us:[0,0,0,0]},
       cam:{ok:false,sen:"-",w:0,h:0,fs:8,fsmax:9,live:false,fps10:0,err:0},
       net:{ap:false,sta:0,ws:0},sys:{heap:0,psram:0},fw:"-"});
S.lastRx=0;
</script>
</body>
</html>)rawliteral";
