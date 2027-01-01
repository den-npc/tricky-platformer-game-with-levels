// Paints the 20 farm backgrounds and the menu background in a browser, once, as pictures. Needs Playwright.
const {chromium}=require('playwright'),fs=require('fs'),path=require('path');
(async()=>{const out=process.argv[2],b=await chromium.launch(),p=await b.newPage();
let h=fs.readFileSync(path.join(__dirname,'../index.html'),'utf8').replace('window.__game={',()=>'window.__farm=(i,w,h,base,menu,k)=>{lvl=i*5;const a=document.createElement("canvas");a.width=Math.ceil(w*k);a.height=Math.ceil(h*k);const q=a.getContext("2d");q.scale(k,k);farm=farm||a;paintFarm(q,w,h,base,menu);return a.toDataURL("image/png").split(",")[1]};window.__game={');
await p.setContent(h,{waitUntil:'domcontentloaded'});
for(let i=0;i<21;i++)fs.writeFileSync(`${out}/farm${i}.png`,Buffer.from(await p.evaluate(i=>i<20?__farm(i,960,512,400,0,2/3):__farm(0,640,480,480*.86,1,1),i),'base64'));
await b.close()})();
