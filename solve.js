// Proves every level (and every trap variant) can be beaten with inputs held for HOLD frames.
const fs=require('fs'),vm=require('vm'),path=require('path');
const src=fs.readFileSync(path.join(__dirname,'index.html'),'utf8').match(/<script id="engine">([\s\S]*?)<\/script>/)[1];
const E=vm.runInThisContext(src+';({LEVELS,build,fresh,clone,step,T,PW})');
const HOLD=+process.argv[2]||6,only=process.argv[3],IN=[[0,1,0],[0,1,1],[1,0,0],[1,0,1],[0,0,0],[0,0,1]];
const sols={},done=new Set();let bad=0;
for(let i=0;i<E.LEVELS.length;i++){if(only&&i!=only-1)continue;for(let v=0;v<6;v++){
  const L=E.build(i,v),id=i+JSON.stringify(L);if(done.has(id))continue;done.add(id);let q=[{S:E.fresh(L),p:null,a:-1}],seen=new Set(),win=null,n=0,far=0;
  for(let dep=0;dep<160&&q.length&&!win;dep++){const nx=[];
    for(const N of q){for(let a=0;a<6&&!win;a++){const S=E.clone(N.S);for(let k=0;k<HOLD&&!S.dead&&!S.win;k++)E.step(L,S,...IN[a]);
      n++;if(S.win){win={S,p:N,a};break}if(S.dead)continue;far=Math.max(far,S.x/40);
      const key=[S.x/10|0,S.y/10|0,S.vx/1.6|0,S.vy/3|0,S.jh,S.g,S.rev,S.tr,S.zz/12|0,S.s.join(''),S.t.map(t=>t<0?'':t/12|0).join()].join('|');
      if(seen.has(key))continue;seen.add(key);nx.push({S,p:N,a})}if(win)break}
    q=nx;if(q.length>9000){q.sort(()=>Math.random()-.5);q.length=9000}}
  // a trusting player: runs right, jumps only at visible holes
  const S=E.fresh(L);while(!S.dead&&!S.win&&S.n<900){const c=S.x+E.PW+4,g=S.gd&&!L.some((o,k)=>o.k=='solid'&&S.X[k]<=c&&S.X[k]+o.w>=c&&S.Y[k]>=S.y);S.h=g?16:Math.max(0,(S.h||0)-1);E.step(L,S,0,1,S.h>0?1:0)}
  if(win){let p=[],w=win;while(w.p){p.unshift(w.a);w=w.p}sols[i+'_'+v]=p}else bad++;
  console.log(`L${i+1} v${v} ${win?'OK '+(win.S.n/60).toFixed(1)+'s traps='+win.S.s.filter((s,k)=>s||win.S.t[k]>=0).length+'/'+L.filter(o=>o.st.length||/rev|flip/.test(o.k)).length:'UNSOLVED far='+far.toFixed(1)}  naive:${S.dead||(S.win?'WIN':'stuck')}@${(S.x/40).toFixed(1)} n=${n}`)}}
fs.writeFileSync(process.env.OUT||'/dev/null',JSON.stringify(sols));process.exit(bad?1:0);
