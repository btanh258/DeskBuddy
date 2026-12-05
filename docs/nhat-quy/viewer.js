const picker=document.getElementById('picker');
const directory=document.getElementById('groups');
for(const [index,[label,items]] of groups.entries()){
  const opt=document.createElement('optgroup');opt.label=label;picker.append(opt);
  const h=document.createElement('h2');h.textContent=label;directory.append(h);
  const sheet=document.createElement('a');
  sheet.href='renders/'+String(index+1).padStart(2,'0')+'.png';
  sheet.textContent='Xem bảng ảnh sáng và tối';directory.append(sheet);
  const links=document.createElement('div');links.className='links';directory.append(links);
  for(const [id,title] of items){
    const choice=document.createElement('option');choice.value=id;choice.textContent=title;opt.append(choice);
    const b=document.createElement('button');b.textContent=title;b.dataset.to=id;links.append(b);
  }
}
document.getElementById('count').textContent='Danh mục · '+entries.length+' màn hình và trạng thái';
const panes=[document.getElementById('light'),document.getElementById('dark')];
function paint(){
  const candidate=location.hash.slice(1),id=Object.hasOwn(captions,candidate)?candidate:'home';
  picker.value=id;
  panes.forEach((pane,i)=>pane.innerHTML=scene(id,Boolean(i)));
  directory.querySelectorAll('button').forEach(b=>b.setAttribute('aria-current',String(b.dataset.to===id)));
}
function go(id){if(Object.hasOwn(captions,id))location.hash=id}
function step(n){go(entries[(picker.selectedIndex+n+entries.length)%entries.length][0])}
picker.onchange=()=>go(picker.value);
document.getElementById('prev').onclick=()=>step(-1);
document.getElementById('next').onclick=()=>step(1);
function activate(target){
  if(target.dataset.toggle){const key=target.dataset.toggle;demoPower[key]=!demoPower[key];paint()}
  else go(target.dataset.to);
}
document.addEventListener('click',e=>{const target=e.target.closest('[data-to],[data-toggle]');if(target)activate(target)});
document.addEventListener('keydown',e=>{
  if(e.target.matches('.hit')&&['Enter',' '].includes(e.key)){e.preventDefault();activate(e.target);return}
  if(e.target.tagName==='SELECT')return;
  if(e.key==='ArrowLeft')step(-1);
  if(e.key==='ArrowRight')step(1);
});
window.addEventListener('hashchange',paint);
paint();
