const M = require('./bvmsh_model.js');
let seed=12345; const R=()=>{seed=(seed*1103515245+12345)%2147483648; return seed/2147483648;};
const rnd=(a,b)=>a+R()*(b-a);
const TZ=[5.65,15.4,30.75,60,82,226], LO=M.T_U_MIN, HI=M.T_U_MAX;
const out={};
for (let st=0;st<6;st++){
  // deterministic grid
  let maxdev=0, inPass=0, nGrid=0, minT=1e9, maxT=0;
  for (const u of [0.9,0.95,1,1.05,1.1]) for (let i=0;i<23;i++){const T=-50+i*5; const m=M.simulate(st,u,T,0);
    const d=Math.abs(m.tk-TZ[st])/TZ[st]; maxdev=Math.max(maxdev,d); minT=Math.min(minT,m.tk); maxT=Math.max(maxT,m.tk);
    const w=M.normWindow(st,u,T); nGrid++; if(m.tk>=w.lo-1e-9&&m.tk<=w.hi+1e-9)inPass++;}
  const ref=M.simulate(st,1,20,0).tk;
  const N=1000, bv=[]; let bTNK=0,bPass=0,aTNK=0;
  for(let k=0;k<N;k++){const u=rnd(0.9,1.1),T=rnd(-50,60);const m=M.simulate(st,u,T,0);
    const sp=(1+rnd(-0.01,0.01))*(1+rnd(-0.1,0.1)); const w=M.normWindow(st,u,T);
    const t=m.tk*sp; bv.push(t); if(t<LO[st])bTNK++; if(t>HI[st])aTNK++; if(t<w.lo)bPass++;}
  const mean=bv.reduce((a,b)=>a+b)/N, sd=Math.sqrt(bv.reduce((a,b)=>a+(b-mean)**2,0)/N);
  out[st]={ref,maxdev,minT,maxT,inPass,nGrid,mean,sd,sdrel:sd/mean,bTNK,aTNK,bPass,min:Math.min(...bv),max:Math.max(...bv),
    tau:M.tauNom(st), rEkv:M.rEkv(st)/1e6, gCold:M.gCold(st), gHot:M.gHot(st)};
  if(st===5) require('fs').writeFileSync('../results/bvmsh_mc_step6.json',JSON.stringify(bv));
  if(st===5||st===3||st===0) require('fs').writeFileSync('../results/bvmsh_mc_step'+(st+1)+'.json',JSON.stringify(bv));
}
console.log(JSON.stringify(out,null,1));
