#pragma once

// The headset microphone, captured with Android's AAudio and mixed into the recording's sound.
namespace Mic {
// Main thread. Opens the mic at the recording's sample rate. Without the permission it only logs.
void Start(int sampleRate);
void Stop();
// Audio thread. Fills out with `frames` mono samples (silence if muted, closed or behind).
void Read(float* out, int frames, float gain);
}  // namespace Mic
