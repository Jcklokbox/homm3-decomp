// Verify native decoded-sample ownership and nonblocking ordered cue playback using
// nonmusical synthetic PCM. No installed-game files or sound hardware.
#include "Platform/Sound.h"
#include "Platform/SoundIntro.h"
#include "../../src/Platform/Audio.h"
#include "../../src/Platform/Host.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {
void check(bool ok,const char* why)
{
    if (!ok) { std::fprintf(stderr,"battle audio: %s\n",why); std::exit(1); }
}
std::vector<u8> wave(u32 milliseconds=200)
{
    const u32 rate=44100, samples=rate*milliseconds/1000, bytes=samples*2;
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
    if (argc!=2 && argc!=3) return 2;
    const bool realDevice=argc==3 && std::string(argv[2])=="device";
    const std::filesystem::path folder=argv[1];
    std::filesystem::create_directories(folder);
    const std::string base=folder.string(), output=(folder/"synthetic.wav").string();
    setenv("HOMM3_DATA",base.c_str(),1);
    setenv("HOMM3_USER_DATA",base.c_str(),1);
    if(realDevice) {
        unsetenv("HOMM3_AUDIO_RENDER");
        setenv("SDL_AUDIODRIVER","dummy",1);
    } else setenv("HOMM3_AUDIO_RENDER",output.c_str(),1);
    // Editor startup supplies the same game clock without opening a window
    // or parsing an input replay. Mark it unattended for deterministic time.
    setenv("HOMM3_INPUT_REPLAY","synthetic",1);
    unsetenv("HOMM3_REAL_CLOCK"); unsetenv("HOMM3_REPLAY_PACE");
    check(platform::host::startup(platform::host::Program::Editor),"host startup");
    check(platform::host::virtualClock(),"deterministic game clock");
    auto device=platform::openSoundDevice();
    check(device!=nullptr,"native mixer opens");
    platform::SoundIntro cue;
    std::string track;
    i32 loops=-1;
    auto begin=[&](bool paused=false,u32 duration=200) {
        auto bytes=wave(duration);
        cue.begin(device,bytes.data(),127,paused);
        // Replace source bytes and destroy them immediately, as the game
        // resource is disposed after synchronous native PCM decode.
        std::fill(bytes.begin(),bytes.end(),0);
    };
    auto ready=[&](const char* name,i32 expectedLoops=0) {
        check(cue.takeReady(track,loops) && track==name && loops==expectedLoops && !cue.pending(),
              "armed track becomes ready exactly once with original name/loop policy");
        check(!cue.takeReady(track,loops),"ready track cannot dispatch twice");
    };
    if(realDevice) {
        // Hardware-equivalent SDL dummy output takes real time even when a
        // replay/game clock jumps forward. The cue gate must follow the actual
        // audio device, not the already-completed gameplay-clock voice.
        begin(false,1000);
        cue.arm("device-fixture",0);
        advance(10000);
        check(cue.pending() && !cue.takeReady(track,loops),"virtual time jump does not cut off actual cue output");
        const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(4);
        bool done=false;
        while(std::chrono::steady_clock::now()<limit) {
            if(cue.takeReady(track,loops)) {done=true;break;}
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        check(done && track=="device-fixture" && loops==0 && !cue.pending(),"actual SDL audio output naturally drains");
        platform::host::shutdown();
        std::puts("Battle opening cue waits for actual SDL output, not the accelerated game clock");
        return 0;
    }
    // Cue remains asynchronous to gameplay. An unrelated effect can mix
    // while the new background track MUST remain unstarted until cue end.
    begin(); cue.arm("track-fixture",0);
    check(cue.pending() && !cue.takeReady(track,loops),"cue begins without blocking or early track");
    advance(40);
    auto unrelated=std::make_shared<platform::audio::Sound>();
    unrelated->rate=44100; unrelated->samples.assign(4410,1024);
    auto effect=platform::audio::play(unrelated,0,1.0f); unrelated.reset();
    advance(40);
    check(platform::audio::active(effect) && !cue.takeReady(track,loops),"unrelated battle effects may overlap cue, track waits");
    platform::audio::stop(effect);
    advance(119);
    check(!cue.takeReady(track,loops),"no overlap one millisecond before cue end");
    advance(1); ready("track-fixture");
    // Start the synthetic second voice only in response to gate readiness.
    auto background=std::make_shared<platform::audio::Sound>();
    background->rate=44100; background->samples.assign(4410,2048);
    auto second=platform::audio::play(background,0,1.0f); background.reset();
    advance(40); platform::audio::stop(second); advance(20); // t=260

    begin(); cue.arm("paused-fixture",1); advance(40); cue.pause(true); // t=300
    advance(100); check(!cue.takeReady(track,loops),"focus/pause freezes cue sequence");
    cue.pause(false); advance(159); check(!cue.takeReady(track,loops),"resume preserves remaining cue duration");
    advance(1); ready("paused-fixture",1); advance(20); // t=580

    begin(true); cue.arm("initially-paused",0); advance(30);
    check(!cue.takeReady(track,loops),"initial paused cue starts no track or sample");
    cue.pause(false); advance(200); ready("initially-paused"); advance(20); // t=830

    begin(); advance(20); cue.cancel(); cue.arm("abandoned-before-arm",0); advance(20);
    check(!cue.pending() && !cue.takeReady(track,loops),"cancel before arm cannot later start music");
    begin(); cue.arm("abandoned-after-arm",0); advance(20); cue.cancel(); advance(20);
    check(!cue.pending() && !cue.takeReady(track,loops),"cancel after arm suppresses stale battle track");
    begin(); cue.arm("muted-during-cue",0); advance(20); cue.setVolume(0); ready("muted-during-cue"); advance(20); // t=950
    {auto bytes=wave();cue.begin(device,bytes.data(),0);cue.arm("initial-mute",0);ready("initial-mute");}
    cue.begin(device,nullptr,127);cue.arm("missing-cue",0);ready("missing-cue");
    {auto bytes=wave();cue.begin(nullptr,bytes.data(),127);cue.arm("missing-device",0);ready("missing-device");}
    begin();advance(200);check(cue.pending()&&!cue.takeReady(track,loops),"cue may finish before track is armed");
    cue.arm("late-arm",0);ready("late-arm");advance(20); // t=1170
    begin();cue.arm("old-battle",0);advance(20);
    begin();cue.arm("replacement-battle",0);advance(200);ready("replacement-battle");advance(20); // t=1410

    platform::host::shutdown();
    std::ifstream file(output,std::ios::binary);
    std::vector<u8> bytes((std::istreambuf_iterator<char>(file)),{});
    check(bytes.size()>=44+44100u*1410/1000*4,"rendered synthetic frames exist");
    auto value=[&](u32 ms,int channel) {
        const size_t at=44+(44100u*ms/1000*2+channel)*2;
        return static_cast<i16>(static_cast<u16>(bytes[at])|(static_cast<u16>(bytes[at+1])<<8));
    };
    for(int channel:{0,1}) {
        check(value(10,channel)==4096,"freed cue retains PCM data");
        check(value(60,channel)==5120 && value(100,channel)==4096,"unrelated sound overlaps cue only");
        check(value(190,channel)==4096 && value(210,channel)==2048,"exact rendered sequence: cue then second voice, never overlapping");
        check(value(250,channel)==0 && value(280,channel)==4096 && value(350,channel)==0 &&
              value(450,channel)==4096 && value(570,channel)==0,"paused cue output stops and resumes remaining PCM");
        check(value(600,channel)==0 && value(650,channel)==4096 && value(820,channel)==0,"initially paused cue starts on resume only");
        check(value(840,channel)==4096 && value(860,channel)==0 && value(880,channel)==4096 && value(900,channel)==0,
              "cancel before and after arm immediately stops cue");
        check(value(920,channel)==4096 && value(940,channel)==0 && value(1000,channel)==4096 && value(1160,channel)==0,
              "mute during cue and late arm retain correct actual output");
        check(value(1180,channel)==4096 && value(1200,channel)==4096 && value(1400,channel)==0,
              "replacement cancels old cue instead of overlapping two battle cues");
    }
    file.close();std::filesystem::remove(output);
    std::puts("Battle cue gate: actual ordered PCM, ownership, independent effects, pause, mute, cancel, late-arm and replacement passed");
}
