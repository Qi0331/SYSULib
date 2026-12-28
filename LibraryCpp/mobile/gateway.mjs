import https from 'node:https';
import net from 'node:net';
import {readFile,stat} from 'node:fs/promises';
import {readFileSync,existsSync} from 'node:fs';
import {join} from 'node:path';

const [address,certDir]=process.argv.slice(2);
if (!net.isIPv4(address) || !certDir) throw Error('请通过 Start-Mobile.cmd 启动');
const catalog=join(process.env.LOCALAPPDATA,'CampusLibrary','catalog');
const coverRoot = ['../LibraryWeb/assets/covers/', '../../LibraryWeb/assets/covers/']
  .map(path => new URL(path,import.meta.url))
  .find(path => existsSync(new URL('sources.json',path)));
const covers = coverRoot ? JSON.parse(readFileSync(new URL('sources.json',coverRoot),'utf8')) : {};
const campusRoot = new URL('../assets/campus/', import.meta.url);
const mediaCache=new Map();
async function media(id){
  if(!Number.isSafeInteger(id)||id<1)return {};
  const path=join(catalog,id+'.json');
  try{
    const info=await stat(path);
    if(mediaCache.get(id)?.version===info.mtimeMs)return mediaCache.get(id);
    const saved=JSON.parse(await readFile(path,'utf8'));
    const item={version:info.mtimeMs,intro:saved.intro||'',classic:saved.classic===true,
      cover:saved.image?Buffer.from(saved.image,'base64'):null};
    mediaCache.set(id,item);return item;
  }catch(e){if(e.code==='ENOENT')return {};throw e;}
}
const ops=new Set(['login','view','version','track','changepwd','borrow','return','renew','reserve','cancel','favorite']);
const files=new Map(['index.html','app.js','style.css'].map(name=>[
  '/'+name,readFileSync(new URL(name,import.meta.url))
]));
function backend(data) {
  return new Promise((resolve,reject)=>{
    const socket=net.createConnection(Number(process.env.LIBRARY_PORT || 8765),'127.0.0.1');
    let reply='';
    socket.setEncoding('utf8');
    socket.setTimeout(6000,()=>socket.destroy(Error('timeout')));
    socket.on('error',reject);
    socket.on('connect',()=>socket.write(JSON.stringify(data)+'\n'));
    socket.on('data',chunk=>{
      reply+=chunk;
      if(reply.includes('\n')){
        socket.destroy();
        try {resolve(JSON.parse(reply));} catch(e){reject(e);}
      }
    });
    socket.on('close',()=>reject(Error('closed')));
  });
}
const server=https.createServer({
  key:readFileSync(join(certDir,'key.pem')),cert:readFileSync(join(certDir,'cert.pem'))
},async(req,res)=>{
  res.setHeader('Cache-Control','no-store');
  res.setHeader('X-Content-Type-Options','nosniff');
  res.setHeader('Content-Security-Policy',"default-src 'self'; img-src 'self'; frame-ancestors 'none'; base-uri 'none'");
  const path=req.url==='/'?'/index.html':req.url;
  const campusRoute = /^\/campus\/([A-Za-z0-9_-]+\.(jpg|png))$/.exec(path);
  if(req.method==='GET' && campusRoute){
    try {
      const bytes=await readFile(new URL(campusRoute[1],campusRoot));
      res.setHeader('Content-Type',campusRoute[2]==='png'?'image/png':'image/jpeg');
      res.setHeader('Cache-Control','private, max-age=86400');
      return res.end(bytes);
    } catch {res.writeHead(404);return res.end();}
  }
  const bundled = /^\/jackets\/([A-Za-z0-9-]+)\.jpg$/.exec(path);
  if(req.method==='GET' && bundled && Object.hasOwn(covers,bundled[1])){
    try {
      const bytes=await readFile(new URL(bundled[1]+'.jpg',coverRoot));
      res.setHeader('Content-Type','image/jpeg');
      res.setHeader('Cache-Control','private, max-age=86400');
      return res.end(bytes);
    } catch {res.writeHead(404);return res.end();}
  }
  const coverRoute=/^\/covers\/(\d+)\.jpg(?:\?v=\d+(?:\.\d+)?)?$/.exec(path);
  if(req.method==='GET' && coverRoute){
    try{
      const item=await media(Number(coverRoute[1]));
      if(!item.cover){res.writeHead(404);return res.end();}
      res.setHeader('Content-Type','image/jpeg');return res.end(item.cover);
    }catch{res.writeHead(500);return res.end();}
  }
  if(req.method==='GET' && files.has(path)){
    res.setHeader('Content-Type',({'/index.html':'text/html','/app.js':'text/javascript','/style.css':'text/css'})[path]+'; charset=utf-8');
    return res.end(files.get(path));
  }
  res.setHeader('Content-Type','application/json; charset=utf-8');
  function fail(status,error){res.writeHead(status);res.end(JSON.stringify({error}));}
  if(req.method!=='POST'||path!=='/api')return fail(404,'地址无效');
  if(req.headers['content-type']!=='application/json')return fail(415,'需要 JSON 请求');
  try {
    let raw='';
    req.setEncoding('utf8');
    for await(const part of req){raw+=part;if(raw.length>4096)return fail(413,'请求过长');}
    let data;
    try{data=JSON.parse(raw);}catch{return fail(400,'请求无效');}
    if(!data||!ops.has(data.op))return fail(400,'无效操作');
    const result=await backend(data);
    if(data.op==='login' && result.admin)return fail(403,'请使用读者账号');
    if(result.users || result.stats)return fail(403,'请使用读者账号');
    if(data.op==='view' && result.books){
      result.media={};
      await Promise.all(result.books.map(async ([id,code,title])=>{
        const m=await media(id);
        const fallback=covers[code]?.title===title ? '/jackets/'+code+'.jpg' : '';
        result.media[id]={intro:m.intro||'',classic:!!m.classic,cover:m.cover?'/covers/'+id+'.jpg?v='+m.version:fallback};
      }));
    }
    res.end(JSON.stringify(result));
  }catch{fail(503,'无法联系图书馆服务端，请检查电脑上的服务端窗口。');}
});
server.requestTimeout=10000;
server.on('error', error => {
  if (error.code === 'EADDRNOTAVAIL') console.error('网络地址已变化，请连接 Wi-Fi 或热点后重新运行 Start-Mobile.cmd。');
  else if (error.code === 'EADDRINUSE') console.error('手机端口 8443 已被占用，请检查是否已打开手机服务窗口。');
  else console.error(error.message);
  process.exitCode = 1;
});
server.listen(8443,address,()=>console.log('手机浏览器地址：https://'+address+':8443'));
