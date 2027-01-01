// Proves every level (and every trap variant) can be beaten with inputs held for HOLD frames.
const fs=require('fs'),vm=require('vm'),path=require('path');
const src=fs.readFileSync(path.join(__dirname,'index.html'),'utf8').match(/<script id="engine">([\s\S]*?)<\/script>/)[1];
const E=vm.runInThisContext(src+';({LEVELS,build,fresh,clone,step,T,PW})');
const MODE=+(process.env.MODE??1); // 0 easy, 1 medium, 2 hard
const HOLD=+process.argv[2]||6,only=process.argv[3],IN=[[0,1,0],[0,1,1],[1,0,0],[1,0,1],[0,0,0],[0,0,1]];
const sols={},done=new Set();let bad=0;
for(let i=0;i<E.LEVELS.length;i++){if(only&&i!=only-1)continue;for(let v=0;v<6;v++){
  const L=E.build(i,v,MODE),id=i+JSON.stringify(L);if(done.has(id))continue;done.add(id);let q=[{S:E.fresh(L),p:null,a:-1}],seen=new Set(),CAP=L.boss?2500:6000,win=null,n=0,far=0;
  for(let dep=0;dep<(L.boss?260:160)&&q.length&&!win;dep++){const nx=[];
    for(const N of q){for(let a=0;a<6&&!win;a++){const S=E.clone(N.S);for(let k=0;k<HOLD&&!S.dead&&!S.win;k++)E.step(L,S,...IN[a],process.env.NOEGG?0:1);
      n++;if(S.win){win={S,p:N,a};break}if(S.dead)continue;far=Math.max(far,S.x/40);
      const key=[S.x/10|0,S.y/10|0,S.vx/1.6|0,S.vy/3|0,S.jh,S.g,S.rev,S.tr,S.zz/12|0,S.ky,S.sl/10|0,S.jn*!!L.mj,L.auto?S.f:0,L.echo?(S.ex/16|0)+'.'+(S.ey/16|0):0,S.b?[S.b.hp,S.b.on,S.b.m,S.b.t/10|0,S.b.x/24|0,S.b.y/24|0,S.b.k,S.b.n||0,S.pr.length,S.b.q,S.eg.length,S.cd>>3]:'',S.s.join(''),S.t.map(t=>t<0?'':t/12|0).join()].join('|');
      if(seen.has(key))continue;seen.add(key);nx.push({S,p:N,a})}if(win)break}
    q=nx;if(q.length>CAP){q.forEach(N=>N.r=Math.random()+(N.S.b?N.S.b.hp*.2:0)-N.S.win);q.sort((a,b)=>a.r-b.r);q.length=CAP}}
  // a trusting player: runs right, jumps only at visible holes
  const S=E.fresh(L);while(!S.dead&&!S.win&&S.n<900){const c=S.x+E.PW+4,g=S.gd&&!L.some((o,k)=>o.k=='solid'&&S.X[k]<=c&&S.X[k]+o.w>=c&&S.Y[k]>=S.y);S.h=g?16:Math.max(0,(S.h||0)-1);E.step(L,S,0,1,S.h>0?1:0)}
  if(win){let p=[],w=win;while(w.p){p.unshift(w.a);w=w.p}sols[i+'_'+v]=p}else bad++;
  console.log(`L${i+1} v${v} ${win?'OK '+(win.S.n/60).toFixed(1)+'s traps='+win.S.s.filter((s,k)=>s||win.S.t[k]>=0).length+'/'+L.filter(o=>o.st.length||/rev|flip/.test(o.k)).length:'UNSOLVED far='+far.toFixed(1)}  naive:${S.dead||(S.win?'WIN':'stuck')}@${(S.x/40).toFixed(1)} n=${n}`)}}
fs.writeFileSync(process.env.OUT||'/dev/null',JSON.stringify(sols));process.exit(bad?1:0);
