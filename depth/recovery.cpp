#define MARKETPULSE_LIBRARY
#include "../marketpulse.cpp"

using Ns = long long;
constexpr Ns ms=1000000, heartbeat=ms, snapshot=5*ms;
struct Feed { Ns t; Event e; };
struct Policy {
    int cooldown=0;
    Ns estimate=ms;
    bool selectReplay(int gap,int recent) {
        if(cooldown>0) { --cooldown; return false; }
        return gap<=8 && estimate<snapshot && recent*estimate<48*ms;
    }
    void observe(Ns elapsed,bool failed) {
        estimate=(3*estimate+elapsed)/4;
        if(failed) cooldown=3;
    }
};
struct Report {
    vector<Ns> delays;
    int images=0, attempts=0, failures=0, overflows=0;
    void show(const char* name) {
        sort(delays.begin(),delays.end());
        auto n=delays.size();
        check(n>0);
        cout<<name<<','<<n<<','<<attempts<<','<<images<<','<<failures<<','<<overflows
            <<','<<delays[(n-1)/2]/1000<<','<<delays[(99*n+99)/100-1]/1000<<'\n';
    }
};

void verifyPolicy() {
    Policy p;
    check(p.selectReplay(1,0) && !p.selectReplay(12,0) && !p.selectReplay(1,64));
    p.observe(2*ms,true);
    for(int i=0;i<3;i++) check(!p.selectReplay(1,0));
    check(p.selectReplay(1,0));
}

int main() {
    verifyPolicy();
    vector<Feed> tape;
    Ns t; int id,price,size;
    while(cin>>t>>id>>price>>size) {
        check(tape.empty() || t>=tape.back().t);
        tape.push_back({t,{int(tape.size()+1),id,price,size}});
    }
    check(cin.eof() && tape.size()>=256);
    int n=int(tape.size()), deepest=0;
    Book prefix;
    Orders oracle;
    Policy policy;
    Report metrics[4];
    int beats=0, k=0;
    mt19937 rng(123);
    for(int i=0;i<n;i++) {
        auto e=tape[i].e;
        prefix.apply(e);
        if(e.qty) oracle[e.id]={e.tick,e.qty};
        else check(oracle.erase(e.id)==1);
        deepest=max(deepest,int(prefix.levels.size()));
        if(i%128==0 || i==n-1) prefix.verify(oracle,i+1);
        if(i<31 || (i-31)%max(16,n/300)!=0 || i+16>=n) continue;
        int start=i+1;
        Ns loss=tape[start].t;
        // Each periodic heartbeat reports the last emitted sequence, including lost data.
        Ns beat=(loss/heartbeat+1)*heartbeat;
        int first=start+1;
        int target=1+int(rng()%12);
        while(first<start+target && tape[first].t<beat) ++first;
        Ns jump=tape[first].t;
        bool signalled=beat<jump;
        beats+=signalled;
        int recent=0;
        for(int j=i;j>=0 && tape[j].t>tape[i].t-ms;--j) ++recent;
        // Independent of the selection logic. Alternate healthy and impaired links.
        bool outage=(k++/7)%3==2;
        Ns rtt=outage?2*ms:50000+int(rng()%450001);
        for(int mode=0;mode<4;mode++) {
            Report& m=metrics[mode];
            Receiver rx;
            rx.book=prefix;
            Ns now=mode==0?jump:min(jump,beat);
            int next=first;
            auto deliver=[&]{
                while(next<n && tape[next].t<=now) rx.receive(tape[next++].e);
            };
            deliver();
            bool replay=mode==2 || (mode==3 && policy.selectReplay(first-start,recent));
            bool failed=false;
            if(replay) {
                ++m.attempts;
                now+=rtt;
                deliver();
                failed=outage || rx.overflow;
                if(mode==3) policy.observe(rtt,failed);
                if(!failed)
                    for(int j=start;j<first;j++) rx.receive(tape[j].e);
                else ++m.failures;
            }
            if(!replay || failed) {
                ++m.images;
                now+=snapshot;
                deliver();
                Book image=prefix;
                for(int j=start;j<next;j++) image.apply(tape[j].e);
                if(rx.overflow) { ++m.overflows; rx.reset(image); }
                else check(rx.restore(image));
            }
            Orders truth=oracle;
            for(int j=start;j<next;j++) {
                auto q=tape[j].e;
                if(q.qty) truth[q.id]={q.tick,q.qty};
                else check(truth.erase(q.id)==1);
            }
            rx.book.verify(truth,next);
            check(!rx.overflow && rx.pending.empty());
            m.delays.push_back(now-loss);
        }
    }
    check(deepest>0);
    cout<<"events="<<n<<" peak_levels="<<deepest<<" heartbeat_first="<<beats<<'\n';
    cout<<"policy,trials,replays,images,failed_replays,overflows,p50_us,p99_us\n";
    metrics[0].show("jump_snapshot");
    metrics[1].show("heartbeat_snapshot");
    metrics[2].show("heartbeat_replay");
    metrics[3].show("heartbeat_adaptive");
}
