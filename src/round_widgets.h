#ifndef CLOCKUI_ROUND_WIDGETS_H
#define CLOCKUI_ROUND_WIDGETS_H

#include <grvl/Painter.h>
#include <grvl/component/ProgressBar.h>
#include <grvl/component/Slider.h>

/*
 * grvl's ProgressBar and Slider draw their bars as plain rectangles. These two behave exactly like
 * them, in XML and in JavaScript, but round both ends of the track and of the filled part:
 *
 * <roundProgressBar ... />  takes the attributes of <progressBar>
 * <roundSlider ... />       takes the attributes of <slider>
 *
 * The ends are half circles, as high as the bar. A slider that is not horizontal, has no image, or is not
 * continuous is drawn by grvl as usual.
 *
 * The slider also has a `value` property in JavaScript, which grvl's slider lacks.
 */
class RoundProgressBar : public grvl::ProgressBar {
public:
	static constexpr const char *name = "RoundProgressBar";

	static RoundProgressBar *BuildFromXML(grvl::XmlElement xml);

	void Draw(grvl::Painter &painter, int32_t ParentRenderX, int32_t ParentRenderY) override;
};

class RoundSlider : public grvl::Slider {
public:
	static constexpr const char *name = "RoundSlider";

	static RoundSlider *BuildFromXML(grvl::XmlElement xml);

	void Draw(grvl::Painter &painter, int32_t ParentRenderX, int32_t ParentRenderY) override;
	void PopulateJavaScriptObject(grvl::JSObjectBuilder &builder) override;
};

#endif /* CLOCKUI_ROUND_WIDGETS_H */
