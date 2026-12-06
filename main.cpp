#include <algorithm>
#include <charconv>
#include <cstdint>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <queue>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

using Tick = std::int64_t;
struct Job { Tick at, duration; std::string tenant, id; };
struct Active {
    Tick finish; std::string tenant;
    bool operator>(const Active& rhs) const {
        return std::tie(finish, tenant) > std::tie(rhs.finish, rhs.tenant);
    }
};
struct Stats { std::vector<Tick> waits; Tick end = 0; };
struct Report { Stats all; std::map<std::string, Stats> tenants; };

Tick number(const std::string& text, Tick low, Tick high) {
    Tick n = 0;
    const auto out = std::from_chars(text.data(), text.data()+text.size(), n);
    if (out.ec != std::errc{} || out.ptr != text.data()+text.size() || n<low || n>high)
        throw std::runtime_error("invalid number: " + text);
    return n;
}
bool token(const std::string& s) {
    return !s.empty() && s.size()<=80 && s.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") == std::string::npos;
}
std::vector<Job> read_jobs(std::istream& in) {
    std::vector<Job> jobs;
    std::map<std::string, bool> ids;
    std::string line;
    std::size_t line_no = 0;
    while (std::getline(in,line)) {
        ++line_no;
        if (!line.empty() && line.back()=='\r') line.pop_back();
        if (line_no==1) {
            if (line!="arrival,tenant,job,duration") throw std::runtime_error("invalid header");
            continue;
        }
        try {
            const auto a=line.find(',');
            const auto b=a==std::string::npos?a:line.find(',',a+1);
            const auto c=b==std::string::npos?b:line.find(',',b+1);
            if (c==std::string::npos || line.find(',',c+1)!=std::string::npos)
                throw std::runtime_error("expected four unquoted fields");
            auto tenant=line.substr(a+1,b-a-1), id=line.substr(b+1,c-b-1);
            if (!token(tenant) || !token(id)) throw std::runtime_error("invalid tenant or job ID");
            if (!ids.emplace(id,true).second) throw std::runtime_error("duplicate job ID: "+id);
            jobs.push_back({number(line.substr(0,a),0,1000000000),number(line.substr(c+1),1,1000000000),tenant,id});
            if (jobs.size()>100000) throw std::runtime_error("trace exceeds 100000 jobs");
        } catch (const std::runtime_error& e) {
            throw std::runtime_error("line "+std::to_string(line_no)+": "+e.what());
        }
    }
    if (in.bad()) throw std::runtime_error("failed to read trace");
    if (jobs.empty()) throw std::runtime_error("trace must contain at least one job");
    std::stable_sort(jobs.begin(),jobs.end(),[](const Job& a,const Job& b){return a.at<b.at;});
    return jobs;
}

Report run(const std::vector<Job>& jobs, std::size_t workers, bool fair) {
    struct Bucket { std::deque<std::size_t> pending; std::size_t running=0, served=0; };
    using Key = std::tuple<std::size_t,std::size_t,std::size_t,std::string>;
    std::map<std::string,Bucket> buckets;
    std::deque<std::size_t> fifo;
    std::priority_queue<Active,std::vector<Active>,std::greater<Active>> active;
    std::priority_queue<Key,std::vector<Key>,std::greater<Key>> eligible;
    auto refresh=[&](const std::string& tenant) {
        auto& b=buckets.at(tenant);
        if (!b.pending.empty()) eligible.emplace(b.running,b.served,b.pending.front(),tenant);
    };
    Report report;
    std::size_t next=0, waiting=0;
    Tick now=0;
    while(next<jobs.size() || waiting || !active.empty()) {
        while(!active.empty() && active.top().finish==now) {
            if(fair) {
                const auto tenant=active.top().tenant;
                --buckets.at(tenant).running;
                refresh(tenant);
            }
            active.pop();
        }
        while(next<jobs.size() && jobs[next].at==now) {
            if(fair) {
                auto& b=buckets[jobs[next].tenant];
                const bool first=b.pending.empty();
                b.pending.push_back(next);
                if(first) refresh(jobs[next].tenant);
            } else fifo.push_back(next);
            ++waiting;
            ++next;
        }
        while(waiting && active.size()<workers) {
            std::size_t selected;
            if(fair) {
                while(true) {
                    const auto [running,served,front,tenant]=eligible.top();
                    eligible.pop();
                    auto& b=buckets.at(tenant);
                    if(b.pending.empty() || b.pending.front()!=front ||
                       b.running!=running || b.served!=served) continue;
                    selected=front;
                    b.pending.pop_front();
                    ++b.running;
                    ++b.served;
                    refresh(tenant);
                    break;
                }
            } else {
                selected=fifo.front();
                fifo.pop_front();
            }
            --waiting;
            const auto& job=jobs[selected];
            const auto finish=now+job.duration;
            auto& stat=report.tenants[job.tenant];
            stat.waits.push_back(now-job.at);
            stat.end=std::max(stat.end,finish);
            report.all.waits.push_back(now-job.at);
            report.all.end=std::max(report.all.end,finish);
            active.push({finish,job.tenant});
        }
        const auto no_event=std::numeric_limits<Tick>::max();
        const auto end=active.empty()?no_event:active.top().finish;
        const auto arrival=next==jobs.size()?no_event:jobs[next].at;
        now=std::min(end,arrival);
    }
    return report;
}

void show(const std::string& policy, const std::string& tenant, Stats stats) {
    std::sort(stats.waits.begin(),stats.waits.end());
    auto p=[&](std::size_t percentile){return stats.waits[(stats.waits.size()*percentile+99)/100-1];};
    std::cout << policy << ',' << tenant << ',' << stats.waits.size() << ',' << p(50)
              << ',' << p(95) << ',' << stats.waits.back() << ',' << stats.end << '\n';
}

int main(int argc, char** argv) {
    if(argc==2 && std::string(argv[1])=="--help") {
        std::cout << "Usage: quota-window-sim <trace.csv> <workers> [compare|fair|fifo]\n";
        return 0;
    }
    try {
        if(argc<3 || argc>4) throw std::runtime_error("use --help for syntax");
        const auto workers=static_cast<std::size_t>(number(argv[2],1,100000));
        const std::string policy=argc==4?argv[3]:"compare";
        if(policy!="compare" && policy!="fair" && policy!="fifo")
            throw std::runtime_error("policy must be compare, fair or fifo");
        std::ifstream trace(argv[1]);
        if(!trace) throw std::runtime_error("cannot open trace");
        const auto jobs=read_jobs(trace);
        std::cout << "policy,scope,jobs,p50_wait,p95_wait,max_wait,last_finish\n";
        for(const std::string name : {"fifo","fair"}) {
            if(policy!="compare" && policy!=name) continue;
            const Report report=run(jobs,workers,name=="fair");
            show(name,"all",report.all);
            for(const auto& [tenant,stats]:report.tenants) show(name,"tenant:"+tenant,stats);
        }
        return 0;
    } catch(const std::exception& e) {
        std::cerr << "quota-window-sim: " << e.what() << '\n';
        return 2;
    }
}
