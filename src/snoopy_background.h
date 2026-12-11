#ifndef CLOCKUI_SNOOPY_BACKGROUND_H
#define CLOCKUI_SNOOPY_BACKGROUND_H

#include <filesystem>
#include <memory>

#include <grvl/Painter.h>
#include <grvl/component/Component.h>

/*
 * The background pattern of the Snoopy clock face. The folder has one 720x720 picture per colourway (made by
 * scripts/gen_snoopy.py). One is picked at random every time the face is shown (the one before is never picked again right away), and about every hour the
 * background crossfades to another one, in a shuffled order that does not repeat until all have been shown.
 *
 * Only the picture on the screen is in memory: 2 MB. During the 2.5 s of a fade the next picture and the blended
 * frame are held as well, and are freed after it. The rest of the time the picture is a plain copy of rows.
 *
 * <snoopyBackground id="snoopy_bg" x="0" y="0" width="720" height="720" />
 */
class SnoopyBackground : public grvl::Component {
public:
	static constexpr const char *name = "SnoopyBackground";

	SnoopyBackground();

	static SnoopyBackground *BuildFromXML(grvl::XmlElement xml);

	void Draw(grvl::Painter &painter, int32_t ParentX, int32_t ParentY) override;

	struct State;

private:
	std::shared_ptr<State> state;
};

/* The folder of the .png files. Call before the XML is built. */
void snoopy_background_init(const std::filesystem::path &dir);

/* True during a fade, when the main loop should pace itself for animation */
bool snoopy_background_fading();

/* Called on every frame of the main loop: ends the fade of a screen that has been left */
void snoopy_background_poll();

#endif /* CLOCKUI_SNOOPY_BACKGROUND_H */
