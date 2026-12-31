(() => {
for (const card of document.querySelectorAll('[data-v68-demo]')) {
  const button=card.querySelector('.demo-play');
  const img=card.querySelector('img[data-gif]');
  const label=button&&button.querySelector('.demo-play-label');
  const notice=card.querySelector('.demo-error');
  if (!button||!img||!img.dataset.gif||!img.dataset.poster||!label) continue;
  const stop=()=>{
    card.dataset.playing='false';
    button.setAttribute('aria-pressed','false');
    label.textContent=button.dataset.playLabel;
    img.src=img.dataset.poster;
    img.alt=img.dataset.posterAlt||img.alt;
  };
  const play=()=>{
    card.dataset.playing='true';
    button.setAttribute('aria-pressed','true');
    label.textContent=button.dataset.stopLabel;
    img.src=img.dataset.gif;
    img.alt=img.dataset.gifAlt||img.alt;
    if(notice) notice.hidden=true;
  };
  button.hidden=false;
  button.addEventListener('click',()=>card.dataset.playing==='true'?stop():play());
  img.addEventListener('error',()=>{
    if(card.dataset.playing!=='true')return;
    stop(); if(notice) notice.hidden=false;
  });
  // Auto-play once the GIF enters view only when reduced-motion is not set.
  // A user can stop it immediately; the observer will never restart it after the first entry.
  if (!matchMedia("(prefers-reduced-motion: reduce)").matches) {
    if (typeof IntersectionObserver === "function") {
      const observer=new IntersectionObserver(entries=>{
        if(entries.some(e=>e.isIntersecting)) {observer.disconnect();if(card.dataset.playing!=="true")play()}
      },{threshold:0.2});observer.observe(img);
      button.addEventListener("click",()=>observer.disconnect(),{once:true});
    } else {play()}
  }
  // Stop when the visitor leaves the document, allowing a deliberate restart.
  document.addEventListener('visibilitychange',()=>{if(document.hidden&&card.dataset.playing==='true')stop()});
}
})();