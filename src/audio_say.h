// Notification speech: Home Assistant text-to-speech fetched as WAV and played
// on the speaker, one line after another.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

constexpr size_t AUDIO_SAY_MAX = 400;  // bytes of text

// Queues a line; false with err when the queue is full or the worker cannot start.
bool audioSay(const String& text, uint8_t vol, String& err);
void audioSayStatusJson(JsonObject o);
