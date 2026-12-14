// NS4168 I2S speaker: built-in sounds and WAV clips from the gallery storage,
// played by one task on core 0.
#ifndef AUDIO_H
#define AUDIO_H

#include <Arduino.h>
#include <ArduinoJson.h>

enum AudioSound : uint8_t { SND_FINISHED = 0, SND_ERROR, SND_COOLED, SND_CLICK, SND_TIMER, SND_DOORBELL, SND_COUNT };

// Starts the task when the speaker is enabled; the save handler calls it again.
void audioInit();
// Event sounds, gated by audioSettings (enabled, per-event switch, night mute).
void audioEvent(AudioSound s);
// Tile tap; dropped while another sound plays.
void audioClick();
// Timer melody, once; not muted at night. False when it is off. Stop leaves other sounds alone.
bool audioTimer();
void audioStopTimer();
bool audioBusy();  // a sound is waiting, loading or playing
// Portal Test button: ignores the enabled switch and the night. file "" = built-in.
bool audioTest(AudioSound s, uint8_t vol, const String& file, String& err);
bool audioPlayTone(uint16_t hz, uint16_t ms, uint8_t vol);
void audioStop();
bool audioSoundByName(const String& name, AudioSound& s);
// Notification sound and speech: the enabled switch and night mute apply.
bool audioNotifyAllowed();
// sound = a built-in name (finished, error, cooled, timer, click) or a file from "Your sounds".
bool audioNotifyCheck(const String& sound, String& err);
void audioNotifySound(const String& sound, uint8_t vol);
// Plays mono PCM from PSRAM when nothing plays or waits, and frees base when done.
// Busy or failed: the caller still owns base.
enum AudioPlay : uint8_t { AUDIO_PLAY_STARTED, AUDIO_PLAY_BUSY, AUDIO_PLAY_FAILED };
AudioPlay audioPlayPcmIfIdle(void* base, int16_t* pcm, uint32_t frames, uint32_t rate, uint8_t vol);
// Runs fn on the audio task with the speaker channel closed; other sounds wait.
bool audioRunExclusive(void (*fn)(void*), void* arg);
// Volume 0..100: 0 = silent, 1..100 = -49.5..0 dB in 0.5 dB steps, under the
// board's cap. Shared by deck sounds and the AI agent's voice.
uint16_t audioGainQ15(uint8_t vol);
// A volume saved on the old linear scale (amplitude %) at the same loudness.
uint8_t audioVolumeFromLinear(uint8_t linear);

const char* audioDir();
bool audioValidName(const String& name);
// Opens a WAV and checks its header; ms = duration.
bool audioProbe(const String& name, uint32_t& rate, uint8_t& channels, uint32_t& ms, String& err);
bool audioProbeFile(const String& path, uint32_t& rate, uint8_t& channels, uint32_t& ms, String& err);
// After an upload or delete: cached file clips are dropped.
void audioFilesChanged();
void audioStatusJson(JsonObject o);
void audioFilesJson(JsonArray a);

#endif  // AUDIO_H
