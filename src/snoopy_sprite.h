#ifndef CLOCKUI_SNOOPY_SPRITE_H
#define CLOCKUI_SNOOPY_SPRITE_H

#include <filesystem>
#include <memory>

#include <grvl/Painter.h>
#include <grvl/component/Component.h>

/*
 * The Snoopy clips of the Snoopy clock face, made by scripts/gen_snoopy.py into romfs/snoopy/*.spr.
 *
 * A clip is not kept in memory. The file is read one frame at a time: the frame on the screen is
 * LZ4 decoded into a single ARGB4444 image, which is replaced when the next frame is due (12 times a
 * second) and freed when the clip ends. Between clips nothing is decoded and no frames are requested, so
 * the UI idles as it does on any other screen.
 *
 * A clip is played a moment after the screen is shown, and then about every 5 minutes (4 to 6) while it stays
 * open, in a shuffled order. A tap on the clock plays one at once. Use it from XML as
 * <snoopySprite id="snoopy" x="0" y="0" width="720" height="720" />
 * where x and y are where the square of the clip is put on the screen.
 */
class SnoopySprite : public grvl::Component {
public:
	static constexpr const char *name = "SnoopySprite";

	SnoopySprite();

	static SnoopySprite *BuildFromXML(grvl::XmlElement xml);

	void Draw(grvl::Painter &painter, int32_t ParentX, int32_t ParentY) override;

	struct State;

private:
	std::shared_ptr<State> state;
};

/*
 * 1 normally. CLOCKUI_SNOOPY_TIME_SCALE=60 makes the waits of the Snoopy face 60 times shorter (not the frame
 * rate of a clip, nor the length of a fade), to try it out without waiting for an hour.
 */
double snoopy_time_scale();

/* The folder of the .spr files. Call before the XML is built. */
void snoopy_sprite_init(const std::filesystem::path &dir);

/* Plays a clip as soon as the Snoopy face is drawn next, in place of the one that is playing. For JavaScript as SnoopyPlay(). */
void snoopy_sprite_play();

/* True while a clip is playing, when the main loop should keep the pace of the clip and not of the idle UI */
bool snoopy_sprite_playing();

/* Called on every frame of the main loop: frees the clip of a screen that has been left */
void snoopy_sprite_poll();

#endif /* CLOCKUI_SNOOPY_SPRITE_H */
