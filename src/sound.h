#ifndef CLOCKUI_SOUND_H
#define CLOCKUI_SOUND_H

#include <filesystem>

/*
 * Opens every .wav, .mp3 and .flac in `dir` and adds these functions to JavaScript, where the name of a
 * sound is its file name without the extension. The volume is 0 to 100. A .wav is meant for a short effect
 * and is decoded up front, the other two are meant for music and are streamed.
 *
 *   PlaySound(name, volume = 100)                          from the start
 *   FadeInSound(name, ms, volume = 100)                    from silence, or at once for 0 ms. Carries on where
 *                                                          StopSound() left it.
 *   FadeOutSound(name, ms)                                 to silence, then stops, keeping the position
 *   SetSoundVolume(name, volume)
 *   StopSound(name)                                        keeps the position
 *   SoundLength(name), SoundPosition(name)                 in seconds
 *   SoundAtEnd(name)                                       a sound has played to its end
 *   SeekSound(name, seconds)
 *
 * Without an audio device, or with a name that has no file, the functions do nothing.
 */
void sound_init(const std::filesystem::path &dir);
void sound_shutdown();

#endif /* CLOCKUI_SOUND_H */
