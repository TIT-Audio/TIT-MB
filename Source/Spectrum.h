#pragma once
#include <vector>
#include <complex>
#include <cmath>
#include <algorithm>
// Analizador de espectro por bandas de 1/6 de octava (calibrado: un seno de amplitud A marca A). Copia del de TIT METER.
namespace titmb {
constexpr double kPiS = 3.14159265358979323846;
class Spectrum {
public:
    static constexpr int kFft=16384;
    void prepare(double sr,double fmin=5.0,double fmax=30000.0,double bandsPerOct=6.0){
        fs=sr; fmaxEff=std::min(fmax,0.5*sr*0.999); int nb=(int)std::ceil(std::log2(fmaxEff/fmin)*bandsPerOct);
        edges.resize(nb+1); for(int i=0;i<=nb;++i) edges[i]=fmin*std::pow(2.0,(double)i/bandsPerOct); edges.back()=std::min(edges.back(),fmaxEff);
        win.resize(kFft); double ws=0; for(int i=0;i<kFft;++i){ win[i]=0.5-0.5*std::cos(2*kPiS*i/kFft); ws+=win[i]; } norm=2.0/ws;
        buf.assign(kFft,0.f); pos=0; bars.assign(nb,-120.f); smooth.assign(nb,-120.f); }
    void push(float x){ buf[pos]=x; pos=(pos+1)%kFft; }
    int numBars() const { return (int)bars.size(); }
    // calcula las barras (dBFS de pico de sinusoide equivalente) con caida suave
    // Calcula la amplitud lineal por barra (calibrada: un seno de amplitud A marca A).
    // Barra = max( potencia sumada en la banda / ENBW de Hann , pico local de 3 bins ) -> ruido = potencia de banda, tonos exactos.
    void computeAmp(){
        std::vector<std::complex<double>> a(kFft); for(int i=0;i<kFft;++i) a[i]={buf[(pos+i)%kFft]*win[i],0.0}; fft(a);
        std::vector<double> p(kFft/2+1); for(int k=0;k<=kFft/2;++k){ double m=std::abs(a[k])*norm; p[k]=m*m; }
        amp.assign(bars.size(),0.0);
        for(size_t b=0;b<bars.size();++b){
            int k0=(int)std::ceil(edges[b]*kFft/fs), k1=(int)std::ceil(edges[b+1]*kFft/fs)-1; if(k0<1) k0=1;
            double sum=0, pk3=0; 
            if(k1<k0){ int kn=std::max(1,(int)std::lround(0.5*(edges[b]+edges[b+1])*kFft/fs)); k0=k1=kn; }
            for(int k=k0;k<=k1&&k<kFft/2;++k){ sum+=p[k]; double t=(p[k-1]+p[k]+p[k+1])/1.5; if(t>pk3) pk3=t; }
            // ruido (energia repartida en muchos bins) sube unos 6 dB sobre la potencia (lectura instantanea) como el medidor de referencia; tonos (energia concentrada) quedan exactos
            double ps=sum/1.5, conc=ps>1e-30?std::min(1.0,pk3/ps):1.0; double g=1.0+1.07*(1.0-conc);
            amp[b]=std::max(std::sqrt(ps)*g, std::sqrt(pk3)); }
    }
    void setFromAmps(const std::vector<double>& m,float fallDb=1.5f){
        for(size_t b=0;b<bars.size()&&b<m.size();++b){ float db=m[b]>1e-9?(float)(20.0*std::log10(m[b])):-120.f; bars[b]=db; smooth[b]=std::max(db,smooth[b]-fallDb); } }
    void compute(float fallDb=1.5f){ computeAmp(); setFromAmps(amp,fallDb); }
    std::vector<double> amp;
    std::vector<float> bars, smooth; std::vector<double> edges;
private:
    static void fft(std::vector<std::complex<double>>& a){ int n=(int)a.size(); for(int i=1,j=0;i<n;++i){ int bit=n>>1; for(;j&bit;bit>>=1) j^=bit; j^=bit; if(i<j) std::swap(a[i],a[j]); }
        for(int len=2;len<=n;len<<=1){ double ang=-2*kPiS/len; std::complex<double> wl(std::cos(ang),std::sin(ang)); for(int i=0;i<n;i+=len){ std::complex<double> w(1); for(int j=0;j<len/2;++j){ auto u=a[i+j], v=a[i+j+len/2]*w; a[i+j]=u+v; a[i+j+len/2]=u-v; w*=wl; } } } }
    double fs=48000, fmaxEff=30000, norm=1; std::vector<double> win; std::vector<float> buf; int pos=0;
};

// Correlacion de fase, pan y RMS (ventana ~300 ms)

}
