#include "mic.hpp"
#include "config.hpp"
#include "logging.hpp"

#include <aaudio/AAudio.h>

#include <algorithm>
#include <cstdint>
#include <mutex>

namespace {
AAudioStream* g_stream = nullptr;  // main thread only
int g_channels = 1;

// Ring buffer between the mic callback and the game's audio thread.
constexpr int kSize = 32768;
float g_ring[kSize];
int g_head = 0, g_count = 0;
int g_maxLag = 7200;  // oldest samples are dropped past this, so the voice stays in sync
std::mutex g_m;

aaudio_data_callback_result_t OnMic(AAudioStream*, void*, void* data, int32_t frames) {
    const float* in = static_cast<const float*>(data);
    std::lock_guard<std::mutex> lk(g_m);
    for (int i = 0; i < frames; i++) {
        g_ring[(g_head + g_count) % kSize] = in[i * g_channels];
        if (g_count < g_maxLag) g_count++;
        else g_head = (g_head + 1) % kSize;
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
}  // namespace

namespace Mic {
void Start(int sampleRate) {
    Stop();
    AAudioStreamBuilder* b = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_INPUT);
    AAudioStreamBuilder_setSampleRate(b, sampleRate);
    AAudioStreamBuilder_setChannelCount(b, 1);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setDataCallback(b, OnMic, nullptr);
    aaudio_result_t res = AAudioStreamBuilder_openStream(b, &g_stream);
    AAudioStreamBuilder_delete(b);
    if (res != AAUDIO_OK) {
        Logger.warn("could not open the mic ({}), is the permission granted?", (int)res);
        g_stream = nullptr;
        return;
    }
    g_channels = std::max(1, (int)AAudioStream_getChannelCount(g_stream));
    {
        std::lock_guard<std::mutex> lk(g_m);
        g_head = g_count = 0;
        g_maxLag = std::clamp(sampleRate * 3 / 20, 1024, kSize);  // 150 ms
    }
    if (AAudioStream_getFormat(g_stream) != AAUDIO_FORMAT_PCM_FLOAT || AAudioStream_requestStart(g_stream) != AAUDIO_OK) {
        Logger.warn("could not start the mic");
        Stop();
        return;
    }
    Logger.info("mic recording");
}

void Stop() {
    if (!g_stream) return;
    AAudioStream_requestStop(g_stream);
    AAudioStream_close(g_stream);
    g_stream = nullptr;
    std::lock_guard<std::mutex> lk(g_m);
    g_head = g_count = 0;
}

void Read(float* out, int frames, float gain) {
    std::lock_guard<std::mutex> lk(g_m);
    bool muted = Cfg().micMuted;
    for (int i = 0; i < frames; i++) {
        float s = 0.0f;
        if (g_count > 0) {
            s = g_ring[g_head];
            g_head = (g_head + 1) % kSize;
            g_count--;
        }
        out[i] = muted ? 0.0f : s * gain;
    }
}
}  // namespace Mic
