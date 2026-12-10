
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
static std::vector<float> render(float drive, float tone, int os, double rate=48000, float amplitude=0.5f, bool harmonix=true, double frequency=220.0)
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
                block.setSample(ch,i,amplitude*static_cast<float>(std::cos(2*juce::MathConstants<double>::pi*frequency*(offset+i)/rate)));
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
static double harmonic(const std::vector<float>& data,int order,double frequency=220.0)
{
    std::complex<double> sum{};
    for(size_t i=0;i<data.size();++i)
        sum+=static_cast<double>(data[i])*std::polar(1.0,-2*juce::MathConstants<double>::pi*frequency*order*i/48000.0);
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
            for (float drive : {1.0f,8.0f,10.0f})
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
                check(harmonic(data,drive>0?24:13)>1e-8,"Last selected Chebyshev order is present");
                if (drive < 0)
                    for (int order=15;order<=25;order+=2)
                        check(harmonic(data,order)<1e-8,"Odd bank stops at six orders (H13)");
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
        for(float sign : {-1.0f,1.0f})
        {
            const int first=sign>0?2:3;
            const int stages=sign>0?12:6;
            std::array<double,12> previous{};
            for(float drive : {0.01f,0.1f,0.25f,0.5f,1.0f,2.0f,4.0f,6.0f,8.0f,8.25f,8.5f,9.0f,9.5f,10.0f})
            {
                const auto data=render(sign*drive,0,2);
                for(int stage=0;stage<stages;++stage)
                {
                    const double level=harmonic(data,first+2*stage)/harmonic(data,1);
                    if(previous[stage]>3e-6)
                        check(level>=previous[stage]*0.998,"Relative harmonic strength never falls as Drive rises");
                    if(level>3e-6) previous[stage]=level;
                }
                const double firstLevel=harmonic(data,first);
                for(int stage=1;stage<stages;++stage)
                    check(harmonic(data,first+stage*2)<firstLevel*1.001+1e-8,"Lowest selected harmonic remains dominant");
                if(drive==0.01f)
                {
                    const double floorDB=20*std::log10(firstLevel/harmonic(data,1));
                    std::cout << "floor sign=" << sign << " level=" << floorDB << " dBc\n";
                    check(floorDB>-128 && floorDB<-122,"Initial excitation starts near -125 dBc");
                    check(harmonic(data,first+2)<1e-8,"Only first harmonic is visible at lowest Drive");
                }
            }
            const auto middle=render(sign*4,0,2),ready=render(sign*8,0,2),full=render(sign*10,0,2);
            for(int stage=0;stage<2;++stage)
            {
                const double gap=20*std::log10(harmonic(middle,first+2*stage)/harmonic(middle,first+2*(stage+1)));
                std::cout << "gentle gap=" << gap << " dB\n";
                check(std::abs(gap-24)<0.20,"Gentle range retains a descending 24 dB staircase");
            }
            double previousDB=0;
            for(int stage=0;stage<stages;++stage)
            {
                const double t=stage/static_cast<double>(stages-1);
                const double expected=-8.0-117.0*(t-0.25*t*(1-t));
                const double measured=20*std::log10(harmonic(full,first+2*stage)/harmonic(full,1));
                std::cout << "open curve sign="<<sign<<" stage="<<stage<<" target="<<expected<<" measured="<<measured<<" dBc\n";
                check(std::abs(measured-expected)<(stage==stages-1?1.5:0.4),"Selected bank follows the 25-percent open curve from -8 to -125 dBc");
                if(stage>0) check(measured<previousDB,"Maximum-drive harmonic curve descends at every order");
                previousDB=measured;
            }
            for(int stage=0;stage<3;++stage)
                check(harmonic(full,first+stage*2)>harmonic(ready,first+stage*2),"Push increases both lower and higher harmonics together");
        }
        const auto dark=render(8,-10,2),bright=render(8,10,2);
        check(std::abs(harmonic(dark,2)-harmonic(bright,2))>1e-4,"HEAT Tone coefficients change Harmonix spectrum");
        for(double rate : {44100.0,96000.0,192000.0})
            for(int os=0;os<4;++os)
                for(float drive : {-10.0f,10.0f})
                    render(drive,10,os,rate,4.0f);
        check(true,"Overload remains finite at all sample rates and oversampling settings");

        for(int os : {0,2,3})
            for(float sign : {-1.0f,1.0f})
                for(float drive : {4.0f,8.0f,10.0f})
                    for(float tone : {-10.0f,0.0f,10.0f})
                    {
                        const auto data=render(sign*drive,tone,os);
                        double energy=0; for(float value:data) energy+=value*value;
                        const double rms=std::sqrt(energy/data.size());
                        const double error=20*std::log10(rms/(0.5/std::sqrt(2.0)));
                        std::cout << "autogain os="<<os<<" drive="<<sign*drive<<" tone="<<tone<<" error="<<error<<" dB\n";
                        check(std::abs(error)<0.30,"Harmonix RMS remains within 0.3 dB of input on calibration reference");
                    }
        for(float level : {0.05f,0.8f})
        {
            const auto data=render(10,0,2,48000,level);
            double energy=0;for(float value:data) energy+=value*value;
            check(std::abs(20*std::log10(std::sqrt(energy/data.size())/(level/std::sqrt(2.0))))<0.30,
                  "Auto compensation remains consistent at quiet and loud input levels");
        }
        const auto zero=render(0,0,2),zeroHeat=render(0,0,2,48000,0.5f,false);
        check(zero==zeroHeat,"Harmonix at zero matches the zero-Drive dry processing exactly");
        for(float drive : {-0.1f,-0.01f,0.01f,0.1f})
        {
            const auto nearZero=render(drive,0,2);
            double difference=0;
            for(size_t i=0;i<zero.size();++i) difference=std::max(difference,std::abs(static_cast<double>(nearZero[i]-zero[i])));
            check(difference<2e-5,"Tiny Drive adjustments do not damage or jump the audio");
        }
        for(float sign : {-1.0f,1.0f})
            for(float tone : {-10.0f,0.0f,10.0f})
                for(double frequency : {100.0,220.0,440.0,880.0,1760.0,4000.0})
                {
                    const auto data=render(sign*10,tone,2,48000,0.5f,true,frequency);
                    const double fundamental=harmonic(data,1,frequency);
                    double largest=0;
                    for(int order=(sign>0?2:3);order<=25 && order*frequency<22000;order+=2)
                        largest=std::max(largest,harmonic(data,order,frequency)/fundamental);
                    double energy=0;for(float value:data) energy+=value*value;
                    const double rmsGain=20*std::log10(std::sqrt(energy/data.size())/(0.5/std::sqrt(2.0)));
                    std::cout << "dominance sign="<<sign<<" tone="<<tone<<" frequency="<<frequency<<" largest="<<20*std::log10(largest)<<" dBc RMS="<<rmsGain<<" dB\n";
                    check(largest<0.95,"No added harmonic exceeds the fundamental across frequency and Tone sweep");
                    check(rmsGain<1.0,"Maximum push does not raise RMS by more than one dB across frequency sweep");
                }
        for(int os=0;os<4;++os)
            for(float sign : {-1.0f,1.0f})
            {
                const auto data=render(sign*10,0,os);
                auto output=dir.getChildFile("noise_"+juce::String(os)+"_"+(sign>0?"even":"odd")+".f32").createOutputStream();
                check(output!=nullptr,"Noise reference file created");
                output->setPosition(0);output->truncate();
                check(output->write(data.data(),data.size()*sizeof(float)),"Noise reference render exported");
            }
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
        auto* panel=editor->getChildComponent(0);
        auto* link=dynamic_cast<juce::Button*>(panel->findChildWithID("link"));
        auto* bypass=dynamic_cast<juce::Button*>(panel->findChildWithID("bypass"));
        check(link && bypass,"Skin controls have stable component identifiers");
        check(bypass->getWidth()<link->getWidth(),"Pro Tools small button is bypass and OMITIR is individual");
        check(link->getToggleState() && !p.isLinkedMode(),"OMITIR is selected when the instance is individual");
        bypass->triggerClick();juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
        check(p.getAPVTS().getRawParameterValue(FLHeatAudioProcessor::kParamBypass)->load()>=0.5f && !p.isLinkedMode(),"Small Pro Tools button toggles bypass without changing Individual");
        bypass->triggerClick();juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
        link->triggerClick();juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
        check(p.isLinkedMode() && !link->getToggleState(),"Turning OMITIR off enables linked mode");
        link->triggerClick();juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
        check(!p.isLinkedMode() && link->getToggleState(),"Selecting OMITIR sets individual mode");
        snapshot(p,*editor,dir,"Pro Tools - Individual selected");
        p.setSkinIndex(0);juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
        check(!link->getToggleState() && link->getWidth()<bypass->getWidth(),"Metal retains LNK/IND semantics and original button layout");
        p.setSkinIndex(1);juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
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
