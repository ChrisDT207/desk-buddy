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
#mute{width:100%}
.moods{display:grid;grid-template-columns:1fr 1fr;gap:10px}
button{min-height:52px;border:2px solid #2b3848;border-radius:12px;background:#1a232e;color:inherit;font:inherit;cursor:pointer}
button[aria-pressed=true]{border-color:#5cc8ff;background:#17364a}
form{display:flex;gap:10px}
input{flex:1;min-width:0;min-height:52px;padding:0 14px;border:2px solid #2b3848;border-radius:12px;background:#0b0f14;color:inherit;font:inherit}
#send{padding:0 20px;background:#5cc8ff;border-color:#5cc8ff;color:#06202e;font-weight:600}
#note{min-height:24px;color:#9fb0c3}
</style></head><body>
<h1>Desk Buddy</h1>
<p id="info">Connecting...</p>
<h2>Mood</h2>
<div class="moods">
<button data-m="0">Automatic</button><button data-m="1">Happy</button>
<button data-m="2">Sleepy</button><button data-m="3">Grumpy</button>
<button data-m="4">In love</button><button data-m="5">Nap now</button>
</div>
<h2><label for="text">Send a message</label></h2>
<form><input id="text" maxlength="80" autocomplete="off" placeholder="Hello!"><button id="send">Send</button></form>
<h2>Sound</h2>
<button id="mute" disabled>Mute sounds</button>
<p id="note" role="status"></p>
<script>
const $=q=>document.querySelector(q),note=$('#note');
async function send(path,data){
  try{const r=await fetch(path,{method:'POST',body:new URLSearchParams(data)});if(!r.ok)throw 0;return true}
  catch(e){note.textContent="Couldn't reach Desk Buddy. Check that it's on.";return false}
}
const mute=$('#mute');
function showMute(on){mute.disabled=false;mute.dataset.on=on?1:0;mute.textContent=on?'Turn sounds on':'Mute sounds'}
async function refresh(){
  try{
    const s=await(await fetch('/status')).json();
    const p=[s.asleep?'Asleep':'Awake'];
    if(s.time)p.unshift(s.time);
    if(s.temp!==null)p.push(s.temp+'\u00b0C',s.humidity+'% humidity');
    showMute(s.muted);
    $('#info').textContent=p.join(' \u00b7 ');
    document.querySelectorAll('[data-m]').forEach(b=>b.setAttribute('aria-pressed',b.dataset.m==s.mood&&b.dataset.m!='5'));
  }catch(e){$('#info').textContent='Not connected'}
}
document.querySelectorAll('[data-m]').forEach(b=>b.onclick=async()=>{if(await send('/mood',{m:b.dataset.m})){note.textContent=b.textContent+' it is!';refresh()}});
mute.onclick=async()=>{const on=mute.dataset.on!='1';if(await send('/mute',{on:on?1:0})){showMute(on);note.textContent=on?'Sounds are off.':'Sounds are on. They stay quiet from 22:00 to 06:00.'}};
$('form').onsubmit=async e=>{e.preventDefault();const t=$('#text');if(!t.value.trim())return;if(await send('/message',{text:t.value})){note.textContent='Sent!';t.value='';refresh()}};
refresh();setInterval(refresh,5000);
</script></body></html>)HTML";
