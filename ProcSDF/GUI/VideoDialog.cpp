#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/VideoDialog.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "ImGUI/imgui_internal.h"
#include "Common/Timeline.h"
#include "Common/VideoFile.h"
#include "GUI/Field.h"
#include "GUI/GUI.h"
#include "GUI/ItemFinder.h"
#include "GUI/MotionCard.h"
#include "GUI/Theme.h"
#include "Rendering/Renderer.h"
#include "Scene/Scene.h"

static const char* const TITLE = "Save as video";
static const float WIDTH = 700.0f;
static const float HEIGHT = 346.0f;
static const float COLUMN_GAP = 24.0f;
static const ImVec2 PREVIEW_SIZE(320.0f, 320.0f);
// No video gets longer than this many seconds, unless one loop already is.
static const float LONGEST_VIDEO = 120.0f;
static const int MOST_LOOPS = 20;

struct Shape
{
	const char* m_name;
	int m_width;
	int m_height;
};
static const Shape SHAPES[] = { { "Square", 1080, 1080 }, { "Portrait", 1080, 1920 }, { "Landscape", 1920, 1080 } };

struct Quality
{
	const char* m_name;
	int m_samples;
	const char* m_description;
};
static const Quality QUALITIES[] = {
	{ "Quick", 16, "Soft shadows and blurry reflections look a bit grainy." },
	{ "Good", 32, "Looks good for almost everything." },
	{ "Best", 128, "Very smooth, but it takes four times as long as Good." },
};

enum class Step
{
	CHOOSING,
	WORKING,
	DONE,
	FAILED
};
static Step s_step = Step::CHOOSING;
static bool s_mustOpen = false;
static bool s_isOpen = false;
static bool s_isTiny = false;

static int s_shape = 0;
static int s_quality = 1;
static int s_framesPerSecond = 30;
static int s_loops = 1;

static int s_doneFrames = 0;
// Without the time that the page was hidden, because nothing happens then.
static float s_workedSeconds = 0.0f;
static float s_shownSecondsLeft = 0.0f;

bool VideoDialog::isAvailable()
{
	return VideoFile::isAvailable(30);
}

void VideoDialog::open()
{
	s_mustOpen = true;
}

bool VideoDialog::isOpen()
{
	return s_isOpen;
}

void VideoDialog::makeTinyVideos()
{
	s_isTiny = true;
}

static ImVec2 getPreviewSize()
{
	const ImVec2 l_size((float)SHAPES[s_shape].m_width, (float)SHAPES[s_shape].m_height);
	return l_size * std::min(PREVIEW_SIZE.x / l_size.x, PREVIEW_SIZE.y / l_size.y);
}

void VideoDialog::changePictureSize(int& p_width, int& p_height)
{
	if (s_isOpen)
	{
		const ImVec2 l_size = getPreviewSize() * ImGui::GetIO().DisplayFramebufferScale;
		p_width = std::max((int)std::lround(l_size.x), 1);
		p_height = std::max((int)std::lround(l_size.y), 1);
	}
}

// MAKING IT

static int getFrameCount()
{
	return std::max((int)std::lround(Timeline::getLength() * s_framesPerSecond), 1);
}

static int getMostLoops()
{
	return std::min(std::max((int)(LONGEST_VIDEO / Timeline::getLength()), 1), MOST_LOOPS);
}

static void startVideo()
{
	const int l_frameCount = getFrameCount(), l_shrink = s_isTiny ? 10 : 1;
	Export l_export;
	l_export.m_width = SHAPES[s_shape].m_width / l_shrink;
	l_export.m_height = SHAPES[s_shape].m_height / l_shrink;
	l_export.m_samples = s_isTiny ? 1 : QUALITIES[s_quality].m_samples;
	for (int i = 0; i < l_frameCount; i++)
	{
		// The end of the loop is also its start, so it doesn't get a frame.
		l_export.m_moments.push_back((float)i / l_frameCount);
	}
	l_export.m_onFrame = [](int p_frame, const std::vector<unsigned char>& p_pixels) {
		VideoFile::addFrame(p_pixels);
		s_doneFrames = p_frame + 1;
	};
	l_export.m_isReady = VideoFile::isReady;

	if (Renderer::getSingleton()->startExport(l_export))
	{
		VideoFile::start(l_export.m_width, l_export.m_height, s_framesPerSecond, l_frameCount, s_loops);
		s_step = Step::WORKING;
		s_doneFrames = 0;
		s_workedSeconds = 0.0f;
		s_shownSecondsLeft = 0.0f;
	}
}

static void stopVideo(Step p_nextStep)
{
	Renderer::getSingleton()->cancelExport();
	VideoFile::cancel();
	s_step = p_nextStep;
}

// Goes on to the next step when the video is done or can't be finished.
static void watchVideo()
{
	// The picture shows the frames of the video now, and those have to keep coming.
	Timeline::hold();
	GUI::getSingleton()->keepAwake();
	// Longer frames than this mean that nobody looked at the page.
	s_workedSeconds += std::min(ImGui::GetIO().DeltaTime, 2.0f);

	const VideoFile::State l_state = VideoFile::getState();
	if (l_state == VideoFile::State::DONE)
	{
		VideoFile::download();
		s_step = Step::DONE;
	}
	else if (l_state == VideoFile::State::FAILED)
	{
		stopVideo(Step::FAILED);
	}
	else if (!Renderer::getSingleton()->isExporting() && s_doneFrames < getFrameCount())
	{
		// Another scene was opened, for instance by dropping a file on the page.
		stopVideo(Step::CHOOSING);
	}
}

// PARTS OF THE DIALOG

static void drawText(const std::string& p_text, ImU32 p_color = theme::QUIET)
{
	ImGui::PushStyleColor(ImGuiCol_Text, p_color);
	ImGui::PushTextWrapPos(0.0f);
	ImGui::TextUnformatted(p_text.c_str());
	ImGui::PopTextWrapPos();
	ImGui::PopStyleColor();
}

static void drawTitle(const std::string& p_text)
{
	theme::pushFont(theme::Font::TITLE);
	drawText(p_text, theme::TEXT);
	theme::popFont();
}

static void moveCamera(float p_side)
{
	const ImGuiIO& l_io = ImGui::GetIO();
	Camera& l_camera = Scene::getSingleton()->m_camera;
	if (ImGui::IsItemActive())
	{
		const ImVec2 l_move = l_io.MouseDelta / p_side;
		if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && !l_io.KeyShift)
		{
			l_camera.orbit(l_move.x, l_move.y);
		}
		else
		{
			l_camera.pan(l_move.x, l_move.y, Scene::getSingleton()->getSettingNumber("camera", "focal"));
		}
	}
	if (ImGui::IsItemHovered() && l_io.MouseWheel != 0.0f)
	{
		l_camera.zoom(std::pow(0.9f, l_io.MouseWheel));
	}
}

// The picture in the shape of the video, or the frame that is being made. The camera can still be moved here.
static void drawPreview()
{
	const Renderer* l_renderer = Renderer::getSingleton();
	const ImVec2 l_corner = ImGui::GetCursorScreenPos(), l_target = getPreviewSize();
	const ImVec2 l_size(theme::spring(ImGui::GetID("width"), l_target.x, l_target.x), theme::spring(ImGui::GetID("height"), l_target.y, l_target.y));
	const ImRect l_rect(l_corner + (PREVIEW_SIZE - l_size) * 0.5f, l_corner + (PREVIEW_SIZE + l_size) * 0.5f);

	// It covers everything while the shape changes.
	const float l_part = (l_size.x / l_size.y) * l_renderer->getHeight() / std::max(l_renderer->getWidth(), 1);
	const ImVec2 l_half(std::min(l_part, 1.0f) * 0.5f, std::min(1.0f / l_part, 1.0f) * 0.5f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddImageRounded((ImTextureID)(intptr_t)l_renderer->getRenderTexture(), l_rect.Min, l_rect.Max,
		ImVec2(0.5f - l_half.x, 0.5f + l_half.y), ImVec2(0.5f + l_half.x, 0.5f - l_half.y), ImGui::GetColorU32(IM_COL32_WHITE), theme::NODE_ROUNDING);

	ImGui::SetCursorScreenPos(l_rect.Min);
	ImGui::InvisibleButton("Preview", l_rect.GetSize(), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
	ItemFinder::add("Preview", l_rect.Min, l_rect.Max);
	std::string l_caption = "Drag the picture to look around";
	if (s_step == Step::WORKING)
	{
		l_caption = "Frame " + std::to_string(std::min(s_doneFrames + 1, getFrameCount())) + " of " + std::to_string(getFrameCount());
	}
	else
	{
		moveCamera(std::min(l_size.x, l_size.y));
	}
	theme::drawTextCentered(l_drawList, ImVec2(l_corner.x + PREVIEW_SIZE.x * 0.5f, l_corner.y + HEIGHT - 9.0f), theme::QUIET, l_caption, 17.0f);
}

static void drawShapes()
{
	const float l_gap = 8.0f;
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const ImVec2 l_size((ImGui::GetContentRegionAvail().x - 2.0f * l_gap) / 3.0f, 84.0f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	for (int i = 0; i < IM_ARRAYSIZE(SHAPES); i++)
	{
		const Shape& l_shape = SHAPES[i];
		const ImVec2 l_start = l_corner + ImVec2(i * (l_size.x + l_gap), 0.0f);
		ImGui::SetCursorScreenPos(l_start);
		if (ImGui::InvisibleButton(l_shape.m_name, l_size))
		{
			s_shape = i;
		}
		const ImGuiID l_ID = ImGui::GetItemID();
		const float l_hover = theme::animate(l_ID, ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);
		const float l_choice = theme::animate(ImHashStr("chosen", 0, l_ID), i == s_shape ? 1.0f : 0.0f, i == s_shape ? 1.0f : 0.0f);
		l_drawList->AddRectFilled(l_start, l_start + l_size, ImGui::GetColorU32(theme::mix(theme::FIELD, theme::HOVER, l_hover)), theme::NODE_ROUNDING);
		l_drawList->AddRect(l_start + ImVec2(1.0f, 1.0f), l_start + l_size - ImVec2(1.0f, 1.0f), ImGui::GetColorU32(theme::fade(theme::PINK, l_choice)), theme::NODE_ROUNDING, 0, 2.0f);

		// They all have about the same area.
		const float l_scale = 29.0f / std::sqrt((float)l_shape.m_width * l_shape.m_height);
		const ImVec2 l_middle = l_start + ImVec2(l_size.x * 0.5f, 33.0f), l_half = ImVec2((float)l_shape.m_width, (float)l_shape.m_height) * (0.5f * l_scale);
		l_drawList->AddRectFilled(l_middle - l_half, l_middle + l_half, ImGui::GetColorU32(theme::mix(theme::QUIET, theme::PINK, l_choice)), 4.0f);
		theme::drawTextCentered(l_drawList, l_start + ImVec2(l_size.x * 0.5f, 67.0f), theme::mix(theme::QUIET, theme::TEXT, std::max(l_choice, l_hover)), l_shape.m_name, 17.0f);
		ItemFinder::add(l_shape.m_name, l_start, l_start + l_size);
	}
	ImGui::SetCursorScreenPos(l_corner + ImVec2(0.0f, l_size.y + l_gap));
}

struct Option
{
	std::string m_name;
	std::string m_description;
};

// A row with a label and a few options at its end. Returns the index of the chosen one.
static int drawOptions(const std::string& p_label, const std::vector<Option>& p_options, int p_chosen)
{
	const ImRect l_rect(ImGui::GetCursorScreenPos(), ImGui::GetCursorScreenPos() + ImVec2(ImGui::GetContentRegionAvail().x, theme::ROW_SIZE));
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(theme::FIELD), theme::FIELD_ROUNDING);
	theme::drawText(l_drawList, ImVec2(l_rect.Min.x + 10.0f, l_rect.GetCenter().y - theme::TEXT_SIZE * 0.5f), theme::QUIET, p_label);

	ImGui::PushID(p_label.c_str());
	std::vector<ImRect> l_places(p_options.size());
	float l_end = l_rect.Max.x - 4.0f;
	for (int i = (int)p_options.size() - 1; i >= 0; i--)
	{
		const float l_width = theme::getTextSize(p_options[i].m_name, theme::TEXT_SIZE, true).x + 20.0f;
		l_places[i] = ImRect(l_end - l_width, l_rect.Min.y + 4.0f, l_end, l_rect.Max.y - 4.0f);
		l_end -= l_width + 2.0f;
	}
	int l_chosen = p_chosen;
	const ImRect& l_target = l_places[p_chosen];
	const float l_left = theme::spring(ImGui::GetID("left"), l_target.Min.x, l_target.Min.x), l_right = theme::spring(ImGui::GetID("right"), l_target.Max.x, l_target.Max.x);
	l_drawList->AddRectFilled(ImVec2(l_left, l_target.Min.y), ImVec2(l_right, l_target.Max.y), ImGui::GetColorU32(theme::PINK), 8.0f);
	for (int i = 0; i < (int)p_options.size(); i++)
	{
		const Option& l_option = p_options[i];
		ImGui::SetCursorScreenPos(l_places[i].Min);
		if (ImGui::InvisibleButton(l_option.m_name.c_str(), l_places[i].GetSize()))
		{
			l_chosen = i;
		}
		theme::tooltip(l_option.m_description);
		const float l_hover = theme::animate(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);
		const float l_choice = theme::animate(ImHashStr("chosen", 0, ImGui::GetItemID()), i == p_chosen ? 1.0f : 0.0f, i == p_chosen ? 1.0f : 0.0f);
		theme::drawTextCentered(l_drawList, l_places[i].GetCenter(), theme::mix(theme::mix(theme::QUIET, theme::TEXT, l_hover), theme::INK, l_choice), l_option.m_name, theme::TEXT_SIZE, true);
		ItemFinder::add(l_option.m_name, l_places[i].Min, l_places[i].Max);
	}
	ImGui::PopID();
	ImGui::SetCursorScreenPos(ImVec2(l_rect.Min.x, l_rect.Max.y + 8.0f));
	return l_chosen;
}

static std::string describeLength(float p_seconds)
{
	if (p_seconds < 60.0f)
	{
		const std::string l_number = field::toText(std::round(p_seconds * 10.0f) / 10.0f);
		return l_number + (l_number == "1" ? " second" : " seconds");
	}
	const int l_seconds = (int)std::lround(p_seconds);
	const std::string l_minutes = std::to_string(l_seconds / 60) + (l_seconds < 120 ? " minute" : " minutes");
	return l_seconds % 60 == 0 ? l_minutes : l_minutes + " " + std::to_string(l_seconds % 60);
}

static std::string describeTimeLeft(float p_seconds)
{
	if (p_seconds < 8.0f)
	{
		return "A few seconds left";
	}
	if (p_seconds < 55.0f)
	{
		return "About " + std::to_string(5 * (int)std::ceil(p_seconds / 5.0f)) + " seconds left";
	}
	if (p_seconds < 90.0f)
	{
		return "About a minute left";
	}
	const int l_minutes = (int)std::lround(p_seconds / 60.0f);
	return "About " + (l_minutes < 90 ? std::to_string(l_minutes) + " minutes left" : std::to_string((l_minutes + 30) / 60) + " hours left");
}

// The last button is at the bottom, next to the end of the preview.
static void goToBottom()
{
	ImGui::SetCursorPosY(HEIGHT - theme::ROW_SIZE - 3.0f);
}

static void drawSettings()
{
	drawShapes();
	std::vector<Option> l_qualities;
	for (const Quality& l_quality : QUALITIES)
	{
		l_qualities.push_back({ l_quality.m_name, l_quality.m_description });
	}
	s_quality = drawOptions("Quality", l_qualities, s_quality);
	if (VideoFile::isAvailable(60))
	{
		const std::vector<Option> l_rates = { { "30", "Fine for most videos." }, { "60", "Fast things move more smoothly, but it takes twice as long." } };
		s_framesPerSecond = drawOptions("Frames per second", l_rates, s_framesPerSecond == 60 ? 1 : 0) == 1 ? 60 : 30;
	}

	field::Format l_format;
	l_format.m_isWhole = true;
	l_format.m_speed = 0.05f;
	l_format.m_min = 1.0f;
	l_format.m_max = (float)getMostLoops();
	field::Options l_options;
	l_options.m_description = "How often the loop plays in the video.";
	s_loops = std::min(s_loops, getMostLoops());
	float l_loops = (float)s_loops;
	if (getMostLoops() > 1 && field::number("Loops", l_loops, l_format, l_options) == field::Event::CHANGED)
	{
		s_loops = (int)std::lround(l_loops);
	}

	const Shape& l_shape = SHAPES[s_shape];
	ImGui::Dummy(ImVec2(0.0f, 4.0f));
	theme::pushFont(theme::Font::BOLD);
	drawText(describeLength((float)getFrameCount() * s_loops / s_framesPerSecond), theme::TEXT);
	theme::popFont();
	ImGui::SameLine();
	drawText("with " + std::to_string(l_shape.m_width) + " \xc3\x97 " + std::to_string(l_shape.m_height) + " pixels");
	if (Scene::getSingleton()->hasMusic())
	{
		drawText("It moves to the demo beat and has no sound.");
	}
	goToBottom();
	if (theme::button(ICON_FILM_STRIP "  Make video", theme::Look::PRIMARY, -FLT_MIN))
	{
		startVideo();
	}
}

static void drawProgress()
{
	const Renderer* l_renderer = Renderer::getSingleton();
	const float l_progress = l_renderer->isExporting() ? l_renderer->getExportProgress() : 1.0f;
	if (!l_renderer->isExporting())
	{
		drawTitle("Almost done");
	}
	else if (s_workedSeconds < 2.0f || l_progress == 0.0f)
	{
		drawTitle("Getting started");
	}
	else
	{
		const float l_secondsLeft = s_workedSeconds / l_progress * (1.0f - l_progress);
		// It only goes up when it was clearly wrong, or it would jump back and forth.
		if (s_shownSecondsLeft == 0.0f || l_secondsLeft < s_shownSecondsLeft || l_secondsLeft > 1.2f * s_shownSecondsLeft)
		{
			s_shownSecondsLeft = l_secondsLeft;
		}
		drawTitle(describeTimeLeft(s_shownSecondsLeft));
	}

	const ImVec2 l_corner = ImGui::GetCursorScreenPos() + ImVec2(0.0f, 6.0f), l_bar(ImGui::GetContentRegionAvail().x, 14.0f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_corner, l_corner + l_bar, ImGui::GetColorU32(theme::FIELD), l_bar.y * 0.5f);
	l_drawList->AddRectFilled(l_corner, l_corner + ImVec2(std::max(l_bar.x * l_progress, l_bar.y), l_bar.y), ImGui::GetColorU32(theme::PINK), l_bar.y * 0.5f);
	ItemFinder::add("Video progress", l_corner, l_corner + l_bar);
	ImGui::Dummy(ImVec2(0.0f, l_bar.y + 18.0f));
	drawText("Keep this page in front. It waits for you while you look at another tab.");
	goToBottom();
	if (theme::button("Cancel", theme::Look::NORMAL, -FLT_MIN))
	{
		stopVideo(Step::CHOOSING);
	}
}

static void drawResult()
{
	const bool l_isDone = s_step == Step::DONE;
	const float l_radius = 34.0f, l_scale = theme::spring(ImGui::GetID("result"), 1.0f, 0.2f);
	const ImVec2 l_middle = ImGui::GetCursorScreenPos() + ImVec2(l_radius, l_radius + 6.0f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddCircleFilled(l_middle, l_radius * l_scale, ImGui::GetColorU32(l_isDone ? theme::YELLOW : theme::RED));
	theme::drawTextCentered(l_drawList, l_middle, theme::INK, l_isDone ? ICON_CONFETTI : ICON_WARNING, 1.2f * l_radius * l_scale);
	ImGui::Dummy(ImVec2(0.0f, 2.0f * l_radius + 14.0f));
	if (!l_isDone)
	{
		drawTitle("That didn't work");
		drawText("The part of your browser that makes videos stopped. Closing other programs often helps.");
		goToBottom();
		if (theme::button("Back", theme::Look::NORMAL, -FLT_MIN))
		{
			s_step = Step::CHOOSING;
		}
		return;
	}
	drawTitle("Your video is ready");
	char l_size[32];
	const double l_megabytes = VideoFile::getMegabytes();
	if (l_megabytes < 0.95)
	{
		snprintf(l_size, sizeof(l_size), "%.0f KB", l_megabytes * 1000.0);
	}
	else
	{
		snprintf(l_size, sizeof(l_size), l_megabytes < 9.95 ? "%.1f MB" : "%.0f MB", l_megabytes);
	}
	drawText(std::string("Look for loop.mp4 in your downloads. It has ") + l_size + ".");
	goToBottom();
	const float l_width = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
	if (theme::button("Save it again", theme::Look::NORMAL, l_width))
	{
		VideoFile::download();
	}
	ImGui::SameLine();
	if (theme::button("Done", theme::Look::PRIMARY, l_width))
	{
		ImGui::CloseCurrentPopup();
	}
}

// Videos of something that stands still wouldn't be of any use.
static void drawHint()
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	MotionCard::paintWave(ImGui::GetWindowDrawList(), l_corner + ImVec2(24.0f, 26.0f), ImVec2(40.0f, 22.0f), 0.0f, theme::YELLOW);
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 64.0f);
	drawText("Nothing moves yet. Click on the wave next to a number, and then come back to save the loop as a video.");
}

void VideoDialog::draw()
{
	if (s_step == Step::WORKING)
	{
		watchVideo();
	}
	if (s_mustOpen)
	{
		s_mustOpen = false;
		if (s_step != Step::WORKING)
		{
			s_step = Step::CHOOSING;
		}
		ImGui::OpenPopup(TITLE);
	}
	const bool l_hasMotion = Scene::getSingleton()->hasMotion();
	const bool l_isOpen = theme::beginDialog(TITLE, l_hasMotion ? WIDTH : 460.0f, s_step != Step::WORKING);
	s_isOpen = l_isOpen && l_hasMotion;
	if (!l_isOpen)
	{
		return;
	}
	if (!l_hasMotion)
	{
		drawHint();
		theme::endDialog();
		return;
	}
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const float l_left = PREVIEW_SIZE.x + COLUMN_GAP, l_width = ImGui::GetContentRegionAvail().x - l_left;
	drawPreview();
	ImGui::SetCursorScreenPos(l_corner + ImVec2(l_left, 0.0f));
	ImGui::BeginChild("Settings", ImVec2(l_width, HEIGHT), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	switch (s_step)
	{
	case Step::CHOOSING: drawSettings(); break;
	case Step::WORKING: drawProgress(); break;
	default: drawResult(); break;
	}
	ImGui::EndChild();
	theme::endDialog();
}
