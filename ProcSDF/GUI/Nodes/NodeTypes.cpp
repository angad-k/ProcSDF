#include "GUI/Nodes/NodeTypes.h"
#include <map>
#include "GUI/Nodes/FinalNode.h"
#include "GUI/Nodes/ObjectNode.h"
#include "GUI/Nodes/OperationNodes.h"
#include "GUI/Nodes/PrimitiveNodes.h"
#include "GUI/Nodes/TransformNodes.h"

template<typename t_nodeType>
static Node* create()
{
	return new t_nodeType();
}

Node* createNode(const std::string& p_nodeName)
{
	static const std::map<std::string, Node* (*)()> l_types = {
		{ node_name::FINAL_NODE, create<FinalNode> },
		{ node_name::OBJECT_NODE, create<ObjectNode> },
		{ node_name::INTERSECTION_NODE, create<IntersectionNode> },
		{ node_name::UNION_NODE, create<UnionNode> },
		{ node_name::SUBTRACTION_NODE, create<SubtractionNode> },
		{ node_name::ROUND_NODE, create<RoundNode> },
		{ node_name::ONION_NODE, create<OnionNode> },
		{ node_name::SPHERE_NODE, create<SphereNode> },
		{ node_name::BOX_NODE, create<BoxNode> },
		{ node_name::TORUS_NODE, create<TorusNode> },
		{ node_name::BOX_FRAME_NODE, create<BoxFrameNode> },
		{ node_name::ROUND_BOX_NODE, create<RoundBoxNode> },
		{ node_name::CONE_NODE, create<ConeNode> },
		{ node_name::CAPSULE_NODE, create<CapsuleNode> },
		{ node_name::CYLINDER_NODE, create<CylinderNode> },
		{ node_name::TRANSLATION_NODE, create<TranslationNode> },
		{ node_name::ROTATIONX_NODE, create<RotationNodeX> },
		{ node_name::ROTATIONY_NODE, create<RotationNodeY> },
		{ node_name::ROTATIONZ_NODE, create<RotationNodeZ> },
		{ node_name::SCALING_NODE, create<ScaleNode> },
	};
	const auto l_type = l_types.find(p_nodeName);
	return l_type == l_types.end() ? nullptr : l_type->second();
}
