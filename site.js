(() => {
const menu=document.querySelector('.menu'), nav=document.querySelector('#nav');
if(menu && nav){
  const closeMenu=()=>{menu.setAttribute('aria-expanded','false');nav.classList.remove('open')};
  menu.addEventListener('click',()=>{const open=menu.getAttribute('aria-expanded')==='true'; if(open) closeMenu();else{menu.setAttribute('aria-expanded','true');nav.classList.add('open')}});
  nav.querySelectorAll('a').forEach(a=>a.addEventListener('click',closeMenu));
  document.addEventListener('keydown',e=>{if(e.key==='Escape')closeMenu()});
}
const lightbox=document.querySelector('#lightbox'), shots=[...document.querySelectorAll('.gallery-card')];
if(lightbox && typeof lightbox.showModal==='function'){
  let current=0, last;
  const picture=lightbox.querySelector('.lb-stage img'), label=lightbox.querySelector('#lb-label'), original=lightbox.querySelector('.lb-original');
  const show=i=>{current=(i+shots.length)%shots.length;const shot=shots[current],thumb=shot.querySelector('img');picture.src=shot.href;picture.alt=thumb.alt;label.textContent=shot.querySelector('.gallery-label').textContent.replace(/^\d+/, '').trim();original.href=shot.href};
  shots.forEach((a,i)=>a.addEventListener('click',e=>{if(e.ctrlKey||e.metaKey||e.shiftKey||e.altKey)return;e.preventDefault();last=a;show(i);lightbox.showModal();lightbox.querySelector('.lb-close').focus()}));
  lightbox.querySelector('.lb-close').addEventListener('click',()=>lightbox.close());
  lightbox.querySelector('.lb-prev').addEventListener('click',()=>show(current-1));
  lightbox.querySelector('.lb-next').addEventListener('click',()=>show(current+1));
  lightbox.addEventListener('click',e=>{if(e.target===lightbox)lightbox.close()});
  lightbox.addEventListener('keydown',e=>{if(e.key==='ArrowLeft'){e.preventDefault();show(current-1)}else if(e.key==='ArrowRight'){e.preventDefault();show(current+1)}});
  lightbox.addEventListener('close',()=>{picture.removeAttribute('src');last?.focus()});
}
})();
