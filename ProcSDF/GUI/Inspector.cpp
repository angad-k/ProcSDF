#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/Inspector.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include "ImGUI/imgui_internal.h"
#include "Common/custom.h"
#include "GUI/CodeEditor.h"
#include "GUI/GUI.h"
#include "GUI/ItemFinder.h"
#include "GUI/NodeActions.h"
#include "GUI/NodeEditor.h"
#include "GUI/ParameterEditor.h"
#include "GUI/Theme.h"
#include "Rendering/ShaderGenerator.h"
#include "Rendering/TextAtlas.h"
#include "Scene/Scene.h"

static const float PADDING = 16.0f;

Inspector* Inspector::s_inspector = nullptr;

static void drawText(const std::string& p_text, ImU32 p_color = theme::QUIET)
{
	ImGui::PushStyleColor(ImGuiCol_Text, p_color);
	ImGui::PushTextWrapPos(0.0f);
	ImGui::TextUnformatted(p_text.c_str());
	ImGui::PopTextWrapPos();
	ImGui::PopStyleColor();
}

// An icon on a colored circle with the name of what the panel is about.
static void drawTitle(const char* p_icon, ImU32 p_color, const std::string& p_name)
{
	const float l_size = 44.0f;
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const float l_width = ImGui::GetContentRegionAvail().x;
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	const ImVec2 l_middle = l_corner + ImVec2(l_size, l_size) * 0.5f;
	l_drawList->AddCircleFilled(l_middle, l_size * 0.5f, ImGui::GetColorU32(p_color));
	theme::drawTextCentered(l_drawList, l_middle, theme::INK, p_icon, 28.0f);
	theme::drawText(l_drawList, l_corner + ImVec2(l_size + 12.0f, (l_size - 26.0f) * 0.5f), theme::TEXT, theme::shorten(p_name, l_width - l_size - 12.0f, 26.0f, true), 26.0f, true);
	ImGui::Dummy(ImVec2(l_width, l_size));
}

// A few words about something that is missing.
static void drawHint(const std::string& p_text)
{
	const float l_width = ImGui::GetContentRegionAvail().x, l_padding = 12.0f;
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const ImVec2 l_textSize = ImGui::CalcTextSize(p_text.c_str(), nullptr, false, l_width - 2.0f * l_padding);
	ImGui::GetWindowDrawList()->AddRectFilled(l_corner, l_corner + ImVec2(l_width, l_textSize.y + 2.0f * l_padding), ImGui::GetColorU32(theme::mix(theme::PANEL, theme::ORANGE, 0.16f)), theme::FIELD_ROUNDING);
	ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), ImGui::GetFontSize(), l_corner + ImVec2(l_padding, l_padding), ImGui::GetColorU32(theme::TEXT), p_text.c_str(), nullptr, l_width - 2.0f * l_padding);
	ImGui::Dummy(ImVec2(l_width, l_textSize.y + 2.0f * l_padding));
}

void Inspector::draw()
{
	const std::vector<int> l_selection = NodeEditor::getSingleton()->getSelection();
	if (l_selection != m_lastSelection)
	{
		m_lastSelection = l_selection;
		ImGui::SetNextWindowScroll(ImVec2(0.0f, 0.0f));
	}

	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(PADDING, PADDING));
	ImGui::BeginChild("Content", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_AlwaysUseWindowPadding);
	ImGui::PopStyleVar();
	// Something else fades in.
	const ImGuiID l_ID = ImHashData(l_selection.data(), l_selection.size() * sizeof(int), ImGui::GetID("content"));
	ImGui::PushStyleVar(ImGuiStyleVar_Alpha, theme::animate(l_ID, 1.0f, 0.2f, 14.0f));
	if (l_selection.empty())
	{
		drawScene();
	}
	else if (l_selection.size() == 1)
	{
		ImGui::PushID(l_selection[0]);
		drawNode(*Scene::getSingleton()->getNode(l_selection[0]));
		ImGui::PopID();
	}
	else
	{
		drawSeveral(l_selection);
	}
	ImGui::PopStyleVar();
	ImGui::EndChild();
}

// THE SCENE

void Inspector::drawScene()
{
	drawTitle(ICON_PLANET, theme::PURPLE, "Scene");
	drawText("How the whole picture looks.");
	ImGui::Dummy(ImVec2(0.0f, 2.0f));
	std::vector<SettingGroup>& l_groups = Scene::getSingleton()->m_settings;
	const auto l_drawAll = [&](bool p_isAdvanced) {
		for (size_t i = 0; i < l_groups.size(); i++)
		{
			if (l_groups[i].m_isAdvanced == p_isAdvanced && drawSection(l_groups[i].m_key, theme::getIcon(l_groups[i]), l_groups[i].m_label, !p_isAdvanced))
			{
				drawSettings(l_groups[i], getDefaultSettings()[i]);
			}
		}
	};
	l_drawAll(false);
	if (std::any_of(l_groups.begin(), l_groups.end(), [](const SettingGroup& p_group) { return p_group.m_isAdvanced; })
		&& drawSection("more", ICON_DOTS_THREE, "More", false))
	{
		l_drawAll(true);
	}
}

// A heading that people can open and close. Returns whether it is open.
bool Inspector::drawSection(const std::string& p_key, const char* p_icon, const std::string& p_label, bool p_isOpenAtFirst)
{
	bool& l_isOpen = m_isOpen.emplace(p_key, p_isOpenAtFirst).first->second;
	const ImVec2 l_corner = ImGui::GetCursorScreenPos(), l_size(ImGui::GetContentRegionAvail().x, 36.0f);
	if (ImGui::InvisibleButton(p_label.c_str(), l_size))
	{
		l_isOpen = !l_isOpen;
	}
	const ImGuiID l_ID = ImGui::GetItemID();
	const float l_hover = theme::animate(l_ID, ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);
	const float l_turn = theme::animate(ImHashStr("open", 0, l_ID), l_isOpen ? 1.0f : 0.0f, l_isOpen ? 1.0f : 0.0f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_corner - ImVec2(8.0f, 0.0f), l_corner + l_size + ImVec2(8.0f, 0.0f), ImGui::GetColorU32(theme::fade(theme::FIELD, l_hover)), theme::FIELD_ROUNDING);
	const float l_middle = l_corner.y + l_size.y * 0.5f;
	theme::drawTextCentered(l_drawList, ImVec2(l_corner.x + 11.0f, l_middle), theme::mix(theme::QUIET, theme::YELLOW, l_turn), p_icon, 22.0f);
	theme::drawText(l_drawList, ImVec2(l_corner.x + 32.0f, l_middle - theme::TEXT_SIZE * 0.5f), theme::TEXT, p_label, theme::TEXT_SIZE, true);
	// The arrow turns from the right to the bottom.
	const ImVec2 l_tip(ImCos(0.5f * IM_PI * l_turn), ImSin(0.5f * IM_PI * l_turn)), l_side(-l_tip.y, l_tip.x), l_center(l_corner.x + l_size.x - 10.0f, l_middle);
	const ImVec2 l_arrow[3] = { l_center - l_tip * 2.5f - l_side * 5.0f, l_center + l_tip * 2.5f, l_center - l_tip * 2.5f + l_side * 5.0f };
	l_drawList->AddPolyline(l_arrow, 3, ImGui::GetColorU32(theme::QUIET), 0, 2.0f);
	return l_isOpen;
}

void Inspector::drawSettings(SettingGroup& p_group, const SettingGroup& p_defaults)
{
	ImGui::PushID(p_group.m_key.c_str());
	if (!p_group.m_description.empty())
	{
		theme::pushFont(theme::Font::SMALL);
		drawText(p_group.m_description);
		theme::popFont();
	}
	ParameterEditor::draw(p_group.m_parameters, p_defaults.m_parameters, !p_group.m_isAdvanced);
	ImGui::Dummy(ImVec2(0.0f, 6.0f));
	ImGui::PopID();
}

// NODES

void Inspector::drawNode(Node& p_node)
{
	NodeEditor* l_editor = NodeEditor::getSingleton();
	drawTitle(theme::getIcon(*p_node.m_type), theme::getColor(*p_node.m_type), p_node.m_type->m_label);
	drawText(p_node.m_type->m_description);
	ImGui::Dummy(ImVec2(0.0f, 4.0f));
	if (p_node.m_type->m_isCustom && !CodeEditor::isOpen() && theme::button(ICON_CODE "  Edit the code", theme::Look::NORMAL, -FLT_MIN))
	{
		CodeEditor::openNode(p_node.m_ID);
	}

	const int l_freeInput = NodeActions::findFreeInput(p_node);
	if (l_freeInput >= 0)
	{
		drawHint(p_node.m_inputs.size() == 1 ? "Nothing goes into this yet." : "Nothing goes into \"" + p_node.m_type->m_inputs[l_freeInput] + "\" yet.");
		if (theme::button(ICON_PLUS "  Add a shape", theme::Look::NORMAL, -FLT_MIN))
		{
			l_editor->openAddMenu();
		}
		ImGui::Dummy(ImVec2(0.0f, 4.0f));
	}
	else if (!NodeActions::findShown().count(p_node.m_ID))
	{
		drawHint("This isn't in the picture yet, because no object shows it.");
		if (theme::button(ICON_EYE "  Show it", theme::Look::NORMAL, -FLT_MIN))
		{
			NodeActions::show(p_node.m_ID);
		}
		ImGui::Dummy(ImVec2(0.0f, 4.0f));
	}

	if (p_node.m_type->m_hasText)
	{
		char l_text[NODE_TEXT_LIMIT + 1];
		snprintf(l_text, sizeof(l_text), "%s", p_node.m_text.c_str());
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (ImGui::InputTextWithHint("##Text", "Your text", l_text, sizeof(l_text)))
		{
			p_node.m_text = l_text;
		}
		ItemFinder::add("Text", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
		// A character has up to 4 bytes, so there may be a few left that none fits into.
		if (p_node.m_text.size() + 4 > NODE_TEXT_LIMIT)
		{
			drawHint("There is no room for more characters.");
			ItemFinder::add("Full text", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
		}
		if (!TextAtlas::hasLetters(p_node.m_text))
		{
			drawHint("Some of these characters don't show, because the fonts only have Latin, Hindi and some Japanese ones.");
			ItemFinder::add("Missing letters", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
		}
	}
	ParameterEditor::draw(p_node.m_parameters, p_node.m_type->m_parameters);
	if (p_node.is(NodeKind::OBJECT))
	{
		theme::heading("Material");
		drawMaterialPicker({ &p_node });
		drawMaterial(p_node);
	}

	ImGui::Dummy(ImVec2(0.0f, 8.0f));
	drawActions();
}

// What can be done with everything that is selected.
void Inspector::drawActions()
{
	const float l_width = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
	if (theme::button(ICON_STACK "  Duplicate", theme::Look::NORMAL, l_width))
	{
		NodeEditor::getSingleton()->duplicateSelection();
	}
	theme::tooltip(GUI::getShortcut("D"));
	ImGui::SameLine();
	if (theme::button(ICON_TRASH "  Delete", theme::Look::NORMAL, l_width))
	{
		NodeEditor::getSingleton()->deleteSelection();
	}
	theme::tooltip("Del");
}

void Inspector::drawSeveral(const std::vector<int>& p_IDs)
{
	NodeEditor* l_editor = NodeEditor::getSingleton();
	std::vector<Node*> l_objects;
	for (int l_ID : p_IDs)
	{
		Node* l_node = Scene::getSingleton()->getNode(l_ID);
		if (l_node->is(NodeKind::OBJECT))
		{
			l_objects.push_back(l_node);
		}
	}
	drawTitle(ICON_SELECTION_ALL, theme::PINK, std::to_string(p_IDs.size()) + " nodes");
	ImGui::Dummy(ImVec2(0.0f, 2.0f));

	if (p_IDs.size() - l_objects.size() >= 2)
	{
		theme::heading("Combine them");
		const char* const l_names[] = { "Union", "Subtraction", "Intersection" };
		const float l_gap = ImGui::GetStyle().ItemSpacing.x, l_width = std::floor((ImGui::GetContentRegionAvail().x - 2.0f * l_gap) / 3.0f);
		for (const char* l_name : l_names)
		{
			const NodeTypePointer l_type = findNodeType(l_name);
			const ImVec2 l_corner = ImGui::GetCursorScreenPos(), l_size(l_width, 70.0f);
			const bool l_isPressed = ImGui::InvisibleButton(("combine " + l_type->m_label).c_str(), l_size);
			const float l_hover = theme::animate(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);
			ImDrawList* l_drawList = ImGui::GetWindowDrawList();
			l_drawList->AddRectFilled(l_corner, l_corner + l_size, ImGui::GetColorU32(theme::mix(theme::FIELD, theme::HOVER, l_hover)), theme::FIELD_ROUNDING);
			theme::drawTextCentered(l_drawList, l_corner + ImVec2(l_width * 0.5f, 26.0f), theme::getColor(*l_type), theme::getIcon(*l_type), 30.0f + 3.0f * l_hover);
			theme::drawTextCentered(l_drawList, l_corner + ImVec2(l_width * 0.5f, 54.0f), theme::mix(theme::QUIET, theme::TEXT, l_hover), theme::shorten(l_type->m_label, l_width - 4.0f, 16.0f), 16.0f);
			theme::tooltip(l_type->m_description);
			ImGui::SameLine();
			if (l_isPressed)
			{
				l_editor->addNode(l_type);
				ImGui::NewLine();
				return;
			}
		}
		ImGui::NewLine();
	}
	if (!l_objects.empty())
	{
		theme::heading("Material");
		drawMaterialPicker(l_objects);
	}

	ImGui::Dummy(ImVec2(0.0f, 8.0f));
	if (theme::button(ICON_GRID_NINE "  Arrange", theme::Look::NORMAL, -FLT_MIN))
	{
		l_editor->arrangeSelection();
	}
	theme::tooltip("Puts them in order, from left to right.");
	drawActions();
}

// MATERIALS

static size_t countObjects(int p_materialID)
{
	const std::vector<Node*>& l_nodes = Scene::getSingleton()->m_nodes;
	return std::count_if(l_nodes.begin(), l_nodes.end(), [&](const Node* p_node) { return p_node->is(NodeKind::OBJECT) && p_node->m_materialID == p_materialID; });
}

static bool drawMaterialBall(const Material& p_material, bool p_isChosen, float p_size)
{
	ImGui::PushID(p_material.m_ID);
	const ImVec2 l_middle = ImGui::GetCursorScreenPos() + ImVec2(p_size, p_size) * 0.5f;
	const bool l_isPressed = ImGui::InvisibleButton(("material " + std::to_string(p_material.m_ID)).c_str(), ImVec2(p_size, p_size));
	const float l_scale = theme::spring(ImGui::GetItemID(), ImGui::IsItemActive() ? 0.88f : ImGui::IsItemHovered() ? 1.1f : 1.0f, 1.0f);
	const float l_choice = theme::animate(ImHashStr("chosen", 0, ImGui::GetItemID()), p_isChosen ? 1.0f : 0.0f, p_isChosen ? 1.0f : 0.0f);
	const float l_radius = p_size * 0.5f - 5.0f;
	if (l_choice > 0.0f)
	{
		ImGui::GetWindowDrawList()->AddCircle(l_middle, l_radius + 3.5f, ImGui::GetColorU32(theme::fade(theme::PINK, l_choice)), 0, 2.5f);
	}
	theme::drawBall(ImGui::GetWindowDrawList(), l_middle, l_radius * l_scale * (1.0f - 0.06f * l_choice), p_material);
	theme::tooltip(p_material.m_name);
	ImGui::PopID();
	return l_isPressed;
}

// All materials as balls. The objects get the one that someone clicks on.
void Inspector::drawMaterialPicker(const std::vector<Node*>& p_objects)
{
	Scene* l_scene = Scene::getSingleton();
	const int l_columns = 6;
	const float l_size = std::floor(ImGui::GetContentRegionAvail().x / l_columns);
	const auto l_assign = [&](int p_materialID) {
		for (Node* l_object : p_objects)
		{
			l_object->m_materialID = p_materialID;
		}
		l_scene->markChanged();
	};

	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
	int l_column = 0;
	for (const Material* l_material : l_scene->m_materials)
	{
		const bool l_isChosen = std::all_of(p_objects.begin(), p_objects.end(), [&](const Node* p_object) { return p_object->m_materialID == l_material->m_ID; });
		if (drawMaterialBall(*l_material, l_isChosen, l_size))
		{
			l_assign(l_material->m_ID);
		}
		if (++l_column % l_columns != 0)
		{
			ImGui::SameLine();
		}
	}
	const ImVec2 l_middle = ImGui::GetCursorScreenPos() + ImVec2(l_size, l_size) * 0.5f;
	const bool l_isPressed = ImGui::InvisibleButton("New material", ImVec2(l_size, l_size));
	const float l_scale = theme::spring(ImGui::GetItemID(), ImGui::IsItemActive() ? 0.88f : ImGui::IsItemHovered() ? 1.1f : 1.0f, 1.0f);
	const float l_radius = (l_size * 0.5f - 5.0f) * l_scale;
	ImGui::GetWindowDrawList()->AddCircleFilled(l_middle, l_radius, ImGui::GetColorU32(ImGui::IsItemHovered() ? theme::HOVER : theme::FIELD));
	theme::drawTextCentered(ImGui::GetWindowDrawList(), l_middle, theme::TEXT, ICON_PLUS, l_radius * 1.1f);
	theme::tooltip("New material");
	ImGui::PopStyleVar();
	ImGui::Dummy(ImVec2(0.0f, 2.0f));
	if (l_isPressed)
	{
		l_assign(NodeActions::addMaterial());
	}
}

// Gives a material another kind. The color and whatever else both kinds have stay the same.
static void changeKind(Material* p_material, const MaterialTypePointer& p_type)
{
	Scene* l_scene = Scene::getSingleton();
	Material* l_new = new Material(p_type);
	l_new->m_ID = p_material->m_ID;
	const std::string l_number = " " + std::to_string(p_material->m_ID + 1);
	l_new->m_name = p_material->m_name == p_material->m_type->m_label + l_number ? p_type->m_label + l_number : p_material->m_name;
	for (Parameter& l_parameter : l_new->m_parameters)
	{
		const Parameter* l_old = findParameter(p_material->m_parameters, l_parameter.m_key);
		if (l_old && l_old->m_type == l_parameter.m_type)
		{
			l_parameter.m_numbers = l_old->m_numbers;
		}
	}
	std::replace(l_scene->m_materials.begin(), l_scene->m_materials.end(), p_material, l_new);
	delete p_material;
	l_scene->markChanged();
}

void Inspector::drawMaterial(Node& p_object)
{
	Scene* l_scene = Scene::getSingleton();
	Material* l_material = l_scene->getMaterial(p_object.m_materialID);
	ImGui::PushID(l_material->m_ID);

	const size_t l_users = countObjects(l_material->m_ID);
	if (l_users > 1)
	{
		drawText(std::to_string(l_users) + " objects have this one.");
		if (theme::button(ICON_COPY "  Make it separate", theme::Look::NORMAL, -FLT_MIN))
		{
			Material* l_copy = l_scene->addMaterial(l_material->m_type);
			l_copy->m_parameters = l_material->m_parameters;
			p_object.m_materialID = l_copy->m_ID;
			l_material = l_copy;
		}
	}

	char l_name[64];
	snprintf(l_name, sizeof(l_name), "%s", l_material->m_name.c_str());
	const bool l_canDelete = l_scene->m_materials.size() > 1;
	ImGui::SetNextItemWidth(l_canDelete ? -theme::ROW_SIZE - 6.0f : -FLT_MIN);
	if (ImGui::InputTextWithHint("##Material name", "Name", l_name, sizeof(l_name)))
	{
		l_material->m_name = l_name;
	}
	ItemFinder::add("Material name", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
	bool l_mustDelete = false;
	if (l_canDelete)
	{
		ImGui::SameLine(0.0f, 6.0f);
		l_mustDelete = theme::iconButton(ICON_TRASH, "Delete this material");
	}

	std::vector<MaterialTypePointer> l_types = getMaterialTypes();
	for (const auto& l_custom : l_scene->m_customMaterials)
	{
		l_types.push_back(makeCustomMaterialType(l_custom.second));
	}
	MaterialTypePointer l_newType;
	const float l_end = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 6.0f));
	for (size_t i = 0; i < l_types.size(); i++)
	{
		const float l_width = theme::getTextSize(l_types[i]->m_label).x + 44.0f;
		if (i > 0 && ImGui::GetItemRectMax().x + 6.0f + l_width <= l_end)
		{
			ImGui::SameLine();
		}
		const bool l_isOn = l_types[i]->m_name == l_material->m_type->m_name;
		if (theme::chip(theme::getIcon(l_types[i]->m_kind), l_types[i]->m_label, l_isOn, l_width) && !l_isOn)
		{
			l_newType = l_types[i];
		}
		theme::tooltip(l_types[i]->m_description);
	}
	const std::string l_ownLabel = "Your own";
	const float l_ownWidth = theme::getTextSize(l_ownLabel).x + 44.0f;
	if (ImGui::GetItemRectMax().x + 6.0f + l_ownWidth <= l_end)
	{
		ImGui::SameLine();
	}
	const bool l_isOwn = theme::chip(ICON_CODE, l_ownLabel, false, l_ownWidth);
	theme::tooltip("Write a pattern yourself, as a function.");
	ImGui::PopStyleVar();
	if (l_material->m_type->isCode() && !CodeEditor::isOpen() && theme::button(ICON_CODE "  Edit the code", theme::Look::NORMAL, -FLT_MIN))
	{
		CodeEditor::openMaterial(l_material->m_ID);
	}

	ImGui::Dummy(ImVec2(0.0f, 2.0f));
	ParameterEditor::draw(l_material->m_parameters, l_material->m_type->m_parameters);
	ImGui::PopID();
	if (l_newType)
	{
		changeKind(l_material, l_newType);
	}
	else if (l_isOwn)
	{
		changeKind(l_material, CodeEditor::startMaterial());
		CodeEditor::openMaterial(p_object.m_materialID);
	}
	else if (l_mustDelete)
	{
		l_scene->deleteMaterial(l_material->m_ID);
	}
}

void Inspector::openCode(const std::string& p_fileName, const std::string& p_code)
{
	Scene* l_scene = Scene::getSingleton();
	const custom::Description l_material = custom::describe(p_code, true);
	// A function that turns a position into a vec3 can be a pattern or a transform. Only patterns have colors.
	const bool l_isMaterial = l_material.m_kind == custom::Kind::SCATTER || (l_material.m_kind == custom::Kind::PATTERN
		&& std::any_of(l_material.m_parameters.begin(), l_material.m_parameters.end(), [](const Parameter& p_parameter) { return p_parameter.m_type == Parameter::Type::COLOR; }));
	if (l_isMaterial)
	{
		l_scene->addMaterial(l_scene->addCustomMaterial(p_code));
		GUI::getSingleton()->notify(l_material.m_name + " is one of your materials now. Select an object to use it.");
	}
	else if (const NodeTypePointer l_type = l_scene->addCustomNode(p_code))
	{
		NodeEditor::getSingleton()->addNode(l_type);
	}
	else
	{
		GUI::getSingleton()->notify(p_fileName + ": " + custom::describe(p_code, false).m_problem, true);
	}
}
