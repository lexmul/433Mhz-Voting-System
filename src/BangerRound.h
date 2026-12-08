#pragma once
#include <cstdint>

// Only the RF/event loop mutates this state. BLE receives value snapshots.
class BangerRound {
public:
    static constexpr uint8_t Capacity=20;
    static constexpr uint32_t DurationMs=30000, CountdownMs=5000;
    enum class Phase : uint8_t { Ready, Countdown, Voting, TieIntro, ReactionWait, ReactionGo,
        Match, MemoryShow, MemoryPlay, GreenWins, RedWins, Draw };
    enum class Game : uint8_t { None, Reaction, Match, Memory };
    enum class Action : uint8_t { Ignored, Started, Reset, Counted, Changed, Duplicate, Full,
        AlreadyRunning, GameInput, Early };
    struct State {
        uint32_t id, step;
        Phase phase;
        uint8_t green, red, seconds;
        Game game;
        uint8_t greenPoints, redPoints, challenge;
        char target;
        uint8_t code; // base-3, four symbols (A/B/C)
        uint32_t selected;
    };
    struct DisplayAck { uint32_t id, step; };
    void seed(uint32_t s) { rng_=s?s:0x9e3779b9u; }
    static bool needsAck(Phase p) {
        return p==Phase::Countdown || p==Phase::TieIntro || p==Phase::ReactionWait ||
            p==Phase::ReactionGo || p==Phase::Match || p==Phase::MemoryShow || p==Phase::MemoryPlay;
    }
    void displayAck(DisplayAck a,uint32_t now) {
        if(a.id==id_ && a.step==step_ && needsAck(phase_) && !armed_) {
            armed_=true; startedAt_=now;
        }
    }
    Action press(uint32_t fob,char button,uint32_t now,uint32_t master) {
        tick(now);
        if(fob==master && button=='D') { reset(); return Action::Reset; }
        if(fob==master && button=='C' && !inGame()) {
            if(phase_==Phase::Voting || phase_==Phase::Countdown) return Action::AlreadyRunning;
            reset(); enter(Phase::Countdown,now,CountdownMs); return Action::Started;
        }
        if(phase_==Phase::Voting) {
            if(button!='A'&&button!='B') return Action::Ignored;
            int i=find(fob);
            if(i>=0) {
                auto &p=players_[i];
                if(p.team==button) return Action::Duplicate;
                if(button=='A'){++green_;--red_;}else{++red_;--green_;}
                p.team=button; return Action::Changed;
            }
            if(count_==Capacity) return Action::Full;
            players_[count_++]={fob,button,0,false};
            if(button=='A') ++green_; else ++red_;
            return Action::Counted;
        }
        const int i=find(fob);
        if(i<0) return Action::Ignored;
        Player &p=players_[i];
        if((phase_==Phase::ReactionWait || (phase_==Phase::ReactionGo && !armed_)) && button=='A') {
            p.done=true; return Action::Early;
        }
        if(!armed_ || p.done) return Action::Ignored;
        if(phase_==Phase::ReactionGo && button=='A') {
            p.done=true; point(p); finish(p.team,now); return Action::GameInput;
        }
        if(phase_==Phase::Match && button>='A' && button<='C') {
            p.done=true; if(button==target_) point(p); return Action::GameInput;
        }
        if(phase_==Phase::MemoryPlay && button>='A' && button<='C') {
            if(button!=symbol(code_,p.progress)) { p.done=true; return Action::GameInput; }
            if(++p.progress==4){p.done=true; point(p);} return Action::GameInput;
        }
        return Action::Ignored;
    }
    void tick(uint32_t now) {
        if(!armed_ || !duration_ || now-startedAt_<duration_) return;
        switch(phase_) {
        case Phase::Countdown: enter(Phase::Voting,now,DurationMs); break;
        case Phase::Voting:
            if(green_>red_) finish('A',now);
            else if(red_>green_) finish('B',now);
            else if(!count_) enter(Phase::Draw,now,0); // no teams exist
            else startGame(now);
            break;
        case Phase::TieIntro:
            clearInputs();
            if(game_==Game::Reaction) enter(Phase::ReactionWait,now,2000+uniform(4001));
            else if(game_==Game::Match) nextMatch(now);
            else { makeCode(); enter(Phase::MemoryShow,now,5000); }
            break;
        case Phase::ReactionWait: enter(Phase::ReactionGo,now,7000); break;
        case Phase::ReactionGo: startGame(now); break; // no valid reaction: try a different game
        case Phase::Match:
            if(challenge_<5) nextMatch(now); else resolveGame(now);
            break;
        case Phase::MemoryShow: clearInputs(); enter(Phase::MemoryPlay,now,12000); break;
        case Phase::MemoryPlay: resolveGame(now); break;
        default: break;
        }
    }
    void reset() {
        ++id_; ++step_; phase_=Phase::Ready; count_=green_=red_=greenPoints_=redPoints_=challenge_=code_=0;
        game_=Game::None; target_=' '; selected_=0; armed_=true; duration_=0;
    }
    State state(uint32_t now) const {
        uint8_t seconds=phase_==Phase::Ready?30:0;
        if(duration_ && phase_!=Phase::ReactionWait) {
            uint32_t elapsed=armed_?now-startedAt_:0;
            if(elapsed<duration_) seconds=static_cast<uint8_t>((duration_-elapsed+999)/1000);
        }
        return {id_,step_,phase_,green_,red_,seconds,game_,greenPoints_,redPoints_,challenge_,target_,code_,selected_};
    }
    static bool equal(const State&a,const State&b) {
        return a.id==b.id&&a.step==b.step&&a.phase==b.phase&&a.green==b.green&&a.red==b.red&&a.seconds==b.seconds&&
            a.game==b.game&&a.greenPoints==b.greenPoints&&a.redPoints==b.redPoints&&a.challenge==b.challenge&&
            a.target==b.target&&a.code==b.code&&a.selected==b.selected;
    }
    static char symbol(uint8_t code,uint8_t i) {
        for(uint8_t j=0;j<i;++j) code/=3;
        return static_cast<char>('A'+code%3);
    }
    static const char* name(Phase p) {
        switch(p){
        case Phase::Ready:return "ready"; case Phase::Countdown:return "get ready"; case Phase::Voting:return "voting";
        case Phase::TieIntro:return "tie-break intro"; case Phase::ReactionWait:return "reaction wait";
        case Phase::ReactionGo:return "reaction GO"; case Phase::Match:return "button match";
        case Phase::MemoryShow:return "memorize code"; case Phase::MemoryPlay:return "enter code";
        case Phase::GreenWins:return "green wins"; case Phase::RedWins:return "red wins"; case Phase::Draw:return "no votes";
        } return "unknown";
    }
private:
    struct Player {uint32_t id; char team; uint8_t progress; bool done;};
    Player players_[Capacity]{};
    uint32_t id_=1,step_=1,startedAt_=0,duration_=0,rng_=0x9e3779b9u,selected_=0;
    uint8_t count_=0,green_=0,red_=0,greenPoints_=0,redPoints_=0,challenge_=0,code_=0;
    char target_=' ';
    Phase phase_=Phase::Ready;
    Game game_=Game::None;
    bool armed_=true;
    int find(uint32_t id) const {for(uint8_t i=0;i<count_;++i) if(players_[i].id==id)return i; return -1;}
    bool inGame()const {return phase_==Phase::TieIntro||phase_==Phase::ReactionWait||phase_==Phase::ReactionGo||phase_==Phase::Match||phase_==Phase::MemoryShow||phase_==Phase::MemoryPlay;}
    uint32_t random32(){rng_^=rng_<<13;rng_^=rng_>>17;rng_^=rng_<<5;return rng_;}
    uint32_t uniform(uint32_t n){const uint32_t threshold=(0u-n)%n;uint32_t r;do{r=random32();}while(r<threshold);return r%n;}
    void enter(Phase p,uint32_t now,uint32_t duration){phase_=p;++step_;startedAt_=now;duration_=duration;armed_=!needsAck(p);}
    void clearInputs(){for(uint8_t i=0;i<count_;++i){players_[i].done=false;players_[i].progress=0;}}
    void point(const Player&p){if(p.team=='A')++greenPoints_;else ++redPoints_;}
    void startGame(uint32_t now){
        Game old=game_; do{game_=static_cast<Game>(1+uniform(3));}while(game_==old);
        greenPoints_=redPoints_=challenge_=code_=0;target_=' ';clearInputs();
        enter(Phase::TieIntro,now,5000);
    }
    void nextMatch(uint32_t now){
        char old=target_;do{target_=static_cast<char>('A'+uniform(3));}while(target_==old);
        ++challenge_;clearInputs();enter(Phase::Match,now,4000);
    }
    void makeCode(){char last=' ';unsigned factor=1;code_=0;for(int i=0;i<4;++i){char c;do{c=static_cast<char>('A'+uniform(3));}while(c==last);code_+=(c-'A')*factor;factor*=3;last=c;}}
    void resolveGame(uint32_t now){if(greenPoints_>redPoints_)finish('A',now);else if(redPoints_>greenPoints_)finish('B',now);else startGame(now);}
    void finish(char team,uint32_t now){
        if(team=='A') {uint32_t n=uniform(green_);for(uint8_t i=0;i<count_;++i)if(players_[i].team=='A'){if(n==0){selected_=players_[i].id;break;}--n;}}
        enter(team=='A'?Phase::GreenWins:Phase::RedWins,now,0);
    }
};
