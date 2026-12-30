#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/CodeEditor.h"
#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include "ImGUI/imgui_internal.h"
#include "Common/custom.h"
#include "Common/History.h"
#include "Common/os.h"
#include "GUI/CodeField.h"
#include "GUI/ItemFinder.h"
#include "GUI/NodeActions.h"
#include "GUI/Theme.h"
#include "Rendering/Renderer.h"
#include "Rendering/ShaderGenerator.h"
#include "Scene/Scene.h"

static const float PADDING = 14.0f;
static const char* const HELP_TITLE = "Write your own";
// How long people have to stop typing before their code gets tried out.
static const double PAUSE = 0.4;

static bool s_isOpen = false;
static bool s_isMaterial = false;
// The node or material that it was opened for. Undo can change the name of the code, but not this.
static int s_ID = -1;
static std::string s_name;
// What people see, what they had when it was tried out last, and what the scene has.
static std::string s_code;
static std::string s_triedCode;
static std::string s_usedCode;
// Why the scene can't have it.
static std::string s_problem;
static double s_lastChange = 0.0;
// Every other text gets a field of its own, because fields remember what was typed.
static int s_field = 0;
static bool s_mustFocus = false;
// Unfinished code of closed editors, by whether it is for a material, and its name.
static std::map<std::pair<bool, std::string>, std::string> s_drafts;

struct Status
{
	const char* m_icon = ICON_CHECK;
	ImU32 m_color = theme::GREEN;
	std::string m_text;
	int m_line = 0;
};
static Status s_status;

// SOMETHING TO START WITH

// The lines are short enough for a small window.
static const char* const SHAPE_CODE = R"(// How far is it to the surface from here?
// Inside of the shape that is less than 0.
float MyShape(vec3 position,
    // These become settings.
    float size = 1.0,
    float bumps = 8.0,
    float height = 0.1)
{
    vec3 waves = sin(bumps*position);
    float bump = waves.x*waves.y*waves.z;
    float ball = length(position) - size;
    // The bumps can be closer than they seem,
    // so go a bit less far.
    return 0.6*(ball - height*bump);
}
)";
static const char* const OPERATION_CODE = R"(// Makes one distance out of two.
// min(first, second) shows both shapes,
// max(first, second) where they overlap.
float MyOperation(float first, float second,
    // These become settings.
    float steps = 3.0,
    float width = 0.3)
{
    float size = width/steps;
    float way = second - width - first + size;
    float zigzag = abs(mod(way, 2.0*size) - size);
    float stairs = 0.5*(second - width + first + zigzag);
    return min(min(first, second), stairs);
}
)";
static const char* const TRANSFORM_CODE = R"(// Where should we look for the shape
// instead of here?
vec3 MyTransform(vec3 position,
    // These become settings.
    float waves = 3.0,
    float height = 0.15)
{
    position.y -= height*sin(waves*position.x);
    return position;
}
)";
static const char* const PATTERN_CODE = R"(// Which color does it have here?
vec3 MyPattern(vec3 position,
    // These become settings.
    vec3 color = vec3(1.0, 0.4, 0.6),
    vec3 other_color = vec3(1.0, 0.95, 0.85),
    float stripes = 3.0)
{
    float wave = sin(2.0*PI*stripes*position.y);
    float side = smoothstep(-0.05, 0.05, wave);
    return mix(color, other_color, side);
}
)";

const std::vector<NodeTypePointer>& CodeEditor::getTemplates()
{
	static std::vector<NodeTypePointer> s_templates;
	if (s_templates.empty())
	{
		const auto l_add = [](const char* p_name, NodeKind p_kind, const char* p_description, const std::vector<std::string>& p_inputs) {
			NodeType l_type;
			l_type.m_name = p_name;
			l_type.m_label = p_name;
			l_type.m_kind = p_kind;
			l_type.m_group = "Your own";
			l_type.m_description = p_description;
			l_type.m_keywords = "own custom code function glsl write program formula";
			l_type.m_inputs = p_inputs;
			s_templates.push_back(std::make_shared<NodeType>(l_type));
		};
		l_add("New shape", NodeKind::SHAPE, "Write a shape yourself, as a function.", {});
		l_add("New operation", NodeKind::OPERATION, "Write your own way to combine two shapes.", { "First", "Second" });
		l_add("New transform", NodeKind::TRANSFORM, "Write your own way to move or bend a shape.", { "Shape" });
	}
	return s_templates;
}

bool CodeEditor::isTemplate(const NodeTypePointer& p_type)
{
	const std::vector<NodeTypePointer>& l_templates = getTemplates();
	return std::find(l_templates.begin(), l_templates.end(), p_type) != l_templates.end();
}

// Gives the function in the code a name that isn't taken.
static std::string withFreeName(const std::string& p_code, const std::string& p_name, const std::map<std::string, std::string>& p_taken)
{
	std::string l_name = p_name, l_code = p_code;
	for (int i = 2; p_taken.count(l_name); i++)
	{
		l_name = p_name + std::to_string(i);
	}
	return l_code.replace(l_code.find(p_name + "("), p_name.size(), l_name);
}

NodeTypePointer CodeEditor::startNode(const NodeTypePointer& p_template)
{
	Scene* l_scene = Scene::getSingleton();
	const bool l_isShape = p_template->m_kind == NodeKind::SHAPE, l_isOperation = p_template->m_kind == NodeKind::OPERATION;
	return l_scene->addCustomNode(withFreeName(l_isShape ? SHAPE_CODE : l_isOperation ? OPERATION_CODE : TRANSFORM_CODE,
		l_isShape ? "MyShape" : l_isOperation ? "MyOperation" : "MyTransform", l_scene->m_customNodes));
}

MaterialTypePointer CodeEditor::startMaterial()
{
	Scene* l_scene = Scene::getSingleton();
	return l_scene->addCustomMaterial(withFreeName(PATTERN_CODE, "MyPattern", l_scene->m_customMaterials));
}

// WHAT IS OPEN

// The name of the code in the scene, or an empty string when it isn't there anymore.
static std::string findName()
{
	const Scene* l_scene = Scene::getSingleton();
	if (!s_isMaterial)
	{
		const Node* l_node = l_scene->getNode(s_ID);
		return l_node && l_node->m_type->m_isCustom ? l_node->m_type->m_name : "";
	}
	for (const Material* l_material : l_scene->m_materials)
	{
		if (l_material->m_ID == s_ID && l_material->m_type->isCode())
		{
			return l_material->m_type->m_name;
		}
	}
	return "";
}

// Undo may have brought back other code, or none at all.
static void followScene()
{
	const std::string l_name = findName();
	const std::map<std::string, std::string>& l_codes = s_isMaterial ? Scene::getSingleton()->m_customMaterials : Scene::getSingleton()->m_customNodes;
	const auto l_code = l_codes.find(l_name);
	if (l_code == l_codes.end())
	{
		s_isOpen = false;
	}
	else if (l_name != s_name || l_code->second != s_usedCode)
	{
		s_name = l_name;
		s_usedCode = l_code->second;
		const auto l_draft = s_drafts.find({ s_isMaterial, s_name });
		s_code = l_draft == s_drafts.end() ? s_usedCode : l_draft->second;
		s_triedCode = s_usedCode;
		s_problem.clear();
		s_field++;
	}
}

// Gives the scene what people have written.
static void tryOut()
{
	Scene* l_scene = Scene::getSingleton();
	const std::string l_name = s_name;
	s_triedCode = s_code;
	s_problem = s_isMaterial ? l_scene->changeCustomMaterial(l_name, s_code) : l_scene->changeCustomNode(l_name, s_code);
	if (s_problem.empty())
	{
		s_drafts.erase({ s_isMaterial, l_name });
		s_usedCode = s_code;
		s_name = findName();
		// Code can also keep the graphics card busy until the page has to be closed.
		History::getSingleton()->keep();
	}
}

static void open(bool p_isMaterial, int p_ID)
{
	CodeEditor::close();
	s_isOpen = true;
	s_isMaterial = p_isMaterial;
	s_ID = p_ID;
	s_name.clear();
	s_status = Status();
	s_mustFocus = true;
	followScene();
}

void CodeEditor::openNode(int p_ID)
{
	open(false, p_ID);
}

void CodeEditor::openMaterial(int p_ID)
{
	open(true, p_ID);
}

bool CodeEditor::isOpen()
{
	return s_isOpen;
}

void CodeEditor::close()
{
	if (!s_isOpen)
	{
		return;
	}
	followScene();
	if (s_isOpen && s_code != s_triedCode)
	{
		tryOut();
	}
	if (s_isOpen && s_code != s_usedCode)
	{
		s_drafts[{ s_isMaterial, s_name }] = s_code;
	}
	s_isOpen = false;
}

void CodeEditor::reset()
{
	s_isOpen = false;
	s_drafts.clear();
}

// DRAWING

static custom::Kind getKind()
{
	return custom::describe(s_usedCode, s_isMaterial).m_kind;
}

// Whether the picture has something that needs this code. Nobody tells what is wrong with the code otherwise.
static bool isShown()
{
	const std::unordered_set<int> l_shown = NodeActions::findShown();
	const Scene* l_scene = Scene::getSingleton();
	return std::any_of(l_scene->m_nodes.begin(), l_scene->m_nodes.end(), [&](const Node* p_node) {
		const bool l_isUser = s_isMaterial ? p_node->is(NodeKind::OBJECT) && l_scene->getMaterial(p_node->m_materialID)->m_type->isCode() && l_scene->getMaterial(p_node->m_materialID)->m_type->m_name == s_name
			: p_node->m_type->m_isCustom && p_node->m_type->m_name == s_name;
		return l_isUser && l_shown.count(p_node->m_ID) && !ShaderGenerator::getSingleton()->isIncomplete(p_node->m_ID);
	});
}

// What is there to say about the code. Stays the same until the newest code is through.
static void updateStatus()
{
	const Renderer* l_renderer = Renderer::getSingleton();
	if (s_code != s_triedCode || l_renderer->isCompiling())
	{
		return;
	}
	s_status = Status();
	const bool l_hasError = !l_renderer->getShaderError().empty();
	const ShaderProblem& l_error = l_renderer->getShaderProblem();
	if (!s_problem.empty())
	{
		s_status = { ICON_WARNING, theme::RED, s_problem };
	}
	else if (!isShown())
	{
		s_status = { ICON_INFO, theme::ORANGE, "Nothing in the picture uses this yet, so nobody has checked it. Does it have something in every input?" };
	}
	else if (l_hasError && l_error.m_name == s_name && l_error.m_isMaterial == s_isMaterial)
	{
		s_status = { ICON_WARNING, theme::RED, "Line " + std::to_string(l_error.m_line) + ": " + l_error.m_message, l_error.m_line };
	}
	else if (l_hasError)
	{
		s_status = { ICON_WARNING, theme::RED, l_error.getText() };
	}
	else
	{
		s_status.m_text = "It works. Changes show as soon as you stop typing.";
	}
}

static const std::vector<std::string>& getWords()
{
	static std::vector<std::string> s_words;
	if (s_words.empty())
	{
		s_words = { "PI", "random", "dot2", "ndot" };
		for (const NodeTypePointer& l_type : getNodeTypes())
		{
			if (!l_type->m_changesDistance && !l_type->m_hasPlaces && !l_type->m_hasText)
			{
				s_words.push_back(l_type->m_name);
			}
		}
	}
	return s_words;
}

static void drawHelp()
{
	const auto l_explain = [](const char* p_code, const char* p_text) {
		theme::pushFont(theme::Font::CODE);
		ImGui::PushStyleColor(ImGuiCol_Text, theme::TEAL);
		ImGui::TextUnformatted(p_code);
		ImGui::PopStyleColor();
		theme::popFont();
		ImGui::TextUnformatted(p_text);
		ImGui::Dummy(ImVec2(0.0f, 4.0f));
	};
	ImGui::PushTextWrapPos(0.0f);
	if (s_isMaterial)
	{
		l_explain("vec3 Name(vec3 position)", "A pattern. It returns the color at a position.");
	}
	else
	{
		l_explain("float Name(vec3 position)", "A shape. It returns how far it is to the surface.");
		l_explain("float Name(vec2 position)", "A flat shape. It gets a setting for how thick it is.");
		l_explain("float Name(float first, float second)", "An operation. It makes one distance out of two.");
		l_explain("vec3 Name(vec3 position)", "A transform. It returns where to look instead.");
	}
	theme::heading("Settings");
	ImGui::TextUnformatted("Everything behind that becomes a setting: float, int, bool, vec2 or vec3. With = 2.0 behind it, it starts there. A vec3 with color in its name is a color.");
	ImGui::Dummy(ImVec2(0.0f, 4.0f));
	theme::heading("Good to know");
	ImGui::TextUnformatted(s_isMaterial ? "The language is GLSL. Helpers go above the function, and Sphere, Box and all the others are there as well."
		: "The language is GLSL. Helpers go above the function, and Sphere, Box and all the others are there as well. Most shapes from the page of Inigo Quilez work when you paste them.");
	ImGui::PopTextWrapPos();
	ImGui::Dummy(ImVec2(0.0f, 4.0f));
	if (!s_isMaterial && theme::button(ICON_ARROW_SQUARE_OUT "  Shapes to paste"))
	{
		OS::openLink("https://iquilezles.org/articles/distfunctions/");
	}
}

static void drawHeader(float p_width)
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	if (theme::button(ICON_CARET_LEFT "  Nodes##Back to the nodes"))
	{
		CodeEditor::close();
	}
	theme::tooltip("Esc");

	const custom::Kind l_kind = getKind();
	const std::string l_label = l_kind == custom::Kind::SHAPE ? "Shape" : l_kind == custom::Kind::OPERATION ? "Operation" : l_kind == custom::Kind::TRANSFORM ? "Transform"
		: l_kind == custom::Kind::PATTERN ? "Pattern" : "Material";
	const float l_left = ImGui::GetItemRectMax().x + 16.0f, l_radius = theme::ROW_SIZE * 0.5f, l_right = l_corner.x + p_width - theme::ROW_SIZE - 8.0f;
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	const ImVec2 l_middle(l_left + l_radius, l_corner.y + l_radius);
	l_drawList->AddCircleFilled(l_middle, l_radius, ImGui::GetColorU32(theme::TEAL));
	theme::drawTextCentered(l_drawList, l_middle, theme::INK, ICON_CODE, 22.0f);
	const float l_textLeft = l_middle.x + l_radius + 10.0f;
	theme::drawText(l_drawList, ImVec2(l_textLeft, l_corner.y - 2.0f), theme::TEXT, theme::shorten(s_name, l_right - l_textLeft, theme::TEXT_SIZE, true), theme::TEXT_SIZE, true);
	theme::drawText(l_drawList, ImVec2(l_textLeft, l_corner.y + 18.0f), theme::QUIET, l_label, 16.0f);

	ImGui::SetCursorScreenPos(ImVec2(l_corner.x + p_width - theme::ROW_SIZE, l_corner.y));
	if (theme::iconButton(ICON_QUESTION, "How this works"))
	{
		ImGui::OpenPopup(HELP_TITLE);
	}
	if (theme::beginDialog(HELP_TITLE, 480.0f))
	{
		drawHelp();
		theme::endDialog();
	}
}

bool CodeEditor::draw()
{
	if (s_isOpen)
	{
		followScene();
	}
	const ImVec2 l_corner = ImGui::GetCursorScreenPos(), l_size = ImGui::GetContentRegionAvail();
	if (!s_isOpen || l_size.x < 1.0f || l_size.y < 1.0f)
	{
		return s_isOpen;
	}
	if (s_code != s_triedCode)
	{
		if (ImGui::GetTime() - s_lastChange > PAUSE)
		{
			tryOut();
		}
		theme::requestFrame();
	}
	updateStatus();

	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_corner, l_corner + l_size, ImGui::GetColorU32(theme::PANEL), theme::CARD_ROUNDING);
	const float l_width = l_size.x - 2.0f * PADDING;
	ImGui::SetCursorScreenPos(l_corner + ImVec2(PADDING, PADDING));
	drawHeader(l_width);

	const float l_iconSpace = 32.0f;
	const float l_statusHeight = std::min(ImGui::CalcTextSize(s_status.m_text.c_str(), nullptr, false, l_width - l_iconSpace).y, 4.0f * theme::TEXT_SIZE);
	const ImVec2 l_field = l_corner + ImVec2(PADDING, PADDING + theme::ROW_SIZE + 12.0f);
	const ImVec2 l_fieldEnd = l_corner + l_size - ImVec2(PADDING, PADDING + l_statusHeight + 10.0f);
	ImGui::SetCursorScreenPos(l_field);
	ImGui::PushID(s_field);
	// The line only fits as long as nothing has changed.
	if (CodeField::draw("Code", s_code, ImMax(l_fieldEnd - l_field, ImVec2(80.0f, 60.0f)), getWords(), s_code == s_triedCode ? s_status.m_line : 0, s_mustFocus))
	{
		s_lastChange = ImGui::GetTime();
	}
	ImGui::PopID();
	s_mustFocus = false;

	const bool l_isWaiting = s_code != s_triedCode || Renderer::getSingleton()->isCompiling();
	const float l_opacity = theme::animate(ImGui::GetID("status"), l_isWaiting ? 0.45f : 1.0f, 1.0f, 10.0f);
	const ImVec2 l_text(l_corner.x + PADDING + l_iconSpace, l_fieldEnd.y + 10.0f);
	theme::drawTextCentered(l_drawList, ImVec2(l_corner.x + PADDING + 13.0f, l_text.y + theme::TEXT_SIZE * 0.5f), theme::fade(s_status.m_color, l_opacity), s_status.m_icon, 22.0f);
	const ImVec4 l_clip(l_corner.x, l_text.y, l_corner.x + l_size.x, l_text.y + l_statusHeight);
	l_drawList->AddText(ImGui::GetFont(), ImGui::GetFontSize(), l_text, ImGui::GetColorU32(theme::fade(theme::TEXT, l_opacity)), s_status.m_text.c_str(), nullptr, l_width - l_iconSpace, &l_clip);
	ItemFinder::add(s_status.m_text, l_text, l_text + ImVec2(l_width - l_iconSpace, l_statusHeight));
	return true;
}
