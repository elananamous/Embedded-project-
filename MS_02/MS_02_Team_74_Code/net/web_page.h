/*
 * web_page.h - The control page served at "/" (HTML + CSS + JavaScript).
 *
 * Kept in flash as one constant string. The page polls /status every 200 ms
 * and redraws itself, so all game logic stays on the Pico.
 * Only included by web_server.c.
 */
#ifndef WEB_PAGE_H
#define WEB_PAGE_H

static const char WEB_PAGE_HTML[] =
"<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>Neural Calibrator</title><style>"
"*{box-sizing:border-box}"
"body{margin:0;min-height:100vh;display:flex;align-items:center;justify-content:center;"
"padding:16px;background:#1b1916;color:#e9e1d1;font-family:Georgia,'Times New Roman',serif}"
".card{width:100%;max-width:420px;padding:28px 22px;border-radius:14px;background:#2c2924;"
"box-shadow:inset 0 2px 0 #3a362f,inset 0 -3px 0 #1c1a17,0 10px 30px #0008;text-align:center}"
"h1{margin:0 0 6px;font-size:22px;letter-spacing:3px;color:#d9a441;"
"text-shadow:0 1px 0 #000,0 -1px 0 #4a443a}"
".sub{margin:0 0 20px;font-size:13px;letter-spacing:2px;color:#9b917f;text-transform:uppercase}"
".riddle{font-style:italic;font-size:18px;line-height:1.5;margin:0 0 18px}"
".hint{font-size:14px;line-height:1.5;color:#b9ae99}"
".bad{color:#ff7a6b;font-weight:bold}"
"button{font:inherit;font-weight:bold;letter-spacing:2px;color:#1b1916;background:#d9a441;"
"border:0;border-radius:10px;padding:16px;cursor:pointer;touch-action:none;"
"user-select:none;-webkit-user-select:none;-webkit-touch-callout:none}"
"button:disabled{opacity:.35;cursor:default}"
".wide{width:100%;margin-top:8px}"
".state{display:flex;align-items:center;justify-content:center;gap:10px;font-size:18px;"
"letter-spacing:2px;margin-bottom:18px}"
".dot{width:16px;height:16px;border-radius:50%;background:#555}"
".meter{position:relative;height:34px;border-radius:8px;background:#1b1916;"
"box-shadow:inset 0 2px 6px #000;overflow:hidden}"
"#zone{position:absolute;top:0;bottom:0;background:#3fae6a55;"
"border-left:2px solid #3fae6a;border-right:2px solid #3fae6a}"
"#bar{position:absolute;left:0;top:0;bottom:0;width:0;"
"background:linear-gradient(90deg,#8a6a2a,#d9a441);transition:width .15s}"
".read{margin:10px 0 18px;font-size:15px;color:#b9ae99}.read b{font-size:24px;color:#e9e1d1}"
".pad{display:grid;grid-template-columns:1fr 1fr;gap:12px}"
".pad button{padding:22px 0;font-size:16px}.pad button.on{background:#f3c46a}"
"#msg{min-height:22px;margin:16px 0 0}"
".small{margin:14px 0 0;font-size:12px;color:#7d7464}"
".flash{animation:fl .4s steps(2) infinite}@keyframes fl{50%{background:#f2c230}}"
"[hidden]{display:none!important}"
"</style></head><body><main class='card'>"

/* ---- Locked screen ---- */
"<section id='locked'><h1>THE NEURAL CALIBRATOR</h1><p class='sub'>Tablet sealed</p>"
"<p class='riddle' id='riddle'></p>"
"<p class='hint'>Speak the answer into the microphone.</p>"
"<p id='wrong' class='bad' hidden>Wrong answer &mdash; try again.</p></section>"

/* ---- Welcome screen ---- */
"<section id='welcome' hidden><h1>WELCOME, CALIBRATOR</h1><p class='sub'>Tablet unlocked</p>"
"<p id='again' class='bad' hidden>The crystal slipped. TRY AGAIN.</p>"
"<p class='hint'>Close the gripper until the meter sits inside the green zone, "
"then let go of the controls and hold steady for 5 seconds.</p>"
"<button id='start' class='wide'>START</button></section>"

/* ---- Control screen ---- */
"<section id='ctrl' hidden><div class='state'><span class='dot' id='dot'></span>"
"<span id='mode'></span></div>"
"<div class='meter'><div id='zone'></div><div id='bar'></div></div>"
"<p class='read'>Grip integrity <b id='units'>0</b> / target <span id='tgt'></span></p>"
"<div class='pad'><button id='open'>&#9664; OPEN</button>"
"<button id='close'>CLOSE &#9654;</button></div>"
"<p id='msg'></p><button id='replay' class='wide' hidden>PLAY AGAIN</button></section>"
"<p class='small' id='conn'>Connecting&hellip;</p></main>"

/* ---- Behaviour ---- */
"<script>"
"const $=i=>document.getElementById(i);let held=null,rep=null,fails=0;"
"function cmd(a){return fetch('/cmd?a='+a,{cache:'no-store'}).catch(()=>{})}"
/* hold-to-move: repeat the command while the arrow is held, 'stop' on release */
"function press(a){if(held===a)return;release();held=a;$(a).classList.add('on');"
"cmd(a);rep=setInterval(()=>cmd(a),120)}"
"function release(){if(!held)return;$(held).classList.remove('on');held=null;"
"clearInterval(rep);cmd('stop')}"
"['open','close'].forEach(id=>{const b=$(id);"
"b.addEventListener('pointerdown',e=>{e.preventDefault();if(b.disabled)return;"
"b.setPointerCapture(e.pointerId);press(id)});"
"['pointerup','pointercancel','lostpointercapture'].forEach(ev=>b.addEventListener(ev,release))});"
"addEventListener('blur',release);document.addEventListener('visibilitychange',release);"
"$('start').onclick=$('replay').onclick=()=>cmd('start');"
"const MODES={adjust:['ADJUSTMENT','#e04a3a'],hold:['HOLD','#3a7be0'],"
"success:['SUCCESS','#3fae6a'],fail:['FAILURE','#e04a3a']};"
"const MSGS={adjust:'Close the gripper gently\\u2026',"
"hold:'Hold steady! Do not touch the controls.',"
"success:'Calibrated! The reward has been released.',"
"fail:'Grip lost. Releasing the crystal \\u2014 TRY AGAIN.'};"
"function render(s){const m=MODES[s.screen];"
"$('locked').hidden=s.screen!=='locked';$('welcome').hidden=s.screen!=='welcome';"
"$('ctrl').hidden=!m;$('riddle').textContent=s.riddle;"
"$('wrong').hidden=!s.wrong;$('again').hidden=!s.again;if(!m)return;"
"$('mode').textContent=s.screen==='hold'?'HOLD '+(s.hold/1000).toFixed(1)+' s':m[0];"
"$('dot').style.background=m[1];$('dot').classList.toggle('flash',s.screen==='fail');"
"$('bar').style.width=Math.min(100,s.units*100/s.max)+'%';"
"$('zone').style.left=((s.target-s.tol)*100/s.max)+'%';"
"$('zone').style.width=(2*s.tol*100/s.max)+'%';"
"$('units').textContent=s.units;$('tgt').textContent=s.target+' \\u00b1 '+s.tol;"
"const live=s.screen==='adjust';$('open').disabled=$('close').disabled=!live;if(!live)release();"
"$('msg').textContent=MSGS[s.screen];$('msg').className=s.screen==='fail'?'bad':'';"
"$('replay').hidden=s.screen!=='success'}"
"async function poll(){try{const r=await fetch('/status',{cache:'no-store'});"
"render(await r.json());fails=0;$('conn').textContent='Connected to the arm';}"
"catch(e){if(++fails>3)$('conn').textContent='Connection lost \\u2014 retrying\\u2026'}"
"setTimeout(poll,200)}"
"poll();"
"</script></body></html>";

#endif /* WEB_PAGE_H */
