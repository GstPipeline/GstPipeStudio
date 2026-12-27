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
  const width=compact?760:1440;
  const scale=W/width;
  const target=compact?380:320;
  const rows=1+2*Math.max(1,Math.floor(H/(2*scale*target)));
  const pitch=H/rows;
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
      const w=Math.max(100,51+label.length*9.5), h=64;
      // The lower branch starts a beat after the upper branch.
      const delay=inputs.some(a=>a.type==='tee' && a.y<y)?100:0;
      const time=inputs.length?Math.max(...inputs.map(a=>a.time))+145+delay:260+stagger+localY*.37;
      const color=({source:'#9cbac7',sink:'#a4c582',ai:'#b7acc9',tee:'#a2b98a',mux:'#a2b98a'})[type]||'#b6c7d0';
      const mount=svg(nodes,'g',{transform:'translate('+x+' '+y+')'});
      const g=svg(mount,'g',{});
      const rect={x:-w/2,y:-h/2,width:w,height:h,rx:9};
      svg(g,'rect',{...rect,y:-h/2+5,fill:'#050709',opacity:.55});
      svg(g,'rect',{...rect,stroke:'#495158','stroke-width':1.5,fill:'#191d21'});
      svg(g,'path',{d:'M'+(-w/2+1)+' 3h'+(w-2),stroke:'#30383e'});
      svg(g,'path',{d:glyph[type],transform:'translate('+(19-w/2)+' -14) scale(.83)',stroke:color,'stroke-width':2,'stroke-linejoin':'round','stroke-linecap':'round',fill:'none'});
      const font={'font-family':'GPS Mono,monospace'};
      svg(g,'text',{...font,x:34-w/2,y:-9,fill:'#f2f4f5','font-size':15}).textContent=label;
      svg(g,'text',{...font,x:15-w/2,y:22,fill:color,'font-size':12,'letter-spacing':1}).textContent=type.toUpperCase();
      svg(g,'circle',{cx:w/2-17,cy:17,r:4,fill:'#475358'});
      const active=svg(g,'circle',{cx:w/2-17,cy:17,r:4,fill:'#8bb54b'});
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
        parts.push({path,packet,start,end,mid,from:a.y+sy,to:y+dy,time:a.time+15,arrival:time});
      });
      return {x,y,w,g,type,time};
    }
    function input(label,x,y){
      return node(label,'source',x,y);
    }
    if(compact){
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
  for(let row=0;row<rows;row++)if(row!==rows-1)graph(row);
  const branch=document.querySelector('#branch');
  branch.classList.add('arriving');
  branch.style.cssText='z-index:51;opacity:0;pointer-events:none';
  const reveal=document.createElement('style');
  reveal.textContent='.pitch,.art:before,.scenarios,.result,.showcase,.story,.try,footer,.top nav,.top button{opacity:var(--arrive,0)}.pitch{transform:translateY(var(--lift,12px))}';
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
  let raf,done=false;
  function finish(){
    if(done)return;
    done=true;cancelAnimationFrame(raf);events.abort();
    reveal.remove();
    branch.removeAttribute('style');
    branch.classList.remove('arriving');
    branch.querySelectorAll('.wire:not(.packet)').forEach(p=>p.removeAttribute('style'));
    document.documentElement.style.removeProperty('--arrive');
    document.documentElement.style.removeProperty('--lift');
    shade.remove();name.replaceChildren(text);name.removeAttribute('style');name.removeAttribute('aria-label');
  }
  for(const event of ['pointerdown','wheel','keydown','touchstart','resize','pagehide','focusin'])
    window.addEventListener(event,finish,{once:true,passive:true,signal:events.signal});
  reduce.addEventListener('change',finish,{signal:events.signal});
  const safety=setTimeout(finish,3600);
  const ease=u=>{u=Math.min(1,Math.max(0,u));return u*u*(3-2*u)};
  const lerp=(a,b,t)=>a+(b-a)*t;
  function start(){
    if(done)return;
    const target=branch.getBoundingClientRect();
    const links=branch.querySelectorAll('.wire:not(.packet)');
    const origin=Math.min(W*.96/target.width,pitch*.99/target.height);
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
      const ink=t<2525?0:1;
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
      // Keep the completed Stop symbol still before moving to the header.
      const land=f(2220,2990);
      const sx=lerp(origin,1,land);
      const bx=lerp(W*.5,target.left+target.width/2,land);
      const by=lerp(H-pitch*.5,target.top+target.height/2,land);
      branch.style.transform='translate('+(bx-target.left-target.width*sx/2)+'px,'+(by-target.top-target.height*sx/2)+'px) scale('+sx+')';
      branch.style.opacity=f(280,820)*(.42+.58*f(2220,2930));
      links.forEach((link,i)=>{
        link.style.strokeDasharray=1;
        link.style.strokeDashoffset=1-f(450+i*140,700+i*140);
      });
      if(t>=2510)branch.classList.remove('arriving');
      const pull=f(2080,2380);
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
      for(const part of parts){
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
      shade.style.opacity=1-f(2300,2770);
      document.documentElement.style.setProperty('--arrive',f(2600,3000));
      document.documentElement.style.setProperty('--lift',12*(1-f(2600,3000))+'px');
      name.style.visibility='visible';
      if(t<3000)raf=requestAnimationFrame(draw);else {clearTimeout(safety);finish()}
    }
    draw(clock);
  }
  Promise.race([document.fonts.load('600 17px "GPS Sans"'),new Promise(r=>setTimeout(r,150))]).then(start,start);
})();
