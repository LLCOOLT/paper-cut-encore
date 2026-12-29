#pragma once
// A few threads that turn the game's textures into what the graphics card reads.

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace pce {
namespace vk {

class Jobs {
public:
    ~Jobs() { Stop(); }
    void Add(std::function<void()> job);
    /** Works along until everything that was added is done. */
    void Finish();
    void Stop();

private:
    bool RunOne(std::unique_lock<std::mutex>& lock);

    std::mutex m_Mutex;
    std::condition_variable m_Work;
    std::condition_variable m_Done;
    std::deque<std::function<void()>> m_Queue;
    std::vector<std::thread> m_Threads;
    int m_Running = 0;
    bool m_Stops = false;
};

}  // namespace vk
}  // namespace pce
