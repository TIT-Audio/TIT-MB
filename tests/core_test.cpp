#include "../Source/TitMbCore.h"
#include "../Source/LinearBands.h"
#include <cstdio>
#include <vector>
using namespace titmb;
static int fails=0;
static void chk(const char*n,double v,double e,double tol){ bool ok=std::fabs(v-e)<=tol; printf("%-62s %9.3f  esperado %9.3f +-%.2f  %s\n",n,v,e,tol,ok?"OK":"FALLA"); if(!ok) ++fails; }
static double rmsDb(const std::vector<float>&x,size_t a,size_t b){ double s=0; for(size_t i=a;i<b;++i) s+=x[i]*x[i]; return 10*std::log10(s/(b-a)+1e-20); }
int main(){ const double fs=48000;
  // 1) suma de bandas plana (sin dinamica): barrido de tonos, 6 bandas, cada pendiente
  for(int slope=0;slope<4;++slope){ double worst=0;
    for(double f: {50.,100.,150.,300.,700.,1000.,2000.,3500.,6000.,9000.,12000.,15000.}){ Engine e; e.prepare(fs); Params p; p.nBands=6; p.slope=24+24*slope; for(int q=0;q<12;++q) p.xslope[q]=p.slope;
      for(int k=0;k<6;++k){ p.band[k].dyn.type=CompDown; p.band[k].dyn.thr=20; /* nunca actua */ }
      const int N=48000; std::vector<float> L(N),R(N); for(int i=0;i<N;++i) L[i]=R[i]=(float)(0.1*std::sin(2*kPi*f*i/fs));
      e.process(L.data(),R.data(),nullptr,nullptr,N,p);
      double in=10*std::log10(0.1*0.1/2); worst=std::max(worst,std::fabs(rmsDb(L,24000,N)-in)); }
    char n[80]; snprintf(n,80,"suma plana 6 bandas pendiente %d: error max (dB)",slope); chk(n,worst,0.0,0.05); }
  // 1b) suma plana con 13 segmentos (6 bandas + huecos), pendiente 0 y 3
  for(int slope: {0,3}){ double worst=0;
    for(double f: {40.,90.,170.,330.,600.,1000.,1700.,3000.,5000.,8000.,11000.,16000.}){ Engine e; e.prepare(fs); Params p; p.nBands=13; p.slope=24+24*slope; for(int q=0;q<12;++q) p.xslope[q]=p.slope;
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
    d.type=CompDown; d.thr=-20; d.ratio=100; d.rangeDb=6; chk("rango 6 dB: reduccion suave hacia el rango (medido con musica; 20 dB -> -5.43)",staticGain(d,0),-5.427,0.005); }
  // 3) compresion real: tono de 1 kHz por la banda, nivel estable
  { Engine e; e.prepare(fs); Params p; p.nBands=3; p.xover[0]=300; p.xover[1]=3000; p.slope=1; for(int q=0;q<12;++q) p.xslope[q]=48; for(int k=0;k<3;++k) p.band[k].dyn.thr=20;
    p.band[1].dyn.type=CompDown; p.band[1].dyn.thr=-30; p.band[1].dyn.ratio=4; p.band[1].dyn.knee=0; p.band[1].dyn.attackPct=0; p.band[1].dyn.releasePct=0; p.band[1].dyn.rangeDb=30;
    const int N=96000; std::vector<float> L(N),R(N); const double A=std::pow(10,-18.0/20)*std::sqrt(2.0); for(int i=0;i<N;++i) L[i]=R[i]=(float)(A*std::sin(2*kPi*1000*i/fs));
    e.process(L.data(),R.data(),nullptr,nullptr,N,p); double outLev=rmsDb(L,48000,N);
    // seno de -18 dB rms = -15 dB de pico; umbral -30: 15 dB sobre umbral -> reduce 11.25 dB -> sale -29.25 dB rms
    chk("compresion 1 kHz (-15 dB pico, thr -30, 4:1): nivel de salida",outLev,-29.25,0.4); }
  // 4) latencia por lookahead y alineacion seco/humedo
  { Engine e; e.prepare(fs); Params p; p.nBands=2; for(int k=0;k<2;++k) p.band[k].dyn.thr=20; p.band[0].lookaheadMs=5; chk("latencia (muestras) 5 ms",e.latencySamples(p),240,1); }
  // 5) bandas de fase lineal: la suma de las respuestas es un impulso en N/2 y cada banda tiene la magnitud esperada
  { const int N=4096; const double xo[2]={300,3000}; const double sl2[2]={48,48}; auto irs=designLinearBands(fs,3,xo,sl2,N);
    double worst=0; for(int n=0;n<N;++n){ double sum=0; for(int b=0;b<3;++b) sum+=irs[b][n]; double ex=(n==N/2)?1.0:0.0; worst=std::max(worst,std::fabs(sum-ex)); }
    chk("fase lineal: suma de bandas = impulso (error max)",worst,0.0,1e-4);
    // magnitud de la banda central a 1 kHz (plana) y a 300 Hz (-6 dB)
    auto mag=[&](int b,double f){ std::complex<double> a=0; for(int n=0;n<N;++n) a+=(double)irs[b][n]*std::exp(std::complex<double>(0,-2*kPi*f*n/fs)); return 20*std::log10(std::abs(a)); };
    chk("fase lineal: banda central a 1 kHz (dB)",mag(1,1000),0.0,0.1); chk("fase lineal: banda central en el crossover 300 Hz (dB)",mag(1,300),-6.02,0.3); { double m=mag(0,3000); chk("fase lineal: banda baja a 3 kHz (< -30 dB => 1 si cumple)",m<-30.0?1.0:0.0,1.0,1e-9); } }
  // 6) fase dinamica: con ganancia 1 (bandas sin accion) la salida es exactamente la entrada; con compresion el nivel baja
  { Engine e; e.prepare(fs); Params q; q.nBands=3; q.xover[0]=300; q.xover[1]=3000; q.slope=1; for(int z=0;z<12;++z) q.xslope[z]=48; q.phaseMode=2;
    for(int k=0;k<3;++k){ q.band[k].active=true; q.band[k].bypass=false; q.band[k].dyn.thr=20; q.band[k].dyn.knee=0; q.band[k].lookaheadMs=0; }   // umbral 0 dB: nunca actua
    std::vector<float> L(48000),R(48000),L0; for(int i=0;i<48000;++i){ L[i]=R[i]=0.5f*std::sin(2*kPi*1000*i/fs)+0.3f*std::sin(2*kPi*120*i/fs); } L0=L;
    e.process(L.data(),R.data(),nullptr,nullptr,48000,q);
    chk("fase dinamica sin accion: nivel igual a la entrada (dB)",rmsDb(L,24000,48000)-rmsDb(L0,24000,48000),0.0,0.05);
    chk("fase dinamica: latencia (muestras)",e.latencySamples(q),0.0,0.5); }
  // 7) audicion: con audSeg la salida es la senal de la banda elegida (el seno de 1 kHz pasa, el de 100 Hz casi no)
  { Engine e; e.prepare(fs); Params q; q.nBands=2; q.xover[0]=500; q.slope=1; for(int z=0;z<12;++z) q.xslope[z]=48; q.phaseMode=2; q.audSeg=1;
    for(int k=0;k<2;++k){ q.band[k].active=true; q.band[k].bypass=false; q.band[k].dyn.thr=20; q.band[k].lookaheadMs=0; }
    int N=48000; std::vector<float> L(N),R(N); for(int i=0;i<N;++i){ L[i]=R[i]=0.5f*std::sin(2*kPi*1000*i/fs); }
    e.process(L.data(),R.data(),nullptr,nullptr,N,q); double a=0; for(int i=24000;i<N;++i) a+=L[i]*L[i]; a=std::sqrt(a/24000)*1.41421356;
    chk("audicion banda alta, 1 kHz (pico)",a,0.5,0.02);
    std::vector<float> L2(N),R2(N); for(int i=0;i<N;++i){ L2[i]=R2[i]=0.5f*std::sin(2*kPi*100*i/fs); } Engine e2; e2.prepare(fs); e2.process(L2.data(),R2.data(),nullptr,nullptr,N,q);
    double b=0; for(int i=24000;i<N;++i) b+=L2[i]*L2[i]; b=std::sqrt(b/24000)*1.41421356; chk("audicion banda alta, 100 Hz (< 0.01 => 1 si cumple)",b<0.01?1.0:0.0,1.0,1e-9); }
  // 8) enlace estereo medido en el original: L -10 dB / R -40 dB, umbral -30, rango 30, 4:1; enlace 0 -> R intacto, 50 -> R baja ~10,6 dB, 100 -> R baja ~14,9 dB
  for(int lk : {0,50,100}){ Engine e; e.prepare(fs); Params q; q.nBands=1; q.slope=1; for(int z=0;z<12;++z) q.xslope[z]=48; q.phaseMode=2; q.band[0].active=true; q.band[0].bypass=false; q.band[0].dyn.thr=-30; q.band[0].dyn.rangeDb=30; q.band[0].stereoLink=lk; q.band[0].lookaheadMs=1;
    int N=48000*6; std::vector<float> L(N),R(N); for(int i=0;i<N;++i){ double s=std::sin(2*kPi*1000*i/fs); L[i]=0.316228*s; R[i]=0.01*s; }
    e.process(L.data(),R.data(),nullptr,nullptr,N,q); double b=0; for(int i=24000;i<N-24000;++i) b+=R[i]*R[i]; b=20*std::log10(std::sqrt(b/(N-48000))*1.41421356);
    const double ex = lk==0 ? -40.0 : (lk==50 ? -50.60 : -54.87); chk(lk==0?"enlace 0: R (dB)":(lk==50?"enlace 50: R (dB)":"enlace 100: R (dB)"),b,ex,0.6); }
  // 9) pendientes distintas por crossover: la suma sigue plana
  { double worst=0; for(double f: {50.,100.,150.,300.,700.,1000.,2000.,3500.,6000.,9000.,12000.}){ Engine e; e.prepare(fs); Params p; p.nBands=6; const double sl[5]={24,96,48,72,24}; for(int q=0;q<5;++q) p.xslope[q]=sl[q];
      p.xover[0]=100; p.xover[1]=400; p.xover[2]=1500; p.xover[3]=5000; p.xover[4]=10000; for(int k=0;k<6;++k){ p.band[k].active=true; p.band[k].bypass=true; p.band[k].lookaheadMs=0; }
      std::vector<float> L(48000),R(48000); for(int i=0;i<48000;++i) L[i]=R[i]=0.5f*std::sin(2*kPi*f*i/fs); auto L0=L; e.process(L.data(),R.data(),nullptr,nullptr,48000,p);
      double a=0,b=0; for(int i=24000;i<48000;++i){ a+=L[i]*L[i]; b+=L0[i]*L0[i]; } worst=std::max(worst,std::fabs(10*std::log10(a/b))); }
    chk("pendientes mixtas: suma plana (error max dB)",worst,0.0,0.05); }
  // 10) solo de una banda grave en fase dinamica: solo graves
  { Engine e; e.prepare(fs); Params p; p.nBands=2; p.xover[0]=300; p.slope=1; for(int q=0;q<12;++q) p.xslope[q]=48; p.phaseMode=2; for(int k=0;k<2;++k){ p.band[k].active=true; p.band[k].bypass=true; p.band[k].lookaheadMs=0; } p.band[0].solo=true;
    std::vector<float> L(96000),R; for(int i=0;i<96000;++i) L[i]=0.3f*std::sin(2*kPi*100*i/fs)+0.3f*std::sin(2*kPi*2000*i/fs); R=L; e.process(L.data(),R.data(),nullptr,nullptr,96000,p);
    double a=0,b=0; for(int i=48000;i<96000;++i){ a+=L[i]*std::sin(2*kPi*100*i/fs); b+=L[i]*std::sin(2*kPi*2000*i/fs); } a=std::fabs(a)/24000; b=std::fabs(b)/24000;
    chk("solo grave en fase dinamica: 2 kHz presente (dB bajo 100 Hz)",20*std::log10((b+1e-9)/(a+1e-9)),-80.0,60.0); }
  // 11) fase dinamica con compresion en un grave: poca distorsion y misma ganancia que fase minima cerca del crossover
  for(int mode: {0,2}){
    auto run=[&](double fr,double amp,double* thd){ Engine e; e.prepare(fs); Params p; p.nBands=2; p.xover[0]=300; p.phaseMode=mode; p.xslope[0]=48;
      for(int k=0;k<2;++k){ p.band[k].active=true; p.band[k].bypass=false; p.band[k].lookaheadMs=0; p.band[k].dyn.thr=-30; p.band[k].dyn.ratio=8; p.band[k].dyn.knee=0; p.band[k].dyn.rangeDb=30; }
      const int n=96000; std::vector<float> L(n),R; for(int i=0;i<n;++i) L[i]=(float)(amp*std::sin(2*kPi*fr*i/fs)); R=L; auto L0=L; e.process(L.data(),R.data(),nullptr,nullptr,n,p);
      double a=0,b=0,c1=0,c2=0; const int s0=48000; for(int i=s0;i<n;++i){ double w=2*kPi*fr*i/fs; a+=L[i]*std::sin(w); b+=L[i]*std::cos(w); c1+=L0[i]*std::sin(w); c2+=L0[i]*std::cos(w); }
      double fund=std::sqrt(a*a+b*b), fund0=std::sqrt(c1*c1+c2*c2); double tot=0; for(int i=s0;i<n;++i) tot+=(double)L[i]*L[i]; tot/= (n-s0); double pf=(fund/(n-s0))*(fund/(n-s0))*2; // potencia del fundamental
      if(thd) *thd=10*std::log10(std::max(1e-12,(tot-pf))/std::max(1e-12,pf)); return 20*std::log10(fund/fund0); };
    double thd=0; double g60=run(60,0.3,&thd), g250=run(250,0.3,nullptr), g1k=run(1000,0.3,nullptr);
    printf("modo %d: ganancia 60 Hz %.2f dB, 250 Hz %.2f dB, 1 kHz %.2f dB, distorsion 60 Hz %.1f dB\n",mode,g60,g250,g1k,thd);
    chk(mode==0?"minima: distorsion 60 Hz < -30 dB":"dinamica: distorsion 60 Hz < -30 dB",thd,-60.0,30.0);
  }
  printf(fails?"HAY FALLOS\\n":"todo OK\\n"); return fails?1:0; }
