#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/Handles.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "ImGUI/imgui_internal.h"
#include "Common/Timeline.h"
#include "GUI/ItemFinder.h"
#include "GUI/Theme.h"
#include "Scene/Placement.h"
#include "Scene/Scene.h"

static const float PI = 3.14159265f;
// Sizes on the screen, which don't depend on how far away things are.
static const float ARROW_START = 20.0f;
static const float ARROW_END = 96.0f;
static const float RING_RADIUS = 66.0f;
static const float KNOB_RADIUS = 8.0f;
static const float RESIZE_DISTANCE = 118.0f;
// How far away from a handle it can still be grabbed.
static const float REACH = 9.0f;
static const int RING_PARTS = 72;

static const char* const NAMES[] = { "Move X", "Move Y", "Move Z", "Turn X", "Turn Y", "Turn Z", "Move freely", "Resize" };

Handles* Handles::s_handles = nullptr;

static ImU32 getColor(int p_handle)
{
	static const ImU32 s_colors[] = { theme::RED, theme::GREEN, theme::BLUE };
	return p_handle < 6 ? s_colors[p_handle % 3] : theme::TEXT;
}

static float getLength(const ImVec2& p_vector)
{
	return std::sqrt(ImLengthSqr(p_vector));
}

// VIEW

bool Handles::View::project(const Vec3& p_position, ImVec2& p_pixel) const
{
	const Vec3 l_position = p_position - m_origin;
	const float l_depth = -dot(l_position, m_back);
	if (l_depth < 0.01f)
	{
		return false;
	}
	p_pixel = m_middle + ImVec2(dot(l_position, m_right), -dot(l_position, m_up)) * (m_zoom / l_depth);
	return true;
}

Vec3 Handles::View::getRay(const ImVec2& p_pixel) const
{
	const ImVec2 l_offset = (p_pixel - m_middle) * (1.0f / m_zoom);
	return m_right * l_offset.x - m_up * l_offset.y - m_back;
}

float Handles::View::getPixelSize(const Vec3& p_position) const
{
	return std::max(-dot(p_position - m_origin, m_back), 0.01f) / m_zoom;
}

Handles::View Handles::makeView(const ImVec2& p_corner, const ImVec2& p_size)
{
	const Scene* l_scene = Scene::getSingleton();
	// The same as in the renderer.
	Camera l_camera = l_scene->m_camera;
	l_camera.orbit(-l_scene->getSettingNumber("camera", "turn") / 180.0f, 0.0f);
	float l_rotation[9];
	l_camera.getRotation(l_rotation);
	View l_view;
	l_view.m_origin = Vec3(l_camera.m_origin[0], l_camera.m_origin[1], l_camera.m_origin[2]);
	l_view.m_right = Vec3(l_rotation[0], l_rotation[1], l_rotation[2]);
	l_view.m_up = Vec3(l_rotation[3], l_rotation[4], l_rotation[5]);
	l_view.m_back = Vec3(l_rotation[6], l_rotation[7], l_rotation[8]);
	l_view.m_middle = p_corner + p_size * 0.5f;
	l_view.m_zoom = 0.5f * std::min(p_size.x, p_size.y) * std::max(l_scene->getSettingNumber("camera", "focal"), 0.01f);
	return l_view;
}

// SHAPES

Handles::Shape Handles::makeShape(Handle p_handle, const View& p_view, const Vec3& p_middle, const Vec3& p_axis)
{
	Shape l_shape;
	ImVec2 l_middle;
	p_view.project(p_middle, l_middle);
	const float l_unit = p_view.getPixelSize(p_middle);
	const Vec3 l_toCamera = normalize(p_view.m_origin - p_middle);
	const float l_facing = std::fabs(dot(p_axis, l_toCamera));

	if (p_handle == MOVE_FREELY)
	{
		l_shape.m_line = { l_middle };
	}
	else if (p_handle == RESIZE)
	{
		l_shape.m_line = { l_middle + ImVec2(RESIZE_DISTANCE, -RESIZE_DISTANCE) * 0.7071f };
	}
	else if (p_handle <= MOVE_Z)
	{
		ImVec2 l_start, l_end;
		l_shape.m_canBeUsed = p_view.project(p_middle + p_axis * (ARROW_START * l_unit), l_start)
			&& p_view.project(p_middle + p_axis * (ARROW_END * l_unit), l_end);
		// Nobody can tell how far an arrow gets dragged that points at the camera.
		l_shape.m_canBeUsed &= l_facing < 0.97f;
		l_shape.m_line = { l_start, l_end };
	}
	else
	{
		const Vec3 l_right = normalize(cross(std::fabs(p_axis.y) < 0.9f ? Vec3(0.0f, 1.0f, 0.0f) : Vec3(1.0f, 0.0f, 0.0f), p_axis));
		const Vec3 l_up = cross(p_axis, l_right);
		// Start in the back, so that the front is in one piece.
		const Vec3 l_front = normalize(l_toCamera - p_axis * dot(p_axis, l_toCamera));
		const float l_start = l_facing > 0.999f ? 0.0f : std::atan2(dot(l_front, l_up), dot(l_front, l_right)) + PI;
		for (int i = 0; i <= RING_PARTS; i++)
		{
			const float l_angle = l_start + 2.0f * PI * i / RING_PARTS;
			const Vec3 l_offset = l_right * std::cos(l_angle) + l_up * std::sin(l_angle);
			ImVec2 l_pixel;
			if (!p_view.project(p_middle + l_offset * (RING_RADIUS * l_unit), l_pixel))
			{
				l_shape.m_canBeUsed = false;
				break;
			}
			// A ring that faces the camera is all front.
			(dot(l_offset, l_toCamera) > -0.05f ? l_shape.m_line : l_shape.m_back).push_back(l_pixel);
		}
		// The back is in two pieces, one before and one after the front.
		const auto l_gap = l_shape.m_back.begin() + l_shape.m_back.size() / 2;
		std::rotate(l_shape.m_back.begin(), l_gap, l_shape.m_back.end());
	}
	return l_shape;
}

static float getDistance(const std::vector<ImVec2>& p_line, const ImVec2& p_mouse)
{
	float l_distance = p_line.empty() ? FLT_MAX : getLength(p_mouse - p_line.back());
	for (size_t i = 1; i < p_line.size(); i++)
	{
		l_distance = std::min(l_distance, getLength(p_mouse - ImLineClosestPoint(p_line[i - 1], p_line[i], p_mouse)));
	}
	return l_distance;
}

void Handles::paint(Handle p_handle, const Shape& p_shape) const
{
	const bool l_isActive = m_dragged == p_handle || (m_dragged == NONE && m_hovered == p_handle);
	const float l_active = theme::animate(ImGui::GetID(NAMES[p_handle]), l_isActive ? 1.0f : 0.0f, 0.0f, 24.0f);
	// The others step back while one is in use.
	const float l_opacity = !p_shape.m_canBeUsed ? 0.2f : m_dragged != NONE && m_dragged != p_handle ? 0.25f : 1.0f;
	const ImU32 l_color = theme::fade(theme::mix(getColor(p_handle), theme::TEXT, 0.45f * l_active), l_opacity);
	const ImU32 l_shade = theme::fade(theme::BACKGROUND, 0.45f * l_opacity);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();

	const auto l_drawLine = [&](const std::vector<ImVec2>& p_line, float p_width, float p_part) {
		if (p_line.size() > 1)
		{
			l_drawList->AddPolyline(p_line.data(), (int)p_line.size(), theme::fade(l_shade, p_part), 0, p_width + 2.5f);
			l_drawList->AddPolyline(p_line.data(), (int)p_line.size(), theme::fade(l_color, p_part), 0, p_width);
		}
	};
	if (p_handle <= MOVE_Z)
	{
		l_drawLine(p_shape.m_line, 3.5f + 1.5f * l_active, 1.0f);
	}
	else if (p_handle <= TURN_Z)
	{
		l_drawLine(p_shape.m_back, 1.5f, 0.25f);
		l_drawLine(p_shape.m_line, 2.5f + 2.0f * l_active, 1.0f);
	}
	if (p_shape.m_line.empty() || (p_handle > MOVE_Z && p_handle <= TURN_Z))
	{
		return;
	}
	const ImVec2 l_knob = p_shape.m_line.back();
	const float l_radius = (p_handle == RESIZE ? 13.0f : p_handle == MOVE_FREELY ? 7.0f : KNOB_RADIUS) + 2.0f * l_active;
	l_drawList->AddCircleFilled(l_knob, l_radius + 1.5f, l_shade);
	l_drawList->AddCircleFilled(l_knob, l_radius, l_color);
	if (p_handle == RESIZE)
	{
		theme::drawTextCentered(l_drawList, l_knob, theme::fade(theme::BACKGROUND, l_opacity), ICON_RESIZE, 17.0f);
	}
}

// DRAGGING

// Where the mouse is around the middle, on the plane of a ring.
float Handles::getAngle(const View& p_view, const Vec3& p_middle, const Vec3& p_axis, const ImVec2& p_mouse)
{
	const Vec3 l_ray = p_view.getRay(p_mouse);
	const Vec3 l_hit = p_view.m_origin + l_ray * (dot(p_middle - p_view.m_origin, p_axis) / dot(l_ray, p_axis)) - p_middle;
	const Vec3 l_right = normalize(cross(std::fabs(p_axis.y) < 0.9f ? Vec3(0.0f, 1.0f, 0.0f) : Vec3(1.0f, 0.0f, 0.0f), p_axis));
	return std::atan2(dot(l_hit, cross(p_axis, l_right)), dot(l_hit, l_right));
}

void Handles::startDragging(const View& p_view, const Placement& p_placement, const Shape& p_shape)
{
	m_dragged = m_hovered;
	m_startMouse = ImGui::GetIO().MousePos;
	m_startMiddle = p_placement.getMiddle();
	m_startMoment = Timeline::getMoment();
	m_startParameters.clear();
	for (const Node* l_node : p_placement.getTransforms())
	{
		m_startParameters[l_node->m_ID] = l_node->m_parameters;
	}
	m_hasMoved = false;
	m_angle = 0.0f;
	m_label.clear();
	if (m_dragged <= MOVE_Z)
	{
		m_startAxis = Pose().m_axes[m_dragged];
	}
	else if (m_dragged <= TURN_Z)
	{
		m_startAxis = p_placement.getAxis(m_dragged - TURN_X);
		m_isSeenFromTheSide = std::fabs(dot(m_startAxis, normalize(p_view.getRay(m_startMouse)))) < 0.3f;
		if (!m_isSeenFromTheSide)
		{
			m_lastAngle = getAngle(p_view, m_startMiddle, m_startAxis, m_startMouse);
			return;
		}
		// The part of the front that is closest to the mouse goes this way.
		size_t l_nearest = 0;
		for (size_t i = 1; i + 1 < p_shape.m_line.size(); i++)
		{
			if (ImLengthSqr(p_shape.m_line[i] - m_startMouse) < ImLengthSqr(p_shape.m_line[l_nearest] - m_startMouse))
			{
				l_nearest = i;
			}
		}
		m_tangent = (p_shape.m_line[l_nearest + 1] - p_shape.m_line[l_nearest]) * (RING_PARTS / (2.0f * PI));
	}
}

// Rounds to steps while Shift is down.
static float snap(float p_value, float p_step)
{
	return ImGui::GetIO().KeyShift ? std::round(p_value / p_step) * p_step : p_value;
}

void Handles::drag(const View& p_view, Placement& p_placement)
{
	const ImVec2 l_mouse = ImGui::GetIO().MousePos, l_way = l_mouse - m_startMouse;
	// A click alone shouldn't change anything.
	m_hasMoved |= getLength(l_way) > 2.0f;
	if (!m_hasMoved)
	{
		return;
	}
	for (Node* l_node : p_placement.getTransforms())
	{
		const auto l_start = m_startParameters.find(l_node->m_ID);
		// The ones that were added since then start without any effect.
		l_node->m_parameters = l_start == m_startParameters.end() ? l_node->m_type->m_parameters : l_start->second;
	}

	char l_label[64] = "";
	const OtherMoment l_moment(m_startMoment);
	if (m_dragged <= MOVE_Z)
	{
		// The place on the arrow that is closest to what is under the mouse.
		const auto l_getPlace = [&](const ImVec2& p_pixel) {
			const Vec3 l_ray = normalize(p_view.getRay(p_pixel)), l_offset = p_view.m_origin - m_startMiddle;
			const float l_cosine = dot(l_ray, m_startAxis);
			return (dot(l_offset, m_startAxis) - l_cosine * dot(l_offset, l_ray)) / std::max(1.0f - l_cosine * l_cosine, 1e-4f);
		};
		const float l_distance = snap(l_getPlace(l_mouse) - l_getPlace(m_startMouse), 0.25f);
		p_placement.move(m_startAxis * l_distance);
		std::snprintf(l_label, sizeof(l_label), "%c  %+.2f", "XYZ"[m_dragged], l_distance);
	}
	else if (m_dragged <= TURN_Z)
	{
		if (m_isSeenFromTheSide)
		{
			m_angle = (l_way.x * m_tangent.x + l_way.y * m_tangent.y) / std::max(ImLengthSqr(m_tangent), 1.0f);
		}
		else
		{
			const float l_angle = getAngle(p_view, m_startMiddle, m_startAxis, l_mouse);
			// So that it can go around more than once.
			m_angle += std::remainder(l_angle - m_lastAngle, 2.0f * PI);
			m_lastAngle = l_angle;
		}
		const float l_degrees = snap(m_angle * 180.0f / PI, 15.0f);
		p_placement.turn(m_dragged - TURN_X, l_degrees);
		std::snprintf(l_label, sizeof(l_label), "%c  %+.0f\xC2\xB0", "XYZ"[m_dragged - TURN_X], l_degrees);
	}
	else if (m_dragged == MOVE_FREELY)
	{
		const float l_unit = p_view.getPixelSize(m_startMiddle);
		p_placement.move(p_view.m_right * (l_way.x * l_unit) - p_view.m_up * (l_way.y * l_unit));
	}
	else
	{
		ImVec2 l_middle;
		p_view.project(m_startMiddle, l_middle);
		const float l_factor = std::max(snap(getLength(l_mouse - l_middle) / std::max(getLength(m_startMouse - l_middle), 1.0f), 0.1f), 0.02f);
		p_placement.resize(l_factor);
		std::snprintf(l_label, sizeof(l_label), "\xC3\x97 %.2f", l_factor);
	}
	m_label = l_label;
}

bool Handles::draw(int p_nodeID, const ImVec2& p_corner, const ImVec2& p_size)
{
	const bool l_isPressed = ImGui::IsItemActive(), l_isHovered = ImGui::IsItemHovered();
	if (!l_isPressed || p_nodeID != m_nodeID)
	{
		m_dragged = NONE;
	}
	m_nodeID = p_nodeID;
	Placement l_placement(Scene::getSingleton()->getNode(p_nodeID));
	if (!l_placement.isValid())
	{
		m_dragged = NONE;
		return false;
	}

	const View l_view = makeView(p_corner, p_size);
	if (m_dragged != NONE)
	{
		drag(l_view, l_placement);
	}
	const Vec3 l_middle = l_placement.getMiddle();
	ImVec2 l_pixel;
	if (!l_view.project(l_middle, l_pixel))
	{
		return m_dragged != NONE;
	}

	Shape l_shapes[COUNT];
	for (int i = 0; i < COUNT; i++)
	{
		const Vec3 l_axis = i <= MOVE_Z ? Pose().m_axes[i] : i <= TURN_Z ? l_placement.getAxis(i - TURN_X) : Vec3();
		l_shapes[i] = makeShape((Handle)i, l_view, l_middle, l_axis);
	}

	if (m_dragged == NONE)
	{
		m_hovered = NONE;
		float l_best = REACH;
		for (int i = 0; i < COUNT && l_isHovered; i++)
		{
			// Knobs are bigger than lines.
			const float l_size = i == RESIZE ? 8.0f : i == MOVE_FREELY ? 3.0f : 0.0f;
			const float l_distance = getDistance(l_shapes[i].m_line, ImGui::GetIO().MousePos) - l_size;
			if (l_shapes[i].m_canBeUsed && l_distance < l_best)
			{
				l_best = l_distance;
				m_hovered = (Handle)i;
			}
		}
		if (m_hovered != NONE && ImGui::IsItemActivated() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			startDragging(l_view, l_placement, l_shapes[m_hovered]);
		}
	}
	if (m_hovered != NONE || m_dragged != NONE)
	{
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
	}

	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->PushClipRect(p_corner, p_corner + p_size, true);
	// Rings first, so that the arrows can be seen in front of them.
	for (const Handle l_handle : { TURN_X, TURN_Y, TURN_Z, MOVE_X, MOVE_Y, MOVE_Z, MOVE_FREELY, RESIZE })
	{
		const Shape& l_shape = l_shapes[l_handle];
		paint(l_handle, l_shape);
		if (l_shape.m_canBeUsed && !l_shape.m_line.empty())
		{
			const bool l_isRing = l_handle >= TURN_X && l_handle <= TURN_Z;
			const ImVec2 l_grip = l_isRing ? l_shape.m_line[l_shape.m_line.size() / 2] : l_shape.m_line.back();
			ItemFinder::add(NAMES[l_handle], l_grip - ImVec2(4.0f, 4.0f), l_grip + ImVec2(4.0f, 4.0f));
		}
	}
	const std::string l_text = m_dragged == NONE ? (m_hovered == NONE ? "" : NAMES[m_hovered]) : m_label;
	if (!l_text.empty())
	{
		const ImVec2 l_size = theme::getTextSize(l_text, 17.0f, true) + ImVec2(20.0f, 10.0f);
		const ImVec2 l_start = ImMin(ImGui::GetIO().MousePos + ImVec2(16.0f, 18.0f), p_corner + p_size - l_size - ImVec2(6.0f, 6.0f));
		l_drawList->AddRectFilled(l_start, l_start + l_size, theme::fade(theme::BACKGROUND, 0.85f), l_size.y * 0.5f);
		theme::drawTextCentered(l_drawList, l_start + l_size * 0.5f, theme::TEXT, l_text, 17.0f, true);
	}
	l_drawList->PopClipRect();
	return m_dragged != NONE;
}