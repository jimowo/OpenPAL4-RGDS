#pragma once
#include "core/base/frame_worker.h"
#include <algorithm>
#include <utility>
#include <atomic>
#include <vector>
namespace pal4::portable {
// Only tank records and their private stream buffers are simulated here.
// Emitters, shared RNG, nested objects and camera work stay on the caller.
class ParticleJobs {
    struct Job {void* owner; double delta; void (*run)(void*,double);};
    struct Batch {
        std::vector<Job> jobs;
        std::atomic<std::size_t> next{};
        FrameWorker a{"RGDS-Tank1"},b{"RGDS-Tank2"},c{"RGDS-Tank3"};
        void Consume(){
            for(;;){
                auto i=next.fetch_add(1,std::memory_order_relaxed);
                if(i>=jobs.size())return;
                auto& j=jobs[i];j.run(j.owner,j.delta);
            }
        }
        void Join(){
            std::exception_ptr failure;
            for(auto* worker:{&a,&b,&c})try{worker->Wait();}catch(...){if(!failure)failure=std::current_exception();}
            jobs.clear();
            if(failure)std::rethrow_exception(failure);
        }
    };
    inline static thread_local Batch* running_{};
    inline static thread_local ParticleJobs* active_{};
    ParticleJobs* previous_=active_;
    std::vector<Job> jobs_;
public:
    static void Sync(){
        if(auto* b=std::exchange(running_,nullptr))b->Join();
    }
    ParticleJobs(){Sync();active_=this;}
    ~ParticleJobs(){active_=previous_;}
    static void BeforeEmit(void* owner){
        for(auto* p=active_;p;p=p->previous_){
            auto& jobs=p->jobs_;
            const auto it=std::find_if(jobs.begin(),jobs.end(),[=](const auto& j){return j.owner==owner;});
            if(it==jobs.end())continue;
            const Job job=*it;
            jobs.erase(it);
            job.run(job.owner,job.delta);
        }
    }
    static bool Queue(void* owner,double delta,void (*run)(void*,double)){
        if(!active_)return false;
        active_->jobs_.push_back({owner,delta,run});
        return true;
    }
    static void Retire(void* owner) noexcept {
        try{Sync();}catch(...){}
        for(auto* p=active_;p;p=p->previous_)
            std::erase_if(p->jobs_,[=](auto& j){return j.owner==owner;});
    }
    void Flush(){
        if(jobs_.empty())return;
        Sync();
        if(jobs_.size()<3 || previous_ || !FrameWorker::Enabled()){
            for(auto& j:jobs_)j.run(j.owner,j.delta);
            return;
        }
        static thread_local Batch batch;
        batch.jobs.swap(jobs_);
        batch.next.store(0,std::memory_order_relaxed);
        running_=&batch;
        try{
            auto task=[work=&batch]{work->Consume();};
            if(!batch.a.Submit(task)){batch.Consume();Sync();return;}
            batch.b.Submit(task);
            batch.c.Submit(task);
        }catch(...){Sync();throw;}
    }
};
}
