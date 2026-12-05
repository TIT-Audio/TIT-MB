// Compara la envolvente (ataque / release) de TIT MB con las medidas del multibanda de referencia.
#include "../Source/TitMbCore.h"
#include <cstdio>
using namespace titmb;
int main(){ const double fs=48000;
  const double pct[3]={0,50,100};
  // medidas de referencia (ganancia dB) en 1.5 s + t (ataque) y 3.0 s + t (release)
  const int attT[]={1,3,6,10,20,40,80,160,300,500,800}; const int relT[]={1,5,10,20,50,100,200,300,500,800,1200,1600,2000,2400};
  const double attRef[3][11]={{-15.45,-15.04,-15.0,-15,-15,-15,-15,-15,-15,-15,-15},{-1.67,-3.21,-5.18,-7.31,-10.82,-13.77,-14.89,-15,-15,-15,-15},{-0.11,-0.23,-0.39,-0.62,-1.16,-2.18,-4.0,-6.91,-10.27,-12.81,-14.31}};
  const double relRef[3][14]={{-15.0,-14.73,-14.07,-12.84,-9.75,-6.17,-2.47,-0.99,-0.16,-0.01,0,0,0,0},{-15.0,-14.99,-14.98,-14.91,-14.44,-13.14,-9.85,-6.82,-2.9,-0.71,-0.1,-0.01,0,0},{-14.95,-14.95,-14.95,-14.95,-14.94,-14.91,-14.77,-14.57,-14.0,-12.91,-11.29,-9.68,-8.21,-6.92}};
  for(int k=0;k<3;++k){
    Engine e; e.prepare(fs); Params p; p.nBands=1; BandParams& b=p.band[0]; b.dyn.type=CompDown; b.dyn.thr=-30; b.dyn.ratio=4; b.dyn.knee=0; b.dyn.rangeDb=30; b.dyn.attackPct=pct[k]; b.dyn.releasePct=pct[k]; b.lookaheadMs=1;
    const int N=(int)(10*fs); std::vector<float> L(N),R(N); std::vector<double> inl(N);
    for(int i=0;i<N;++i){ double t=i/fs; double db=(t<1.5||(t>=3.0&&t<5.5)||t>=7.0)?-40.0:-10.0; inl[i]=db; L[i]=R[i]=(float)(std::pow(10,db/20)*std::sin(2*kPi*1000*i/fs)); }
    e.process(L.data(),R.data(),nullptr,nullptr,N,p); const int lat=e.latencySamples(p);
    // ganancia = (RMS 1 ms de la salida, alineada quitando la latencia) / entrada
    auto gainAt=[&](double t){ int c=(int)(t*fs)+lat; double s=0; for(int i=-24;i<24;++i){ double v=L[c+i]; s+=v*v; } double out=10*std::log10(s/48*2+1e-20); return out-(( (t<1.5||(t>=3.0&&t<5.5)||t>=7.0)?-40.0:-10.0)); };
    double eAtt=0,eRel=0; printf("== ataque/release %g %%\n",pct[k]);
    for(int m=0;m<11;++m){ double g=gainAt(1.5+attT[m]/1000.0); eAtt=std::max(eAtt,std::fabs(g-attRef[k][m])); }
    for(int m=0;m<14;++m){ double g=gainAt(3.0+relT[m]/1000.0); eRel=std::max(eRel,std::fabs(g-relRef[k][m])); if(k==1) printf("  rel %4d ms  mio %7.2f  ref %7.2f\n",relT[m],g,relRef[k][m]); }
    printf("  error max ataque %.2f dB, release %.2f dB\n",eAtt,eRel);
  }
}
