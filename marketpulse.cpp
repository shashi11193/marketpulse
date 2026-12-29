// Offline sequence recovery benchmark. No exchange connectivity.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <map>
#include <random>
#include <stdexcept>
#include <vector>

using namespace std;
using Clock = chrono::steady_clock;
void check(bool ok) {
    if (!ok) throw runtime_error("recovery invariant failed");
}

// Signed tick encodes side. Quantity zero cancels an order.
struct Event { int seq, id, tick, qty; };
using Orders = map<int, pair<int,int>>;
struct Book {
    int seq = 0;
    Orders orders;
    map<int,int> levels;

    void apply(Event e) {
        check(e.seq == seq + 1);
        auto it = orders.find(e.id);
        if (it != orders.end()) {
            auto [price, size] = it->second;
            if ((levels.at(price) -= size) == 0) levels.erase(price);
            orders.erase(it);
        } else check(e.qty > 0);
        if (e.qty) {
            orders[e.id] = {e.tick, e.qty};
            levels[e.tick] += e.qty;
        }
        seq = e.seq;
    }
    void verify(const Orders& expected, int end) const {
        map<int,int> totals;
        for (const auto& entry : expected)
            totals[entry.second.first] += entry.second.second;
        check(seq == end && orders == expected && levels == totals);
    }
};

struct Receiver {
    static constexpr size_t capacity = 64;
    Book book;
    map<int,Event> pending;
    size_t peak = 0;
    bool overflow = false;
    int high = 0;

    void drain() {
        while (!pending.empty() && pending.begin()->first == book.seq + 1) {
            book.apply(pending.begin()->second);
            pending.erase(pending.begin());
        }
    }
    void receive(Event e) {
        high = max(high, e.seq);
        if (overflow || e.seq <= book.seq) return;
        if (e.seq == book.seq + 1) {
            book.apply(e);
            drain();
        } else if (!pending.count(e.seq)) {
            if (pending.size() == capacity) {
                overflow = true;
                return;
            }
            pending.emplace(e.seq, e);
            peak = max(peak, pending.size());
        }
    }
    bool restore(const Book& snapshot) {
        if (snapshot.seq < book.seq || overflow) return false;
        book = snapshot;
        pending.erase(pending.begin(), pending.upper_bound(book.seq));
        drain();
        return true;
    }
    // After overflow only accept an authoritative image covering all lost packets.
    void reset(const Book& snapshot) {
        check(snapshot.seq >= high && snapshot.seq >= book.seq);
        book = snapshot;
        pending.clear();
        overflow = false;
    }
};

void tests() {
    Receiver r;
    r.receive({2,1,101,7});
    r.receive({2,1,101,7});
    check(r.pending.size()==1 && r.book.seq==0);
    r.receive({1,1,101,2});
    r.receive({1,1,101,2});
    r.book.verify({{1,{101,7}}},2);
    check(!r.restore(Book{}));
    r.receive({3,1,101,0});
    r.book.verify({},3);
    for (int i=5;i<=69;++i) r.receive({i,i,-99,2});
    check(r.overflow && r.peak==64 && !r.restore(r.book));
    bool rejected=false;
    try { r.reset(r.book); } catch(const runtime_error&) { rejected=true; }
    check(rejected);
}

struct Scenario { const char* name; int lost, tail; bool retransmit; };
void bench(Scenario s, bool hybrid) {
    mt19937 rng(241);
    Book source;
    Orders oracle;
    vector<double> timings;
    size_t peak=0;
    int snapshots=0, replayed=0;
    auto generate = [&]() {
        int id = int(rng()%2048);
        int qty = oracle.count(id) && rng()%5==0 ? 0 : 1+int(rng()%100);
        int tick = rng()%2 ? 101+int(rng()%20) : -100+int(rng()%20);
        Event e{source.seq+1,id,tick,qty};
        if (qty) oracle[id]={tick,qty};
        else oracle.erase(id);
        source.apply(e);
        return e;
    };
    for(int i=0;i<5000;++i) generate();
    for(int trial=0;trial<320;++trial) {
        Receiver rx;
        rx.book=source;
        vector<Event> missing, live;
        for(int i=0;i<s.lost;++i) missing.push_back(generate());
        for(int i=0;i<s.tail/2;++i) live.push_back(generate());
        Book checkpoint=source;
        for(int i=int(live.size());i<s.tail;++i) live.push_back(generate());
        // Both strategies get the same live arrivals and recovery images.
        auto begin=Clock::now();
        for(auto e:live) rx.receive(e);
        rx.receive(live.back());
        check(rx.book.seq==missing.front().seq-1);
        // Reverse replay queues all missing events except the first.
        bool image = !hybrid || !s.retransmit || rx.overflow ||
                     rx.pending.size()+missing.size()-1 > Receiver::capacity;
        if(rx.overflow) rx.reset(source);
        else if(image) check(rx.restore(checkpoint));
        else for(auto it=missing.rbegin();it!=missing.rend();++it) rx.receive(*it);
        double us=chrono::duration<double,micro>(Clock::now()-begin).count();
        rx.book.verify(oracle,live.back().seq);
        check(rx.pending.empty() && !rx.overflow);
        if(trial>=20) {
            timings.push_back(us);
            peak=max(peak,rx.peak);
            snapshots+=image;
            if(!image) replayed+=s.lost;
        }
    }
    sort(timings.begin(),timings.end());
    cout<<s.name<<','<<(hybrid?"hybrid":"snapshot")<<','<<timings[149]<<','
        <<timings[296]<<','<<peak<<','<<snapshots<<','<<replayed<<'\n';
}

#ifndef MARKETPULSE_LIBRARY
int main() {
    tests();
    cout<<"scenario,strategy,p50_us,p99_us,peak_buffer,snapshots,retransmitted_events\n";
    for(auto scenario:vector<Scenario>{{"small_gap",2,12,true},{"burst",16,48,true},
                                      {"replay_pressure",20,56,true},{"unrecoverable",8,32,false},{"overflow",8,96,true}})
        for(bool hybrid:{false,true}) bench(scenario,hybrid);
}
#endif
