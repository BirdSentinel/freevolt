#pragma once
#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
namespace fr {
// A persistent worker for a frozen frame. The caller must join the frame with
// finish() before changing any referenced data or using the graphics queue.
class FrameWorker {
    std::mutex mutex;
    std::condition_variable wake, complete;
    std::function<void()> work;
    std::exception_ptr error;
    bool requested = false, running = false, stopping = false;
    std::thread thread;
    void run() {
        std::unique_lock<std::mutex> lock(mutex);
        for (;;) {
            wake.wait(lock, [&] { return requested || stopping; });
            if (stopping && !requested)
                return;
            requested = false;
            running = true;
            lock.unlock();
            std::exception_ptr failure;
            try {
                work();
            } catch (...) {
                failure = std::current_exception();
            }
            lock.lock();
            error = failure;
            running = false;
            complete.notify_one();
        }
    }

  public:
    explicit FrameWorker(std::function<void()> task) : work(std::move(task)), thread([this] { run(); }) {}
    ~FrameWorker() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_one();
        thread.join();
    }
    FrameWorker(const FrameWorker&) = delete;
    FrameWorker& operator=(const FrameWorker&) = delete;
    void start() {
        std::unique_lock<std::mutex> lock(mutex);
        complete.wait(lock, [&] { return !requested && !running; });
        error = nullptr;
        requested = true;
        wake.notify_one();
    }
    void finish() {
        std::unique_lock<std::mutex> lock(mutex);
        complete.wait(lock, [&] { return !requested && !running; });
        auto failure = error;
        error = nullptr;
        lock.unlock();
        if (failure)
            std::rethrow_exception(failure);
    }
};
} // namespace fr
