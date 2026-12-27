(()=>{
 const toggle=document.querySelector('.hamb'),nav=document.querySelector('#pages');
 function open(on){
   toggle.setAttribute('aria-expanded',on);
   nav.classList.toggle('open',on);
 }
 toggle.onclick=()=>open(!nav.classList.contains('open'));
 document.addEventListener('click',e=>{if(!toggle.contains(e.target))open(false)});
 document.addEventListener('keydown',e=>{
   if(e.key==='Escape'&&nav.classList.contains('open')){open(false);toggle.focus()}
 });
 document.addEventListener('focusin',e=>{if(!e.target.closest('.top'))open(false)});
 matchMedia('(max-width:720px)').onchange=()=>open(false);
 document.querySelector('.tour')?.addEventListener('click',()=>{
   document.querySelectorAll('.showcase video').forEach(v=>v.pause());
 });
})();
(()=>{
 const tabs=document.querySelector('.tour');
 if(!tabs)return;
 const buttons=[...tabs.querySelectorAll('button')];
 const select=document.createElement('select');
 select.setAttribute('aria-label','Explore features');
 select.className='features';
 buttons.forEach((button,i)=>select.add(new Option(button.textContent,i)));
 select.onchange=()=>buttons[select.value].click();
 tabs.before(select);
 new MutationObserver(()=>{select.selectedIndex=buttons.findIndex(b=>b.getAttribute('aria-selected')==='true')})
  .observe(tabs,{subtree:true,attributes:true,attributeFilter:['aria-selected']});
})();
