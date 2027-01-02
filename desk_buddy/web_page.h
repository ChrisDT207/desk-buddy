// The page your phone opens to control Desk Buddy
#pragma once

const char WEB_PAGE[] = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Desk Buddy</title>
<style>
*{box-sizing:border-box}
body{margin:0 auto;max-width:440px;padding:24px 16px;background:#10151c;color:#e8eef5;font:16px system-ui,sans-serif}
h1{font-size:24px;margin:0 0 4px}
h2{font-size:16px;margin:28px 0 10px}
#info{color:#9fb0c3;margin:0}
.moods{display:grid;grid-template-columns:1fr 1fr;gap:10px}
button{min-height:52px;border:2px solid #2b3848;border-radius:12px;background:#1a232e;color:inherit;font:inherit;cursor:pointer}
button[aria-pressed=true]{border-color:#5cc8ff;background:#17364a}
form{display:flex;gap:10px;flex-wrap:wrap}
.row{display:flex;gap:10px;margin-bottom:10px}
.row>*{flex:1;min-width:0}
label{color:#9fb0c3;font-size:14px}
h2 label{color:inherit;font-size:inherit}
label input{width:100%;margin-top:6px;color:#e8eef5;font-size:16px}
.wide{width:100%}
#clock{font-size:40px;font-weight:600;margin:0;font-variant-numeric:tabular-nums}
#phase,#done{color:#9fb0c3;margin:0 0 10px}
#days{display:grid;grid-template-columns:repeat(7,1fr);gap:6px;margin-bottom:10px}
#days button{padding:0}
#ringing{border:2px solid #5cc8ff;border-radius:12px;padding:14px;margin-top:20px}
#ringing p{margin:0 0 10px}
#ringing .row{margin:0}
[hidden]{display:none!important}
input{color-scheme:dark;flex:1;min-width:0;min-height:52px;padding:0 14px;border:2px solid #2b3848;border-radius:12px;background:#0b0f14;color:inherit;font:inherit}
#send{padding:0 20px;background:#5cc8ff;border-color:#5cc8ff;color:#06202e;font-weight:600}
#note{position:sticky;bottom:0;min-height:24px;margin:16px 0 0;padding:10px 0;background:#10151c;color:#9fb0c3}
</style></head><body>
<h1>Desk Buddy</h1>
<p id="info">Connecting...</p>
<div id="ringing" hidden><p id="ringtext"></p><div class="row"><button id="snoozenow">Snooze</button><button id="stop">Stop</button></div></div>
<h2>Mood</h2>
<div class="moods">
<button data-m="0">Automatic</button><button data-m="1">Happy</button>
<button data-m="2">Sleepy</button><button data-m="3">Grumpy</button>
<button data-m="4">In love</button><button data-m="5">Nap now</button>
</div>
<h2><label for="text">Send a message</label></h2>
<form id="say"><input id="text" maxlength="80" autocomplete="off" placeholder="Hello!"><button id="send">Send</button></form>
<h2>Focus timer</h2>
<p id="clock">--:--</p>
<p id="phase">Connecting...</p>
<div class="row"><button id="go" disabled>Start</button><button id="cancel" disabled>Cancel</button></div>
<form id="timerform">
<div class="row wide" style="margin:0"><label>Focus minutes<input id="focus" type="number" min="1" max="180" required></label><label>Break minutes<input id="rest" type="number" min="1" max="60" required></label></div>
<button class="wide">Save times</button></form>
<h2>Alarm</h2>
<form id="alarmform">
<button type="button" class="wide" id="alarmon" aria-pressed="false">Alarm is off</button>
<div class="row wide" style="margin:0"><label>Time<input id="alarmtime" type="time" required></label><label>Snooze minutes<input id="snooze" type="number" min="1" max="60" required></label></div>
<div id="days" class="wide" role="group" aria-label="Days" style="margin:0"></div>
<button class="wide">Save alarm</button></form>
<h2>Sound</h2>
<button id="mute" class="wide" disabled>Mute sounds</button>
<p id="note" role="status"></p>
<script>
const $=q=>document.querySelector(q),note=$('#note');
async function send(path,data){
  try{const r=await fetch(path,{method:'POST',body:new URLSearchParams(data)});if(!r.ok)throw 0;return true}
  catch(e){say("Couldn't reach Desk Buddy. Check that it's on.");return false}
}
function say(t){note.textContent=t}
const mute=$('#mute'),days=$('#days'),names=['Sunday','Monday','Tuesday','Wednesday','Thursday','Friday','Saturday'];
let left=0,running=false,loaded=false;
for(const d of [1,2,3,4,5,6,0]){const b=document.createElement('button');b.type='button';b.dataset.d=d;b.textContent=names[d].slice(0,2);b.setAttribute('aria-label',names[d]);b.onclick=()=>press(b,!pressed(b));days.append(b)}
function pressed(b){return b.getAttribute('aria-pressed')=='true'}
function press(b,on){b.setAttribute('aria-pressed',on)}
function showClock(){$('#clock').textContent=String(Math.floor(left/60)).padStart(2,'0')+':'+String(left%60).padStart(2,'0')}
function showAlarmOn(on){press($('#alarmon'),on);$('#alarmon').textContent=on?'Alarm is on':'Alarm is off'}
function showTimer(t){
  left=t.phase?t.left:t.focus*60;running=t.phase>0&&!t.paused;showClock();
  $('#phase').textContent=(t.phase==0?'Ready':t.paused?'Paused':t.phase==1?'Focusing':'On a break')+' \u00b7 '+t.done+' finished today';
  $('#go').textContent=t.phase==0?'Start':t.paused?'Continue':'Pause';$('#go').disabled=false;$('#cancel').disabled=t.phase==0;
}
function showAlarm(a){
  $('#ringing').hidden=a.state==0;$('#ringtext').textContent=a.state==1?'The alarm is ringing':'The alarm is snoozing';$('#snoozenow').hidden=a.state!=1;
}
// Fills in the boxes once, so it never overwrites what you're typing
function fillForms(s){
  $('#focus').value=s.timer.focus;$('#rest').value=s.timer.rest;$('#alarmtime').value=s.alarm.time;$('#snooze').value=s.alarm.snooze;
  showAlarmOn(s.alarm.on);days.querySelectorAll('button').forEach(b=>press(b,!!(s.alarm.days>>b.dataset.d&1)));loaded=true;
}
function showMute(on){mute.disabled=false;mute.dataset.on=on?1:0;mute.textContent=on?'Turn sounds on':'Mute sounds'}
async function refresh(){
  try{
    const s=await(await fetch('/status')).json();
    const p=[s.asleep?'Asleep':'Awake'];
    if(s.time)p.unshift(s.time);
    if(s.temp!==null)p.push(s.temp+'\u00b0C',s.humidity+'% humidity');
    showMute(s.muted);showTimer(s.timer);showAlarm(s.alarm);if(!loaded)fillForms(s);
    $('#info').textContent=p.join(' \u00b7 ');
    document.querySelectorAll('[data-m]').forEach(b=>b.setAttribute('aria-pressed',b.dataset.m==s.mood&&b.dataset.m!='5'));
  }catch(e){$('#info').textContent='Not connected';running=false}
}
document.querySelectorAll('[data-m]').forEach(b=>b.onclick=async()=>{if(await send('/mood',{m:b.dataset.m})){note.textContent=b.textContent+' it is!';refresh()}});
mute.onclick=async()=>{const on=mute.dataset.on!='1';if(await send('/mute',{on:on?1:0})){showMute(on);note.textContent=on?'Sounds are off. Alarms still ring.':'Sounds are on. They stay quiet from 22:00 to 06:00.'}};
const act=(id,path,data)=>$(id).onclick=async()=>{if(await send(path,data)){say('');refresh()}};
act('#go','/timer',{do:'tap'});act('#cancel','/timer',{do:'cancel'});act('#snoozenow','/ring',{do:'snooze'});act('#stop','/ring',{do:'stop'});
$('#timerform').onsubmit=async e=>{e.preventDefault();if(await send('/timer-settings',{focus:$('#focus').value,rest:$('#rest').value})){say('Times saved. They apply from the next start.');refresh()}};
$('#alarmon').onclick=()=>{showAlarmOn(!pressed($('#alarmon')));say('Press Save alarm to keep this.')};
$('#alarmform').onsubmit=async e=>{
  e.preventDefault();const on=pressed($('#alarmon')),[h,m]=$('#alarmtime').value.split(':').map(Number);
  let d=0;days.querySelectorAll('button').forEach(b=>{if(pressed(b))d|=1<<b.dataset.d});
  if(on&&!d){say('Choose at least one day.');return}
  if(await send('/alarm',{on:on?1:0,minutes:h*60+m,days:d,snooze:$('#snooze').value})){say(on?'Alarm set for '+$('#alarmtime').value+'.':'Alarm is off.');refresh()}
};
setInterval(()=>{if(running&&left>0){left--;showClock()}},1000);
$('#say').onsubmit=async e=>{e.preventDefault();const t=$('#text');if(!t.value.trim())return;if(await send('/message',{text:t.value})){note.textContent='Sent!';t.value='';refresh()}};
refresh();setInterval(refresh,5000);
</script></body></html>)HTML";
