// Use the same receiver as the synthetic benchmark.
#define MARKETPULSE_LIBRARY
#include "marketpulse.cpp"

struct Quote { long long ns; Event event; };

struct Fault { const char* name; int gap, rtt_us, jitter_us; bool timeout; };

void simulate(const vector<Quote>& tape, Fault fault, bool hybrid) {
    vector<long long> waits;
    int images=0, overflows=0;
    size_t peak=0;
    mt19937 rng(101);
    Book prefix;
    Orders expected;
    size_t cursor=0;
    auto prefix_step = [&]() {
        Event e=tape.at(cursor++).event;
        prefix.apply(e);
        expected[e.id]={e.tick,e.qty};
    };
    for(size_t start=32; start+fault.gap+1<tape.size(); start+=256) {
        while(cursor<start) prefix_step();
        Book clean=prefix;
        auto truth=expected;
        size_t consumed=start;
        auto advance=[&]() {
            auto e=tape.at(consumed++).event;
            clean.apply(e);
            truth[e.id]={e.tick,e.qty};
        };
        Receiver r;
        r.book=clean;
        size_t next=start+fault.gap;
        long long detect=tape[next].ns;
        int delay=fault.rtt_us+int(rng()%(fault.jitter_us+1));
        auto deliver = [&](long long until) {
            while(next<tape.size() && tape[next].ns<=until)
                r.receive(tape[next++].event);
        };
        // Detect by sequence jump. Later packets continue during recovery.
        long long finish=detect;
        if(hybrid) {
            finish+=delay*1000LL;
            deliver(finish);
            if(!fault.timeout && !r.overflow) {
                for(size_t k=start;k<start+fault.gap;k++) r.receive(tape[k].event);
            }
        }
        if(!hybrid || fault.timeout || r.overflow) {
            ++images;
            finish+=5000000;
            deliver(finish);
            while(consumed<next) advance();
            if(r.overflow) {
                ++overflows;
                r.reset(clean);
            } else check(r.restore(clean));
        }
        while(consumed<next) advance();
        r.book.verify(truth,int(next));
        check(!r.overflow && r.pending.empty());
        peak=max(peak,r.peak);
        waits.push_back((finish-tape[start].ns)/1000);
    }
    check(waits.size()>=10);
    sort(waits.begin(), waits.end());
    cout<<fault.name<<','<<(hybrid?"hybrid":"snapshot")<<','<<waits.size()
        <<','<<waits[(waits.size()-1)/2]<<','<<waits[(99*waits.size()+99)/100-1]
        <<','<<images<<','<<overflows<<','<<peak<<'\n';
}

int main() {
    vector<Quote> tape;
    long long ns;
    int side,price,qty;
    while(cin>>ns>>side>>price>>qty) {
        check(tape.empty() || ns>=tape.back().ns);
        check((side==0 || side==1) && qty>0 && tape.size()<2000000);
        tape.push_back({ns,{int(tape.size()+1),side,price,qty}});
    }
    check(cin.eof() && tape.size()>=3000);
    cout<<"quotes="<<tape.size()<<"\nfault,strategy,trials,p50_us,p99_us,images,overflow,peak\n";
    for(auto fault:vector<Fault>{{"reorder",1,50,50,false},{"burst",8,500,500,false},
                                  {"timeout",8,2000,500,true},{"stall",16,50000,5000,false}})
        for(bool hybrid:{false,true}) simulate(tape,fault,hybrid);
}
