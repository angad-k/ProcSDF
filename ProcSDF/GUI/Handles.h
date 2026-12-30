#pragma once
#include <map>
#include <string>
#include <vector>
#include "ImGUI/imgui.h"
#include "Common/Vec3.h"
#include "Common/parameter.h"
class Placement;

// Arrows, rings and a knob over the picture, which move, turn and resize what is selected.
class Handles
{
private:
	static Handles* s_handles;

	enum Handle
	{
		NONE = -1,
		MOVE_X, MOVE_Y, MOVE_Z,
		TURN_X, TURN_Y, TURN_Z,
		MOVE_FREELY,
		RESIZE,
		COUNT
	};

	// How the picture shows the scene.
	struct View
	{
		Vec3 m_origin;
		Vec3 m_right;
		Vec3 m_up;
		Vec3 m_back;
		ImVec2 m_middle;
		// How many pixels something is wide that is as wide as it is far away.
		float m_zoom = 1.0f;

		// False for what is behind the camera.
		bool project(const Vec3& p_position, ImVec2& p_pixel) const;
		// The direction from the camera to a pixel.
		Vec3 getRay(const ImVec2& p_pixel) const;
		// How big things are that take up one pixel, at this position.
		float getPixelSize(const Vec3& p_position) const;
	};

	// A handle on the screen.
	struct Shape
	{
		// Where it can be grabbed.
		std::vector<ImVec2> m_line;
		// The part of a ring that is behind the others.
		std::vector<ImVec2> m_back;
		bool m_canBeUsed = true;
	};

	Handle m_hovered = NONE;
	Handle m_dragged = NONE;
	// The node that is selected.
	int m_nodeID = -1;

	// What there was when the mouse button went down. Every movement starts again from there.
	ImVec2 m_startMouse;
	Vec3 m_startMiddle;
	Vec3 m_startAxis;
	float m_startMoment = 0.0f;
	std::map<int, std::vector<Parameter>> m_startParameters;
	bool m_hasMoved = false;
	// How far a ring was turned so far, and the angle of the mouse for that. In radians.
	float m_angle = 0.0f;
	float m_lastAngle = 0.0f;
	// The direction on the screen that turns a ring which is seen from the side, in pixels per radian.
	ImVec2 m_tangent;
	bool m_isSeenFromTheSide = false;
	// What it does right now, for people.
	std::string m_label;

	static View makeView(const ImVec2& p_corner, const ImVec2& p_size);
	static Shape makeShape(Handle p_handle, const View& p_view, const Vec3& p_middle, const Vec3& p_axis);
	static float getAngle(const View& p_view, const Vec3& p_middle, const Vec3& p_axis, const ImVec2& p_mouse);

	void startDragging(const View& p_view, const Placement& p_placement, const Shape& p_shape);
	void drag(const View& p_view, Placement& p_placement);
	void paint(Handle p_handle, const Shape& p_shape) const;
public:
	static Handles* getSingleton() {
		if (!s_handles)
		{
			s_handles = new Handles();
		}
		return s_handles;
	}

	// Call this right after the picture, which has to be an item that can be pressed.
	void draw(int p_nodeID, const ImVec2& p_corner, const ImVec2& p_size);
	// Whether the mouse is on a handle or drags one, so that it doesn't turn the camera too.
	bool isInUse() const
	{
		return m_hovered != NONE || m_dragged != NONE;
	}
	// For when nothing is selected.
	void letGo()
	{
		m_hovered = m_dragged = NONE;
	}
};