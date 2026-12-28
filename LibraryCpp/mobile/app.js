const $=id=>document.getElementById(id);
let token='',page='home',snapshot={},busy=false,lastVersion=0,pollBusy=false,searchTimer=null,lastKw='',lastViewedBook=0;
function track(payload){if(!token)return;fetch('/api',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({op:'track',token,...payload})}).catch(()=>{});}
function node(tag,text){const e=document.createElement(tag);e.textContent=text;return e;}
let detailId=null;
function bookCover(row){
  const wrap=node('div','');wrap.className='jacket';wrap.setAttribute('aria-hidden','true');
  wrap.append(node('strong',row[2]),node('small',row[3]));
  const media=snapshot.media?.[row[0]];
  const url=media?.cover || (media?.hasCover ? '/api/cover/'+row[0] : (row[1] ? '/jackets/'+encodeURIComponent(row[1])+'.jpg' : ''));
  if(url){const img=new Image();img.alt='';img.loading='lazy';img.onerror=()=>img.remove();img.src=url;wrap.append(img);}
  return wrap;
}
function bookTile(row,featured=false){
  const tile=node('button','');tile.className=featured?'heroTile':'shelfTile';
  tile.append(bookCover(row),node('strong',row[2]),node('small',row[3]));
  if(featured)tile.append(node('span','可借 '+row[5]+' / '+row[4]+' 册'));
  tile.onclick=()=>{detailId=row[0];if(row[0]!==lastViewedBook){lastViewedBook=row[0];track({bookId:row[0]});}render();window.scrollTo(0,0);};
  return tile;
}
function action(card,label,op,id){
  const button=node('button',label);
  button.onclick=()=>run(async()=>{
    await api(op,{id});
    await refresh();
    $('message').textContent=label+'成功';
  });
  card.append(button);
}
function detailPage(row){
  const list=$('list'),back=node('button','‹ 返回'+(page==='home'?'发现':'馆藏'));back.className='back';
  back.onclick=()=>{detailId=null;render();};list.append(back);
  const card=node('article','');card.className='detail';
  card.append(bookCover(row),node('h2',row[2]),node('p',row[3]),node('p','ISBN '+row[1]+' · 可借 '+row[5]+' / '+row[4]+' 册'));
  const hold=snapshot.holds.find(h=>h[5]===row[0]);
  const borrowed=snapshot.loans.some(l=>l[10]===row[0] && !l[6]);
  if(!Number(row[9])) card.append(node('p','该书已停止外借'));
  else if(borrowed) card.append(node('p','你正在借阅这本书'));
  else if(hold?.[3]) action(card,'领取已保留册','borrow',row[0]);
  else if(hold) card.append(node('p','已预约，正在排队'));
  else if(row[5]) action(card,'借阅','borrow',row[0]);
  else if(row[4]) action(card,'预约','reserve',row[0]);
  else card.append(node('p','暂无馆藏册'));
  const isFav=(snapshot.favorites||[]).includes(row[0]);
  const favBtn=node('button',isFav?'★ 已收藏':'☆ 加入书单');
  favBtn.className='fav-btn';
  favBtn.onclick=()=>run(async()=>{
    const r=await api('favorite',{id:row[0]});
    snapshot.favorites=r.favorites||[];
    render();
    $('message').textContent=r.favorite?'已加入书单（已同步）':'已移出书单';
  });
  card.append(favBtn);
  list.append(card,node('h2','内容简介'),node('p',snapshot.media?.[row[0]]?.intro||'这本书尚未录入简介。'));
}
async function api(op,fields={}){
  const res=await fetch('/api',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({op,token,...fields})});
  const value=await res.json();
  if(value.error)throw Error(value.error);
  return value;
}
async function run(task){
  if(busy)return;
  busy=true;
  try{await task();}catch(e){$('message').textContent=e.message;}finally{busy=false;}
}
async function refresh(){const next=await api('view');if(next.version)lastVersion=Number(next.version);if(JSON.stringify(next)!==JSON.stringify(snapshot)){snapshot=next;render();}}
function homePage(){
  const list=$('list');
  const byId=new Map(snapshot.books.map(row=>[row[0],row]));
  const overdue=(snapshot.loans||[]).filter(l=>!l[6] && l[8]==='已逾期').length;
  const soon=(snapshot.loans||[]).filter(l=>!l[6] && l[8]==='即将到期').length;
  const arrived=(snapshot.holds||[]).filter(h=>!!h[3]).length;
  if(overdue||soon||arrived){
    const parts=[];
    if(overdue) parts.push(overdue+' 本已逾期');
    if(soon) parts.push(soon+' 本即将到期');
    if(arrived) parts.push(arrived+' 本预约已到书');
    const bar=node('button','提醒：'+parts.join('、')+' · 点击查看 ›');
    bar.className='mobile-alert'+(overdue?' danger':'');
    bar.onclick=()=>{page=(overdue||soon)?'loans':'holds';detailId=null;render();};
    list.append(bar);
  }
  const books=(snapshot.recommendations||[]).map(id=>byId.get(id)).filter(Boolean);
  list.append(node('h2',snapshot.recommendationTitle||'本馆推荐'));
  if(books.length)list.append(bookTile(books.shift(),true));
  else list.append(node('p','暂无新的可借推荐，请到馆藏页查看全部图书。'));
  function shelf(title,rows){
    if(!rows.length)return;
    list.append(node('h2',title));
    const strip=node('div','');strip.className='shelf';
    for(const row of rows){
      const tile=bookTile(row);
      tile.setAttribute('aria-label',row[2]+' · '+row[3]);
      tile.replaceChildren(tile.firstElementChild);
      strip.append(tile);
    }
    list.append(strip);
  }
  const favRows=(snapshot.favorites||[]).map(id=>byId.get(id)).filter(Boolean);
  shelf('我的书单 · 已收藏',favRows);
  list.append(node('h2','热门书目 · 综合热度榜'));
  const hot=snapshot.hotBooks||[];
  if(!hot.length) list.append(node('p','暂无热度记录'));
  hot.forEach((entry,index)=>{
    const [id,score,loans,favs,searches]=entry;
    const book=byId.get(id);
    if(!book)return;
    const tile=bookTile(book,true);
    tile.classList.add('rank');
    const detail=loans!==undefined ? ('热度 '+score+'（借'+loans+'·藏'+(favs||0)+'·搜'+(searches||0)+'）') : (score+' 次');
    tile.querySelector('span').textContent='第 '+(index+1)+' 名 · '+detail+' · '+(book[5]?'可借 '+book[5]+' 册':'查看预约');
    const bar=node('progress','');
    bar.max=hot[0][1]||1;
    bar.value=score;
    bar.setAttribute('aria-label',book[2]+'综合热度');
    tile.append(bar);
    list.append(tile);
  });
  shelf('经典选读',(snapshot.books||[]).filter(r=>snapshot.media?.[r[0]]?.classic));
  shelf('你可能也喜欢',books);
}
const categoryOf = row => row[6]?.trim() || '未分类';

function renderCatalog(){
  const books=snapshot.books||[];
  const category=$('category');
  const previous=category.value;
  const names=[...new Set(books.map(categoryOf))].sort((a,b)=>a.localeCompare(b,'zh'));
  category.replaceChildren(new Option('全部分类',''),...names.map(name=>new Option(name,name)));
  if(names.includes(previous)) category.value=previous;
  const query=$('search').value.trim().toLowerCase();
  const matches=books.filter(row=>{
    if(category.value && categoryOf(row)!==category.value) return false;
    if($('available').checked && (!Number(row[9]) || Number(row[5])<=0)) return false;
    return row.slice(1,4).join(' ').toLowerCase().includes(query);
  });
  $('resultCount').textContent='共 '+matches.length+' 种图书';
  for(const row of matches) $('list').append(bookTile(row));
  if(!matches.length) $('list').append(node('p','没有匹配的图书，请调整筛选条件。'));
}

function render(){
  $('list').replaceChildren();
  $('filters').hidden=page!=='books';
  document.querySelectorAll('[data-page]').forEach(b=>b.setAttribute('aria-current',String(b.dataset.page===page)));
  if(detailId!==null){const row=snapshot.books?.find(r=>r[0]===detailId);if(row){$('filters').hidden=true;detailPage(row);return;}detailId=null;}
  if(page==='home'){homePage();return;}
  if(page==='books'){renderCatalog();return;}
  for(const row of snapshot[page]||[]){
    const [id,,title]=row;
    const card=node('article','');
    card.append(node('h3',title));
    if(page==='loans'){
      const status=row[8];
      const fine=Number(row[9]||0);
      const paid=Number(row[11]||0)!==0;
      if(!row[6] && status==='已逾期') card.classList.add('loan-overdue');
      else if(!row[6] && status==='即将到期') card.classList.add('loan-soon');
      const fineText=fine>0 ? ' · 滞纳金 ¥'+fine.toFixed(2)+(paid?'（已结清）':'') : '';
      card.append(node('p',status+fineText+' · 馆藏号 '+row[3]+' · 到期 '+row[5]));
      if(!row[6]){action(card,'续借','renew',id);action(card,'归还','return',id);}
    }else{
      card.append(node('p',row[3]?'可领取 · 馆藏号 '+row[3]+' · 保留至 '+row[4]:'正在排队'));
      if(row[3]) action(card,'领取已保留册','borrow',row[5]);
      action(card,'取消预约','cancel',id);
    }
    $('list').append(card);
  }
  if(!$('list').children.length)$('list').append(node('p','暂无符合条件的记录'));
}
$('login').onsubmit=e=>{e.preventDefault();run(async()=>{
  const result=await api('login',{name:$('name').value,password:$('pass').value});
  if(result.admin) throw Error('手机端仅限读者账号，馆员请使用桌面管理端');
  token=result.token;await refresh();$('pass').value='';$('login').hidden=true;$('desk').hidden=false;$('message').textContent='';
});};
document.querySelectorAll('[data-page]').forEach(b=>b.onclick=()=>{page=b.dataset.page;detailId=null;render();});
$('search').oninput=()=>{
  render();
  clearTimeout(searchTimer);
  const kw=$('search').value.trim();
  if(!kw) return;
  searchTimer=setTimeout(()=>{
    if(kw.toLowerCase()===lastKw) return;
    lastKw=kw.toLowerCase();
    const books=snapshot.books||[];
    const matches=books.filter(r=>r.slice(1,4).join(' ').toLowerCase().includes(lastKw));
    track({keyword:kw,resultCount:matches.length,matchedIds:matches.slice(0,5).map(r=>r[0])});
  },1200);
};
$('category').onchange=render;
$('available').onchange=render;
$('reset').onclick=()=>{
  $('search').value='';
  $('category').value='';
  $('available').checked=false;
  render();
};
$('refresh').onclick=()=>run(refresh);
$('logout').onclick=()=>location.reload();
setInterval(async()=>{
  if(!token||document.hidden||$('desk').hidden||busy||pollBusy)return;
  pollBusy=true;
  try{
    const r=await api('version');
    const v=Number(r.version||0);
    if(v>0&&v!==lastVersion) await refresh();
  }catch{}finally{pollBusy=false;}
},3000);
