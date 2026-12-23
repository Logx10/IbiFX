// Same painter in the embedded display, the magnified view and the React panel.
function displayName(d){
 return {eq:'Resposta em frequência',pitch:'Espectro de saída',echo:'Resposta ao impulso',reverb:'Cauda do reverb',chorus:'Nível por canal',tape:'Forma de onda',limit:'Redução de ganho'}[d.type]
}
function explanation(d){
 if(!d.on)return 'Bypass · sinal direto';
 switch(d.type){
  case 'eq':return d.id===13?'Circuito + Level':'Filtro passa-altas';
  case 'pitch':return 'Seno de 220 Hz';
  case 'echo':return d.first>0?'Primeiro eco em '+(d.first*1000).toLocaleString('pt-BR',{maximumFractionDigits:2})+' ms':'Som direto';
  case 'reverb':return 'Picos após um impulso';
  case 'chorus':return 'Seno de 300 Hz · RMS em 10 ms';
  case 'tape':return 'Seno de 1 kHz · saída e entrada';
  case 'limit':return 'Nível de entrada × redução';
 }
}
function chartPoint(d,x){
 let q=Math.min(1,Math.max(0,x)),pos=q*(d.series[0].length-1),i=Math.floor(pos),j=Math.ceil(pos);
 const hz=d.log?d.lo*(d.hi/d.lo)**q:d.lo+(d.hi-d.lo)*q;
 const val=d.series.map(s=>['echo','reverb'].includes(d.type)?s[Math.round(pos)]:s[i]+(s[j]-s[i])*(pos-i));
 return {hz,val}
}
function plotText(d,x){
 const {hz,val}=chartPoint(d,x),fmt=(n,digits)=>n.toLocaleString('pt-BR',{maximumFractionDigits:digits});
 const unit=d.axis==='s'?fmt(hz*1000,1)+' ms':fmt(hz,d.axis==='Hz'?(hz<100?1:0):2)+' '+d.axis;
 const amp=n=>n<=-190?'−∞':(n>.049?'+':'')+fmt(n,d.unit?2:3);
 return unit+'  ·  '+(d.stereo?'L '+amp(val[0])+'  R '+amp(val[1]):amp(val[0]))+(d.unit?' '+d.unit:'');
}
function scopeDraw(canvas,d,opt={}){
 if(!canvas||!d)return;
 const mini=!!opt.mini,ctx=canvas.getContext('2d'),h=mini?222:Math.max(80,canvas.clientHeight),w=mini?Math.round(h*opt.aspect):Math.max(130,canvas.clientWidth);
 const ratio=mini?1:Math.min(2.4,Math.max(1.5,window.devicePixelRatio||1));
 if(canvas.width!==Math.round(w*ratio)||canvas.height!==Math.round(h*ratio)){canvas.width=Math.round(w*ratio);canvas.height=Math.round(h*ratio)}
 const c=ctx,small=w<465&&!mini,top=mini?13:11,left=mini?14:small?34:49,right=w-(mini?14:small?15:26),bottom=h-(mini?36:23);
 const width=right-left,height=bottom-top;
 const swatch=['#efb778','#ffaa72','#ffb052','#86d9ff','#a1f9c7','#ac9afe','#feb963','#9ecfff','#6de1e4','#70eee3','#f4bb7c','#ff8d70','#69e4d8','#ffd081'];
 let main=d.on?swatch[d.id]:'#a3adac',other=d.type==='tape'?'#879bab':'#f5b67e',min=d.min,max=d.max;
 const clip=(v,lo,hi)=>Math.min(hi,Math.max(lo,v));
 if(d.id===13){
  const floor=Math.min(...d.series[0]),peak=Math.max(...d.series[0]);
  min=floor<=-170?-36:Math.max(-60,Math.min(-9,6*Math.floor((floor-1)/6)));
  max=Math.min(18,Math.max(9,6*Math.ceil((peak+1)/6)));
 }
 if(d.id===12)min=Math.max(-54,Math.min(-18,6*Math.floor((Math.min(...d.series[0])-1)/6)));
 const X=q=>left+q*width,H=n=>X(d.log?Math.log(n/d.lo)/Math.log(d.hi/d.lo):(n-d.lo)/(d.hi-d.lo)),Y=n=>bottom-height*(clip(n,min,max)-min)/(max-min);
 c.setTransform(ratio,0,0,ratio,0,0);c.lineCap='round';c.lineJoin='round';
 const background=c.createLinearGradient(0,0,0,h);background.addColorStop(0,mini?'#192324':'#161f21');background.addColorStop(1,mini?'#101719':'#101618');
 c.fillStyle=background;c.fillRect(0,0,w,h);
 function label(str,x,y,color='#9caeae',align='center',size=mini?22:small?10:11){
  c.font=(mini?'bold ':'')+size+'px ui-monospace, Menlo, monospace';c.textAlign=align;c.textBaseline='middle';c.fillStyle=color;c.fillText(str,x,y)
 }
 function line(x,y,u,v,col,t=1){c.beginPath();c.strokeStyle=col;c.lineWidth=t;c.moveTo(x,y);c.lineTo(u,v);c.stroke()}
 if(mini&&d.type==='tape'&&opt.meter&&d.on){
  const db=opt.meter.rms,center=w/2,y=h*1.22,rad=h*.99;
  c.fillStyle='#e7d4aa';c.fillRect(0,0,w,h);
  const p=(u,f)=>[center+Math.sin(u)*rad*f,y-Math.cos(u)*rad*f];
  for(let i=0;i<=50;i++){
   const a=(i/50-.5)*2.01;
   line(...p(a,1),...p(a,i%10?.94:.87),i>37?'#a53321':'#33251c',i%10?2:4)
  }
  label('RMS    '+(db<=-65?'−∞':db.toFixed(1))+' dBFS',w*.5,h*.85,'#433124','center',20);
  const a=(clip((db+60)/60,0,1)-.5)*2.01;line(center,y,...p(a,1.06),'#a63016',5);return;
 }
 if(mini&&d.type==='limit'&&opt.meter&&d.on){
  const gr=opt.meter.gr;for(let i=0;i<32;i++){
   c.fillStyle=(i+.5)*.5<=gr?(i<12?'#9be69d':i<20?'#ffc062':'#fa624f'):'#2c393d';
   c.fillRect(19+i*(w-34)/32,43,(w-34)/32-5,100);
  }label('GR  '+gr.toFixed(1)+' dB',w*.5,180,main,'center',32);return
 }
 let xticks=d.log?(d.type==='pitch'?[55,110,220,440,880,1760]:[20,50,100,200,500,1000,2000,5000,10000,20000]):[];
 if(!xticks.length)xticks=Array.from({length:small?5:7},(_,j)=>d.lo+(d.hi-d.lo)*j/(small?4:6));
 if(d.type==='chorus')xticks=[0,1,2,3,4];
 if(d.type==='tape')xticks=[0,.5,1,1.5,2];
 if(d.type==='limit')xticks=[-24,-18,-12,-6,0,6,12];
 if(d.type==='echo'&&d.hi<1)xticks=[0,.2,.4,.6,.8];
 if(d.type==='echo'&&d.hi>=1)xticks=d.hi===2?[0,.5,1,1.5,2]:d.hi===4?[0,1,2,3,4]:d.hi===7?[0,1,2,3,4,5,6,7]:[0,2,4,6,8,10];
 if(small&&d.type==='eq')xticks=[20,100,500,2000,10000,20000];
 for(let tick of xticks){
  if(tick>d.hi||tick<d.lo)continue;
  const x=H(tick);
  line(x,top,x,bottom,mini?'#324244':'#283538',mini?2:1);
  if(!mini){
   let name=d.log&&tick>=1000?(tick/1000)+'k':String(+tick.toFixed(2)).replace('.',',');
   if(tick===xticks.at(-1)&&!small)name+=' '+d.axis;
   label(name,Math.min(x,w-(d.axis==='dBFS'?29:22)),bottom+13)
  }
 }
 const step=(max-min)/Math.max(2,Math.min(7,Math.floor(height/22)));
 let spacing=[.5,1,2,3,6,9,12,18,24,36,48].find(n=>n>=step)||48;
 if(d.id===13&&height>=95&&max-min<=30)spacing=6;
 if(d.type==='tape')spacing=height>90?1:2;
 if(d.id===5){
  const mid=(top+bottom)*.5,step=height<105?60:30;
  for(let value=-60;value<=0;value+=step){
   for(const sign of value===-60?[1]:[-1,1]){
    const y=mid+sign*height*(value+60)/120;
    line(left,y,right,y,'#324144',mini?2:1);
    if(!mini)label(String(value),left-9,y,'#9aa9ad','right')
   }
  }
 }else for(let i=Math.ceil(min/spacing);i<=Math.floor(max/spacing);i++){
  let n=i*spacing,y=Y(n);line(left,y,right,y,n===0?'#6e7471':'#2c383b',mini?2:1);
  if(!mini)label((n>0?'+':'')+n,left-9,y,'#9aa9ad','right')
 }
 if(mini&&d.id===13){
  for(let [f,l] of [[85,'B'],[750,'M'],[6000,'T']])label(l,H(f),h-15,'#e8dcb9','center',24);
 }else if(mini){
  let caption=d.stereo?'L     /     R':d.type==='echo'?(d.first>0?Math.round(d.first*1000)+' ms':'DRY'):d.type==='limit'?'GR    /    dB':d.type==='tape'?'IN    /    OUT':d.id===12?Math.round(d.p[0])+' Hz':'0 – 3 s';
  label(caption,w/2,h-15,'#e4e3d2','center',21)
 }
 if(!mini&&opt.spectrum&&d.log&&opt.spectrum.length){
  const buf=opt.spectrum;
  for(let i=0;i<100;i++){
   const a=chartPoint(d,i/100).hz,b=chartPoint(d,(i+1)/100).hz;
   let pk=-110;
   for(let j=Math.round(a*2*buf.length/d.rate);j<=Math.round(b*2*buf.length/d.rate);j++)pk=Math.max(pk,buf[j]??-120);
   const sh=clip((pk+90)/90,0,1)*height;
   c.fillStyle='#3c888866';c.fillRect(X(i/100),bottom-sh,Math.max(1,width/100-1.5),sh)
  }
 }
 for(let j=d.series.length-1;j>=0;j--){
  const series=d.series[j],col=j?other:main,len=series.length-1,mid=d.id===5?(top+bottom)/2:bottom;
  const path=new Path2D(),bars=d.type==='echo'||d.type==='reverb';
  for(let k=0;k<=len;k++){
   const x=X(k/len),val=series[k],y=Y(val);
   if(bars){
    if(val<=min)continue;
    const pos=d.id===5?mid+(j?1:-1)*(bottom-y)*.5:y;
    path.moveTo(x,mid);path.lineTo(x,pos)
   }else if(k===0)path.moveTo(x,y);else path.lineTo(x,y)
  }
  if(d.id===5){
   line(left,mid,right,mid,'#5c726f',mini?2:1);
   if(!mini)label(j?'R':'L',left+12,j?bottom-9:top+9,col)
  }
  c.save();c.strokeStyle=col;c.globalAlpha=d.type==='reverb'?.82:1;
  if(!bars&&d.type!=='tape'&&!j){
   const fill=new Path2D(path);fill.lineTo(right,bottom);fill.lineTo(left,bottom);fill.closePath();
   const gradient=c.createLinearGradient(0,top,0,bottom);gradient.addColorStop(0,col+'3f');gradient.addColorStop(1,col+'04');c.fillStyle=gradient;c.fill(fill)
  }
  c.lineWidth=mini?(d.type==='echo'?10:bars?1.4:6):d.type==='echo'?3.4:bars?1.35:j?1.7:2.4;
  if(!bars||d.type==='echo'){c.shadowBlur=mini?12:5;c.shadowColor=col+'80'}
  c.stroke(path);c.restore();
 }
 if(opt.cursor!=null&&!mini){
  const x=X(opt.cursor),q=chartPoint(d,opt.cursor);
  line(x,top,x,bottom,'#e4e6dc90');
  if(!['echo','reverb'].includes(d.type))q.val.forEach((n,i)=>{c.beginPath();c.fillStyle=i?other:main;c.arc(x,Y(n),4,0,Math.PI*2);c.fill()});
 }
 if(!d.on&&mini){c.fillStyle='#111619b0';c.fillRect(0,0,w,h);label('BYPASS',w*.5,h*.5,'#b5b8b2','center',28)}
 if(d.type==='limit'&&opt.meter&&!mini&&d.on){
  const x=H(clip(opt.meter.peak,d.lo,d.hi));line(x,top,x,bottom,'#e5efc9',1.5)
 }
}

export {displayName,explanation,plotText,scopeDraw};
