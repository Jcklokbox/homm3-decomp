// Actual soundManager lifecycle on the normal cooperative game scheduler,
// replacing only the game's main and providing synthetic, nonmusical MP3 data.
#include "soundmgr.h"
#include "csprite.h"
#include "cmbtmgr.h"
#include "prefs.h"
#include "kb.h"
#include "../../src/Platform/Host.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

// The existing music worker's diagnostic names. No test-only engine API.
extern char currentStream[260];
extern char waitingStream[260];

namespace {
void check(bool valid,const char* reason)
{
    if (!valid) {
        std::fprintf(stderr,"battle music lifecycle: %s (current=%s waiting=%s)\n",
            reason,currentStream,waitingStream);
        std::exit(1);
    }
}
void advance(soundManager& manager,i32 milliseconds,const char* forbidden = nullptr)
{
    for (i32 elapsed=0; elapsed<milliseconds; elapsed+=20) {
        platform::host::advanceClock(20);
        platform::host::yieldToTasks();
        manager.ServiceMusicIntro();
        platform::serviceSound();
        if (forbidden)
            check(std::strcmp(currentStream,forbidden)!=0,"abandoned track was never committed");
    }
}
bool playing(const char* name)
{
    return std::strcmp(currentStream,name)==0 && MP3stream
        && platform::musicStatus(MP3stream)==platform::soundPlaying;
}
}

int main()
{
    namespace fs=std::filesystem;
    const auto base=fs::current_path();
    fs::create_directories(base/"mp3");
    // A single silence MP3 generated from scratch. Names are distinct to
    // exercise the actual worker/name ownership; there are no game assets.
    if (std::system("ffmpeg -nostdin -hide_banner -loglevel error -y "
                     "-f lavfi -i anullsrc=r=44100:cl=mono -t 2 "
                     "-codec:a libmp3lame mp3/fixture.mp3") != 0) {
        std::puts("skipped: ffmpeg MP3 encoder unavailable");
        return 77;
    }
    for (const char* name: {"scene", "scene2", "abandoned", "during_fade",
                           "muted_battle", "focus_abandoned", "late_arm", "closing",
                           "replacement"}) {
        fs::copy_file(base/"mp3/fixture.mp3",base/"mp3"/(std::string(name)+".mp3"));
    }
    const auto root=base.string(), output=(base/"lifecycle.wav").string();
    setenv("HOMM3_DATA",root.c_str(),1);
    setenv("HOMM3_USER_DATA",root.c_str(),1);
    setenv("HOMM3_AUDIO_RENDER",output.c_str(),1);
    setenv("HOMM3_INPUT_REPLAY","synthetic",1);
    unsetenv("HOMM3_REAL_CLOCK"); unsetenv("HOMM3_REPLAY_PACE");
    check(platform::host::startup(platform::host::Program::Editor),"host startup");
    check(platform::host::virtualClock(),"virtual game clock");
    soundManager manager;
    combatManager combat;
    gpSoundManager=&manager;
    gpCombatManager=&combat;
    combat.status=baseManager::STATUS_ACTIVE;
    gbNoSound=0; bInShutDown=false; gbForegroundApp=true;
    gConfig.soundOn=gConfig.musicOn=10;
    check(manager.Open(0)==0 && manager.ds,"actual sound manager opens rendering device");

    // No scene has started; cancel after arm before the queued worker runs.
    manager.BeginMusicIntro(nullptr);
    manager.StartMP3AfterIntro("abandoned");
    manager.CancelMusicIntro();
    advance(manager,1200,"abandoned");
    check(!MP3stream && waitingStream[0]==0,"canceled worker did not start");

    manager.StartMP3("scene",MILES_LOOP_FOREVER,false);
    advance(manager,1400);
    check(playing("scene"),"ordinary scene opened real MP3");

    // This worker is already running and sleeping in the previous fade.
    manager.BeginMusicIntro(nullptr);
    manager.StartMP3AfterIntro("during_fade");
    platform::host::yieldToTasks();
    manager.CancelMusicIntro();
    manager.StartMP3("scene2",MILES_LOOP_FOREVER,false);
    advance(manager,2400,"during_fade");
    check(playing("scene2"),"a canceled in-flight request cannot replace new scene");

    manager.StopAllSamples(STOP_MUSIC_TOO);
    advance(manager,1400);
    gConfig.musicOn=0;
    manager.BeginMusicIntro(nullptr);
    manager.StartMP3AfterIntro("muted_battle");
    advance(manager,1200,"muted_battle");
    check(!MP3stream || platform::musicStatus(MP3stream)!=platform::soundPlaying,"mute starts no track");
    gConfig.musicOn=10;
    manager.AdjustMusicVolumes();
    advance(manager,1600);
    check(playing("muted_battle"),"unmute preserves the exact armed track");

    // Focus loss and scene close revoke an already committed battle track.
    gbForegroundApp=false; manager.PauseSamples(); manager.CancelMusicIntro();
    advance(manager,1400);
    gbForegroundApp=true; manager.ResumeStream(); manager.ResumeSamples();
    advance(manager,1400);
    check(!playing("muted_battle") && waitingStream[0]==0,"focus regain never resurrects canceled battle music");

    gbForegroundApp=false;
    manager.BeginMusicIntro(nullptr);
    manager.StartMP3AfterIntro("focus_abandoned");
    advance(manager,200,"focus_abandoned");
    manager.CancelMusicIntro();
    gbForegroundApp=true; manager.ResumeStream(); manager.ResumeSamples();
    advance(manager,1200,"focus_abandoned");

    manager.BeginMusicIntro(nullptr);
    manager.CancelMusicIntro();
    manager.StartMP3AfterIntro("late_arm");
    advance(manager,1200,"late_arm");

    manager.BeginMusicIntro(nullptr);
    manager.StartMP3AfterIntro("closing");
    manager.StartMP3("replacement",MILES_LOOP_FOREVER,false);
    advance(manager,1600,"closing");
    check(playing("replacement"),"ordinary scene request supersedes intro");

    manager.BeginMusicIntro(nullptr);
    manager.StartMP3AfterIntro("closing");
    manager.Close();
    advance(manager,1400,"closing");
    check(!MP3stream,"manager close cancels outstanding worker and audio");
    gpSoundManager=nullptr; gpCombatManager=nullptr;
    platform::host::shutdown();
    std::puts("Actual battle music lifecycle: cancellation before/inside worker, exact unmute, focus, replacement, close passed");
}
