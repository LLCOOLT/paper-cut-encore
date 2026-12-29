#include "jobs.h"

#include <algorithm>

namespace pce {
namespace vk {

bool Jobs::RunOne(std::unique_lock<std::mutex>& lock) {
    if (m_Queue.empty()) {
        return false;
    }
    std::function<void()> job = std::move(m_Queue.front());
    m_Queue.pop_front();
    m_Running++;
    lock.unlock();
    job();
    lock.lock();
    if (--m_Running == 0 && m_Queue.empty()) {
        m_Done.notify_all();
    }
    return true;
}

void Jobs::Add(std::function<void()> job) {
    std::lock_guard<std::mutex> guard(m_Mutex);
    if (m_Threads.empty()) {
        m_Stops = false;
        int count = std::min(std::max(static_cast<int>(std::thread::hardware_concurrency()) / 2, 1), 8);
        for (int i = 0; i < count; i++) {
            m_Threads.emplace_back([this] {
                std::unique_lock<std::mutex> lock(m_Mutex);
                while (!m_Stops) {
                    if (!RunOne(lock)) {
                        m_Work.wait(lock);
                    }
                }
            });
        }
    }
    m_Queue.push_back(std::move(job));
    m_Work.notify_one();
}

void Jobs::Finish() {
    std::unique_lock<std::mutex> lock(m_Mutex);
    while (RunOne(lock)) {
    }
    m_Done.wait(lock, [this] { return m_Running == 0 && m_Queue.empty(); });
}

void Jobs::Stop() {
    {
        std::lock_guard<std::mutex> guard(m_Mutex);
        m_Stops = true;
        m_Work.notify_all();
    }
    for (std::thread& thread : m_Threads) {
        thread.join();
    }
    m_Threads.clear();
}

}  // namespace vk
}  // namespace pce
