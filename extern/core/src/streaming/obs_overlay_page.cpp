#include "pcc/obs_overlay.h"

namespace pcc {
namespace obs {
namespace {

const char PAGE[] = R"(<!doctype html><html><head><meta charset="utf-8"><title>Paper Cut overlay</title><style>
html,body{margin:0;background:transparent;color:#f4ecd8;font:600 16px/1.3 system-ui,sans-serif}
#root{display:flex;flex-direction:column;gap:8px;padding:8px;transform-origin:0 0}
.card{background:rgba(24,20,28,.78);border:2px solid rgba(240,200,96,.6);border-radius:10px;padding:8px 12px;width:max-content;min-width:180px}
.title{color:#f0c860;font-size:13px;text-transform:uppercase;letter-spacing:.06em;margin-bottom:4px}
.big{font:700 34px/1.1 ui-monospace,Consolas,monospace}
.dim{opacity:.6}.row{display:flex;justify-content:space-between;gap:16px}
.ahead{color:#7ee08a}.behind{color:#ff7a6a}.cur{color:#f0c860}
.pad{position:relative;width:228px;height:124px}
.btn{position:absolute;border-radius:50%;border:2px solid #f4ecd8;display:flex;align-items:center;justify-content:center;font-size:12px}
.on{background:#d8403a;border-color:#ffd070}
.gate{position:absolute;width:44px;height:44px;border-radius:50%;border:2px solid rgba(244,236,216,.6)}
.dot{position:absolute;width:12px;height:12px;border-radius:50%;background:#f0c860;margin:-6px 0 0 -6px}
.bar{position:absolute;height:8px;background:rgba(244,236,216,.25);border-radius:4px;overflow:hidden}
.bar i{display:block;height:100%;background:#f0c860}
</style></head><body><div id="root"></div><script>
const L={"splits":"Splits","run":"Run","hp":"HP","fp":"FP","coins":"Coins","level":"Level","loading":"Loading...","points":"Star Points"};
const q=new URLSearchParams(location.search);
const show=(window.PANELS||q.get('show')||'input,timer,splits,run').split(',');
const root=document.getElementById('root');root.style.transform='scale('+(parseFloat(q.get('scale'))||1)+')';
const h=s=>String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'})[c]);
function pad(p){if(!p)return'';const b=p.buttons,B=(k,x,y,r,t)=>`<div class="btn ${b[k]?'on':''}" style="left:${x-r}px;top:${y-r}px;width:${2*r}px;height:${2*r}px">${t}</div>`;
const S=(x,y,v,c)=>`<div class="gate" style="left:${x-22}px;top:${y-22}px"></div><div class="dot" style="left:${x+v[0]*20}px;top:${y-v[1]*20}px;background:${c}"></div>`;
const T=(k,x,y)=>`<div class="bar" style="left:${x}px;top:${y}px;width:60px"><i style="width:${b[k]?100:0}%;background:#d8403a"></i></div>`;
return `<div class="pad">${T('zl',14,0)}${T('zr',154,0)}${T('l',14,12)}${T('r',154,12)}${S(36,48,p.left,'#f0c860')}${S(150,98,p.right,'#f0a030')}
${B('a',216,54,10,'A')}${B('b',196,74,10,'B')}${B('x',196,34,10,'X')}${B('y',176,54,10,'Y')}${B('plus',134,40,7,'+')}${B('minus',94,40,7,'-')}
${B('up',78,82,6,'')}${B('down',78,110,6,'')}${B('left',64,96,6,'')}${B('right',92,96,6,'')}</div>`}
function card(t,body){return `<div class="card">${t?`<div class="title">${h(t)}</div>`:''}${body}</div>`}
function render(s){let o='';
for(const w of show){
if(w==='input'&&s.input)o+=card('',pad(s.input));
if(w==='timer'&&s.timer)o+=card('',`<div class="big ${s.timer.state==='done'?'cur':''}">${h(s.timer.text)}</div><div class="dim">${h(s.timer.realText)}${s.timer.loading?' &middot; '+h(L.loading):''}</div>`);
if(w==='splits'&&s.splits&&s.splits.list.length){let r='';s.splits.list.forEach((x,i)=>{r+=`<div class="row ${i===s.splits.next?'cur':x.time===null?'dim':''}"><span>${h(x.name)}</span><span>${h(x.text||'-')}</span></div>`});
o+=card(L.splits,r)}
if(w==='run'&&s.run){const r=s.run;o+=card(r.map,`<div class="row"><span>${h(L.hp)} ${r.hp}/${r.maxHp}</span><span>${h(L.fp)} ${r.fp}/${r.maxFp}</span></div><div class="row"><span>${h(L.level)} ${r.level}</span><span>${h(L.coins)} ${r.coins}</span></div><div class="row dim"><span>${h(L.points)} ${r.starPoints}</span><span>${h(r.story)}</span></div>`)}
}
root.innerHTML=o}
async function tick(){try{const r=await fetch('/state.json',{cache:'no-store'});render(await r.json())}catch(e){root.innerHTML=''}setTimeout(tick,100)}
tick();
</script></body></html>)";

}  // namespace

const char* GetPageHtml() { return PAGE; }

}  // namespace obs
}  // namespace pcc
