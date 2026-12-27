(()=>{
 const id=s=>document.getElementById(s), svg=id('branch');
 const scenarios=[...document.querySelectorAll('.scenarios button')];
 const small=matchMedia('(max-width:540px)');
 const reduced=matchMedia('(prefers-reduced-motion:reduce)');
 let mode=0,fixed=false,fast=false,lang='';
 const code={PY:"from gps_runtime import Pipeline\n\nwith Pipeline(\"./libdemo.so\") as pipe:\n    pipe.start()\n    pipe.wait_for_eos(timeout_ms=5000)\n",CPP:"#include <gps_runtime/pipeline.hpp>\n\nint main() {\n    auto pipe = gps::runtime::Pipeline::open(\"./libdemo.so\");\n    if (!pipe || !pipe->start()) return 1;\n    return pipe->waitForEos(5000) ? 0 : 1;\n}\n"};
 const notes={
  PY:'Install gps_runtime and the GStreamer plugins used by the export. Run the script inside the export folder.',
  CPP:'Build with the C++17 Runtime SDK. Run the executable inside the export folder.'
 };
 function render(animate=false){
  const mobile=small.matches, width=mobile?390:640,height=mobile?224:200;
  const old=new Map([...svg.querySelectorAll('g')].map(g=>[g.dataset.id,g.getBoundingClientRect()]));
  svg.setAttribute('viewBox','0 0 '+width+' '+height);
  let cards='',links='',title,detail,actions,example;
  const points=[];
  function node(label,value,x,y,w,state=''){
   const i=points.length;
   points.push({x,y,w});
   cards+=`<g data-id="${label}-${value}" transform="translate(${x} ${y})" class="${state}">
    <rect class="card" x="${-w/2}" y="-33" width="${w}" height="66" rx="9"/>
    <text y="-8" class="title">${label}</text><path stroke="var(--line)" d="M${1-w/2} 1h${w-2}"/>
    <text y="22" class="value">${value}</text></g>`;
   return i;
  }
  function link(a,b,state='',sy=0){
   const left=points[a],right=points[b],back=left.x>right.x;
   const turn=left.x===right.x;
   const bend=mobile&&state==='fault';
   const x=left.x+(turn||bend?0:(back?-1:1)*left.w/2),y=left.y+(turn||bend?33:sy);
   const u=right.x+(turn?0:(back?1:-1)*right.w/2),v=right.y-(turn?33:0);
   const mx=(x+u)/2,my=bend?v:(y+v)/2;
   const d=bend?`M${x} ${y}Q${x} ${v} ${mx} ${v}H${u}`:`M${x} ${y}C${mx} ${y} ${mx} ${v} ${u} ${v}`;
   links+=`<path d="${d}" pathLength="1" class="wire ${state}"/>`;
   if(state==='fault')cards+=`<circle cx="${mx}" cy="${my}" r="11" fill="var(--ground)" stroke="var(--error)"/><path d="M${mx-4} ${my-4}l8 8m0 -8l-8 8" stroke="var(--error)" stroke-width="2"/>`;
   else if(!reduced.matches)links+=`<path d="${d}" pathLength="1" class="wire packet ${state}" style="animation-delay:${a*.34}s"/>`;
   for(const [cx,cy] of [[x,y],[u,v]])cards+=`<circle cx="${cx}" cy="${cy}" r="4.5" class="pin ${state}"/>`;
  }
  if(mode===0){
   title=fixed?'RGB output restored':'Format mismatch';
   detail=fixed?'videoconvert changes I420 to RGB before the sink.':'videoscale resizes frames. The next link requires RGB, but receives I420.';
   actions=fixed?'<button data-action="repair">Undo fix</button>':'<button data-action="repair">+ Insert videoconvert</button>';
   example=fixed?'fixed':'broken';
   node('videotestsrc','I420',mobile?83:76,mobile?51:100,146);
   node('videoscale','I420',mobile?306:fixed?247:292,mobile?51:100,126);
   if(fixed)node('videoconvert','I420 → RGB',mobile?306:416,mobile?173:100,146,'ok');
   node('fakesink','RGB',mobile?83:577,mobile?173:100,116,fixed?'':'fault');
   link(0,1);link(1,2,fixed?'':'fault');if(fixed)link(2,3);
  }else if(mode===1){
   title=fast?'60 frames in 1.97 s':'60 frames in 4.81 s';
   detail=fast?'Local test after removing the delay. The source is set to 30 fps.':'Local test at 30 fps. An artificial 80 ms delay in identity slows every frame.';
   actions='<button data-action="speed">'+(fast?'Restore 80 ms':'Remove delay')+'</button>';
   example=fast?'fast':'slow';
   node('videotestsrc','30 fps',mobile?83:76,mobile?51:121,146);
   node('queue','5 max',mobile?306:244,mobile?51:121,100);
   node('identity',fast?'0 ms':'80 ms',mobile?306:408,mobile?173:74,120,fast?'ok':'slow');
   node('fakesink','60 frames',mobile?83:575,mobile?173:121,118);
   link(0,1);link(1,2,fast?'':'slow');link(2,3);
   if(!fast&&!mobile)links+='<path d="M300 121h22" stroke="var(--warning)" stroke-width="8" stroke-dasharray="3 3"/>';
  }else{
   example='demo';
   title='Run two branches from one app';
   detail='Export a 60-frame test pipeline as a shared library. Choose a host language.';
   actions=['PY','CPP'].map(k=>`<button aria-pressed="${lang===k}" data-action="${k}">${k==='PY'?'Python':'C++'}</button>`).join('');
   node('videotestsrc','60 frames',mobile?82:78,mobile?50:100,146);
   node('tee','Split',mobile?82:246,mobile?167:100,80);
   link(0,1);
   for(const y of [mobile?50:45,mobile?167:155]){
    const q=node('queue','Buffer',mobile?224:410,y,mobile?80:104);
    const sink=node('fakesink','Test',mobile?337:575,y,mobile?96:117);
    link(1,q,'',y<100?-12:12);link(q,sink);
   }
  }
  svg.innerHTML=links+cards;
  svg.setAttribute('aria-label',title+'. '+detail);
  if(animate&&!reduced.matches){
   svg.querySelectorAll('g').forEach(g=>{
    const a=old.get(g.dataset.id),b=g.getBoundingClientRect();
    g.animate(a?[{translate:(a.left-b.left)*width/svg.clientWidth+'px '+(a.top-b.top)*width/svg.clientWidth+'px'},{translate:'0px 0px'}]:[{opacity:0},{opacity:1}],{duration:320,easing:'ease-out'});
   });
   svg.querySelectorAll('.wire:not(.packet)').forEach(p=>p.animate([{strokeDasharray:'0 1'},{strokeDasharray:'1 1'}],{duration:420}));
  }
  id('diagnosis').textContent=title;
  id('detail').textContent=detail;
  id('act').innerHTML=actions;
  id('viewer').href='./view/#example='+example;
  id('codebox').hidden=mode!==2||!lang;
  if(!id('codebox').hidden){
   id('codebox').innerHTML=`<a href="./sample/demo.conf" download>Download demo.conf ↓</a><pre>gps-ship demo.conf demo export</pre><pre id="snippet"></pre><p>${notes[lang]}</p><a href="./sample/run.${lang==='PY'?'py':'cpp'}" download>Download host code ↓</a> · <a href="./guide/use-it/">Integration guide ↗</a>`;
   id('snippet').textContent=code[lang];
  }
 }
 scenarios.forEach((b,i)=>b.onclick=()=>{
  scenarios.forEach(t=>t.setAttribute('aria-pressed',t===b));
  mode=i;render(true);
 });
 id('act').onclick=e=>{
  const key=e.target.dataset.action;
  if(!key)return;
  if(key==='repair')fixed=!fixed;
  else if(key==='speed')fast=!fast;
  else lang=key;
  render(true);
  id('act').querySelector('[data-action="'+key+'"]').focus({preventScroll:true});
 };
 small.onchange=()=>render();
 reduced.addEventListener('change',()=>render());
 render();
})();
