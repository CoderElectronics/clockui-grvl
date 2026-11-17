#ifndef ALARM_CLOCK_ANALOG_HANDS_H
#define ALARM_CLOCK_ANALOG_HANDS_H

#include <grvl/Painter.h>
#include <grvl/component/Component.h>

/*
 * The hands of the analog clock face, anti-aliased and drawn from the wall clock on
 * every frame, so the second hand sweeps smoothly. The dial itself is an image.
 *
 * The hands pivot at the centre of the component. Use it from XML as
 * <analogHands id="hands" x="0" y="0" width="720" height="628" />
 */
class AnalogHands : public grvl::Component {
public:
	static constexpr const char *name = "AnalogHands";

	AnalogHands() = default;

	static AnalogHands *BuildFromXML(grvl::XmlElement xml);

	void Draw(grvl::Painter &painter, int32_t ParentX, int32_t ParentY) override;
};

#endif /* ALARM_CLOCK_ANALOG_HANDS_H */
