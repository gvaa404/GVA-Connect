#pragma once

namespace Log {
enum class Event { Startup, Shutdown, SettingsError, PlaybackError, LinkStarted, LinkEnded, Ready };
void record(Event event);
}
