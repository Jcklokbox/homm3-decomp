// Verify native decoded-sample ownership and overlapping mixer voices using
// nonmusical synthetic PCM. No installed-game files or sound hardware.
#include "Platform/Sound.h"
#include "../../src/Platform/Audio.h"
#include "../../src/Platform/Host.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {
void check(bool ok,const char* why)
{
    if (!ok) { std::fprintf(stderr,"battle audio: %s\n",why); std::exit(1); }
}
std::vector<u8> wave()
{
    const u32 rate=44100, samples=rate/5, bytes=samples*2;
    std::vector<u8> file(44+bytes);
    auto put=[&](size_t at,u32 value,int count) {
        for (int i=0;i<count;++i) file[at+i]=static_cast<u8>(value>>(8*i));
    };
    std::memcpy(file.data(),"RIFF",4); put(4,36+bytes,4);
    std::memcpy(file.data()+8,"WAVEfmt ",8); put(16,16,4);
    put(20,1,2); put(22,1,2); put(24,rate,4); put(28,rate*2,4);
    put(32,2,2); put(34,16,2); std::memcpy(file.data()+36,"data",4); put(40,bytes,4);
    for (u32 at=44;at<file.size();at+=2) put(at,4096,2);
    return file;
}
void advance(u32 elapsed)
{
    platform::host::advanceClock(elapsed);
    platform::serviceSound();
}
}

int main(int argc,char** argv)
{
    if (argc!=2) return 2;
    const std::filesystem::path folder=argv[1];
    std::filesystem::create_directories(folder);
    const std::string base=folder.string(), output=(folder/"synthetic.wav").string();
    setenv("HOMM3_DATA",base.c_str(),1);
    setenv("HOMM3_USER_DATA",base.c_str(),1);
    setenv("HOMM3_AUDIO_RENDER",output.c_str(),1);
    // Editor startup supplies the same game clock without opening a window
    // or parsing an input replay. Mark it unattended for deterministic time.
    setenv("HOMM3_INPUT_REPLAY","synthetic",1);
    unsetenv("HOMM3_REAL_CLOCK"); unsetenv("HOMM3_REPLAY_PACE");
    check(platform::host::startup(platform::host::Program::Editor),"host startup");
    check(platform::host::virtualClock(),"deterministic game clock");
    auto device=platform::openSoundDevice();
    check(device!=nullptr,"file-backed mixer opens");
    auto sample=platform::allocateSample(device);
    check(sample!=nullptr,"sample handle");
    {
        auto bytes=wave();
        platform::setSampleFile(sample,bytes.data());
        platform::startSample(sample);
        // Replace every original byte, then release allocation exactly as
        // disposing the game sample resource after MemorySample would do.
        std::fill(bytes.begin(),bytes.end(),0);
    }
    check(platform::sampleStatus(sample)==platform::soundPlaying,"cue continues after source freed");
    advance(40);
    // The combat MP3 path calls the same audio::play primitive. Use only a
    // constant synthetic PCM fixture here, no music or assets of any kind.
    auto background=std::make_shared<platform::audio::Sound>();
    background->rate=44100;
    background->samples.assign(4410,2048);
    auto second=platform::audio::play(background,0,1.0f);
    background.reset();
    check(second!=0 && platform::audio::active(second) &&
          platform::sampleStatus(sample)==platform::soundPlaying,"second voice does not cancel cue");
    advance(40);
    check(platform::sampleStatus(sample)==platform::soundPlaying,"cue still plays during new voice");
    advance(130);
    check(platform::sampleStatus(sample)==platform::soundDone && platform::audio::active(second),
          "cue finishes naturally while independent voice continues");
    advance(40);
    platform::audio::stop(second);
    advance(30);
    check(!platform::audio::active(second),"second voice stopped separately");
    platform::host::shutdown();
    std::ifstream file(output,std::ios::binary);
    std::vector<u8> bytes((std::istreambuf_iterator<char>(file)),{});
    check(bytes.size()>=44+44100u*280/1000*4,"rendered synthetic frames exist");
    auto value=[&](u32 ms,int channel) {
        const size_t at=44+(44100u*ms/1000*2+channel)*2;
        return static_cast<i16>(static_cast<u16>(bytes[at])|(static_cast<u16>(bytes[at+1])<<8));
    };
    for (int channel:{0,1}) {
        check(value(10,channel)==4096,"freed cue retains PCM data");
        check(value(60,channel)==6144,"actual overlapping waveform sum");
        check(value(220,channel)==2048,"new voice alone after natural cue end");
        check(value(265,channel)==0,"silence after both voices end");
    }
    file.close(); std::filesystem::remove(output);
    std::puts("Battle cue PCM ownership, concurrent mixer voices, natural decay and cleanup passed");
}
