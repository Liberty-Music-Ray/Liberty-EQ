#pragma once
// State shared between the audio processor and the window of one plugin instance:
// analyzer sample rings, meters, dynamic-slot readouts. Standard library only.
//
// The processor creates one SharedState per instance and sends its id to the controller
// in a message; the controller looks it up here. Everything the audio thread writes is
// lock-free; the registry itself is only touched from non-audio threads.
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "eq_params.h"

namespace liberty { namespace eq {

class SampleRing
{
public:
    SampleRing() : buf_ (kSize, 0.0f) {}
    // Audio thread.
    void push (float v)
    {
        const uint64_t w = write_.load (std::memory_order_relaxed);
        buf_[(size_t) (w & (kSize - 1))] = v;
        write_.store (w + 1, std::memory_order_release);
    }
    // GUI thread: copies the newest n samples (oldest first). Returns false if fewer than n exist yet.
    bool latest (float* dst, int n) const
    {
        const uint64_t w = write_.load (std::memory_order_acquire);
        if (w < (uint64_t) n) return false;
        for (int i = 0; i < n; ++i) dst[i] = buf_[(size_t) ((w - (uint64_t) n + (uint64_t) i) & (kSize - 1))];
        return true;
    }
    uint64_t written() const { return write_.load (std::memory_order_acquire); }
    static constexpr uint64_t kSize = 1 << 16;
private:
    std::vector<float> buf_;
    std::atomic<uint64_t> write_ { 0 };
};

struct SharedState
{
    SampleRing inRing, outRing; // mono sums before and after the EQ
    std::atomic<float> inPeak { 0 }, outPeak { 0 }, correlation { 0 };
    std::atomic<float> dynOffsetDb[kDynSlots];
    std::atomic<float> autoGainDb { 0 };
    std::atomic<int> phaseMode { 0 };
    std::atomic<double> sampleRate { 48000.0 };
    std::atomic<int> latencySamples { 0 };
    uint32_t id = 0;
    SharedState() { for (auto& d : dynOffsetDb) d.store (0); }
};

class SharedRegistry
{
public:
    static SharedRegistry& instance()
    {
        static SharedRegistry r;
        return r;
    }
    std::shared_ptr<SharedState> create()
    {
        std::lock_guard<std::mutex> lock (m_);
        auto s = std::make_shared<SharedState>();
        s->id = ++counter_;
        map_[s->id] = s;
        return s;
    }
    std::shared_ptr<SharedState> find (uint32_t id)
    {
        std::lock_guard<std::mutex> lock (m_);
        auto it = map_.find (id);
        return it == map_.end() ? nullptr : it->second.lock();
    }
    void purge()
    {
        std::lock_guard<std::mutex> lock (m_);
        for (auto it = map_.begin(); it != map_.end();) it = it->second.expired() ? map_.erase (it) : std::next (it);
    }
private:
    std::mutex m_;
    std::map<uint32_t, std::weak_ptr<SharedState>> map_;
    uint32_t counter_ = 0;
};

}} // namespace liberty::eq
