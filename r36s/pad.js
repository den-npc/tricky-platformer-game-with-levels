// ---------- handheld screen: menu, words and buttons. Runs inside the game's own scope ----------
const UP=1,DOWN=2,LEFT=4,RIGHT=8,BA=16,BB=32,BX=64,BY=128,START=256,SELECT=512,L1=1024,R1=2048,L2=4096,R2=8192;
let was=0,row=0,col=0,rep=0,hand=null,handT=0,selUsed=0;
const K=NATIVE.H/480,VW=NATIVE.W/K,text=(t,x,y,s,f,al='left',font='Nunito')=>{c.font=s+'px '+font;c.textAlign=al;c.fillStyle=f;c.fillText(t,x,y)},
  wide=(t,s,font='Nunito')=>{c.font=s+'px '+font;return c.measureText(t).width},
  fit=(t,x,y,s,w,f,al,font)=>{const q=wide(t,s,font);text(t,x,y,q>w?s*w/q:s,f,al,font)},
  wrap=(t,s,w)=>{const o=[];let l='';for(const q of t.split(' ')){const n=l?l+' '+q:q;if(l&&wide(n,s)>w){o.push(l);l=q}else l=n}o.push(l);return o};
const rows=()=>[['go','mu','bs','x'],['e','m','h'],[0,1,2,3,4],[5,6,7,8,9]];
function press(id){sfx('click');
  if(id=='go'){if(mode=='end'){deaths=frames=0;play(0)}else play(lvl)}
  else if(id=='mu')setMusic(!music);else if(id=='bs')mute();else if(id=='x'){save();NATIVE.quit()}
  else if(typeof id=='string'){hard='emh'.indexOf(id);modes();save()}else play(page*10+id)}
function turn(d){const n=LEVELS.length/10;page=(page+d+n)%n}
function menuKeys(hit){const R=rows();
  if(hit&DOWN)row=(row+1)%4;if(hit&UP)row=(row+3)%4;
  if(hit&RIGHT){col=Math.min(col,R[row].length-1)+1;if(col>=R[row].length){col=0;if(row>1)turn(1)}}
  if(hit&LEFT){col=Math.min(col,R[row].length-1)-1;if(col<0){col=R[row].length-1;if(row>1)turn(-1)}}
  if(hit&(R1|R2))turn(1);if(hit&(L1|L2))turn(-1);
  if(hit&(UP|DOWN|LEFT|RIGHT|L1|R1|L2|R2))sfx('click');
  if(hit&START)press('go');else if(hit&(BA|BB))press(R[row][Math.min(col,R[row].length-1)])}
function button(x,y,w,h,t,s,o){box(x,y,w,h,INK,11);box(x+2.5,y+2.5,w-5,h-5,o.bg,9);if(o.f){c.strokeStyle='#ffd45a';c.lineWidth=5;c.beginPath();c.roundRect(x-4,y-4,w+8,h+8,14);c.stroke()}
  fit(t,x+w/2,y+h/2+s*.35,s,w-10,o.fg,'center',o.font)}
function menuDraw(){const end=mode=='end',R=rows(),fo=(r,i)=>row==r&&Math.min(col,R[r].length-1)==i,DK='#3d2413',CR='#fff4dd';
  text($('mt').textContent,20,58,50,DK,'left','Titan');
  wrap($('mp').textContent,16,VW-40).slice(0,2).forEach((t,i)=>text(t,20,82+i*19,16,DK));
  const B=[['go',$('go').textContent,150],['mu',music?'Music on':'Music off',120],['bs',muted?'Sound off':'Sound on',120],['x','Quit',80]];let x=20;
  B.forEach(([id,t,w],i)=>{button(x,112,w,44,t,i?17:22,{bg:i?CR:HOT,fg:i?DK:'#fff',f:fo(0,i),font:i?'Nunito':'Titan'});x+=w+10});
  ['Easy','Medium','Hard'].forEach((t,i)=>button(20+i*120,168,112,38,t,17,{bg:i==hard?DK:CR,fg:i==hard?CR:DK,f:fo(1,i)}));
  text($('dn').textContent,20,225,16,DK);
  text(`L1   Levels ${page*10+1} to ${page*10+10}   R1`,186,252,17,DK,'center');
  for(let i=0;i<10;i++){const n=page*10+i,bs=LEVELS[n].boss;button(20+i%5*68,263+(i/5|0)*52,60,44,n+1,20,{bg:bs?HOT:n==lvl?'#8a5a34':DK,fg:'#fff4dd',f:fo(2+(i/5|0),i%5),font:'Titan'})}
  box(20,370,332,26,'#fff4ddd9',9);text(`Odd visitors found: ${found.length} of ${LEVELS.length}`,30,388,15,DK);
  fit('A or B  jump     X or Y  throw eggs at a boss     START  menu',20,438,15,480,CR);fit('SELECT  restart     right stick, then R1  tap an odd visitor',20,460,15,480,CR)}
function hudDraw(){const L1=24,dark=PALE,d=$('dc').textContent,dw=wide(d,16);
  text(d,VW-14,L1,16,PALE,'right');fit($('ln').textContent,14,L1+2,23,VW-dw-44,PALE,'left','Titan');fit($('lh').textContent,14,50,16,VW-28,'#fff4ddd0');
  if(!$('tip').hidden)wrap('Hint: '+HINTS[lvl],16,VW-28).forEach((t,i)=>text(t,14,430+i*19,16,'#ffd45a'));
  else if(S.b&&S.b.on&&S.b.hp>0)text('X or Y  throw egg        A or B  jump',VW/2,460,16,'#fff4ddb0','center');
  else if(!lvl)fit('A or B  jump, hold for higher      SELECT  restart      START  menu',VW/2,460,16,VW-28,'#fff4ddb0','center');
  const t=$('say').textContent;if(t){const s=$('say').style,y=parseFloat(s.top)/K+22;c.save();const w=wide(t,25,'Titan'),z=Math.min(25,25*(VW-30)/w);if(s.textShadow)for(const[a,b]of[[-2,0],[2,0],[0,-2],[0,3]])text(t,VW/2+a,y+b,z,INK,'center','Titan');text(t,VW/2,y,z,s.color,'center','Titan');c.restore()}
  if(hand){const[x,y]=hand,g=clock%30<15?1:0;c.strokeStyle=INK;c.lineWidth=7;c.beginPath();c.arc(x,y,13+g,0,7);c.stroke();c.strokeStyle='#ffd45a';c.lineWidth=3;c.beginPath();c.arc(x,y,13+g,0,7);c.stroke();disc(x,y,2.5,'#ffd45a')}}
globalThis.nativeFrame=(t,b,lx,ly,rx,ry)=>{now=t;
  if(lx<-.45)b|=LEFT;if(lx>.45)b|=RIGHT;if(ly<-.55)b|=UP;if(ly>.55)b|=DOWN;
  let hit=b&~was;
  if(mode!='play'){if(b&(UP|DOWN|LEFT|RIGHT)){if(++rep>22&&rep%6==0)hit|=b&15}else rep=0}
  if(b&START&&b&SELECT){save();NATIVE.quit()}
  if(mode=='play'){
    const eggs=b&(BX|BY),jump=b&(BA|BB);
    key.l=b&LEFT?1:0;key.r=b&RIGHT?1:0;key.j=jump?1:0;key.e=eggs?1:0;if(hit&(LEFT|RIGHT|BA|BB|BX|BY))key.fresh=1;
    if(hit&START&&!(b&SELECT)){save();menu();row=0;col=0}
    else if(was&SELECT&&!(b&SELECT)&&!selUsed)start(lvl,1);
    if(Math.hypot(rx,ry)>.25){if(!hand)hand=[VW/2,240];hand[0]=Math.max(8,Math.min(VW-8,hand[0]+rx*7));hand[1]=Math.max(66,Math.min(430,hand[1]+ry*7));handT=240}
    if(hand){if(hit&(R1|R2|L1|L2)){on.pointerdown({clientX:hand[0]*K,clientY:hand[1]*K});handT=240}if(!--handT)hand=null}
  }else menuKeys(hit);
  selUsed=b&SELECT?selUsed||b&START:0;was=b;
  runTimers();c.clear(pal()[3]);c.save();const f=raf;f(now);c.restore();
  c.save();c.setTransform(K,0,0,K,0,0);c.globalAlpha=1;mode=='play'?hudDraw():menuDraw();c.restore()};
globalThis.hintLines=i=>wrap('Hint: '+HINTS[i],16,VW-28).length;
