#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/PictureView.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <string>
#include "ImGUI/imgui_internal.h"
#include "Common/ProjectSaver.h"
#include "Common/Timeline.h"
#include "GUI/CodeEditor.h"
#include "GUI/GUI.h"
#include "GUI/Handles.h"
#include "GUI/ItemFinder.h"
#include "GUI/NodeEditor.h"
#include "GUI/Theme.h"
#include "GUI/VideoDialog.h"
#include "Rendering/Renderer.h"
#include "Rendering/ShaderGenerator.h"
#include "Rendering/TextAtlas.h"
#include "Scene/Scene.h"

// More pixels than this take longer than they are worth. Phones have the sharpest screens and the slowest GPUs.
static const float MAXIMUM_PIXELS = 3.0e6f;
static const float MARGIN = 12.0f;
static const float BUTTON_SIZE = 38.0f;
// How far the mouse can move while it is down for it to count as a click.
static const float CLICK_DISTANCE = 4.0f;
static const ImU32 SHADE = theme::rgb(0x0D0A1A);
static const float SHADE_OPACITY = 0.72f;

static int s_width = 0;
static int s_height = 0;

int PictureView::getWidth()
{
	return s_width;
}

int PictureView::getHeight()
{
	return s_height;
}

// THE CAMERA

// How far it still has to move closer or away, as a logarithm.
static float s_zoomLeft = 0.0f;
// The way back to where the camera was in the beginning.
static Camera s_wayStart;
static float s_wayDone = 1.0f;

static void getTarget(const Camera& p_camera, float p_target[3])
{
	float l_rotation[9];
	p_camera.getRotation(l_rotation);
	for (int i = 0; i < 3; i++)
	{
		p_target[i] = p_camera.m_origin[i] - l_rotation[6 + i] * p_camera.m_distance;
	}
}

// Turns around the point that the camera looks at, instead of flying straight through the scene.
static Camera mixCameras(const Camera& p_from, const Camera& p_to, float p_part)
{
	Camera l_camera;
	l_camera.m_yaw = p_from.m_yaw + std::remainder(p_to.m_yaw - p_from.m_yaw, 360.0f) * p_part;
	l_camera.m_pitch = ImLerp(p_from.m_pitch, p_to.m_pitch, p_part);
	l_camera.m_distance = p_from.m_distance * std::pow(p_to.m_distance / p_from.m_distance, p_part);
	float l_from[3], l_to[3], l_rotation[9];
	getTarget(p_from, l_from);
	getTarget(p_to, l_to);
	l_camera.getRotation(l_rotation);
	for (int i = 0; i < 3; i++)
	{
		l_camera.m_origin[i] = ImLerp(l_from[i], l_to[i], p_part) + l_rotation[6 + i] * l_camera.m_distance;
	}
	return l_camera;
}

static bool isSameCamera(const Camera& p_first, const Camera& p_second)
{
	return std::equal(p_first.m_origin, p_first.m_origin + 3, p_second.m_origin) && p_first.m_yaw == p_second.m_yaw
		&& p_first.m_pitch == p_second.m_pitch && p_first.m_distance == p_second.m_distance;
}

static void moveCamera(const ImVec2& p_size)
{
	const ImGuiIO& l_io = ImGui::GetIO();
	Camera& l_camera = Scene::getSingleton()->m_camera;
	if (ImGui::IsItemActive() && (l_io.MouseDelta.x != 0.0f || l_io.MouseDelta.y != 0.0f))
	{
		const ImVec2 l_move = l_io.MouseDelta / std::min(p_size.x, p_size.y);
		s_wayDone = 1.0f;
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
		s_zoomLeft -= 0.12f * l_io.MouseWheel;
		s_wayDone = 1.0f;
	}
	if (s_zoomLeft != 0.0f)
	{
		const float l_before = s_zoomLeft;
		theme::approach(s_zoomLeft, 0.0f, 18.0f, 0.002f);
		l_camera.zoom(std::exp(l_before - s_zoomLeft));
	}

	if (s_wayDone < 1.0f)
	{
		s_wayDone = std::min(s_wayDone + std::min(l_io.DeltaTime, 0.05f) / 0.55f, 1.0f);
		const Camera& l_goal = ProjectSaver::getSavedCamera();
		l_camera = s_wayDone < 1.0f ? mixCameras(s_wayStart, l_goal, s_wayDone * s_wayDone * (3.0f - 2.0f * s_wayDone)) : l_goal;
		theme::requestFrame();
	}
}

// WHAT IS SELECTED

// Selects what is under the mouse, or the scene itself if there is nothing. Shift adds it to the others or takes it away.
static void selectAtMouse(const ImRect& p_picture)
{
	const ImGuiIO& l_io = ImGui::GetIO();
	const ImVec2 l_place = (l_io.MousePos - p_picture.Min) / p_picture.GetSize();
	const int l_found = Renderer::getSingleton()->findObject(l_place.x, l_place.y);
	NodeEditor* l_editor = NodeEditor::getSingleton();
	std::vector<int> l_selection = l_io.KeyShift ? l_editor->getSelection() : std::vector<int>();
	const auto l_known = std::find(l_selection.begin(), l_selection.end(), l_found);
	if (l_known != l_selection.end())
	{
		l_selection.erase(l_known);
	}
	else if (l_found >= 0)
	{
		l_selection.push_back(l_found);
	}
	l_editor->select(l_selection);
	if (l_found >= 0)
	{
		l_editor->reveal({ l_found });
	}
}

// Goes right after the picture, like everything that asks about the last item.
static void handleSelection(const ImRect& p_picture, bool p_isMovingHandle)
{
	const ImGuiIO& l_io = ImGui::GetIO();
	if (ImGui::IsItemDeactivated() && !p_isMovingHandle && l_io.MouseReleased[ImGuiMouseButton_Left]
		&& l_io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] < CLICK_DISTANCE * CLICK_DISTANCE)
	{
		selectAtMouse(p_picture);
	}
	const std::vector<int> l_selection = NodeEditor::getSingleton()->getSelection();
	// While someone writes code they would only cover what that makes.
	const bool l_isWriting = CodeEditor::isOpen() && !p_isMovingHandle && !p_picture.Contains(l_io.MousePos);
	if (l_selection.size() == 1 && !l_isWriting)
	{
		Handles::getSingleton()->draw(l_selection[0], p_picture.Min, p_picture.GetSize());
	}
	else
	{
		Handles::getSingleton()->letGo();
	}
}

// ON TOP OF THE PICTURE

static bool drawButton(const ImVec2& p_corner, const char* p_icon, const std::string& p_name, const std::string& p_shortcut = "")
{
	ImGui::GetWindowDrawList()->AddRectFilled(p_corner, p_corner + ImVec2(BUTTON_SIZE, BUTTON_SIZE), ImGui::GetColorU32(theme::fade(SHADE, SHADE_OPACITY)), theme::FIELD_ROUNDING);
	ImGui::SetCursorScreenPos(p_corner);
	return theme::iconButton(p_icon, p_name, false, p_shortcut, BUTTON_SIZE);
}

static void drawButtons(const ImRect& p_picture)
{
	GUI* l_gui = GUI::getSingleton();
	ImVec2 l_corner(p_picture.Max.x - MARGIN - BUTTON_SIZE, p_picture.Min.y + MARGIN);
	const bool l_isHidden = l_gui->isEditorHidden();
	if (drawButton(l_corner, l_isHidden ? ICON_X : ICON_ARROWS_OUT, l_isHidden ? "Back to the editor##Hide the editor" : "Hide the editor", l_isHidden ? "Esc" : ""))
	{
		l_gui->setEditorHidden(!l_isHidden);
	}
	const Camera& l_camera = Scene::getSingleton()->m_camera;
	if (!isSameCamera(l_camera, ProjectSaver::getSavedCamera()))
	{
		l_corner.x -= BUTTON_SIZE + 8.0f;
		if (drawButton(l_corner, ICON_ARROWS_CLOCKWISE, "Back to the first view##Reset the camera"))
		{
			s_wayStart = l_camera;
			s_wayDone = 0.0f;
		}
	}
}

// A ring that spins while the scene gets ready and then shows how finished the picture is.
static void drawProgress(const ImRect& p_picture)
{
	const Renderer* l_renderer = Renderer::getSingleton();
	const bool l_isCompiling = l_renderer->isCompiling();
	const bool l_isMoving = Timeline::isPlaying() && Scene::getSingleton()->hasMotion();
	const float l_progress = l_renderer->getProgress();
	const bool l_isWanted = l_isCompiling || (l_progress < 1.0f && !l_isMoving && l_renderer->isBusy());
	const float l_opacity = theme::animate(ImGui::GetID("progress"), l_isWanted ? 1.0f : 0.0f, 0.0f, 6.0f);
	const float l_readying = theme::animate(ImGui::GetID("readying"), l_isCompiling ? 1.0f : 0.0f, 0.0f, l_isCompiling ? 5.0f : 14.0f);
	if (l_opacity == 0.0f)
	{
		return;
	}

	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	const ImVec2 l_corner = p_picture.Min + ImVec2(MARGIN, MARGIN);
	const ImVec2 l_middle = l_corner + ImVec2(BUTTON_SIZE, BUTTON_SIZE) * 0.5f;
	const float l_radius = 11.0f;
	const std::string l_text = "Getting it ready";
	const float l_width = BUTTON_SIZE + (theme::getTextSize(l_text).x + 14.0f) * l_readying;
	l_drawList->AddRectFilled(l_corner, l_corner + ImVec2(l_width, BUTTON_SIZE), ImGui::GetColorU32(theme::fade(SHADE, SHADE_OPACITY * l_opacity)), BUTTON_SIZE * 0.5f);
	l_drawList->AddCircle(l_middle, l_radius, ImGui::GetColorU32(theme::fade(theme::TEXT, 0.2f * l_opacity)), 0, 3.5f);

	const float l_top = -0.5f * IM_PI;
	const float l_turn = (float)std::fmod(ImGui::GetTime() * 5.0, 2.0 * IM_PI);
	const float l_start = l_isCompiling ? l_turn : l_top, l_length = l_isCompiling ? 1.7f : 2.0f * IM_PI * l_progress;
	l_drawList->PathArcTo(l_middle, l_radius, l_start, l_start + l_length, 32);
	l_drawList->PathStroke(ImGui::GetColorU32(theme::fade(l_isCompiling ? theme::YELLOW : theme::TEAL, l_opacity)), 0, 3.5f);
	if (l_isCompiling)
	{
		theme::requestFrame();
	}
	if (l_readying > 0.0f)
	{
		l_drawList->PushClipRect(l_corner, l_corner + ImVec2(l_width, BUTTON_SIZE), true);
		theme::drawText(l_drawList, l_corner + ImVec2(BUTTON_SIZE + 2.0f, (BUTTON_SIZE - theme::TEXT_SIZE) * 0.5f), theme::fade(theme::TEXT, l_readying), l_text);
		l_drawList->PopClipRect();
	}
	ItemFinder::add("Progress", l_corner, l_corner + ImVec2(l_width, BUTTON_SIZE));
}

// A card with a text at the bottom of the picture. The next one goes above it. Returns whether someone clicked on it.
static bool drawCard(const char* p_ID, const ImRect& p_picture, float& p_bottom, const char* p_icon, ImU32 p_color, const std::string& p_text, float p_appearance, bool p_isError)
{
	const float l_iconSpace = 46.0f, l_end = 16.0f;
	const float l_wrap = std::min(p_picture.GetWidth() - 2.0f * MARGIN, 460.0f) - l_iconSpace - l_end;
	const ImVec2 l_textSize = ImGui::CalcTextSize(p_text.c_str(), nullptr, false, std::max(l_wrap, 60.0f));
	// Long messages of the shader compiler shouldn't cover the picture.
	const ImVec2 l_size(l_iconSpace + l_textSize.x + l_end, std::min(l_textSize.y, 6.0f * theme::TEXT_SIZE) + 24.0f);
	const ImVec2 l_corner(p_picture.GetCenter().x - l_size.x * 0.5f, p_bottom - l_size.y + (1.0f - p_appearance) * 30.0f);
	const ImRect l_rect(l_corner, l_corner + l_size);
	p_bottom -= (l_size.y + 8.0f) * p_appearance;

	ImGui::SetCursorScreenPos(l_corner);
	const bool l_isPressed = ImGui::InvisibleButton(p_ID, l_size);
	const float l_hover = theme::animate(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(theme::fade(theme::mix(SHADE, theme::PANEL, l_hover), 0.92f * p_appearance)), 14.0f);
	l_drawList->AddRect(l_rect.Min, l_rect.Max, ImGui::GetColorU32(theme::fade(p_isError ? p_color : theme::TEXT, (p_isError ? 0.7f : 0.1f) * p_appearance)), 14.0f, 0, p_isError ? 1.5f : 1.0f);
	theme::drawTextCentered(l_drawList, ImVec2(l_corner.x + 25.0f, l_corner.y + 12.0f + theme::TEXT_SIZE * 0.5f), theme::fade(p_color, p_appearance), p_icon, 24.0f);
	const ImVec4 l_clip(l_rect.Min.x, l_rect.Min.y, l_rect.Max.x, l_rect.Max.y - 10.0f);
	l_drawList->AddText(ImGui::GetFont(), ImGui::GetFontSize(), l_corner + ImVec2(l_iconSpace, 12.0f), ImGui::GetColorU32(theme::fade(theme::TEXT, p_appearance)),
		p_text.c_str(), nullptr, std::max(l_wrap, 60.0f), &l_clip);
	ItemFinder::add(p_text, l_rect.Min, l_rect.Max);
	return l_isPressed;
}

// Goes to the code that the error comes from, if someone has written that.
static void openWrongCode()
{
	const ShaderProblem& l_problem = Renderer::getSingleton()->getShaderProblem();
	const Scene* l_scene = Scene::getSingleton();
	if (l_problem.m_name.empty() || GUI::getSingleton()->isSceneOnly())
	{
		return;
	}
	GUI::getSingleton()->setEditorHidden(false);
	for (const Node* l_node : l_scene->m_nodes)
	{
		if (!l_problem.m_isMaterial && l_node->m_type->m_isCustom && l_node->m_type->m_name == l_problem.m_name)
		{
			CodeEditor::openNode(l_node->m_ID);
			return;
		}
	}
	for (const Material* l_material : l_scene->m_materials)
	{
		if (l_problem.m_isMaterial && l_material->m_type->isCode() && l_material->m_type->m_name == l_problem.m_name)
		{
			CodeEditor::openMaterial(l_material->m_ID);
			return;
		}
	}
}

static void drawMessages(const ImRect& p_picture)
{
	GUI* l_gui = GUI::getSingleton();
	float l_bottom = p_picture.Max.y - MARGIN;

	// The text stays while the card fades out.
	static std::string s_text;
	static bool s_isError = false;
	const bool l_hasNotification = !l_gui->getNotification().empty();
	if (l_hasNotification)
	{
		s_text = l_gui->getNotification();
		s_isError = l_gui->isNotificationError();
	}
	const float l_appearance = theme::animate(ImGui::GetID("notification"), l_hasNotification ? 1.0f : 0.0f, 0.0f, 12.0f);
	if (l_appearance > 0.0f && drawCard("Notification", p_picture, l_bottom, s_isError ? ICON_WARNING : ICON_INFO, s_isError ? theme::RED : theme::TEAL, s_text, l_appearance, s_isError))
	{
		l_gui->clearNotification();
	}

	const std::string& l_error = Renderer::getSingleton()->getShaderError();
	// The code editor says it next to the code.
	if (!l_error.empty() && !(CodeEditor::isOpen() && !l_gui->isSceneOnly() && !l_gui->isEditorHidden())
		&& drawCard("Shader error", p_picture, l_bottom, ICON_BUG, theme::RED, l_error, theme::animate(ImGui::GetID("error"), 1.0f, 0.0f, 12.0f), true))
	{
		openWrongCode();
	}
	const TextAtlas* l_textAtlas = TextAtlas::getSingleton();
	const std::string& l_incomplete = ShaderGenerator::getSingleton()->getWarning();
	const std::string l_warning = l_incomplete.empty() ? l_textAtlas->getWarning() : l_incomplete;
	if (!l_warning.empty() && drawCard("Warning", p_picture, l_bottom, ICON_WARNING, theme::ORANGE, l_warning, theme::animate(ImGui::GetID("warning"), 1.0f, 0.0f, 12.0f), false))
	{
		for (const Node* l_node : Scene::getSingleton()->m_nodes)
		{
			if (l_incomplete.empty() ? l_node->m_type->m_hasText && l_textAtlas->isMissing(l_node->m_text) : ShaderGenerator::getSingleton()->isIncomplete(l_node->m_ID))
			{
				l_gui->setEditorHidden(false);
				NodeEditor::getSingleton()->show(l_node->m_ID);
				break;
			}
		}
	}
}

void PictureView::draw(const ImVec2& p_size, float p_pixelScale, float p_rounding, ImDrawFlags p_corners)
{
	if (p_size.x < 1.0f || p_size.y < 1.0f)
	{
		return;
	}
	const Renderer* l_renderer = Renderer::getSingleton();
	const float l_pixels = p_size.x * p_size.y * p_pixelScale * p_pixelScale;
	const float l_renderScale = p_pixelScale * std::min(std::sqrt(MAXIMUM_PIXELS / l_pixels), 1.0f);
	s_width = std::max((int)std::lround(p_size.x * l_renderScale), 1);
	s_height = std::max((int)std::lround(p_size.y * l_renderScale), 1);

	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const ImRect l_rect(l_corner, l_corner + p_size);
	ImGui::InvisibleButton("Picture", p_size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_AllowItemOverlap);
	ImGui::SetItemAllowOverlap();
	const bool l_isMovingHandle = Handles::getSingleton()->isInUse();
	if (!l_isMovingHandle || !ImGui::IsMouseDown(ImGuiMouseButton_Left))
	{
		moveCamera(p_size);
	}

	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	const ImTextureID l_texture = (ImTextureID)(intptr_t)l_renderer->getRenderTexture();
	const bool l_isExporting = l_renderer->isExporting() || VideoDialog::isOpen();
	if (l_isExporting)
	{
		// What is being exported can have another shape than this.
		const float l_scale = std::min(p_size.x / l_renderer->getWidth(), p_size.y / l_renderer->getHeight());
		const ImVec2 l_half = ImVec2((float)l_renderer->getWidth(), (float)l_renderer->getHeight()) * (0.5f * l_scale);
		l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(SHADE), p_rounding, p_corners);
		l_drawList->AddImage(l_texture, l_rect.GetCenter() - l_half, l_rect.GetCenter() + l_half, ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
	}
	else
	{
		l_drawList->AddImageRounded(l_texture, l_rect.Min, l_rect.Max, ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f), IM_COL32_WHITE, p_rounding, p_corners);
	}
	const GUI* l_gui = GUI::getSingleton();
	if (!l_isExporting && !l_gui->isSceneOnly() && !l_gui->isEditorHidden())
	{
		handleSelection(l_rect, l_isMovingHandle);
	}
	else
	{
		Handles::getSingleton()->letGo();
	}

	// Phones have buttons and messages of their own.
	if (!l_gui->isSceneOnly())
	{
		drawProgress(l_rect);
		drawButtons(l_rect);
		drawMessages(l_rect);
	}
}
