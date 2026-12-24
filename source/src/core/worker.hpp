#pragma once
#include <atomic>
#include <thread>
#include <utility>

namespace modmee {
// One owner (script thread). Maintenance is optional. If the previous
// pass is still busy, cancel it and leave the work for a later visit.
class Maintenance {
    std::atomic<bool> busy{false};
    std::jthread worker;
public:
    template<class Job>
    bool start(Job job) {
        if (worker.joinable()) {
            worker.request_stop();
            if (busy.load()) return false;
            worker.join();
        }
        busy.store(true);
        try {
            worker=std::jthread([this,task=std::move(job)](std::stop_token stop) mutable {
                try { task(stop); } catch (...) { /* Optional cache work. */ }
                busy.store(false);
            });
        } catch (...) {
            busy.store(false);
            return false;
        }
        return true;
    }
    void stop() {
        if (worker.joinable()) {
            worker.request_stop();
            worker.join();
        }
    }
};
}
