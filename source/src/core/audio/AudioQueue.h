/*
 * Xournal++
 *
 * Queue to connect an audio producer and an audio consumer
 *
 * @author Xournal++ Team
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <limits>
#include <mutex>
#include <utility>

#include "util/safe_casts.h"  // for as_signed

template <typename T>
class AudioQueue {
public:
    void reset() {
        std::lock_guard<std::mutex> lock(internalLock);
        this->streamEnd = false;
        internalQueue.clear();

        this->sampleRate = -1;
        this->channels = 0;
    }

    bool empty() {
        std::lock_guard<std::mutex> lock(internalLock);
        return internalQueue.empty();
    }

    size_t size() {
        std::lock_guard<std::mutex> lock(internalLock);
        return internalQueue.size();
    }

    template <typename Iter>
    void emplace(Iter begI, Iter endI) {
        std::lock_guard<std::mutex> lock(internalLock);
        if (streamEnd) {
            return;
        }
        std::move(begI, endI, std::front_inserter(internalQueue));

        this->pushLockCondition.notify_one();
    }

    template <typename InsertIter>
    InsertIter pop(InsertIter insertIter, size_t nSamples) {
        std::lock_guard<std::mutex> lock(internalLock);

        if (this->channels == 0) {
            return insertIter;
        }

        const auto available = std::min(nSamples, internalQueue.size());
        const auto returnBufferLength = available - available % this->channels;
        auto begI = rbegin(internalQueue);
        auto endI = std::next(begI, as_signed(returnBufferLength));

        auto ret = std::move(begI, endI, insertIter);
        internalQueue.erase(endI.base(), begI.base());

        this->popLockCondition.notify_one();
        return ret;
    }

    void signalEndOfStream() {
        std::lock_guard<std::mutex> lock(internalLock);
        this->streamEnd = true;
        this->pushLockCondition.notify_all();
        this->popLockCondition.notify_all();
    }

    // The queue state and both waits share one mutex, so stopping between
    // checking a predicate and going to sleep cannot lose the final wakeup.
    [[nodiscard]] bool waitForProducer(size_t blockSize) {
        std::unique_lock lock(internalLock);
        pushLockCondition.wait(lock, [&] { return streamEnd || internalQueue.size() >= blockSize; });
        // At EOF drain any remaining complete frames, even a partial block.
        return channels != 0 && internalQueue.size() >= channels;
    }

    [[nodiscard]] bool waitForConsumer(size_t capacity) {
        std::unique_lock lock(internalLock);
        popLockCondition.wait(lock, [&] { return streamEnd || internalQueue.size() < capacity; });
        return !streamEnd;
    }

    bool hasStreamEnded() {
        std::lock_guard<std::mutex> lock(internalLock);
        return this->streamEnd;
    }

    void setAudioAttributes(double lSampleRate, unsigned int lChannels) {
        std::lock_guard<std::mutex> lock(internalLock);
        this->sampleRate = lSampleRate;
        this->channels = lChannels;
    }

    /**
     * @return a pair of the sample rate and the channel count,
     * std::pair<>::first is the sample rate and std::pair<>::second the channel count.
     * Todo (readability, type-safety): create a struct AudioAttributes; remove this comment
     */

    [[nodiscard]] std::pair<double, int> getAudioAttributes() {
        std::lock_guard<std::mutex> lock(internalLock);
        return {this->sampleRate, this->channels};
    }

private:
    std::mutex internalLock;

    std::deque<T> internalQueue;

    std::condition_variable pushLockCondition;
    std::condition_variable popLockCondition;

    double sampleRate{std::numeric_limits<double>::quiet_NaN()};
    uint32_t channels{0};

    bool streamEnd{false};
};
