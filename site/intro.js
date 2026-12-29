// GstPipeStudio homepage preview. The header link is the animated word.
(() => {
  const name = document.querySelector('.top .name');
  const reduce = matchMedia('(prefers-reduced-motion: reduce)');
  const preview = location.protocol === 'file:' || location.search === '?replay';
  if (!name || reduce.matches || location.hash || scrollY) return;
  try {
    if (!preview && sessionStorage.getItem('gps-intro')) return;
    if (!preview) sessionStorage.setItem('gps-intro', 'seen');
  } catch {}
  const text = name.textContent;
  const shade = document.createElement('div');
  shade.setAttribute('aria-hidden','true');
  shade.style.cssText = 'position:fixed;inset:0;z-index:50;background:radial-gradient(ellipse at center,#151819 0,#0b0d0f 76%);cursor:pointer;overflow:hidden';
  document.body.append(shade);
  const svg = (parent,tag,attrs) => {
    const item = document.createElementNS('http://www.w3.org/2000/svg', tag);
    for (const [key,value] of Object.entries(attrs)) item.setAttribute(key,value);
    parent.append(item);
    return item;
  };
  const compact=innerWidth/innerHeight<.93;
  const W=innerWidth,H=innerHeight;
  const grid=document.createElement('div');
  grid.style.cssText='position:absolute;inset:-15%;background:radial-gradient(circle,#acbfc729 1px,transparent 1.2px) center/24px 24px,linear-gradient(#8798a009 1px,transparent 1px) center/120px 120px,linear-gradient(90deg,#8798a009 1px,transparent 1px) center/120px 120px;mask-image:radial-gradient(ellipse,#0002 10%,#000 48%,transparent 80%)';
  shade.append(grid);
  const scene=svg(shade,'svg',{width:W,height:H,style:'position:absolute;inset:0'});
  // Keep the graph visible through the gaps in the wordmark.
  scene.style.maskImage='radial-gradient(ellipse 63% 24% at 50% 49%,#0005 15%,#0007 52%,#000 100%)';
  const network=svg(scene,'g',{});
  const parts=[];
  const glyph={
    source:'M-9 -6h12v12h-12z M3 -2l6 -4v12l-6 -4',
    queue:'M-7 -6v12 M-2 -6v12 M3 -6v12 M8 -6v12',
    tee:'M-9 0h5Q0 0 0 -4T5 -8h4 M-4 0Q0 0 0 4T5 8h4',
    mux:'M9 0h-5Q0 0 0 -4T-5 -8h-4 M4 0Q0 0 0 4T-5 8h-4',
    sink:'M-9 -7h18v12h-18z M0 5v3 M-5 8h10',
    filter:'M-9 -4h18l-4 -4 M9 4h-18l4 4',
    ai:'M-6 -6h12v12h-12z M-3 -9v3 M3 -9v3 M-3 6v3 M3 6v3 M-9 -3h3 M-9 3h3 M6 -3h3 M6 3h3'
  };
  const mono={'font-family':'GPS Mono,monospace'};
  const tone={source:'#9cbac7',sink:'#a4c582',ai:'#b7acc9',tee:'#a2b98a',mux:'#a2b98a'};
  const tall=64;
  function box(g,label,type,w){
    const color=tone[type]||'#b6c7d0';
    const rect={x:-w/2,y:-tall/2,width:w,height:tall,rx:9};
    return {
      shadow:svg(g,'rect',{...rect,y:5-tall/2,fill:'#050709',opacity:.55}),
      card:svg(g,'rect',{...rect,stroke:'#495158','stroke-width':1.5,fill:'#191d21'}),
      line:svg(g,'path',{d:'M'+(-w/2+1)+' 3h'+(w-2),stroke:'#30383e'}),
      icon:svg(g,'path',{d:glyph[type],transform:'translate('+(19-w/2)+' -14) scale(.83)',stroke:color,'stroke-width':2,'stroke-linejoin':'round','stroke-linecap':'round',fill:'none'}),
      name:Object.assign(svg(g,'text',{...mono,x:34-w/2,y:-9,fill:'#f2f4f5','font-size':15}),{textContent:label}),
      kind:Object.assign(svg(g,'text',{...mono,x:15-w/2,y:22,fill:color,'font-size':12,'letter-spacing':1}),{textContent:type.toUpperCase()}),
      idle:svg(g,'circle',{cx:w/2-17,cy:17,r:4,fill:'#475358'}),
      active:svg(g,'circle',{cx:w/2-17,cy:17,r:4,fill:'#8bb54b'})
    };
  }
  const width=compact?760:1440;
  const scale=W/width;
  const target=compact?380:320;
  const rows=1+2*Math.max(1,Math.floor(H/(2*scale*target)));
  const pitch=H/rows;
  let example;
  function graph(row){
    const middle=(rows-1)/2;
    const bottom=row%2===1;
    const lower=row>middle;
    const offset=[-36,48,-8,30,-50][row%5];
    const centerY=(row+.5)*pitch;
    const panel=svg(network,'g',{transform:'translate('+offset*scale+' '+centerY+') scale('+scale+')'});
    const span=compact?470:320;
    const stagger=[0,110,45,170,85][row%5];
    const wires=svg(panel,'g',{}), nodes=svg(panel,'g',{});
    function node(label,type,x,y,...inputs){
      const localY=y;
      y=(y/span-.5)*pitch/scale;
      const w=Math.max(100,51+label.length*9.5);
      // The lower branch starts a beat after the upper branch.
      const delay=inputs.some(a=>a.type==='tee' && a.y<y)?100:0;
      const time=inputs.length?Math.max(...inputs.map(a=>a.time))+145+delay:260+stagger+localY*.37;
      const mount=svg(nodes,'g',{transform:'translate('+x+' '+y+')'});
      const g=svg(mount,'g',{});
      const {active}=box(g,label,type,w);
      const wired=[];
      parts.push({g,time,active,shift:inputs.length?Math.sign(y-inputs[0].y)*22:0});
      function pad(parent,cx,cy){
        svg(parent,'circle',{cx,cy,r:5.5,fill:'#92b65b',stroke:'#192111','stroke-width':2});
      }
      inputs.forEach((a,i)=>{
        const dy=(i-(inputs.length-1)/2)*19;
        const sy=a.type==='tee'?Math.sign(y-a.y)*10:0;
        pad(g,-w/2,dy);pad(a.g,a.w/2,sy);
        const start=a.x+a.w/2, end=x-w/2, mid=(start+end)/2;
        const d='M'+start+' '+(a.y+sy)+' C'+mid+' '+(a.y+sy)+' '+mid+' '+(y+dy)+' '+end+' '+(y+dy);
        const attrs={d,fill:'none',pathLength:1,'stroke-linecap':'round'};
        const path=svg(wires,'path',{...attrs,stroke:'#76964b','stroke-width':2.1,'stroke-dasharray':1});
        const packet=svg(wires,'circle',{r:3.6,fill:'#b6d68a'});
        const wire={path,packet,start,end,mid,from:a.y+sy,to:y+dy,time:a.time+15,arrival:time};
        parts.push(wire);wired.push(wire);
      });
      return {x,y,w,g,label,type,time,wired};
    }
    function input(label,x,y){
      return node(label,'source',x,y);
    }
    function stay(source,...others){
      const boxes=[source];
      for(const other of others)boxes.push(node(...other,boxes.at(-1)));
      example={boxes,at:(x,y)=>[offset*scale+x*scale,centerY+y*scale]};
    }
    // The last row has the page's own example in it, drawn as all the others.
    if(row===rows-1){
      if(compact){
        const decode=node('decodebin','filter',120,70,input('filesrc',-120,190));
        const convert=node('videoconvert','filter',525,60,node('queue','queue',325,150,decode));
        node('appsink','sink',875,140,convert);
        stay(input('videotestsrc',165,372),['videoscale','filter',410,305],['fakesink','sink',650,398]);
      }else{
        const demux=node('qtdemux','tee',81,140,input('filesrc',-120,180));
        node('appsink','sink',482,272,node('queue','queue',290,226,demux));
        const parse=node('h264parse','filter',500,40,node('queue','queue',300,92,demux));
        const convert=node('videoconvert','filter',940,44,node('avdec_h264','filter',722,112,parse));
        node('glimagesink','sink',1345,62,node('queue','queue',1135,118,convert));
        stay(input('videotestsrc',690,252),['videoscale','filter',930,188],['fakesink','sink',1170,262]);
        node('autoaudiosink','sink',1650,150,input('audiotestsrc',1405,206));
      }
    }else if(compact){
      if(row===middle){
        const decode=node('decodebin','filter',73,120,input('filesrc',-120,310));
        const queue=node('queue','queue',270,262,decode);
        const convert=node('videoconvert','filter',468,186,queue);
        const scaleNode=node('videoscale','filter',675,322,convert);
        node('appsink','sink',875,155,scaleNode);
      }else if(bottom){
        const streams=[75,395].map(y=>{
          const src=node('queue','queue',88,y,input('v4l2src',-120,y===75?180:290));
          return node(lower?'videorate':'videoscale','filter',267,y===75?144:326,src);
        });
        const mix=node('compositor','mux',450,235,...streams);
        node('appsink','sink',875,260,node('videoconvert','filter',665,lower?318:130,mix));
      }else{
        const source=node('videoconvert','filter',88,lower?310:155,input('v4l2src',-120,300));
        const split=node('tee','tee',252,235,source);
        const a=node('queue','queue',450,75,split);
        const b=node('queue','queue',450,395,split);
        node('appsink','sink',875,55,node(lower?'videorate':'videoscale','filter',665,145,a));
        node('glimagesink','sink',875,400,node('videoflip','filter',665,300,b));
      }
    }else if(lower && !bottom){
      const src=input('filesrc',-120,180);
      const demux=node('qtdemux','tee',81,134,src);
      const video=node('queue','queue',300,58,demux);
      const audio=node('queue','queue',300,248,demux);
      const parse=node('h264parse','filter',500,110,video);
      const decode=node('avdec_h264','filter',725,58,parse);
      const convert=node('videoconvert','filter',940,116,decode);
      const scaleVideo=node('videoscale','filter',1160,64,convert);
      node('glimagesink','sink',1370,134,scaleVideo);
      const aac=node('aacparse','filter',500,208,audio);
      const pcm=node('avdec_aac','filter',725,265,aac);
      const resample=node('audioconvert','filter',940,214,pcm);
      const rate=node('audioresample','filter',1160,264,resample);
      node('pulsesink','sink',1370,242,rate);
    }else if(!bottom){
      const cam=node('queue','queue',88,90,input('v4l2src',-115,202));
      const convert=node('videoconvert','filter',305,215,cam);
      const tee=node('tee','tee',490,160,convert);
      const a=node('queue','queue',675,57,tee);
      const b=node('queue','queue',675,253,tee);
      const scaled=node('videoscale','filter',886,94,a);
      const encode=node('x264enc','filter',886,212,b);
      const rate=node('videorate','filter',1100,58,scaled);
      const mux=node('mp4mux','mux',1100,255,encode);
      node('appsink','sink',1530,45,node('queue','queue',1320,93,rate));
      node('filesink','sink',1530,282,node('queue','queue',1320,225,mux));
    }else{
      const streams=[70,248].map((y,i)=>{
        const src=node('queue','queue',86,y,input('rtspsrc',-120,i?175:92));
        const depay=node('rtph264depay','filter',298,i?225:95,src);
        return node('nvv4l2decoder','filter',535,y,depay);
      });
      const mux=node('nvstreammux','mux',770,160,...streams);
      const infer=node('nvinfer','ai',975,96,mux);
      const tracker=node('nvtracker','ai',1155,224,infer);
      node('appsink','sink',1550,218,node('nvdsosd','filter',1340,96,tracker));
    }
  }
  for(let row=0;row<rows;row++)graph(row);
  const branch=document.querySelector('#branch');
  branch.style.opacity=0;
  const reveal=document.createElement('style');
  reveal.textContent='.pitch,.scenarios,.showcase,.story,.try,footer,.top nav,.top button{opacity:var(--arrive,0)}.art:before{opacity:calc(.34*var(--arrive,0))}.result,.proof{opacity:var(--told,0)}.pitch{transform:translateY(var(--lift,12px))}';
  document.head.append(reveal);
  const word=document.createElement('span');
  word.style.cssText='display:inline-block;white-space:nowrap;transform-origin:0 0';
  name.replaceChildren(word);
  name.setAttribute('aria-label',text);
  const letters=Array.from(text,ch=>{
    const l=document.createElement('span'); l.style.display='inline-block';l.textContent=ch;word.append(l);return l;
  });
  name.style.cssText='position:relative;z-index:52;pointer-events:none;visibility:hidden';
  const buttons=[0,1].map(()=>{
    const b=svg(name,'svg',{viewBox:'-74 -74 148 148','aria-hidden':'true',
      style:'position:absolute;width:1.09em;height:1.09em;max-width:none;left:0;top:0;overflow:visible;transform-origin:center'});
    svg(b,'path',{d:'M47 -34 A58 58 0 1 0 53 24',stroke:'#ededed','stroke-width':18,'stroke-linecap':'round',fill:'none'});
    svg(b,'circle',{cx:53,cy:24,r:18,fill:'#80b918'});
    const bars=[0,1].map(()=>svg(b,'path',{fill:'#80b918',stroke:'#80b918','stroke-linejoin':'round','stroke-width':6}));
    return {b,bars};
  });
  const events=new AbortController();
  let raf,pose,stage,done=false;
  function finish(){
    if(done)return;
    done=true;cancelAnimationFrame(raf);events.abort();
    reveal.remove();
    branch.removeAttribute('style');
    for(const name of ['--arrive','--lift','--told'])document.documentElement.style.removeProperty(name);
    if(stage)stage.remove();
    shade.remove();name.replaceChildren(text);name.removeAttribute('style');name.removeAttribute('aria-label');
  }
  for(const event of ['pointerdown','wheel','keydown','touchstart','resize','pagehide','focusin'])
    window.addEventListener(event,finish,{once:true,passive:true,signal:events.signal});
  reduce.addEventListener('change',finish,{signal:events.signal});
  const safety=setTimeout(finish,5200);
  const ease=u=>{u=Math.min(1,Math.max(0,u));return u*u*(3-2*u)};
  const lerp=(a,b,t)=>a+(b-a)*t;
  const mix=(a,b,t)=>'color-mix(in srgb,'+a+' '+(100-100*t)+'%,'+b+')';
  const set=(item,attrs)=>{for(const key in attrs)item.setAttribute(key,attrs[key])};
  // Takes the example out of the background, where it stands, and returns what
  // draws it at a time: box by box it goes to its place in the page and takes on
  // the page's look; that its last link fails is seen when it is there.
  function lift(){
    const view=branch.getScreenCTM(), size=view.a;
    // A browser puts the picture on whole pixels.
    const place=(x,y)=>[size*x+Math.round(view.e),size*y+Math.round(view.f)];
    stage=svg(document.body,'svg',{width:W,height:H,'aria-hidden':'true',style:'position:fixed;inset:0;z-index:51;pointer-events:none'});
    const links=[...branch.querySelectorAll('.wire:not(.packet)')], steps=32;
    const wires=example.boxes.slice(1).map(({wired:[wire]},i)=>{
      const {path,packet,start,end,mid,from,to}=wire, link=links[i], points=[];
      for(let j=0;j<=steps;j++){
        const u=j/steps, v=1-u, p=link.getPointAtLength(u*link.getTotalLength());
        points.push([example.at(start*v*v*v+3*mid*u*v+end*u*u*u,lerp(from,to,ease(u))),place(p.x,p.y)]);
      }
      path.style.visibility=packet.style.visibility='hidden';
      const on=(+packet.getAttribute('cx')-start)/(end-start);
      // On a phone the last link leaves its boxes at other sides than it did.
      const turns=points[0][1][0]>points[steps][1][0];
      return {points,on,turns,shown:+packet.style.opacity,
        line:svg(stage,'path',{fill:'none','stroke-linecap':'round','stroke-linejoin':'round'}),
        dot:svg(stage,'circle',{fill:'#b6d68a'})};
    });
    const cards=[...branch.querySelectorAll('g')].map((card,i)=>{
      const {g,x,y,w,label,type}=example.boxes[i];
      g.style.visibility='hidden';
      const [,X,Y]=/\(([\d.]+) ([\d.]+)\)/.exec(card.getAttribute('transform'));
      const [title,value]=card.querySelectorAll('text');
      const mount=svg(stage,'g',{}), look=box(mount,label,type,w);
      const letters=look.name.getComputedTextLength();
      set(look.name,{x:0,'text-anchor':'middle'});
      const says=svg(mount,'text',{...mono,y:22,'text-anchor':'middle','font-size':parseFloat(getComputedStyle(value).fontSize)});
      says.textContent=value.textContent;
      return {mount,...look,says,w,from:example.at(x,y),to:place(+X,+Y),left:34-w/2+letters/2,
        wide:+card.querySelector('rect').getAttribute('width'),font:parseFloat(getComputedStyle(title).fontSize)};
    });
    const pins=wires.map(()=>[0,1].map(()=>svg(stage,'circle',{})));
    const sign=branch.querySelector('circle:not(.pin)');
    const cross=svg(stage,'g',{});
    svg(cross,'circle',{r:11,fill:'var(--ground)',stroke:'var(--error)'});
    svg(cross,'path',{d:'M-4 -4l8 8m0 -8l-8 8',stroke:'var(--error)','stroke-width':2});
    const [cx,cy]=place(+sign.getAttribute('cx'),+sign.getAttribute('cy'));
    return (t,f)=>{
      const go=i=>{const u=Math.min(1,Math.max(0,(t-2220-i*120)/1400));return u*u*u*(u*(6*u-15)+10)};
      const day=f(2380,2880), ink=f(2570,2710), plain=f(2240,2760), fault=f(3680,3980);
      stage.style.opacity=lerp(.42,1,f(2080,2680));
      cards.forEach((c,i)=>{
        const k=go(i), s=lerp(scale,size,k), bad=i===cards.length-1?fault:0;
        const w=lerp(c.w*scale,c.wide*size,k)/s, h=lerp(tall*scale,66*size,k)/s;
        set(c.mount,{transform:'translate('+lerp(c.from[0],c.to[0],k)+' '+lerp(c.from[1],c.to[1],k)+') scale('+s+')'});
        const rect={x:-w/2,y:-h/2,width:w,height:h};
        set(c.shadow,{...rect,y:5-h/2,opacity:.55*(1-plain)});
        set(c.card,{...rect,style:'fill:'+mix('#191d21','var(--panel)',day)+';stroke:'+mix(mix('#495158','var(--edge)',day),'var(--error)',bad)});
        set(c.line,{d:'M'+(1-w/2)+' '+lerp(3,1,k)+'h'+(w-2),style:'stroke:'+mix('#30383e','var(--line)',day)});
        set(c.name,{x:lerp(c.left,0,k),y:lerp(-9,-8,k),style:'font-size:'+lerp(15,c.font,k)+'px;fill:'+mix('#f2f4f5','var(--text)',ink)});
        for(const item of [c.icon,c.kind,c.idle,c.active])item.style.opacity=1-plain;
        set(c.says,{style:'opacity:'+f(2760,3160)+';fill:'+mix(mix('#a2a8b0','var(--muted)',ink),'var(--error)',bad)});
      });
      wires.forEach(({points,line,dot,on,shown,turns},i)=>{
        const bad=i===wires.length-1?fault:0, last=points.length-1;
        const at=points.map(([a,b],j)=>{const k=lerp(go(i),go(i+1),j/last);return [lerp(a[0],b[0],k),lerp(a[1],b[1],k)]});
        const k=go(i+.5), s=lerp(scale,size,k);
        set(line,{d:'M'+at.map(p=>p.join(' ')).join('L'),'stroke-width':lerp(2.1*scale,2.4*size,k),style:'stroke:'+mix(mix('#76964b','var(--wire)',day),'var(--error)',bad)});
        const [px,py]=at[Math.round(on*last)]||at[0];
        set(dot,{cx:px,cy:py,r:3.6*s,opacity:shown*(1-f(2080,2300))});
        [at[0],at[last]].forEach(([x,y],j)=>set(pins[i][j],{cx:x,cy:y,r:lerp(5.5,4.5,k)*s,'stroke-width':2*s,opacity:turns?Math.max(0,1-6*k,6*k-5):1,
          style:'stroke:'+mix('#192111','var(--panel)',day)+';fill:'+mix(mix('#92b65b','var(--run)',day),'var(--error)',bad)}));
      });
      const u=Math.min(1,Math.max(0,(t-3720)/360))-1;
      set(cross,{transform:'translate('+cx+' '+cy+') scale('+size*Math.max(0,1+2.7*u*u*u+1.7*u*u)+')'});
    };
  }
  function start(){
    if(done)return;
    const box=word.getBoundingClientRect();
    const em=parseFloat(getComputedStyle(name).fontSize);
    const widths=letters.map(l=>l.getBoundingClientRect().width);
    const end=letters.length-1;
    const center=innerWidth/2, middle=innerHeight*.49;
    const full=Math.min(innerWidth*.8/box.width,innerHeight*.195/em,10);
    const big=Math.min(innerWidth*.35,innerHeight*.245,265)/em;
    const clock=performance.now();
    let stopped=false;
    function draw(now){
      const t=Math.max(0,now-clock);
      if(stopped && t<2080){raf=requestAnimationFrame(draw);return;}
      stopped=t>=1940;
      const f=(a,b)=>ease((t-a)/(b-a));
      const split=f(735,1120), settle=f(2080,2280), dock=f(2250,3000);
      const pause=f(230,465)*(1-f(810,1120)), stop=f(1700,1940);
      const ink=f(2570,2710);
      const spans=widths.map((w,i)=>{
        if(i===0)return lerp(em*1.12,w,settle);
        if(i===end)return split*lerp(em*1.06,w,settle);
        const start=1120+(i-1)*640/(end-2);
        return w*f(start,start+180);
      });
      const inner=spans.slice(1,-1).reduce((sum,w)=>sum+w,0);
      const limit=innerWidth*.85/(em*(1.15+split*1.15)+inner);
      const size=lerp(Math.min(lerp(big,full,f(1020,1860)),limit),1,dock);
      const total=spans.reduce((a,v)=>a+v,0);
      const ox=lerp(center,box.left+box.width/2,dock)-total*size/2;
      const oy=lerp(middle,box.top+box.height/2,dock)-box.height*size/2;
      word.style.transform='translate('+(ox-box.left)+'px,'+(oy-box.top)+'px) scale('+size+')';
      word.style.color='color-mix(in srgb,#ededed '+(100-ink*100)+'%,var(--text))';
      // The completed Stop symbol is still until here; then all but the example goes.
      const pull=f(2080,2560);
      if(t>=2080){
        pose=pose||lift();
        pose(t,f);
      }
      const drift=f(320,1940);
      const zoom=1.025-.025*drift-.09*pull;
      network.setAttribute('transform','translate('+center+' '+middle+') scale('+zoom+') translate('+(-center)+' '+(-middle)+')');
      grid.style.transform='scale('+(1.05-.05*drift-.1*pull)+')';
      grid.style.opacity=.58*f(0,650)*(1-pull);
      let left=0, pos=0;
      letters.forEach((l,i)=>{
        const edge=i===0||i===end;
        const q=edge ? .86+.14*settle : spans[i]/widths[i];
        if(edge)l.style.opacity=settle;
        l.style.transform='translateX('+(left-pos+(spans[i]-widths[i])/2)+'px) scale('+q+')';
        pos+=widths[i];left+=spans[i];
      });
      buttons.forEach(({b,bars},i)=>{
        const q=(i?split:1)*(1-.16*settle);
        b.style.opacity=1-settle;
        const x=ox+size*(i?total-spans[end]/2:spans[0]/2);
        const y=oy+size*box.height/2;
        b.style.transform='translate('+(x-box.left-em*.545)+'px,'+(y-box.top-em*.545)+'px) scale('+(size*q*(i ? .86 : 1))+')';
        const p=i?1:pause, gap=i?6-6.5*stop:6;
        bars.forEach((bar,j)=>{
          const tri=j?[[4,-9],[24,2],[24,2],[4,13]]:[[-16,-20],[4,-9],[4,13],[-16,24]];
          const a=j?gap+3:-19, z=j?19:-gap-3;
          bar.setAttribute('d','M'+tri.map(([x,y],k)=>lerp(x,k===0||k===3?a:z,p)+' '+lerp(y,k<2?-19:23,p)).join(' L')+' Z');
        });
      });
      if(pull<1)for(const part of parts){
        const {path,g,time}=part;
        if(path){
          const {packet,start,end,mid,from,to,arrival}=part;
          path.style.strokeDashoffset=1-f(time,arrival);
          // One small packet follows the same cubic curve as its connection.
          const u=((Math.min(t,1940)-arrival-85)%730)/240;
          packet.style.opacity=u>0 && u<1 ? Math.sin(Math.PI*u) : 0;
          if(u>0 && u<1){
            const v=1-u;
            packet.setAttribute('cx',start*v*v*v+3*mid*u*v+end*u*u*u);
            packet.setAttribute('cy',lerp(from,to,ease(u)));
          }
        }else{
          const appear=f(time-160,time);
          g.style.opacity=appear;
          g.setAttribute('transform','translate('+(-12*(1-appear))+' '+(part.shift*(1-appear))+') scale('+(.92+.08*appear)+')');
          part.active.style.opacity=f(time,time+55);
        }
      }
      scene.style.opacity=.42*(1-pull);
      shade.style.opacity=1-f(2350,2900);
      document.documentElement.style.setProperty('--arrive',f(2700,3150));
      document.documentElement.style.setProperty('--lift',12*(1-f(2700,3150))+'px');
      document.documentElement.style.setProperty('--told',f(3540,3960));
      name.style.visibility='visible';
      if(t<4120)raf=requestAnimationFrame(draw);else {clearTimeout(safety);finish()}
    }
    draw(clock);
  }
  Promise.race([document.fonts.load('600 17px "GPS Sans"'),new Promise(r=>setTimeout(r,150))]).then(start,start);
})();
