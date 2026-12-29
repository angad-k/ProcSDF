#pragma once
#include "GUI/Nodes/Node.h"

class PrimitiveNode : public Node {
public:
	PrimitiveNode()
	{
		m_titleColor = imgui_colors::PRIMITIVE;
		m_outputPins = { "Output" };
	}

	bool checkIfPrimitive() const override { return true; }
};

class SphereNode : public PrimitiveNode {
public:
	SphereNode()
	{
		m_nodeName = node_name::SPHERE_NODE;
		addFloat("Radius", 1.0f);
	}
};

class BoxNode : public PrimitiveNode {
public:
	BoxNode()
	{
		m_nodeName = node_name::BOX_NODE;
		addFloat3("Box Dimension", 2.0f, 2.0f, 2.0f);
	}
};

class TorusNode : public PrimitiveNode {
public:
	TorusNode()
	{
		m_nodeName = node_name::TORUS_NODE;
		addFloat("Path Radius", 1.0f);
		addFloat("Circle Radius", 0.3f);
	}
};

class BoxFrameNode : public PrimitiveNode {
public:
	BoxFrameNode()
	{
		m_nodeName = node_name::BOX_FRAME_NODE;
		addFloat3("Box Dimension", 1.0f, 1.0f, 1.0f);
		addFloat("Frame Thickness", 0.1f);
	}
};

class RoundBoxNode : public PrimitiveNode {
public:
	RoundBoxNode()
	{
		m_nodeName = node_name::ROUND_BOX_NODE;
		addFloat3("Box Dimension", 0.8f, 0.8f, 0.8f);
		addFloat("Radius", 0.2f);
	}
};

// The tip is at the origin and the base below it. sin and cos are of the angle at the tip.
class ConeNode : public PrimitiveNode {
public:
	ConeNode()
	{
		m_nodeName = node_name::CONE_NODE;
		addFloat("sin", 0.5f);
		addFloat("cos", 0.866f);
		addFloat("height", 1.5f);
	}
};

class CapsuleNode : public PrimitiveNode {
public:
	CapsuleNode()
	{
		m_nodeName = node_name::CAPSULE_NODE;
		addFloat3("Point1", 0.0f, -0.7f, 0.0f);
		addFloat3("Point2", 0.0f, 0.7f, 0.0f);
		addFloat("radius", 0.5f);
	}
};

class CylinderNode : public PrimitiveNode {
public:
	CylinderNode()
	{
		m_nodeName = node_name::CYLINDER_NODE;
		addFloat3("Point1", 0.0f, -1.0f, 0.0f);
		addFloat3("Point2", 0.0f, 1.0f, 0.0f);
		addFloat("radius", 0.7f);
	}
};
