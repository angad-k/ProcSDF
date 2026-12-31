#include "Scene/NodeType.h"
#include "Common/custom.h"

static std::vector<NodeTypePointer> makeNodeTypes()
{
	std::vector<NodeTypePointer> l_types;
	const auto l_add = [&](const std::string& p_name, const std::string& p_label, NodeKind p_kind, const std::string& p_group, const std::string& p_description,
		const std::vector<std::string>& p_inputs, const std::vector<Parameter>& p_parameters, const std::string& p_keywords = "", bool p_changesDistance = false, bool p_hasPlaces = false) {
		l_types.push_back(std::make_shared<NodeType>(NodeType{ p_name, p_label, p_kind, p_group, p_description, p_inputs, p_parameters, p_keywords, p_changesDistance, p_hasPlaces }));
	};
	const Parameter l_blend = Parameter::number("blend", "Blend", 0.0f, 0.0f, 10.0f)
		.describe("How softly the two melt into each other.");

	l_add("Sphere", "Sphere", NodeKind::SHAPE, "Shapes", "A ball.", {}, {
		Parameter::number("radius", "Radius", 1.0f, 0.0f, 1000.0f),
	}, "ball round circle");
	l_add("Box", "Box", NodeKind::SHAPE, "Shapes", "A box with sharp edges.", {}, {
		Parameter::vector("size", "Size", 2.0f, 2.0f, 2.0f),
	}, "cube block");
	l_add("RoundBox", "Round box", NodeKind::SHAPE, "Shapes", "A box with rounded edges.", {}, {
		Parameter::vector("size", "Size", 2.0f, 2.0f, 2.0f),
		Parameter::number("corner", "Corner radius", 0.2f, 0.0f, 100.0f),
	}, "cube block pillow");
	l_add("BoxFrame", "Box frame", NodeKind::SHAPE, "Shapes", "Only the edges of a box.", {}, {
		Parameter::vector("size", "Size", 2.0f, 2.0f, 2.0f),
		Parameter::number("thickness", "Thickness", 0.2f, 0.0f, 100.0f),
	}, "cube wire edges");
	l_add("Cylinder", "Cylinder", NodeKind::SHAPE, "Shapes", "A tube between two points, with flat ends.", {}, {
		Parameter::vector("start", "Start", 0.0f, -1.0f, 0.0f),
		Parameter::vector("end", "End", 0.0f, 1.0f, 0.0f),
		Parameter::number("radius", "Radius", 0.7f, 0.0f, 1000.0f),
	}, "tube pipe column");
	l_add("Capsule", "Capsule", NodeKind::SHAPE, "Shapes", "A tube between two points, with round ends.", {}, {
		Parameter::vector("start", "Start", 0.0f, -0.7f, 0.0f),
		Parameter::vector("end", "End", 0.0f, 0.7f, 0.0f),
		Parameter::number("radius", "Radius", 0.5f, 0.0f, 1000.0f),
	}, "pill sausage line");
	l_add("Cone", "Cone", NodeKind::SHAPE, "Shapes", "A cone that points up.", {}, {
		Parameter::number("radius", "Radius", 0.9f, 0.0f, 1000.0f),
		Parameter::number("height", "Height", 1.8f, 0.0f, 1000.0f),
	}, "spike hat");
	l_add("Torus", "Torus", NodeKind::SHAPE, "Shapes", "A ring that lies flat.", {}, {
		Parameter::number("radius", "Radius", 1.0f).describe("Below 0 it becomes a spindle, if the tube is thick enough."),
		Parameter::number("tube", "Tube radius", 0.3f, 0.0f, 1000.0f),
	}, "ring donut");
	l_add("Text", "3D text", NodeKind::SHAPE, "Shapes", "Solid letters. Type whatever you like.", {}, {
		Parameter::number("size", "Size", 0.8f, 0.0f, 100.0f).describe("How tall the capital letters are."),
		Parameter::number("depth", "Depth", 0.3f, 0.0f, 100.0f),
		Parameter::number("corner", "Roundness", 0.03f, 0.0f, 10.0f).describe("How much of the edges is rounded off."),
	}, "letters word name font write type");
	std::const_pointer_cast<NodeType>(l_types.back())->m_hasText = true;

	l_add("Union", "Union", NodeKind::OPERATION, "Combine", "Both shapes together.", { "First", "Second" }, { l_blend }, "add join merge melt smooth");
	l_add("Subtraction", "Subtraction", NodeKind::OPERATION, "Combine", "The first shape, with the second one cut out of it.", { "Shape", "Cut out" }, { l_blend }, "cut minus hole difference");
	l_add("Intersection", "Intersection", NodeKind::OPERATION, "Combine", "Only where both shapes are.", { "First", "Second" }, { l_blend }, "overlap and common");
	l_add("Round", "Inflate", NodeKind::OPERATION, "Combine", "Grows a shape in all directions, which also rounds its edges.", { "Shape" }, {
		Parameter::number("radius", "Amount", 0.1f),
	}, "round grow thicken");
	l_add("Onion", "Hollow", NodeKind::OPERATION, "Combine", "Leaves only the skin of a shape. Cut it open to see inside.", { "Shape" }, {
		Parameter::number("thickness", "Thickness", 0.2f, 0.0f, 100.0f),
	}, "onion shell skin empty");

	l_add("Translation", "Move", NodeKind::TRANSFORM, "Move", "Puts a shape somewhere else.", { "Shape" }, {
		Parameter::vector("offset", "By", 0.0f, 0.0f, 0.0f),
	}, "translate position shift");
	l_add("Rotation_X", "Rotate X", NodeKind::TRANSFORM, "Move", "Turns a shape around the x axis, like nodding.", { "Shape" }, {
		Parameter::angle("angle", "Angle", 0.0f),
	}, "rotation turn tilt");
	l_add("Rotation_Y", "Rotate Y", NodeKind::TRANSFORM, "Move", "Turns a shape around the y axis, like a carousel.", { "Shape" }, {
		Parameter::angle("angle", "Angle", 0.0f),
	}, "rotation turn spin");
	l_add("Rotation_Z", "Rotate Z", NodeKind::TRANSFORM, "Move", "Turns a shape around the z axis, like a clock.", { "Shape" }, {
		Parameter::angle("angle", "Angle", 0.0f),
	}, "rotation turn roll");
	l_add("Scale", "Scale", NodeKind::TRANSFORM, "Move", "Makes a shape bigger or smaller.", { "Shape" }, {
		Parameter::number("factor", "Factor", 1.0f),
	}, "size resize grow shrink", true);

	l_add("Twist", "Twist", NodeKind::TRANSFORM, "Bend and repeat", "Turns a shape further the higher up it is, like a towel that gets wrung out.", { "Shape" }, {
		Parameter::number("angle", "Angle", 45.0f, -360.0f, 360.0f, 0.5f).describe("How many degrees it turns on the way up, for every unit of height."),
	}, "screw spiral wring drill helix turn", true);
	l_add("Bend", "Bend", NodeKind::TRANSFORM, "Bend and repeat", "Bends a shape that lies along the x axis, like a banana.", { "Shape" }, {
		Parameter::number("angle", "Angle", 90.0f, -360.0f, 360.0f, 0.5f).describe("How many degrees there are between its two ends. 360 makes a ring."),
		Parameter::number("length", "Length", 2.0f, 0.0f, 1000.0f).describe("How much of it bends, from end to end. The rest stays straight."),
	}, "curve arc arch bow curl ring banana", true, true);
	l_add("Repeat", "Repeat", NodeKind::TRANSFORM, "Bend and repeat", "Makes copies of a shape and puts them in rows.", { "Shape" }, {
		Parameter::vector("spacing", "Spacing", 3.0f, 0.0f, 0.0f).describe("How far the copies are apart in each direction. 0 makes no copies that way."),
		Parameter::whole("copies", "Copies", 3, 1, 100).describe("How many there are in a row."),
		Parameter::toggle("endless", "Endless", false).describe("Lets the rows go on forever."),
		Parameter::number("gaps", "Leave out", 0.0f, 0.0f, 1.0f, 0.005f).describe("How many copies are missing, by chance. 0.5 is every other one on average."),
		Parameter::vector("shuffle", "Shuffle", 0.0f, 0.0f, 0.0f).describe("How far each copy moves out of its row by chance, to either side."),
		Parameter::angle("turn", "Turn", 0.0f).describe("How far each copy turns around the y axis by chance, to either side."),
		Parameter::whole("seed", "Seed", 1, 0, 1000).describe("Another number leaves out other copies and shuffles them differently."),
	}, "copy copies array grid row pattern tile duplicate many infinite random vary city", false, true);
	l_add("Mirror", "Mirror", NodeKind::TRANSFORM, "Bend and repeat", "Adds a mirror image of a shape.", { "Shape" }, {
		Parameter::toggle("x", "Left and right", true).describe("Puts the mirror image next to it, along the x axis."),
		Parameter::toggle("y", "Up and down", false).describe("Puts the mirror image below it, along the y axis."),
		Parameter::toggle("z", "Front and back", false).describe("Puts the mirror image behind it, along the z axis."),
		Parameter::number("distance", "Distance", 1.5f).describe("How far the shape gets moved away from the mirror first."),
	}, "reflect reflection symmetry symmetric flip copy both sides kaleidoscope", false, true);

	l_add("Object node", "Object", NodeKind::OBJECT, "Scene", "Gives a shape a material and puts it into the scene.", { "Shape" }, {}, "material show output final");
	return l_types;
}

const std::vector<NodeTypePointer>& getNodeTypes()
{
	static const std::vector<NodeTypePointer> s_types = makeNodeTypes();
	return s_types;
}

NodeTypePointer findNodeType(const std::string& p_name)
{
	for (const NodeTypePointer& l_type : getNodeTypes())
	{
		if (l_type->m_name == p_name)
		{
			return l_type;
		}
	}
	return nullptr;
}

NodeTypePointer makeCustomNodeType(const std::string& p_code)
{
	const custom::Description l_description = custom::describe(p_code, false);
	const custom::Kind l_kind = l_description.m_kind;
	if (l_kind != custom::Kind::SHAPE && l_kind != custom::Kind::OPERATION && l_kind != custom::Kind::TRANSFORM)
	{
		return nullptr;
	}
	NodeType l_type;
	l_type.m_name = l_description.m_name;
	l_type.m_label = l_description.m_name;
	l_type.m_kind = l_kind == custom::Kind::SHAPE ? NodeKind::SHAPE : l_kind == custom::Kind::OPERATION ? NodeKind::OPERATION : NodeKind::TRANSFORM;
	l_type.m_group = "Your own";
	l_type.m_description = "Made with your own code.";
	l_type.m_inputs = l_description.m_inputs;
	l_type.m_parameters = l_description.m_parameters;
	l_type.m_isCustom = true;
	l_type.m_argumentTypes = l_description.m_types;
	l_type.m_isFlat = l_description.m_isFlat;
	return std::make_shared<NodeType>(l_type);
}
