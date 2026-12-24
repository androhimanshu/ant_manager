#pragma once

// Generated beeps played through pw-play / paplay / aplay (non-blocking).
namespace Sound {
bool available();
void success();  // rising two-tone
void failure();  // low double buzz
} // namespace Sound
