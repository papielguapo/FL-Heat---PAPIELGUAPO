
#include "PluginProcessor.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <iostream>
#include <complex>
#include <stdexcept>
#include <chrono>
#include <fstream>

static void check (bool ok, const char* message)
{
    if (!ok) throw std::runtime_error (message);
    std::cout << "PASS " << message << std::endl;
}
static void param (FLHeatAudioProcessor& p, const char* id, float value)
{
    auto* v = p.getAPVTS().getParameter(id);
    v->setValueNotifyingHost(v->convertTo0to1(value));
}
static std::vector<float> render(float drive, float tone, int os, double rate=48000, float amplitude=0.5f, bool harmonix=true)
{
    flheat::HeatDSP dsp;
    dsp.prepare(rate,256);
    dsp.setHarmonix(harmonix);
    dsp.setParameters(drive,tone,false,os);
    juce::AudioBuffer<float> block(2,256);
    std::vector<float> result;
    const int total=static_cast<int>(rate)*2;
    for(int offset=0;offset<total;offset+=256)
    {
        const int count=std::min(256,total-offset);
        block.setSize(2,count,false,false,true);
        for(int i=0;i<count;++i)
            for(int ch=0;ch<2;++ch)
                block.setSample(ch,i,amplitude*static_cast<float>(std::cos(2*juce::MathConstants<double>::pi*220.0*(offset+i)/rate)));
        dsp.processBlock(block);
        for(int i=0;i<count;++i)
        {
            if(!std::isfinite(block.getSample(0,i)) || std::abs(block.getSample(0,i))>1024.0f*std::max(1.0f,amplitude))
                throw std::runtime_error("Nonfinite/unbounded DSP output");
            if(offset+i>=total-48000) result.push_back(block.getSample(0,i));
        }
    }
    return result;
}
static double harmonic(const std::vector<float>& data,int order)
{
    std::complex<double> sum{};
    for(size_t i=0;i<data.size();++i)
        sum+=static_cast<double>(data[i])*std::polar(1.0,-2*juce::MathConstants<double>::pi*220.0*order*i/48000.0);
    return 2*std::abs(sum)/data.size();
}
static void snapshot(FLHeatAudioProcessor& p,juce::AudioProcessorEditor& editor,const juce::File& dir,const juce::String& name)
{
    juce::ignoreUnused(p);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
    juce::PNGImageFormat png;
    auto stream=dir.getChildFile(name+".png").createOutputStream();
    if(stream) {stream->setPosition(0);stream->truncate();}
    check(stream!=nullptr && png.writeImageToStream(editor.createComponentSnapshot(editor.getLocalBounds()),*stream),"UI snapshot rendered");
}
static int benchmark(const char* destination)
{
    std::ofstream out(destination);
    out << "engine,oversampling,drive,seconds,audio_seconds,realtime_percent\n";
    for (bool harmonix : {false,true})
        for (int os : {0,2,3})
            for (float drive : {1.0f,8.0f})
            {
                flheat::HeatDSP dsp; dsp.prepare(48000,256);
                dsp.setHarmonix(harmonix); dsp.setParameters(drive,3,false,os);
                juce::AudioBuffer<float> original(2,256), block(2,256);
                for(int ch=0;ch<2;++ch) for(int i=0;i<256;++i)
                    original.setSample(ch,i,0.3f*std::sin(i*0.131f)+0.15f*std::cos(i*0.317f));
                for(int n=0;n<128;++n) {block.makeCopyOf(original,true);dsp.processBlock(block);}
                std::array<double,3> times{};
                constexpr int blocks=1500;
                for (auto& elapsed : times)
                {
                    const auto start=std::chrono::steady_clock::now();
                    for(int n=0;n<blocks;++n) {block.makeCopyOf(original,true);dsp.processBlock(block);}
                    elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
                }
                std::sort(times.begin(),times.end());
                const double audioSeconds=blocks*256.0/48000;
                out << (harmonix?"Harmonix":"HEAT") << ',' << (1<<os) << ',' << drive << ','
                    << times[1] << ',' << audioSeconds << ',' << 100*times[1]/audioSeconds << '\n';
            }
    const juce::File csv(destination);
    const auto refs=csv.getParentDirectory().getChildFile(csv.getFileNameWithoutExtension()+"-refs");
    refs.createDirectory();
    for (bool engine : {false,true})
        for (int os : {0,2,3})
            for (float drive : {-8.0f,-1.0f,1.0f,8.0f})
            {
                const auto data=render(drive,3,os,48000,0.5f,engine);
                const auto name=(engine?"Harmonix":"HEAT")+juce::String("_")+juce::String(os)+"_"+juce::String(drive,0)+".f32";
                auto stream=refs.getChildFile(name).createOutputStream();
                if(stream) {stream->setPosition(0);stream->truncate();}
                if(!stream || !stream->write(data.data(),data.size()*sizeof(float))) return 1;
            }
    std::cout << "BENCHMARK COMPLETE\n";
    return out.good()?0:1;
}
int main(int argc,char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if(argc>3 && juce::String(argv[2])=="--benchmark") return benchmark(argv[3]);
    try
    {
        const juce::File dir(argc>1 ? juce::String(argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
        dir.createDirectory();
        for(int os=0;os<4;++os)
        {
            for(float drive : {-10.0f,10.0f})
            {
                const auto data=render(drive,0,os);
                double wanted=0,unwanted=0;
                for(int n=2;n<=25;++n)
                {
                    const double a=harmonic(data,n);
                    const bool selected=drive>0 ? n%2==0 : n%2!=0;
                    if(selected) wanted+=a*a; else unwanted+=a*a;
                    std::cout<<"spectrum os="<<os<<" drive="<<drive<<" H"<<n<<"="<<20*std::log10(std::max(a,1e-15))<<" dBFS\n";
                }
                check(wanted>1e-8,"Harmonix creates selected harmonic family");
                check(unwanted < wanted*1e-8,"Opposite harmonic family suppressed by at least 80 dB");
                check(harmonic(data,drive>0?24:25)>1e-8,"Higher Chebyshev orders present");
            }
            flheat::HeatDSP silent;
            silent.prepare(48000,256);
            silent.setHarmonix(true);
            silent.setParameters(10,10,false,os);
            juce::AudioBuffer<float> zero(2,256);
            bool remainsSilent=true;
            for(int i=0;i<64;++i) { zero.clear();silent.processBlock(zero);remainsSilent &= zero.getMagnitude(0,256)==0; }
            check(remainsSilent,"Digital silence stays exactly silent");
        }
        for(float drive : {-10.0f,10.0f})
        {
            double previous=0;
            for(float level : {0.1f,1.0f,1.5f,2.0f,2.5f,3.0f,6.0f,7.0f,8.0f,9.0f,10.0f})
            {
                const auto data=render(std::copysign(level,drive),0,2);
                double energy=0;
                for(int n=2;n<=25;++n) {const auto a=harmonic(data,n);energy+=a*a;}
                check(energy>previous,"Harmonic energy increases with Drive");
                previous=energy;
            }
        }
        for(float sign : {-1.0f,1.0f})
        {
            const int first = sign > 0 ? 2 : 3;
            const auto early = render(sign*0.2f,0,2);
            check(harmonic(early,first)>1e-7 && harmonic(early,first+2)<1e-7,
                  "Low Drive introduces only the first selected harmonic");
            const auto middle = render(sign*3,0,2);
            std::cout << "stage middle active=" << harmonic(middle,first+6) << " waiting=" << harmonic(middle,first+10) << std::endl;
            check(harmonic(middle,first+6)>1e-7 && harmonic(middle,first+10)<1e-6,
                  "Higher orders enter at successive Drive thresholds");
            const auto full = render(sign*10,0,2);
            check(harmonic(full,first)>harmonic(full,first+2)
                  && harmonic(full,first+2)>harmonic(full,first+4),
                  "Successive harmonics retain descending volume steps at full Drive");
        }
        for(float sign : {-1.0f,1.0f})
        {
            for(int stage=1;stage<=12;++stage)
            {
                const float drive=sign*static_cast<float>(stage*8.0/12.0);
                const auto data=render(drive,0,2);
                const int order=stage*2+(sign>0?0:1);
                const double dBc=20*std::log10(harmonic(data,order)/harmonic(data,1));
                std::cout << "stage=" << stage << " sign=" << sign << " target=" << dBc << " dBc\n";
                check(std::abs(dBc-(-8.0-2.0*(stage-1)))<0.20,"Each harmonic reaches its two-dB staircase target before the next stage");
                if(stage<12)
                {
                    const double residual=harmonic(data,order+2)/harmonic(data,order);
                    std::cout << "waiting residual=" << 20*std::log10(std::max(residual,1e-15)) << " dBc\n";
                    check(residual<1e-4,"Following harmonic remains at least 80 dB below the active stage");
                }
            }
            const auto ready=render(sign*8,0,2),squeezed=render(sign*10,0,2);
            const int highest=sign>0?24:25;
            check(std::abs(20*std::log10(harmonic(squeezed,highest)/harmonic(squeezed,1))+8.0)<0.20,
                  "Highest harmonic reaches -8 dBc at maximum Drive");
            for(int order=(sign>0?2:3);order<highest;order+=2)
                check(std::abs(20*std::log10(harmonic(squeezed,order)/harmonic(squeezed,order+2))-2.0)<0.15,
                      "Adjacent selected harmonics remain two dB apart");
            for(int order=(sign>0?2:3);order<=25;order+=2)
            {
                const double extra=20*std::log10(harmonic(squeezed,order)/harmonic(ready,order));
                check(std::abs(extra-22.0)<0.15,"Final squeeze adds 22 dB while preserving the twelve-order staircase");
            }
        }
        const auto dark=render(8,-10,2),bright=render(8,10,2);
        check(std::abs(harmonic(dark,2)-harmonic(bright,2))>1e-4,"HEAT Tone coefficients change Harmonix spectrum");
        for(double rate : {44100.0,96000.0,192000.0})
            for(int os=0;os<4;++os)
                for(float drive : {-10.0f,10.0f})
                    render(drive,10,os,rate,4.0f);
        check(true,"Overload remains finite at all sample rates and oversampling settings");

        flheat::HeatDSP pulse;
        pulse.prepare(48000,256);pulse.setHarmonix(true);pulse.setParameters(0,0,false,2);
        juce::AudioBuffer<float> pulseInput(2,256);
        auto feedPulse = [&](float level,int blocks)
        {
            for(int b=0;b<blocks;++b)
            {
                for(int ch=0;ch<2;++ch) for(int i=0;i<256;++i) pulseInput.setSample(ch,i,level);
                pulse.processBlock(pulseInput);
            }
        };
        feedPulse(0.1f,32); const float quietPulse=pulse.getAudioActivity();
        feedPulse(0.5f,32); const float loudPulse=pulse.getAudioActivity();
        check(quietPulse>0.1f && loudPulse>quietPulse*3,"Meter pulses with input audio even at zero Drive");
        feedPulse(0,64);
        check(pulse.getAudioActivity()<loudPulse*0.1f,"Meter light releases smoothly towards silence");

        FLHeatAudioProcessor p;
        param(p,FLHeatAudioProcessor::kParamLink,0);
        p.prepareToPlay(48000,256);
        p.setHarmonix(true);
        p.setSkinIndex(6);
        auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p.createEditor());
        editor->setSize(360,676);
        editor->setVisible(true);
        snapshot(p,*editor,dir,"Brushed Metal - Harmonix idle");
        param(p,FLHeatAudioProcessor::kParamDrive,8);
        juce::AudioBuffer<float> input(2,256);juce::MidiBuffer midi;
        for(int b=0;b<300;++b)
        {
            for(int i=0;i<256;++i)
                for(int ch=0;ch<2;++ch)
                    input.setSample(ch,i,0.5f*std::cos(2*juce::MathConstants<float>::pi*220.0f*(b*256+i)/48000));
            p.processBlock(input,midi);
        }
        snapshot(p,*editor,dir,"Brushed Metal - Harmonix active");
        p.setSkinIndex(1);
        snapshot(p,*editor,dir,"Pro Tools - Harmonix active");
        p.setHarmonix(false);
        snapshot(p,*editor,dir,"Pro Tools - HEAT");
        editor.reset();
        editor.reset(p.createEditor());
        check(editor->getWidth()==360 && editor->getHeight()==676,"Editor size survives closing and reopening");
        editor->setVisible(false);editor->setVisible(true);
        check(editor->getWidth()==360 && editor->getHeight()==676,"Editor size survives hide and restore");
        p.setHarmonix(true);
        juce::MemoryBlock state;p.getStateInformation(state);
        FLHeatAudioProcessor restored;
        restored.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
        auto restoredEditor=std::unique_ptr<juce::AudioProcessorEditor>(restored.createEditor());
        check(restored.isHarmonix() && restored.getSkinIndex()==1,"Engine and skin survive state roundtrip");
        check(restoredEditor->getWidth()==360 && restoredEditor->getHeight()==676,"Editor size survives saved session");
        FLHeatAudioProcessor linkedA,linkedB;
        linkedA.setHarmonix(true); linkedB.pullSharedBusIfNeeded();
        check(linkedB.isHarmonix(),"Linked instances share Harmonix mode");
        linkedB.setHarmonix(false);linkedA.pullSharedBusIfNeeded();
        check(!linkedA.isHarmonix(),"Linked instances share HEAT mode");
        std::cout<<"ALL CHECKS PASSED\n";
        return 0;
    }
    catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<std::endl;return 1;}
}
