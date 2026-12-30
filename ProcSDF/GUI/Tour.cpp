#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/Tour.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_set>
#include <vector>
#include "ImGUI/imgui_internal.h"
#include "Common/MotionMaker.h"
#include "Common/os.h"
#include "GUI/GUI.h"
#include "GUI/ItemFinder.h"
#include "GUI/MotionCard.h"
#include "GUI/NodeEditor.h"
#include "GUI/Theme.h"
#include "Rendering/Renderer.h"
#include "Scene/Scene.h"

enum Step
{
	TURNING,
	CHANGING,
	MOVING,
	GOING_ON,
	STEP_COUNT
};

struct Text
{
	const char* m_icon;
	ImU32 m_color;
	const char* m_title;
	const char* m_text;
	// The title once it is done.
	const char* m_praise;
};
static const Text TEXTS[STEP_COUNT] = {
	{ ICON_HAND_WAVING, theme::PINK, "Welcome", "Drag the picture to look at it from another side. The wheel gets you closer.", "Nice" },
	{ ICON_CURSOR_CLICK, theme::TEAL, "Change something", "Drag this number to the left or right and watch the picture.", "You got it" },
	{ ICON_WAVE_SINE, theme::YELLOW, "Let it move", "Click the wave next to the number, and it moves by itself.", "It moves" },
	{ ICON_DICE_FIVE, theme::PURPLE, "Your turn", "Surprise me makes a new scene by chance. When you like what you see, Share makes a link to it.", "How about this one" },
};

static const float WIDTH = 290.0f;
static const float GAP = 16.0f;
static const float MARGIN = 8.0f;
static const double SECONDS_UNTIL_START = 1.0;
static const double SECONDS_OF_PRAISE = 1.2;
static const double SECONDS_OF_CONFETTI = 1.1;
// Nothing blinks forever, so that a page that nobody uses can rest.
static const double SECONDS_OF_HINTS = 6.0;

static bool s_isFirstFrame = true;
static bool s_isWaiting = false;
static double s_readyTime = -1.0;

static bool s_isOn = false;
static int s_step = TURNING;
static double s_stepStart = 0.0;
// Below 0 while it isn't done.
static double s_doneTime = -1.0;
static Camera s_startCamera;
static std::vector<float> s_startNumbers;
static int s_startMoving = 0;

// The number that the cards talk about.
static int s_node = -1;
static std::string s_key;

static ImVec2 s_position;
static float s_height = 0.0f;
static bool s_isPlaced = false;

// WHAT PEOPLE DID

static void addNumbers(const std::vector<Parameter>& p_parameters, std::vector<float>& p_numbers, int& p_moving)
{
	for (const Parameter& l_parameter : p_parameters)
	{
		for (const Number& l_number : l_parameter.m_numbers)
		{
			p_numbers.push_back(l_number.m_value);
			p_moving += l_number.isMoving();
		}
	}
}

// All numbers of the scene, and how many of them move.
static std::vector<float> getNumbers(int& p_moving)
{
	const Scene* l_scene = Scene::getSingleton();
	std::vector<float> l_numbers;
	p_moving = 0;
	for (const Node* l_node : l_scene->m_nodes)
	{
		addNumbers(l_node->m_parameters, l_numbers, p_moving);
	}
	for (const Material* l_material : l_scene->m_materials)
	{
		addNumbers(l_material->m_parameters, l_numbers, p_moving);
	}
	for (const SettingGroup& l_group : l_scene->m_settings)
	{
		addNumbers(l_group.m_parameters, l_numbers, p_moving);
	}
	return l_numbers;
}

static void rememberScene()
{
	s_startCamera = Scene::getSingleton()->m_camera;
	s_startNumbers = getNumbers(s_startMoving);
}

static bool hasTurned()
{
	const Camera& l_camera = Scene::getSingleton()->m_camera;
	return l_camera.m_yaw != s_startCamera.m_yaw || l_camera.m_pitch != s_startCamera.m_pitch || l_camera.m_distance != s_startCamera.m_distance;
}

static bool isStepDone()
{
	if (ImGui::IsAnyMouseDown() || ImGui::IsAnyItemActive())
	{
		return false;
	}
	if (s_step == TURNING)
	{
		return hasTurned();
	}
	int l_moving = 0;
	const std::vector<float> l_numbers = getNumbers(l_moving);
	if (l_numbers.size() != s_startNumbers.size())
	{
		// There are other nodes now, or even another scene.
		rememberScene();
		return false;
	}
	return s_step == CHANGING ? l_numbers != s_startNumbers : s_step == MOVING && l_moving > s_startMoving;
}

// THE NUMBER TO CHANGE

static const Parameter* findNumber(const Node& p_node)
{
	const Parameter* l_found = nullptr;
	for (const Parameter& l_parameter : p_node.m_parameters)
	{
		const bool l_isNumber = l_parameter.m_type == Parameter::Type::NUMBER;
		if ((l_isNumber || l_parameter.m_type == Parameter::Type::VECTOR) && !l_parameter.isMoving() && MotionMaker::canMove(l_parameter))
		{
			// One number is easier than three.
			if (l_isNumber)
			{
				return &l_parameter;
			}
			l_found = l_found ? l_found : &l_parameter;
		}
	}
	return l_found;
}

static const Parameter* getNumber()
{
	Node* l_node = Scene::getSingleton()->getNode(s_node);
	return l_node ? findParameter(l_node->m_parameters, s_key) : nullptr;
}

// The closest shape in front of a node that has a number.
static const Node* findShape(const Node* p_from)
{
	std::vector<const Node*> l_nodes = { p_from };
	std::unordered_set<const Node*> l_known = { nullptr };
	for (size_t i = 0; i < l_nodes.size(); i++)
	{
		const Node* l_node = l_nodes[i];
		if (!l_known.insert(l_node).second)
		{
			continue;
		}
		if (l_node->is(NodeKind::SHAPE) && findNumber(*l_node))
		{
			return l_node;
		}
		l_nodes.insert(l_nodes.end(), l_node->m_inputs.begin(), l_node->m_inputs.end());
	}
	return nullptr;
}

// Takes something from the middle of the picture, where everybody sees it change.
static void pickNumber()
{
	NodeEditor* l_editor = NodeEditor::getSingleton();
	const Scene* l_scene = Scene::getSingleton();
	const Node* l_shape = findShape(l_scene->getNode(Renderer::getSingleton()->findObject(0.5f, 0.5f)));
	for (auto l_node = l_scene->m_nodes.begin(); !l_shape && l_node != l_scene->m_nodes.end(); ++l_node)
	{
		l_shape = (*l_node)->is(NodeKind::OBJECT) ? findShape(*l_node) : nullptr;
	}
	if (!l_shape)
	{
		l_editor->select({});
		l_editor->addNode(findNodeType("Sphere"));
		const std::vector<int> l_added = l_editor->getSelection();
		l_shape = l_added.empty() ? nullptr : findShape(l_scene->getNode(l_added[0]));
	}
	if (l_shape)
	{
		s_node = l_shape->m_ID;
		s_key = findNumber(*l_shape)->m_key;
		l_editor->show(s_node);
	}
	rememberScene();
}

// STEPS

static void startStep(int p_step)
{
	s_step = p_step;
	s_stepStart = ImGui::GetTime();
	s_doneTime = -1.0;
	rememberScene();
	if (p_step == GOING_ON)
	{
		// It would cover this one.
		MotionCard::close();
	}
}

void Tour::start()
{
	s_isOn = true;
	s_isWaiting = false;
	s_isPlaced = false;
	s_node = -1;
	GUI::getSingleton()->setEditorHidden(false);
	startStep(TURNING);
	OS::remember("tour", "seen");
}

void Tour::onSurprise()
{
	if (s_isOn && s_step == GOING_ON)
	{
		s_doneTime = ImGui::GetTime();
	}
}

void Tour::onShare()
{
	s_isOn = s_isOn && s_step != GOING_ON;
}

// Only people who have never been here get it without asking.
static void startIfNew()
{
	if (s_isFirstFrame)
	{
		s_isFirstFrame = false;
		s_isWaiting = !OS::isSceneComing() && OS::recall("tour").empty() && OS::recall("scene").empty();
	}
	const GUI* l_gui = GUI::getSingleton();
	if (!s_isWaiting || !Renderer::getSingleton()->isReady() || l_gui->isSceneOnly() || l_gui->isEditorHidden())
	{
		return;
	}
	const double l_now = ImGui::GetTime();
	s_readyTime = s_readyTime < 0.0 ? l_now : s_readyTime;
	if (l_now - s_readyTime < SECONDS_UNTIL_START || ImGui::IsAnyMouseDown() || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup))
	{
		theme::requestFrame();
		return;
	}
	Tour::start();
}

static void updateStep()
{
	const double l_now = ImGui::GetTime();
	if (s_doneTime >= 0.0)
	{
		if (l_now - s_doneTime >= SECONDS_OF_PRAISE)
		{
			if (s_step == GOING_ON)
			{
				s_doneTime = -1.0;
			}
			else
			{
				startStep(s_step + 1);
			}
		}
		theme::requestFrame();
	}
	else if (isStepDone())
	{
		s_doneTime = l_now;
	}
	if (s_doneTime < 0.0 && (s_step == CHANGING || s_step == MOVING))
	{
		const Parameter* l_number = getNumber();
		if (!l_number || l_number->isMoving())
		{
			pickNumber();
		}
	}
}

// DRAWING

// What a card points at. Nothing when it isn't on the screen right now.
static std::vector<ImRect> findTargets()
{
	std::vector<std::string> l_labels;
	const Parameter* l_number = getNumber();
	if (s_step == TURNING)
	{
		l_labels = { "Picture" };
	}
	else if (s_step == GOING_ON)
	{
		l_labels = { "Surprise me", "Share" };
	}
	else if (l_number)
	{
		const bool l_isVector = l_number->m_type == Parameter::Type::VECTOR;
		l_labels = { s_step == MOVING ? "Move " + l_number->m_label : l_isVector ? l_number->m_label + " x" : l_number->m_label };
	}
	std::vector<ImRect> l_targets;
	const std::vector<int> l_selection = NodeEditor::getSingleton()->getSelection();
	const bool l_isHere = s_step == TURNING || s_step == GOING_ON || (l_selection.size() == 1 && l_selection[0] == s_node);
	for (const std::string& l_label : l_labels)
	{
		ImRect l_rect;
		if (l_isHere && ItemFinder::findArea(l_label, l_rect.Min, l_rect.Max))
		{
			l_targets.push_back(l_rect);
		}
	}
	return l_targets;
}

static void moveCard(const std::vector<ImRect>& p_targets)
{
	const ImVec2 l_screen = ImGui::GetIO().DisplaySize;
	ImVec2 l_goal((l_screen.x - WIDTH) * 0.5f, l_screen.y - s_height - 60.0f);
	if (!p_targets.empty() && s_step == TURNING)
	{
		l_goal = ImVec2(p_targets[0].Max.x + GAP, p_targets[0].GetCenter().y - s_height * 0.5f);
	}
	else if (!p_targets.empty())
	{
		// Below it, so that it covers neither the picture nor the card for motion.
		const bool l_fits = p_targets[0].Max.y + GAP + s_height + MARGIN <= l_screen.y;
		l_goal = ImVec2(p_targets[0].GetCenter().x - WIDTH * 0.5f, l_fits ? p_targets[0].Max.y + GAP : p_targets[0].Min.y - GAP - s_height);
	}
	l_goal.x = std::max(std::min(l_goal.x, l_screen.x - WIDTH - MARGIN), MARGIN);
	l_goal.y = std::max(std::min(l_goal.y, l_screen.y - s_height - MARGIN), MARGIN);
	if (!s_isPlaced)
	{
		s_position = l_goal;
		// The height is only known after the first frame.
		s_isPlaced = s_height > 0.0f;
	}
	theme::approach(s_position.x, l_goal.x, 10.0f, 0.3f);
	theme::approach(s_position.y, l_goal.y, 10.0f, 0.3f);
}

// A line around it, with a few waves in the beginning.
static void drawTarget(ImDrawList* p_drawList, const ImRect& p_target)
{
	const float l_space = 4.0f, l_rounding = theme::FIELD_ROUNDING + l_space;
	p_drawList->AddRect(p_target.Min - ImVec2(l_space, l_space), p_target.Max + ImVec2(l_space, l_space), ImGui::GetColorU32(TEXTS[s_step].m_color), l_rounding, 0, 2.5f);
	const float l_time = (float)(ImGui::GetTime() - s_stepStart);
	if (l_time < SECONDS_OF_HINTS && theme::isAnimated())
	{
		const float l_part = l_time / 1.5f - std::floor(l_time / 1.5f), l_reach = l_space + 14.0f * l_part;
		p_drawList->AddRect(p_target.Min - ImVec2(l_reach, l_reach), p_target.Max + ImVec2(l_reach, l_reach),
			ImGui::GetColorU32(theme::fade(TEXTS[s_step].m_color, 1.0f - l_part)), l_rounding + l_reach, 0, 2.0f);
		theme::requestFrame();
	}
}

// A hand that shows how to drag the picture, until someone does it.
static void drawHand(ImDrawList* p_drawList, const ImRect& p_picture)
{
	const float l_time = (float)(ImGui::GetTime() - s_stepStart), l_end = (float)SECONDS_OF_HINTS;
	if (l_time > l_end || hasTurned() || !theme::isAnimated())
	{
		return;
	}
	const float l_opacity = ImSaturate(std::min(l_time, l_end - l_time) * 3.0f), l_radius = 28.0f;
	const float l_reach = std::min(p_picture.GetWidth() * 0.25f, 110.0f);
	const ImVec2 l_middle(p_picture.GetCenter().x, ImLerp(p_picture.Min.y, p_picture.Max.y, 0.78f));
	const ImVec2 l_hand = l_middle + ImVec2(std::sin(l_time * IM_PI) * l_reach, 0.0f);
	p_drawList->AddLine(l_middle - ImVec2(l_reach, 0.0f), l_middle + ImVec2(l_reach, 0.0f), ImGui::GetColorU32(theme::fade(theme::TEXT, 0.35f * l_opacity)), 4.0f);
	p_drawList->AddCircleFilled(l_hand, l_radius, ImGui::GetColorU32(theme::fade(theme::BACKGROUND, 0.85f * l_opacity)));
	theme::drawTextCentered(p_drawList, l_hand, theme::fade(theme::TEXT, l_opacity), ICON_HAND_GRABBING, 34.0f);
	theme::requestFrame();
}

static void drawConfetti(ImDrawList* p_drawList, const ImVec2& p_from)
{
	const float l_time = (float)(ImGui::GetTime() - s_doneTime);
	if (s_doneTime < 0.0 || l_time > SECONDS_OF_CONFETTI || !theme::isAnimated())
	{
		return;
	}
	static const ImU32 COLORS[] = { theme::PINK, theme::YELLOW, theme::TEAL, theme::BLUE, theme::GREEN, theme::PURPLE };
	const float l_opacity = ImSaturate((float)(SECONDS_OF_CONFETTI - l_time) * 2.5f);
	for (int i = 0; i < 28; i++)
	{
		// Different for each of them, but the same in every frame.
		const float l_first = std::fmod(i * 0.618f, 1.0f), l_second = std::fmod(i * i * 0.137f, 1.0f);
		const float l_angle = IM_PI * (1.05f + 0.9f * l_first), l_speed = 170.0f + 230.0f * l_second;
		const ImVec2 l_middle = p_from + ImVec2(std::cos(l_angle), std::sin(l_angle)) * (l_speed * l_time) + ImVec2(0.0f, 420.0f * l_time * l_time);
		const float l_turn = 9.0f * l_time * (l_second - 0.5f) + 6.0f * l_first;
		const ImVec2 l_long = ImVec2(std::cos(l_turn), std::sin(l_turn)) * 5.0f, l_short = ImVec2(-l_long.y, l_long.x) * 0.55f;
		p_drawList->AddQuadFilled(l_middle - l_long - l_short, l_middle + l_long - l_short, l_middle + l_long + l_short, l_middle - l_long + l_short,
			ImGui::GetColorU32(theme::fade(COLORS[i % IM_ARRAYSIZE(COLORS)], l_opacity)));
	}
}

// How far it is, and the ways on and out.
static void drawControls()
{
	const bool l_isLast = s_step == GOING_ON;
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	for (int i = 0; i < STEP_COUNT; i++)
	{
		const float l_state = theme::animate(ImHashData(&i, sizeof(i), ImGui::GetID("dot")), i <= s_step ? 1.0f : 0.0f, i <= s_step ? 1.0f : 0.0f);
		l_drawList->AddCircleFilled(l_corner + ImVec2(5.0f + 15.0f * i, 18.0f), 4.0f, ImGui::GetColorU32(theme::mix(theme::HOVER, TEXTS[i].m_color, l_state)));
	}
	const float l_nextWidth = 74.0f, l_skipWidth = 62.0f, l_end = ImGui::GetWindowContentRegionMax().x;
	if (!l_isLast)
	{
		ImGui::SetCursorPosX(l_end - l_nextWidth - 4.0f - l_skipWidth);
		if (theme::button("Skip##Skip the tour", theme::Look::QUIET, l_skipWidth))
		{
			s_isOn = false;
		}
		ImGui::SameLine(0.0f, 4.0f);
	}
	ImGui::SetCursorPosX(l_end - l_nextWidth);
	if (theme::button(l_isLast ? "Done##Finish the tour" : "Next##Next step", theme::Look::NORMAL, l_nextWidth))
	{
		if (l_isLast)
		{
			s_isOn = false;
		}
		else
		{
			startStep(s_step + 1);
		}
	}
}

static void drawContent()
{
	const Text& l_text = TEXTS[s_step];
	const bool l_isDone = s_doneTime >= 0.0;
	const float l_radius = 17.0f;
	const float l_jump = theme::spring(ImGui::GetID("jump"), l_isDone ? 1.15f : 1.0f, 0.4f);
	const ImVec2 l_corner = ImGui::GetCursorScreenPos(), l_middle = l_corner + ImVec2(l_radius, l_radius);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddCircleFilled(l_middle, l_radius * l_jump, ImGui::GetColorU32(l_isDone ? theme::GREEN : l_text.m_color));
	theme::drawTextCentered(l_drawList, l_middle, theme::INK, l_isDone ? ICON_CHECK : l_text.m_icon, 24.0f * l_jump);
	theme::drawText(l_drawList, l_corner + ImVec2(2.0f * l_radius + 10.0f, l_radius - 11.0f), theme::TEXT, l_isDone ? l_text.m_praise : l_text.m_title, 22.0f, true);
	ImGui::Dummy(ImVec2(0.0f, 2.0f * l_radius));

	// The number can be out of sight, because something else got selected.
	const std::vector<int> l_selection = NodeEditor::getSingleton()->getSelection();
	const bool l_isLost = !l_isDone && (s_step == CHANGING || s_step == MOVING) && (l_selection.size() != 1 || l_selection[0] != s_node);
	ImGui::PushTextWrapPos(0.0f);
	ImGui::TextUnformatted(l_isLost ? "The number is gone, because something else is selected now." : l_text.m_text);
	if (s_step == GOING_ON)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, theme::QUIET);
		theme::pushFont(theme::Font::SMALL);
		ImGui::TextUnformatted("The help menu has this tour, if you want to see it again.");
		theme::popFont();
		ImGui::PopStyleColor();
	}
	ImGui::PopTextWrapPos();
	if (l_isLost && theme::button("Bring it back"))
	{
		NodeEditor::getSingleton()->show(s_node);
	}
	drawControls();
}

void Tour::draw()
{
	startIfNew();
	if (!s_isOn)
	{
		return;
	}
	ItemFinder::keepWatching();
	const GUI* l_gui = GUI::getSingleton();
	if (l_gui->isSceneOnly() || l_gui->isEditorHidden() || ImGui::GetTopMostPopupModal())
	{
		return;
	}
	updateStep();

	const std::vector<ImRect> l_targets = findTargets();
	moveCard(l_targets);
	ImGui::SetNextWindowPos(ImVec2(std::round(s_position.x), std::round(s_position.y)));
	ImGui::SetNextWindowSize(ImVec2(WIDTH, 0.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 16.0f));
	ImGui::PushStyleColor(ImGuiCol_WindowBg, theme::PANEL);
	ImGui::Begin("##Tour", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
		| ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
	ImGui::PopStyleColor();
	ImGui::PopStyleVar();
	s_height = ImGui::GetWindowHeight();
	ImGui::PushStyleVar(ImGuiStyleVar_Alpha, theme::animate(ImGui::GetID("appearance"), 1.0f, 0.0f, 10.0f));

	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	const ImVec2 l_corner = ImGui::GetWindowPos(), l_end = l_corner + ImGui::GetWindowSize();
	l_drawList->PushClipRectFullScreen();
	theme::drawShadow(l_drawList, l_corner, l_end, theme::CARD_ROUNDING, 44.0f, 0.3f);
	l_drawList->AddRect(l_corner, l_end, ImGui::GetColorU32(theme::fade(TEXTS[s_step].m_color, 0.7f)), theme::CARD_ROUNDING, 0, 1.5f);
	if (s_doneTime < 0.0 && s_step == TURNING && !l_targets.empty())
	{
		drawHand(l_drawList, l_targets[0]);
	}
	else if (s_doneTime < 0.0)
	{
		for (const ImRect& l_target : l_targets)
		{
			drawTarget(l_drawList, l_target);
		}
	}
	drawConfetti(l_drawList, l_corner + ImVec2(33.0f, 33.0f));
	l_drawList->PopClipRect();

	drawContent();
	ImGui::PopStyleVar();
	ImGui::End();
}
