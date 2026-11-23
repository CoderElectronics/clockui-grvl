#ifndef CLOCKUI_CONFIG_H
#define CLOCKUI_CONFIG_H

#include <filesystem>

/*
 * The file that keeps the alarms and the settings between runs. It is JSON, read and written with nlohmann/json,
 * and callbacks.js decides what is in it. Two functions are added to JavaScript:
 *
 *   ReadConfigFile()          the text of the file, or "" when there is none or it is not valid JSON
 *   WriteConfigFile(text)     parses the text, so that nothing invalid is written, and saves it nicely formatted.
 *                             Returns whether that worked. The file is replaced in one step, so a crash or a
 *                             power cut does not leave half of it.
 */
void config_init(const std::filesystem::path &file);

/* The folder that the executable is in, where config.json and platform.json are */
std::filesystem::path executable_dir();

/*
 * Where the file is: $CLOCKUI_CONFIG, else config.json in the folder of the executable
 */
std::filesystem::path config_default_path();

#endif /* CLOCKUI_CONFIG_H */
