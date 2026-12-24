#pragma once
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>

namespace modmee {
// File work that must not stop the game (0.42.3). One thread; the jobs run one after the other in the order they were
// given. A job reads and writes files and memory of its own, never the game: natives, the game's memory and everything
// the editor works on stay with the script thread. What a job made is handed over in an object both sides hold: the job
// sets that object's state last, the script thread looks at it in a later tick and takes the result then.
class FileLane {
    std::mutex mx;
    std::condition_variable wake, rest;
    std::deque<std::function<void()>> jobs;
    bool busy=false, closing=false;
    std::thread thread;
    void (*const start)();

    void run() {
        if (start) start();
        std::unique_lock lock(mx);
        for (;;) {
            wake.wait(lock,[&]{ return closing || !jobs.empty(); });
            if (jobs.empty()) return;
            auto job=std::move(jobs.front());
            jobs.pop_front();
            busy=true;
            lock.unlock();
            try { job(); } catch (...) { /* its state says that nothing was made */ }
            job=nullptr;
            lock.lock();
            busy=false;
            rest.notify_all();
        }
    }
public:
    // at_start runs once on the lane's own thread (its priority).
    explicit FileLane(void (*at_start)()=nullptr) : start(at_start) {}
    FileLane(const FileLane&)=delete;
    FileLane& operator=(const FileLane&)=delete;

    // False: there is no thread (any more). The caller does the work itself then.
    bool give(std::function<void()> job) {
        std::lock_guard lock(mx);
        if (closing) return false;
        try {
            if (!thread.joinable()) thread=std::thread([this]{ run(); });
            jobs.push_back(std::move(job));
        } catch (...) { return false; }
        wake.notify_one();
        return true;
    }
    // Everything given so far is done when it returns.
    void wait() {
        std::unique_lock lock(mx);
        rest.wait(lock,[&]{ return jobs.empty() && !busy; });
    }
    // Before the code of the jobs goes away: what was given is done, then the thread ends.
    void stop() {
        {
            std::lock_guard lock(mx);
            closing=true;
        }
        wake.notify_all();
        if (thread.joinable()) thread.join();
    }
};
}
