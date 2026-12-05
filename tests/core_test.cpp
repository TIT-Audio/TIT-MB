#include "../Source/TitMbCore.h"
#include <cstdio>
#include <vector>
using namespace titmb;
static int fails=0;
static void chk(const char*n,double v,double e,double tol){ bool ok=std::fabs(v-e)<=tol; printf("%-62s %9.3f  esperado %9.3f +-%.2f  %s\n",n,v,e,tol,ok?"OK":"FALLA"); if(!ok) ++fails; }
static double rmsDb(const std::vector<float>&x,size_t a,size_t b){ double s=0; for(size_t i=a;i<b;++i) s+=x[i]*x[i]; return 10*std::log10(s/(b-a)+1e-20); }
int main(){ const double fs=48000;
  // 1) suma de bandas plana (sin dinamica): barrido de tonos, 6 bandas, cada pendiente
  for(int slope=0;slope<4;++slope){ double worst=0;
    for(double f: {50.,100.,150.,300.,700.,1000.,2000.,3500.,6000.,9000.,12000.,15000.}){ Engine e; e.prepare(fs); Params p; p.nBands=6; p.slope=slope;
      for(int k=0;k<6;++k){ p.band[k].dyn.type=CompDown; p.band[k].dyn.thr=20; /* nunca actua */ }
      const int N=48000; std::vector<float> L(N),R(N); for(int i=0;i<N;++i) L[i]=R[i]=(float)(0.1*std::sin(2*kPi*f*i/fs));
      e.process(L.data(),R.data(),nullptr,nullptr,N,p);
      double in=10*std::log10(0.1*0.1/2); worst=std::max(worst,std::fabs(rmsDb(L,24000,N)-in)); }
    char n[80]; snprintf(n,80,"suma plana 6 bandas pendiente %d: error max (dB)",slope); chk(n,worst,0.0,0.05); }
  // 1b) suma plana con 13 segmentos (6 bandas + huecos), pendiente 0 y 3
  for(int slope: {0,3}){ double worst=0;
    for(double f: {40.,90.,170.,330.,600.,1000.,1700.,3000.,5000.,8000.,11000.,16000.}){ Engine e; e.prepare(fs); Params p; p.nBands=13; p.slope=slope;
      const double xs[12]={60,120,200,350,600,900,1400,2200,3500,6000,10000,14000}; for(int k=0;k<12;++k) p.xover[k]=xs[k];
      for(int k=0;k<13;++k){ p.band[k].dyn.thr=20; p.band[k].bypass=(k%2==0); }
      const int N=96000; std::vector<float> L(N),R(N); for(int i=0;i<N;++i) L[i]=R[i]=(float)(0.1*std::sin(2*kPi*f*i/fs));
      e.process(L.data(),R.data(),nullptr,nullptr,N,p);
      double in=10*std::log10(0.1*0.1/2); worst=std::max(worst,std::fabs(rmsDb(L,48000,N)-in)); }
    char n[80]; snprintf(n,80,"suma plana 13 segmentos pendiente %d: error max (dB)",slope); chk(n,worst,0.0,0.05); }
  // 2) curva estatica (valores medidos en el multibanda de referencia: umbral -30, rodilla dura salvo indicacion)
  { DynParams d; d.type=CompDown; d.thr=-30; d.ratio=4; d.knee=0; d.rangeDb=30; chk("comp abajo 4:1: entrada 0 dB -> -22.5 (medido -22.500)",staticGain(d,0),-22.5,1e-6);
    d.knee=24; chk("comp abajo, rodilla 24 dB, en el umbral (medido -2.251)",staticGain(d,-30),-2.25,1e-6);
    d.knee=0; d.type=ExpDown; chk("exp abajo 4:1: 3 dB bajo umbral (medido -7.487)",staticGain(d,-33),-7.5,1e-6);
    d.ratio=2; chk("exp abajo 2:1: 3 dB bajo umbral (medido -2.497)",staticGain(d,-33),-2.5,1e-6);
    d.ratio=8; chk("exp abajo 8:1: 3 dB bajo umbral (medido -17.434)",staticGain(d,-33),-17.5,0.2);
    d.ratio=4; d.type=CompUp; chk("comp arriba 4:1: 3 dB bajo umbral (medido +7.495)",staticGain(d,-33),7.5,1e-6);
    d.type=ExpUp; chk("exp arriba 4:1: 3 dB sobre umbral (medido +2.253)",staticGain(d,-27),2.25,1e-6);
    d.type=CompDown; d.thr=-20; d.ratio=100; d.rangeDb=6; chk("rango limita la reduccion a 6 dB",staticGain(d,0),-6.0,1e-6); }
  // 3) compresion real: tono de 1 kHz por la banda, nivel estable
  { Engine e; e.prepare(fs); Params p; p.nBands=3; p.xover[0]=300; p.xover[1]=3000; p.slope=1; for(int k=0;k<3;++k) p.band[k].dyn.thr=20;
    p.band[1].dyn.type=CompDown; p.band[1].dyn.thr=-30; p.band[1].dyn.ratio=4; p.band[1].dyn.knee=0; p.band[1].dyn.attackPct=0; p.band[1].dyn.releasePct=0; p.band[1].dyn.rangeDb=30;
    const int N=96000; std::vector<float> L(N),R(N); const double A=std::pow(10,-18.0/20)*std::sqrt(2.0); for(int i=0;i<N;++i) L[i]=R[i]=(float)(A*std::sin(2*kPi*1000*i/fs));
    e.process(L.data(),R.data(),nullptr,nullptr,N,p); double outLev=rmsDb(L,48000,N);
    // seno de -18 dB rms = -15 dB de pico; umbral -30: 15 dB sobre umbral -> reduce 11.25 dB -> sale -29.25 dB rms
    chk("compresion 1 kHz (-15 dB pico, thr -30, 4:1): nivel de salida",outLev,-29.25,0.4); }
  // 4) latencia por lookahead y alineacion seco/humedo
  { Engine e; e.prepare(fs); Params p; p.nBands=2; for(int k=0;k<2;++k) p.band[k].dyn.thr=20; p.band[0].lookaheadMs=5; chk("latencia (muestras) 5 ms",e.latencySamples(p),240,1); }
  printf(fails?"HAY FALLOS\\n":"todo OK\\n"); return fails?1:0; }
