#include "Rendering/MeshExporter.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <type_traits>
#include <utility>
#include <GLFW/glfw3.h>
#include <json/json.h>
#include "Common/logger.h"
#include "Common/os.h"
#include "GUI/GUI.h"
#include "Rendering/Renderer.h"
#include "Rendering/ShaderGenerator.h"
#include "Rendering/TextAtlas.h"
#include "Scene/Extent.h"
#include "Scene/Scene.h"

static const std::string MESH_VERTEX_SHADER = GLSL_VERSION +
	"void main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }";
static const std::string MESH_SHADER =
#include "Rendering/Shaders/mesh.fs"
"";

MeshExporter* MeshExporter::s_meshExporter = nullptr;

// These are the same in mesh.fs.
static const int WIDTH = 512;
static const int EDGE_ROUNDS = 17;

// The textures have room for this many items and answers.
static const int ITEM_ROWS = 64;
static const int ANSWER_ROWS = 512;
// Every pixel of an answer has four numbers.
static const int BLOCK_PIXELS = 183;
static const int BLOCK_POINTS = 9 * 9 * 9;

// How many cells the longest side of the scene gets, for every level of detail.
static const int DETAILS[3] = { 80, 160, 320 };
// Scenes with little surface, like thin towers on a big square, get more of them. This many times at most.
static const double MORE_CELLS = 2.0;
// The same while looking for the bounds.
static const int BOUNDS_CELLS = 32;
static const int BOUNDS_ROUNDS = 8;
// Shapes that nobody knows the size of have to be this close, in distances between the camera and what it looks at.
// Their distances are often wrong from far away, so if there is nothing it looks closer.
static const double SEARCH_START = 4.0;
static const double SEARCH_END = 0.05;

// How long to work per frame, in seconds.
static const double FRAME_TIME = 0.012;
// Longer than this is only fine if there is no other way.
static const double SLOW_FRAME_TIME = 0.06;
static const double MINIMUM_BUDGET = 20000.0;
static const double MAXIMUM_BUDGET = 1000000.0;

// How far corners stay away from the sides of their cell. Two of them never end up in the same place that way.
static const double MARGIN = 0.01;
// Surfaces that meet at a sharper angle than this have an edge between them. This is the cosine of it.
static const float SMOOTH_LIMIT = 0.77f;

// What is at a place in the grid that has no block.
static const int UNKNOWN_PLACE = -1;
static const int REQUESTED_PLACE = -2;
static const int EMPTY_PLACE = -3;

// Half of the diagonal of a cube. Everything in a cell is at most this far from the closest corner of the cell.
static const double HALF_DIAGONAL = 0.8660255;

// Gives the memory back, which clear and = {} don't.
static void release(auto&... p_lists)
{
	((p_lists = std::remove_reference_t<decltype(p_lists)>()), ...);
}

// CELLS
// The corners of a cell have a bit for every axis. Its edges are counted by axis, and then by the bits of the two axes
// after that.

static int getCellEdge(int p_cornerA, int p_cornerB)
{
	const int l_bit = p_cornerA ^ p_cornerB;
	const int l_axis = l_bit == 1 ? 0 : l_bit == 2 ? 1 : 2;
	return 4 * l_axis + ((p_cornerA >> ((l_axis + 1) % 3)) & 1) + 2 * ((p_cornerA >> ((l_axis + 2) % 3)) & 1);
}

// The start of an edge, as a corner of the cell.
static int getEdgeStart(int p_edge)
{
	const int l_axis = p_edge / 4;
	return ((p_edge & 1) << ((l_axis + 1) % 3)) | (((p_edge >> 1) & 1) << ((l_axis + 2) % 3));
}

// The corners around a side of a cell in a circle. Sides are counted by axis, with the lower one first.
static std::array<int, 4> getSideCorners(int p_side)
{
	const int l_axis = p_side / 2;
	const int l_first = (p_side & 1) << l_axis, l_u = 1 << ((l_axis + 1) % 3), l_v = 1 << ((l_axis + 2) % 3);
	return { l_first, l_first | l_u, l_first | l_u | l_v, l_first | l_v };
}

// Whether two pieces of the surface go through a side. Then there are two ways to connect what goes through its edges.
static bool isAmbiguous(int p_corners, int p_side)
{
	const std::array<int, 4> l_ring = getSideCorners(p_side);
	const auto l_isInside = [&](int i) { return ((p_corners >> l_ring[i]) & 1) != 0; };
	return l_isInside(0) == l_isInside(2) && l_isInside(1) == l_isInside(3) && l_isInside(0) != l_isInside(1);
}

// Puts together the edges that the same piece of surface goes through.
MeshExporter::Pieces MeshExporter::getPieces(int p_corners, int p_turnedSides)
{
	int l_groups[12];
	for (int i = 0; i < 12; i++)
	{
		l_groups[i] = i;
	}
	const auto l_connect = [&](int p_a, int p_b) {
		const int l_from = l_groups[p_a], l_to = l_groups[p_b];
		std::replace(std::begin(l_groups), std::end(l_groups), l_from, l_to);
	};
	for (int l_side = 0; l_side < 6; l_side++)
	{
		const std::array<int, 4> l_ring = getSideCorners(l_side);
		const auto l_isInside = [&](int i) { return ((p_corners >> l_ring[i % 4]) & 1) != 0; };
		const auto l_getEdge = [&](int i) { return getCellEdge(l_ring[i % 4], l_ring[(i + 1) % 4]); };
		if (isAmbiguous(p_corners, l_side))
		{
			// The surface goes around the two corners that are inside, or around the other two if it is turned.
			const bool l_goesAround = ((p_turnedSides >> l_side) & 1) == 0;
			for (int i = 0; i < 4; i++)
			{
				if (l_isInside(i) == l_goesAround)
				{
					l_connect(l_getEdge(i + 3), l_getEdge(i));
				}
			}
			continue;
		}
		int l_last = -1;
		for (int i = 0; i < 4; i++)
		{
			if (l_isInside(i) != l_isInside(i + 1))
			{
				if (l_last >= 0)
				{
					l_connect(l_last, l_getEdge(i));
				}
				l_last = l_getEdge(i);
			}
		}
	}

	Pieces l_pieces;
	int l_names[12];
	int l_count = 0;
	std::fill(std::begin(l_names), std::end(l_names), -1);
	for (int i = 0; i < 12; i++)
	{
		const int l_start = getEdgeStart(i);
		const bool l_isCrossed = ((p_corners >> l_start) & 1) != ((p_corners >> (l_start | (1 << (i / 4)))) & 1);
		if (l_isCrossed && l_names[l_groups[i]] < 0)
		{
			l_names[l_groups[i]] = l_count++;
		}
		l_pieces[i] = (int8_t)(l_isCrossed ? l_names[l_groups[i]] : -1);
	}
	return l_pieces;
}

// Which corners of a cell are inside of something, one bit for each.
int MeshExporter::getCorners(const std::array<int, 3>& p_cell) const
{
	const int l_number = m_blockNumbers[p_cell[0] / 8 + m_blockCounts[0] * (p_cell[1] / 8 + m_blockCounts[1] * (p_cell[2] / 8))];
	if (l_number < 0)
	{
		return 0;
	}
	int l_corners = 0;
	for (int i = 0; i < 8; i++)
	{
		l_corners |= (int)m_blocks[l_number].isInside(p_cell[0] % 8 + (i & 1), p_cell[1] % 8 + ((i >> 1) & 1), p_cell[2] % 8 + (i >> 2)) << i;
	}
	return l_corners;
}

int64_t MeshExporter::getKey(const std::array<int, 3>& p_cell) const
{
	return p_cell[0] + 8 * m_blockCounts[0] * (p_cell[1] + 8 * (int64_t)m_blockCounts[1] * p_cell[2]);
}

int MeshExporter::getTurnedSides(const std::array<int, 3>& p_cell) const
{
	const auto l_entry = m_turnedSides.find(getKey(p_cell));
	return l_entry == m_turnedSides.end() ? 0 : l_entry->second;
}

// The number of the edge that starts at a point of the grid. The surface has to go through it.
uint32_t MeshExporter::findEdge(const std::array<int, 3>& p_point, int p_axis) const
{
	const Block& l_block = m_blocks[m_blockNumbers[p_point[0] / 8 + m_blockCounts[0] * (p_point[1] / 8 + m_blockCounts[1] * (p_point[2] / 8))]];
	const uint16_t l_edge = (uint16_t)(3 * (p_point[0] % 8 + 8 * (p_point[1] % 8) + 64 * (p_point[2] % 8)) + p_axis);
	const auto l_first = m_edges.begin() + l_block.m_firstEdge;
	return (uint32_t)(std::lower_bound(l_first, l_first + l_block.m_edgeCount, l_edge) - m_edges.begin());
}

// STARTING AND STOPPING

void MeshExporter::start(const MeshSettings& p_settings)
{
	if (isBusy())
	{
		return;
	}
	m_settings = p_settings;
	m_settings.m_size = std::min(std::max(m_settings.m_size, 1.0f), 10000.0f);
	m_progress = 0.0f;
	// Something may have changed in this frame, and then the shader that we need doesn't exist yet.
	m_stage = Stage::WAITING;
	GUI::getSingleton()->keepAwake();
}

void MeshExporter::cancel()
{
	m_stage = Stage::IDLE;
	m_progress = 0.0f;
	release(m_uniforms, m_texts, m_objects, m_materials, m_answers, m_answerBytes, m_items, m_distances, m_thinItems, m_blockNumbers, m_blocks, m_edges, m_surface,
		m_quads, m_turnedSides, m_places, m_normals, m_cornerObjects, m_colors, m_colorCorners, m_order, m_file);
	glDeleteTextures(1, &m_itemTexture);
	glDeleteTextures(1, &m_answerTexture);
	glDeleteFramebuffers(1, &m_framebuffer);
	m_itemTexture = m_answerTexture = m_framebuffer = 0;
	// The program stays, because the next export is often one of the same scene.
}

void MeshExporter::fail(const std::string& p_message)
{
	cancel();
	GUI::getSingleton()->notify(p_message, true);
}

void MeshExporter::update()
{
	if (!isBusy())
	{
		return;
	}
	GUI::getSingleton()->keepAwake();
	for (const auto& l_text : m_texts)
	{
		const Uniform l_place = TextAtlas::getSingleton()->getPlace(l_text.first.m_name, l_text.second);
		if (m_stage < Stage::SEPARATING && !std::equal(std::begin(l_place.m_values), std::end(l_place.m_values), l_text.first.m_values))
		{
			fail("A text has changed, so the export had to stop.");
			return;
		}
	}
	const double l_end = glfwGetTime() + FRAME_TIME;
	const Stage l_first = m_stage;
	do
	{
		step();
		// Compiling goes on in the background, so there is nothing to do but to wait for the next frame.
	} while (isBusy() && m_stage != Stage::COMPILING && l_first != Stage::COMPILING && glfwGetTime() < l_end);

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glBindVertexArray(0);
	glBindTexture(GL_TEXTURE_2D, 0);
}

void MeshExporter::step()
{
	// Where every stage starts, as a part of the whole.
	const auto l_setProgress = [&](float p_from, float p_to, size_t p_all) {
		m_progress = std::max(m_progress, p_from + (p_to - p_from) * std::min((float)m_next / std::max(p_all, (size_t)1), 1.0f));
	};
	switch (m_stage)
	{
	case Stage::IDLE: break;
	case Stage::WAITING: startCompiling(); break;
	case Stage::COMPILING: compile(); break;
	case Stage::FINDING_BOUNDS: l_setProgress(0.05f, 0.1f, m_items.size() / 4); findBounds(); break;
	case Stage::FINDING_BLOCKS: l_setProgress(0.1f, 0.12f, m_items.size() / 4); findBlocks(); break;
	case Stage::MEASURING_BLOCKS: l_setProgress(0.12f, 0.53f, m_items.size() / 4); measureBlocks(); break;
	case Stage::FINDING_THIN_PARTS: l_setProgress(0.53f, 0.55f, m_thinItems.size() / 4); findThinParts(); break;
	case Stage::MEASURING_EDGES: l_setProgress(0.55f, 0.8f, m_edges.size()); measureEdges(); break;
	case Stage::SEPARATING: l_setProgress(0.8f, 0.83f, m_blocks.size()); separate(); break;
	case Stage::PLACING_CORNERS: l_setProgress(0.83f, 0.9f, m_blocks.size()); placeCorners(); break;
	case Stage::MEASURING_COLORS: l_setProgress(0.9f, 0.93f, m_colorCorners.size()); measureColors(); break;
	case Stage::WRITING_CORNERS: l_setProgress(0.93f, 0.95f, m_order.size()); writeCorners(); break;
	case Stage::WRITING_TRIANGLES: l_setProgress(0.95f, 1.0f, m_edges.size()); writeTriangles(); break;
	}
}

// Remembers all that the export needs, so that the scene can change meanwhile.
void MeshExporter::readScene()
{
	const Scene* l_scene = Scene::getSingleton();
	const auto l_remember = [&](const std::vector<Uniform>& p_uniforms) {
		m_uniforms.insert(m_uniforms.end(), p_uniforms.begin(), p_uniforms.end());
	};
	TextAtlas* l_atlas = TextAtlas::getSingleton();
	l_atlas->update();
	const ExtentMemory l_memory;
	for (const Node* l_node : l_scene->m_nodes)
	{
		l_remember(l_node->getUniforms());
		if (l_node->m_type->m_hasText)
		{
			m_texts.emplace_back(l_atlas->getPlace(l_node->getTextUniformName(), l_node->m_text), l_node->m_text);
		}
	}
	for (const Material* l_material : l_scene->m_materials)
	{
		l_remember(l_material->getUniforms());
	}
	for (const SettingGroup& l_group : l_scene->m_settings)
	{
		l_remember(l_group.getUniforms());
	}

	const Camera& l_camera = l_scene->m_camera;
	float l_rotation[9];
	l_camera.getRotation(l_rotation);
	m_cameraDistance = std::max((double)l_camera.m_distance, 0.01);
	for (int i = 0; i < 3; i++)
	{
		m_target[i] = l_camera.m_origin[i] - l_rotation[6 + i] * l_camera.m_distance;
		m_boxMin[i] = Extent::UNKNOWN;
		m_boxMax[i] = -Extent::UNKNOWN;
	}

	for (int l_number = 1; const Node* l_node = l_scene->getNode(ShaderGenerator::getSingleton()->getObjectNode(l_number)); l_number++)
	{
		const Extent l_extent = getExtent(l_node);
		for (int i = 0; i < 3; i++)
		{
			m_boxMin[i] = std::min(m_boxMin[i], (double)l_extent.m_min[i]);
			m_boxMax[i] = std::max(m_boxMax[i], (double)l_extent.m_max[i]);
		}

		// People know an object by its shape. What it is made of has a name of its own.
		const Node* l_shape = l_node->m_inputs[0];
		while (l_shape && l_shape->is(NodeKind::TRANSFORM) && l_shape->m_inputs[0])
		{
			l_shape = l_shape->m_inputs[0];
		}
		MeshObject l_object;
		l_object.m_name = l_shape && l_shape->m_type->m_hasText && !l_shape->m_text.empty() ? l_shape->m_text
			: (l_shape ? l_shape->m_type->m_label : l_node->m_type->m_label) + " " + std::to_string(l_node->m_ID);

		const Material* l_source = l_scene->getMaterial(l_node->m_materialID);
		const auto l_known = std::find_if(m_materials.begin(), m_materials.end(), [&](const MeshMaterial& p_material) { return p_material.m_ID == l_source->m_ID; });
		l_object.m_material = (int)(l_known - m_materials.begin());
		if (l_known == m_materials.end())
		{
			MeshMaterial l_material;
			l_material.m_ID = l_source->m_ID;
			l_material.m_name = l_source->m_name;
			l_material.m_kind = l_source->m_type->m_kind;
			const Uniform l_colors = l_source->getColor().getUniform("");
			for (int i = 0; i < 3; i++)
			{
				// The same as to_linear in colors.fs. Corners have the colors of a pattern.
				const float l_color = l_material.hasPattern() ? 1.0f : std::min(std::max(l_colors.m_values[i], 0.0f), 1.0f);
				l_material.m_color[i] = l_color < 0.04045f ? l_color / 12.92f : std::pow((l_color + 0.055f) / 1.055f, 2.4f);
			}
			const auto l_getNumber = [&](const std::string& p_key, float p_otherwise) {
				for (const Parameter& l_parameter : l_source->m_parameters)
				{
					if (l_parameter.m_key == p_key)
					{
						return std::max(l_parameter.getUniform("").m_values[0], 0.0f);
					}
				}
				return p_otherwise;
			};
			// Someone's own code can have parameters with any name.
			if (l_material.hasPattern())
			{
				l_material.m_roughness = l_getNumber("surface_shine", 0.0f) > 0.5f ? l_getNumber("surface_roughness", 0.0f) : 1.0f;
			}
			else if (l_source->is(MaterialKind::MATTE) || l_source->is(MaterialKind::CUSTOM))
			{
				l_material.m_roughness = 1.0f;
			}
			else
			{
				l_material.m_roughness = l_getNumber("roughness", 1.0f);
				l_material.m_ior = l_getNumber("ior", 1.0f);
				l_material.m_energy = l_getNumber("energy", 0.0f);
			}
			m_materials.push_back(l_material);
		}
		m_objects.push_back(l_object);
	}
}

// THE GRAPHICS CARD

void MeshExporter::startCompiling()
{
	readScene();
	if (m_objects.empty())
	{
		fail("There is nothing to export yet. Connect a shape to an object first.");
		return;
	}
	findLimits(SEARCH_START);

	const std::string l_shader = ShaderGenerator::getSingleton()->makeShader(MESH_SHADER);
	if (l_shader != m_shader || m_program == 0)
	{
		glDeleteProgram(m_program);
		m_shader = l_shader;
		m_program = Renderer::createProgram(MESH_VERTEX_SHADER, l_shader);
		m_isLinked = false;
		m_framesCompiling = 0;
	}
	m_stage = Stage::COMPILING;
}

void MeshExporter::compile()
{
	const Renderer* l_renderer = Renderer::getSingleton();
	if (!m_isLinked)
	{
		// The same as in Renderer::finishCompiling.
		m_framesCompiling++;
		m_progress = 0.05f * (1.0f - 1.0f / (1.0f + 0.02f * m_framesCompiling));
		if (!l_renderer->isCompiled(m_program) || (!l_renderer->m_canPollCompilation && m_framesCompiling < 3))
		{
			return;
		}
		GLint l_isLinked = GL_FALSE;
		glGetProgramiv(m_program, GL_LINK_STATUS, &l_isLinked);
		if (!l_isLinked)
		{
			ERR(Renderer::getProgramLog(m_program));
			Renderer::deleteShaders(m_program);
			glDeleteProgram(m_program);
			m_program = 0;
			fail("The graphics card can't make a model of this scene.");
			return;
		}
		Renderer::deleteShaders(m_program);
		m_isLinked = true;
	}

	if (m_VAO == 0)
	{
		glGenVertexArrays(1, &m_VAO);
	}
#ifdef __EMSCRIPTEN__
	m_canDrawFloats = Renderer::hasExtension("EXT_color_buffer_float");
#endif
	const auto l_makeTexture = [](GLuint& p_texture, GLenum p_format, GLenum p_type, int p_rows) {
		glGenTextures(1, &p_texture);
		glBindTexture(GL_TEXTURE_2D, p_texture);
		glTexImage2D(GL_TEXTURE_2D, 0, p_format, WIDTH, p_rows, 0, GL_RGBA, p_type, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	};
	l_makeTexture(m_itemTexture, GL_RGBA32F, GL_FLOAT, ITEM_ROWS);
	l_makeTexture(m_answerTexture, m_canDrawFloats ? GL_RGBA32F : GL_RGBA8, m_canDrawFloats ? GL_FLOAT : GL_UNSIGNED_BYTE, ANSWER_ROWS);
	glBindTexture(GL_TEXTURE_2D, 0);
	glGenFramebuffers(1, &m_framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_answerTexture, 0);

	glUseProgram(m_program);
	for (const Uniform& l_uniform : m_uniforms)
	{
		const GLint l_location = glGetUniformLocation(m_program, l_uniform.m_name.c_str());
		switch (l_uniform.m_size)
		{
		case 1: glUniform1fv(l_location, 1, l_uniform.m_values); break;
		case 2: glUniform2fv(l_location, 1, l_uniform.m_values); break;
		case 3: glUniform3fv(l_location, 1, l_uniform.m_values); break;
		}
	}
	m_budget = MINIMUM_BUDGET;
	m_lastWork = m_lastSpeed = 0.0;
	m_cells = DETAILS[(int)m_settings.m_detail];
	m_isRefined = false;
	m_items.clear();
	m_stage = Stage::FINDING_BOUNDS;
}

// How many items to give to the GPU at once.
int MeshExporter::getBatch(size_t p_itemCount, ItemKind p_kind) const
{
	const int l_room = p_kind == ItemKind::BLOCKS ? WIDTH * ANSWER_ROWS / BLOCK_PIXELS : WIDTH * ITEM_ROWS;
	const int l_affordable = std::max((int)(m_budget / (p_kind == ItemKind::BLOCKS ? BLOCK_POINTS : EDGE_ROUNDS)), 1);
	return (int)std::min(p_itemCount - m_next, (size_t)std::min(l_room, l_affordable));
}

// Asks the shader about some items. The answers stay until the next call: all distances in a block, x first, or one pixel
// for everything else.
const float* MeshExporter::measure(const float* p_items, int p_count, ItemKind p_kind)
{
	// The GPU can still be busy with the picture, and that must not count. Reading makes us wait for it.
	glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
	float l_unused[4];
	glReadPixels(0, 0, 1, 1, GL_RGBA, m_canDrawFloats ? GL_FLOAT : GL_UNSIGNED_BYTE, l_unused);
	const double l_start = glfwGetTime();
	const int l_pixels = p_kind == ItemKind::BLOCKS ? BLOCK_PIXELS : 1;
	const int l_rows = (p_count * l_pixels + WIDTH - 1) / WIDTH;
	const int l_itemRows = (p_count + WIDTH - 1) / WIDTH;
	std::vector<float> l_items(p_items, p_items + 4 * (size_t)p_count);
	l_items.resize(4 * (size_t)WIDTH * l_itemRows);

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, m_itemTexture);
	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, WIDTH, l_itemRows, GL_RGBA, GL_FLOAT, l_items.data());

	glUseProgram(m_program);
	TextAtlas::getSingleton()->bind(m_program);
	const auto l_getLocation = [&](const char* p_name) { return glGetUniformLocation(m_program, p_name); };
	const auto l_setVector = [&](const char* p_name, const std::array<double, 3>& p_vector) {
		glUniform3f(l_getLocation(p_name), (float)p_vector[0], (float)p_vector[1], (float)p_vector[2]);
	};
	glUniform1i(l_getLocation("u_sample"), 0);
	glUniform1i(l_getLocation("u_mesh_items"), 0);
	glUniform1i(l_getLocation("u_mesh_pixels"), l_pixels);
	glUniform1i(l_getLocation("u_mesh_kind"), (int)p_kind);
	glUniform1f(l_getLocation("u_mesh_step"), (float)m_step);
	glUniform1f(l_getLocation("u_mesh_cell"), (float)m_cell);
	glUniform1f(l_getLocation("u_mesh_nudge"), (float)m_nudge);
	l_setVector("u_mesh_corner", m_corner);
	l_setVector("u_mesh_min", m_limitMin);
	l_setVector("u_mesh_max", m_limitMax);

	glBindVertexArray(m_VAO);
	glViewport(0, 0, WIDTH, l_rows);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glDisable(GL_SCISSOR_TEST);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);

	const size_t l_size = 4 * (size_t)WIDTH * l_rows;
	m_answers.resize(l_size);
	if (m_canDrawFloats)
	{
		glUniform1i(l_getLocation("u_mesh_part"), -1);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glReadPixels(0, 0, WIDTH, l_rows, GL_RGBA, GL_FLOAT, m_answers.data());
	}
	else
	{
		m_answerBytes.resize(l_size);
		for (int l_part = 0; l_part < 4; l_part++)
		{
			glUniform1i(l_getLocation("u_mesh_part"), l_part);
			glDrawArrays(GL_TRIANGLES, 0, 3);
			glReadPixels(0, 0, WIDTH, l_rows, GL_RGBA, GL_UNSIGNED_BYTE, m_answerBytes.data());
			for (size_t i = 0; i < l_size; i += 4)
			{
				std::memcpy(&m_answers[i + l_part], &m_answerBytes[i], 4);
			}
		}
	}

	// Reading waits for the GPU, so this is how long it really took.
	const double l_time = glfwGetTime() - l_start;
	const double l_work = (double)p_count * (p_kind == ItemKind::BLOCKS ? BLOCK_POINTS : EDGE_ROUNDS);
	const double l_speed = l_work / std::max(l_time, 1e-4);
	if (l_time < 0.6 * FRAME_TIME)
	{
		m_budget *= l_time < 0.25 * FRAME_TIME ? 2.0 : 1.2;
	}
	else if (l_time > FRAME_TIME)
	{
		// Some machines, for instance ones without a graphics card, take long to answer however little they are asked. More
		// at once is a lot faster there.
		const bool l_isMoreFaster = l_work > m_lastWork ? l_speed > 1.25 * m_lastSpeed : 1.25 * l_speed < m_lastSpeed;
		m_budget *= l_isMoreFaster && l_time < SLOW_FRAME_TIME ? 1.5 : std::max(FRAME_TIME / l_time, 0.5);
	}
	m_budget = std::min(std::max(m_budget, MINIMUM_BUDGET), MAXIMUM_BUDGET);
	m_lastWork = l_work;
	m_lastSpeed = l_speed;
	return m_answers.data();
}

// THE BOUNDS

// Decides which part of the scene to look at. Where it goes on forever, that is what the camera looks at.
void MeshExporter::findLimits(double p_searchReach)
{
	m_searchReach = 0.0;
	m_isCut = false;
	m_round = 0;
	for (int i = 0; i < 3; i++)
	{
		const double l_min = m_boxMin[i], l_max = m_boxMax[i];
		const bool l_isUnknown = l_min <= -Extent::UNKNOWN || l_max >= Extent::UNKNOWN;
		m_isOpen[i] = l_isUnknown || l_min <= -Extent::ENDLESS || l_max >= Extent::ENDLESS;
		if (!m_isOpen[i])
		{
			const double l_room = 0.02 * (l_max - l_min) + 1e-4 + 1e-6 * std::max(std::abs(l_min), std::abs(l_max));
			m_limitMin[i] = l_min - l_room;
			m_limitMax[i] = l_max + l_room;
		}
		else
		{
			const bool l_isSearching = l_isUnknown && p_searchReach > 0.0;
			const double l_limit = m_cameraDistance * (l_isSearching ? p_searchReach : 1.0);
			m_limitMin[i] = m_target[i] - l_limit;
			m_limitMax[i] = m_target[i] + l_limit;
			m_searchReach = l_isSearching ? p_searchReach : m_searchReach;
			m_isCut = m_isCut || !l_isSearching;
		}
	}
	m_min = m_limitMin;
	m_max = m_limitMax;
}

// Looks at all of the box with few big cells, and makes it smaller until nothing is empty at its sides.
void MeshExporter::findBounds()
{
	const int l_points = BOUNDS_CELLS + 1;
	if (m_items.empty())
	{
		m_next = 0;
		m_step = 1.0;
		m_cell = std::max({ m_max[0] - m_min[0], m_max[1] - m_min[1], m_max[2] - m_min[2] }) / (BOUNDS_CELLS - 1);
		for (int i = 0; i < 3; i++)
		{
			m_corner[i] = 0.5 * (m_min[i] + m_max[i]) - 0.5 * BOUNDS_CELLS * m_cell;
		}
		for (int i = 0; i < 64; i++)
		{
			m_items.insert(m_items.end(), { (float)(i % 4), (float)(i / 4 % 4), (float)(i / 16), 0.0f });
		}
		m_distances.resize((size_t)l_points * l_points * l_points);
	}

	const int l_count = getBatch(64, ItemKind::BLOCKS);
	const float* l_answers = measure(&m_items[4 * m_next], l_count, ItemKind::BLOCKS);
	for (int i = 0; i < l_count; i++, m_next++)
	{
		for (int j = 0; j < BLOCK_POINTS; j++)
		{
			const int x = 8 * (int)m_items[4 * m_next] + j % 9, y = 8 * (int)m_items[4 * m_next + 1] + j / 9 % 9, z = 8 * (int)m_items[4 * m_next + 2] + j / 81;
			m_distances[x + l_points * (y + l_points * z)] = l_answers[4 * BLOCK_PIXELS * i + j];
		}
	}
	if (m_next < 64)
	{
		return;
	}

	std::array<int, 3> l_first = { l_points, l_points, l_points }, l_last = { -1, -1, -1 };
	const auto l_include = [&](const std::array<int, 3>& p_point) {
		for (int i = 0; i < 3; i++)
		{
			l_first[i] = std::min(l_first[i], p_point[i]);
			l_last[i] = std::max(l_last[i], p_point[i]);
		}
	};
	const int l_steps[3] = { 1, l_points, l_points * l_points };
	for (int i = 0; i < (int)m_distances.size(); i++)
	{
		const std::array<int, 3> l_point = { i % l_points, i / l_points % l_points, i / (l_points * l_points) };
		if (std::abs(m_distances[i]) <= HALF_DIAGONAL * m_cell)
		{
			l_include(l_point);
		}
		for (int l_axis = 0; l_axis < 3; l_axis++)
		{
			// Custom shapes can say that their surface is further away than it is.
			if (l_point[l_axis] < BOUNDS_CELLS && (m_distances[i] < 0.0f) != (m_distances[i + l_steps[l_axis]] < 0.0f))
			{
				l_include(l_point);
				std::array<int, 3> l_other = l_point;
				l_other[l_axis]++;
				l_include(l_other);
			}
		}
	}
	m_items.clear();
	if (l_last[0] < 0)
	{
		if (m_searchReach > SEARCH_END)
		{
			findLimits(0.25 * m_searchReach);
			return;
		}
		fail("There is nothing to export here. All shapes are empty.");
		return;
	}

	const double l_longest = (BOUNDS_CELLS - 1) * m_cell;
	bool l_isDone = true;
	for (int i = 0; i < 3; i++)
	{
		const double l_min = std::max(m_min[i], m_corner[i] + (l_first[i] - 0.5) * m_cell), l_max = std::min(m_max[i], m_corner[i] + (l_last[i] + 0.5) * m_cell);
		l_isDone = l_isDone && l_min - m_min[i] + m_max[i] - l_max < 0.03 * l_longest;
		m_min[i] = l_min;
		m_max[i] = l_max;
	}
	m_round++;
	if (!l_isDone && m_round < BOUNDS_ROUNDS)
	{
		return;
	}

	bool l_isAtLimit = false;
	for (int i = 0; i < 3; i++)
	{
		l_isAtLimit = l_isAtLimit || (m_isOpen[i] && (m_min[i] <= m_limitMin[i] || m_max[i] >= m_limitMax[i]));
	}
	if (l_isAtLimit && m_searchReach > 0.0)
	{
		findLimits(0.0);
		return;
	}
	startGrid();
}

// THE DISTANCES

void MeshExporter::startGrid()
{
	const double l_longest = std::max({ m_max[0] - m_min[0], m_max[1] - m_min[1], m_max[2] - m_min[2] });
	m_cell = l_longest / (m_cells - 3);
	double l_farthest = 0.0;
	for (int i = 0; i < 3; i++)
	{
		// Flat sides are often at the end of the box, and it helps when those aren't exactly between two cells.
		m_corner[i] = m_min[i] - 1.37 * m_cell;
		m_blockCounts[i] = (int)std::ceil(((m_max[i] - m_min[i]) / m_cell + 2.74) / 8.0);
		m_limitMin[i] = std::max(m_limitMin[i], m_min[i] - 0.3 * m_cell);
		m_limitMax[i] = std::min(m_limitMax[i], m_max[i] + 0.3 * m_cell);
		l_farthest = std::max({ l_farthest, std::abs(m_min[i]), std::abs(m_max[i]) });
	}
	// Far away from the middle of the world, numbers are too coarse for tiny steps.
	m_nudge = std::max(0.02, 2e-5 * l_farthest / m_cell);

	// Only blocks that are close to the surface matter. The shader can check many of their corners at once.
	m_step = 8.0;
	m_next = 0;
	m_items.clear();
	for (int z = 0; z < m_blockCounts[2]; z += 8)
	{
		for (int y = 0; y < m_blockCounts[1]; y += 8)
		{
			for (int x = 0; x < m_blockCounts[0]; x += 8)
			{
				m_items.insert(m_items.end(), { x / 8.0f, y / 8.0f, z / 8.0f, 0.0f });
			}
		}
	}
	m_thinItems.clear();
	m_isMissingParts = false;
	m_distances.assign((size_t)(m_blockCounts[0] + 1) * (m_blockCounts[1] + 1) * (m_blockCounts[2] + 1), 0.0f);
	m_blockNumbers.assign((size_t)m_blockCounts[0] * m_blockCounts[1] * m_blockCounts[2], UNKNOWN_PLACE);
	m_stage = Stage::FINDING_BLOCKS;
}

void MeshExporter::findBlocks()
{
	const std::array<int, 3> l_points = { m_blockCounts[0] + 1, m_blockCounts[1] + 1, m_blockCounts[2] + 1 };
	const size_t l_all = m_items.size() / 4;
	const int l_count = getBatch(l_all, ItemKind::BLOCKS);
	const float* l_answers = measure(&m_items[4 * m_next], l_count, ItemKind::BLOCKS);
	for (int i = 0; i < l_count; i++, m_next++)
	{
		for (int j = 0; j < BLOCK_POINTS; j++)
		{
			const int x = 8 * (int)m_items[4 * m_next] + j % 9, y = 8 * (int)m_items[4 * m_next + 1] + j / 9 % 9, z = 8 * (int)m_items[4 * m_next + 2] + j / 81;
			if (x < l_points[0] && y < l_points[1] && z < l_points[2])
			{
				m_distances[x + (size_t)l_points[0] * (y + (size_t)l_points[1] * z)] = l_answers[4 * BLOCK_PIXELS * i + j];
			}
		}
	}
	if (m_next < l_all)
	{
		return;
	}

	m_items.clear();
	m_next = 0;
	const float l_reach = (float)(8.0 * HALF_DIAGONAL * m_cell);
	for (int z = 0; z < m_blockCounts[2]; z++)
	{
		for (int y = 0; y < m_blockCounts[1]; y++)
		{
			for (int x = 0; x < m_blockCounts[0]; x++)
			{
				bool l_isClose = false;
				int l_inside = 0;
				for (int i = 0; i < 8; i++)
				{
					const float l_distance = m_distances[x + (i & 1) + (size_t)l_points[0] * (y + ((i >> 1) & 1) + (size_t)l_points[1] * (z + (i >> 2)))];
					l_isClose = l_isClose || std::abs(l_distance) <= l_reach;
					l_inside += l_distance < 0.0f;
				}
				if (l_isClose || l_inside % 8 != 0)
				{
					requestBlock({ x, y, z });
				}
			}
		}
	}
	release(m_distances);
	m_step = 1.0;
	m_stage = Stage::MEASURING_BLOCKS;
}

void MeshExporter::requestBlock(const std::array<int, 3>& p_place)
{
	for (int i = 0; i < 3; i++)
	{
		if (p_place[i] < 0 || p_place[i] >= m_blockCounts[i])
		{
			return;
		}
	}
	int& l_number = m_blockNumbers[p_place[0] + m_blockCounts[0] * (p_place[1] + m_blockCounts[1] * p_place[2])];
	if (l_number == UNKNOWN_PLACE)
	{
		l_number = REQUESTED_PLACE;
		m_items.insert(m_items.end(), { (float)p_place[0], (float)p_place[1], (float)p_place[2], 0.0f });
	}
}

// Whether there is something at a point of a block that the grid misses: a surface that is close, but nothing around the
// point is closer to it or inside. Where the block ends nobody knows what comes after it.
bool MeshExporter::isLostPart(const float* p_distances, const std::array<int, 3>& p_point) const
{
	const float l_distance = p_distances[p_point[0] + 9 * (p_point[1] + 9 * p_point[2])];
	if (l_distance < 0.0f || l_distance > (float)(HALF_DIAGONAL * m_cell))
	{
		return false;
	}
	// The points right next to it come first, because one of them is closer almost everywhere. Corners of boxes can be up
	// to three cells away from the first point that is inside.
	for (int l_reach = 1; l_reach <= 3; l_reach += 2)
	{
		std::array<int, 3> l_first, l_last;
		for (int i = 0; i < 3; i++)
		{
			l_first[i] = std::max(p_point[i] - l_reach, 0);
			l_last[i] = std::min(p_point[i] + l_reach, 8);
		}
		for (int z = l_first[2]; z <= l_last[2]; z++)
		{
			for (int y = l_first[1]; y <= l_last[1]; y++)
			{
				for (int x = l_first[0]; x <= l_last[0]; x++)
				{
					if (p_distances[x + 9 * (y + 9 * z)] < (l_reach == 1 ? l_distance : 0.0f))
					{
						return false;
					}
				}
			}
		}
	}
	return true;
}

void MeshExporter::measureBlocks()
{
	const int l_count = getBatch(m_items.size() / 4, ItemKind::BLOCKS);
	const float* l_answers = measure(&m_items[4 * m_next], l_count, ItemKind::BLOCKS);
	for (int i = 0; i < l_count; i++, m_next++)
	{
		const float* l_distances = l_answers + 4 * (size_t)BLOCK_PIXELS * i;
		Block l_block;
		l_block.m_place = { (int)m_items[4 * m_next], (int)m_items[4 * m_next + 1], (int)m_items[4 * m_next + 2] };
		l_block.m_firstEdge = (uint32_t)m_edges.size();
		int l_inside = 0;
		for (int j = 0; j < BLOCK_POINTS; j++)
		{
			const std::array<int, 3> l_point = { j % 9, j / 9 % 9, j / 81 };
			if (l_distances[j] < 0.0f)
			{
				l_block.m_inside[j / 64] |= (uint64_t)1 << (j % 64);
				l_inside++;
			}
			else if (isLostPart(l_distances, l_point))
			{
				// A block with the point in its middle shows more.
				for (int k = 0; k < 3; k++)
				{
					m_thinItems.push_back(l_block.m_place[k] + (l_point[k] - 4) / 8.0f);
				}
				m_thinItems.push_back(0.0f);
			}
		}
		int& l_number = m_blockNumbers[l_block.m_place[0] + m_blockCounts[0] * (l_block.m_place[1] + m_blockCounts[1] * l_block.m_place[2])];
		l_number = EMPTY_PLACE;
		if (l_inside == 0 || l_inside == BLOCK_POINTS)
		{
			continue;
		}
		l_number = (int)m_blocks.size();

		for (int j = 0; j < BLOCK_POINTS; j++)
		{
			const std::array<int, 3> l_point = { j % 9, j / 9 % 9, j / 81 };
			const bool l_isInside = l_block.isInside(l_point[0], l_point[1], l_point[2]);
			for (int l_axis = 0; l_axis < 3; l_axis++)
			{
				if (l_point[l_axis] == 8 || l_isInside == l_block.isInside(l_point[0] + (l_axis == 0), l_point[1] + (l_axis == 1), l_point[2] + (l_axis == 2)))
				{
					continue;
				}
				// All four cells around it need to exist, or there would be a hole. Blocks can only be missing if a
				// distance was too long, which happens with custom shapes.
				const int l_u = (l_axis + 1) % 3, l_v = (l_axis + 2) % 3;
				if (l_point[l_u] % 8 == 0 || l_point[l_v] % 8 == 0)
				{
					for (int k = 0; k < 4; k++)
					{
						std::array<int, 3> l_place = l_block.m_place;
						const int l_cellU = l_point[l_u] - (k & 1), l_cellV = l_point[l_v] - (k >> 1);
						l_place[l_u] += l_cellU < 0 ? -1 : l_cellU / 8;
						l_place[l_v] += l_cellV < 0 ? -1 : l_cellV / 8;
						requestBlock(l_place);
					}
				}
				if (l_point[0] < 8 && l_point[1] < 8 && l_point[2] < 8)
				{
					m_edges.push_back((uint16_t)(3 * (l_point[0] + 8 * l_point[1] + 64 * l_point[2]) + l_axis));
				}
			}
		}
		l_block.m_edgeCount = (uint32_t)m_edges.size() - l_block.m_firstEdge;
		m_blocks.push_back(l_block);
	}
	if (m_next < m_items.size() / 4)
	{
		return;
	}

	// A box has about this many quads for a number of cells.
	const double l_target = 3.0 * DETAILS[(int)m_settings.m_detail] * DETAILS[(int)m_settings.m_detail];
	const double l_factor = std::min(std::sqrt(l_target / std::max(m_edges.size(), (size_t)1)), MORE_CELLS);
	if (!m_isRefined && l_factor > 1.2)
	{
		m_isRefined = true;
		m_cells = (int)(m_cells * l_factor);
		m_blocks.clear();
		m_edges.clear();
		startGrid();
		return;
	}
	if (m_edges.empty())
	{
		fail("There is nothing to export here. The shapes are too thin or empty.");
		return;
	}

	// Most of these places are only at the end of their block, and a block next to it has the rest of the surface.
	size_t l_kept = 0;
	for (size_t i = 0; i < m_thinItems.size(); i += 4)
	{
		bool l_isNextToSurface = false;
		for (int j = 0; j < 8 && !l_isNextToSurface; j++)
		{
			std::array<int, 3> l_cell;
			bool l_isInGrid = true;
			for (int k = 0; k < 3; k++)
			{
				l_cell[k] = (int)(8.0f * m_thinItems[i + k]) + 4 - ((j >> k) & 1);
				l_isInGrid = l_isInGrid && l_cell[k] >= 0 && l_cell[k] < 8 * m_blockCounts[k];
			}
			l_isNextToSurface = l_isInGrid && getCorners(l_cell) != 0;
		}
		if (!l_isNextToSurface)
		{
			std::copy_n(m_thinItems.begin() + i, 4, m_thinItems.begin() + l_kept);
			l_kept += 4;
		}
	}
	m_thinItems.resize(l_kept);
	m_next = 0;
	m_stage = Stage::FINDING_THIN_PARTS;
}

void MeshExporter::findThinParts()
{
	const size_t l_all = m_thinItems.size() / 4;
	if (m_next < l_all)
	{
		const int l_count = getBatch(l_all, ItemKind::BLOCKS);
		const float* l_answers = measure(&m_thinItems[4 * m_next], l_count, ItemKind::BLOCKS);
		for (int i = 0; i < l_count; i++)
		{
			m_isMissingParts = m_isMissingParts || isLostPart(l_answers + 4 * (size_t)BLOCK_PIXELS * i, { 4, 4, 4 });
		}
		m_next += l_count;
	}
	if (m_isMissingParts || m_next >= l_all)
	{
		release(m_thinItems);
		startEdges();
	}
}

void MeshExporter::startEdges()
{
	m_items.clear();
	m_items.reserve(4 * m_edges.size());
	for (const Block& l_block : m_blocks)
	{
		for (uint32_t i = 0; i < l_block.m_edgeCount; i++)
		{
			const int l_edge = m_edges[l_block.m_firstEdge + i], l_point = l_edge / 3;
			const int x = l_point % 8, y = l_point / 8 % 8, z = l_point / 64;
			m_items.insert(m_items.end(), { (float)(8 * l_block.m_place[0] + x), (float)(8 * l_block.m_place[1] + y), (float)(8 * l_block.m_place[2] + z),
				(float)(l_edge % 3 + (l_block.isInside(x, y, z) ? 4 : 0)) });
		}
	}
	m_surface.reserve(m_items.size());
	m_next = 0;
	m_stage = Stage::MEASURING_EDGES;
}

void MeshExporter::measureEdges()
{
	const int l_count = getBatch(m_edges.size(), ItemKind::EDGES);
	const float* l_answers = measure(&m_items[4 * m_next], l_count, ItemKind::EDGES);
	m_surface.insert(m_surface.end(), l_answers, l_answers + 4 * (size_t)l_count);
	m_next += l_count;
	if (m_next == m_edges.size())
	{
		// The items stay, because they say where the edges are.
		release(m_answers, m_answerBytes);
		m_next = 0;
		m_stage = Stage::SEPARATING;
	}
}

// THE CORNERS

// Two pieces of surface can go through the side between two cells. If both cells had a single corner for the two of them,
// four quads would meet in the line between those corners. Turning the side separates them, in both cells.
void MeshExporter::separate()
{
	const Block& l_block = m_blocks[m_next];
	for (int i = 0; i < 512; i++)
	{
		const std::array<int, 3> l_cell = { 8 * l_block.m_place[0] + i % 8, 8 * l_block.m_place[1] + i / 8 % 8, 8 * l_block.m_place[2] + i / 64 };
		const int l_corners = getCorners(l_cell);
		if (l_corners == 0 || l_corners == 255)
		{
			continue;
		}
		for (int l_axis = 0; l_axis < 3; l_axis++)
		{
			const int l_side = 2 * l_axis + 1;
			if (!isAmbiguous(l_corners, l_side))
			{
				continue;
			}
			const auto l_isSinglePiece = [&](const std::array<int, 3>& p_cell, int p_side) {
				const Pieces l_pieces = getPieces(getCorners(p_cell), getTurnedSides(p_cell));
				const std::array<int, 4> l_ring = getSideCorners(p_side);
				const int l_piece = l_pieces[getCellEdge(l_ring[0], l_ring[1])];
				return l_piece == l_pieces[getCellEdge(l_ring[1], l_ring[2])] && l_piece == l_pieces[getCellEdge(l_ring[2], l_ring[3])]
					&& l_piece == l_pieces[getCellEdge(l_ring[3], l_ring[0])];
			};
			std::array<int, 3> l_other = l_cell;
			l_other[l_axis]++;
			if (l_isSinglePiece(l_cell, l_side) && l_isSinglePiece(l_other, l_side - 1))
			{
				m_turnedSides[getKey(l_cell)] |= 1 << l_side;
				m_turnedSides[getKey(l_other)] |= 1 << (l_side - 1);
			}
		}
	}
	m_next++;
	if (m_next == m_blocks.size())
	{
		m_quads.resize(4 * m_edges.size());
		m_places.reserve(3 * m_edges.size() + 3 * m_edges.size() / 8);
		m_lowest = { 1e9f, 1e9f, 1e9f };
		m_highest = { -1e9f, -1e9f, -1e9f };
		m_next = 0;
		m_stage = Stage::PLACING_CORNERS;
	}
}

void MeshExporter::placeCorners()
{
	const Block& l_block = m_blocks[m_next];
	for (int i = 0; i < 512; i++)
	{
		const std::array<int, 3> l_cell = { 8 * l_block.m_place[0] + i % 8, 8 * l_block.m_place[1] + i / 8 % 8, 8 * l_block.m_place[2] + i / 64 };
		const int l_corners = getCorners(l_cell);
		if (l_corners == 0 || l_corners == 255)
		{
			continue;
		}
		const Pieces l_pieces = getPieces(l_corners, getTurnedSides(l_cell));
		const int l_count = *std::max_element(l_pieces.begin(), l_pieces.end()) + 1;
		std::vector<std::array<float, 3>> l_others;
		for (int l_piece = 0; l_piece < l_count; l_piece++)
		{
			placeCorner(l_cell, l_pieces, l_piece, l_others);
		}
	}
	m_next++;
	if (m_next == m_blocks.size())
	{
		startColors();
	}
}

// Asks for the colors of all corners that belong to an object with a pattern.
void MeshExporter::startColors()
{
	m_next = 0;
	for (size_t i = 0; i < m_cornerObjects.size(); i++)
	{
		if (m_materials[m_objects[m_cornerObjects[i]].m_material].hasPattern())
		{
			m_colorCorners.push_back((uint32_t)i);
		}
	}
	if (m_colorCorners.empty())
	{
		startWriting();
		return;
	}
	m_colors.resize(m_places.size());
	m_stage = Stage::MEASURING_COLORS;
}

void MeshExporter::measureColors()
{
	const int l_count = getBatch(m_colorCorners.size(), ItemKind::COLORS);
	std::vector<float> l_items;
	for (int i = 0; i < l_count; i++)
	{
		const size_t l_corner = m_colorCorners[m_next + i];
		l_items.insert(l_items.end(), { m_places[3 * l_corner], m_places[3 * l_corner + 1], m_places[3 * l_corner + 2], (float)(m_cornerObjects[l_corner] + 1) });
	}
	const float* l_answers = measure(l_items.data(), l_count, ItemKind::COLORS);
	for (int i = 0; i < l_count; i++)
	{
		std::copy_n(l_answers + 4 * i, 3, m_colors.begin() + 3 * (size_t)m_colorCorners[m_next + i]);
	}
	m_next += l_count;
	if (m_next == m_colorCorners.size())
	{
		startWriting();
	}
}

// Finds the place in the cell that is closest to all the planes that touch the surface where it goes through the edges.
static std::array<double, 3> findClosestPlace(const std::vector<std::array<double, 3>>& p_points, const std::vector<std::array<double, 3>>& p_normals)
{
	std::array<double, 3> l_middle = {};
	for (const std::array<double, 3>& l_point : p_points)
	{
		for (int i = 0; i < 3; i++)
		{
			l_middle[i] += l_point[i] / p_points.size();
		}
	}
	double l_matrix[3][3] = {}, l_right[3] = {};
	for (size_t k = 0; k < p_points.size(); k++)
	{
		const std::array<double, 3>& n = p_normals[k];
		const double l_distance = n[0] * (p_points[k][0] - l_middle[0]) + n[1] * (p_points[k][1] - l_middle[1]) + n[2] * (p_points[k][2] - l_middle[2]);
		for (int i = 0; i < 3; i++)
		{
			for (int j = 0; j < 3; j++)
			{
				l_matrix[i][j] += n[i] * n[j];
			}
			l_right[i] += n[i] * l_distance;
		}
	}
	for (int i = 0; i < 3; i++)
	{
		// Planes that are almost the same meet far away. This keeps the corner in the middle then.
		l_matrix[i][i] += 0.002 * p_points.size();
	}

	std::array<double, 3> l_place = l_middle;
	std::array<bool, 3> l_isFixed = {};
	std::array<double, 3> l_fixed = {};
	for (int l_round = 0; l_round < 4; l_round++)
	{
		double l_rows[3][4];
		for (int i = 0; i < 3; i++)
		{
			for (int j = 0; j < 3; j++)
			{
				l_rows[i][j] = l_isFixed[i] ? (i == j ? 1.0 : 0.0) : l_matrix[i][j];
			}
			l_rows[i][3] = l_isFixed[i] ? l_fixed[i] : l_right[i];
		}
		for (int i = 0; i < 3; i++)
		{
			int l_best = i;
			for (int j = i + 1; j < 3; j++)
			{
				l_best = std::abs(l_rows[j][i]) > std::abs(l_rows[l_best][i]) ? j : l_best;
			}
			std::swap(l_rows[i], l_rows[l_best]);
			for (int j = 0; j < 3; j++)
			{
				const double l_factor = j == i ? 0.0 : l_rows[j][i] / l_rows[i][i];
				for (int k = i; k < 4; k++)
				{
					l_rows[j][k] -= l_factor * l_rows[i][k];
				}
			}
		}
		// When it ends up outside of the cell, the next best place is on one of the sides.
		int l_worst = -1;
		double l_most = 1e-9;
		for (int i = 0; i < 3; i++)
		{
			l_place[i] = l_middle[i] + l_rows[i][3] / l_rows[i][i];
			const double l_outside = std::max(MARGIN - l_place[i], l_place[i] - (1.0 - MARGIN));
			if (!l_isFixed[i] && l_outside > l_most)
			{
				l_most = l_outside;
				l_worst = i;
			}
		}
		if (l_worst < 0)
		{
			break;
		}
		l_isFixed[l_worst] = true;
		l_fixed[l_worst] = (l_place[l_worst] < 0.5 ? MARGIN : 1.0 - MARGIN) - l_middle[l_worst];
	}
	for (int i = 0; i < 3; i++)
	{
		l_place[i] = std::min(std::max(l_place[i], MARGIN), 1.0 - MARGIN);
	}
	return l_place;
}

void MeshExporter::placeCorner(const std::array<int, 3>& p_cell, const Pieces& p_pieces, int p_piece, std::vector<std::array<float, 3>>& p_others)
{
	std::vector<std::array<double, 3>> l_points, l_normals;
	std::vector<std::pair<int, uint32_t>> l_edges;
	std::array<double, 3> l_way = {};
	bool l_isRough = false;
	for (int i = 0; i < 12; i++)
	{
		if (p_pieces[i] != p_piece)
		{
			continue;
		}
		const int l_start = getEdgeStart(i), l_axis = i / 4;
		const std::array<int, 3> l_offset = { l_start & 1, (l_start >> 1) & 1, l_start >> 2 };
		const uint32_t l_edge = findEdge({ p_cell[0] + l_offset[0], p_cell[1] + l_offset[1], p_cell[2] + l_offset[2] }, l_axis);
		const float* l_surface = &m_surface[4 * (size_t)l_edge];
		std::array<double, 3> l_point = { (double)l_offset[0], (double)l_offset[1], (double)l_offset[2] };
		l_point[l_axis] = l_surface[0] - 2.0 * std::floor(0.5 * l_surface[0]);
		l_points.push_back(l_point);
		l_normals.push_back({ l_surface[1], l_surface[2], l_surface[3] });
		l_edges.emplace_back(i, l_edge);
		// The surface has to face the end of the edge that is outside.
		const double l_outside = m_items[4 * (size_t)l_edge + 3] > 3.5f ? 1.0 : -1.0;
		l_way[l_axis] += l_outside;
		l_isRough = l_isRough || l_outside * l_surface[1 + l_axis] < -0.05;
	}
	const double l_wayLength = std::sqrt(l_way[0] * l_way[0] + l_way[1] * l_way[1] + l_way[2] * l_way[2]);
	if (l_isRough && l_wayLength > 0.0)
	{
		// Fractals have details that are a lot smaller than a cell, so where they face says nothing. The corner goes in the
		// middle then.
		std::array<double, 3> l_middle = {};
		for (int i = 0; i < 3; i++)
		{
			l_way[i] /= l_wayLength;
			for (const std::array<double, 3>& l_point : l_points)
			{
				l_middle[i] += l_point[i] / l_points.size();
			}
		}
		std::fill(l_points.begin(), l_points.end(), l_middle);
		std::fill(l_normals.begin(), l_normals.end(), l_way);
	}

	const std::array<double, 3> l_best = findClosestPlace(l_points, l_normals);
	std::array<float, 3> l_place;
	for (int i = 0; i < 3; i++)
	{
		l_place[i] = (float)(p_cell[i] + l_best[i]);
	}
	// Two pieces of surface that touch must not have the same corner.
	for (size_t i = 0; i < p_others.size(); i++)
	{
		const std::array<float, 3>& l_other = p_others[i];
		if (std::abs(l_other[0] - l_place[0]) + std::abs(l_other[1] - l_place[1]) + std::abs(l_other[2] - l_place[2]) < 0.002f)
		{
			l_place[0] += l_best[0] < 0.5 ? 0.01f : -0.01f;
			i = (size_t)-1;
		}
	}
	p_others.push_back(l_place);
	for (int i = 0; i < 3; i++)
	{
		m_lowest[i] = std::min(m_lowest[i], l_place[i]);
		m_highest[i] = std::max(m_highest[i], l_place[i]);
	}

	// Which of the four corners of a quad this is. They go around the edge, starting with the cell above it on both axes.
	const auto l_setCorner = [&](const std::pair<int, uint32_t>& p_edge, uint32_t p_corner) {
		static const int s_places[4] = { 0, 1, 3, 2 };
		m_quads[4 * (size_t)p_edge.second + s_places[p_edge.first % 4]] = p_corner;
	};
	if (m_settings.m_format == MeshSettings::Format::STL)
	{
		for (const auto& l_edge : l_edges)
		{
			l_setCorner(l_edge, (uint32_t)(m_places.size() / 3));
		}
		m_places.insert(m_places.end(), l_place.begin(), l_place.end());
		return;
	}

	// Every direction that the surface faces here gets a corner of its own, so that sharp edges look sharp. The same goes
	// for objects.
	std::array<bool, 12> l_isDone = {};
	for (size_t i = 0; i < l_edges.size(); i++)
	{
		if (l_isDone[i])
		{
			continue;
		}
		const int l_object = (int)(0.5f * m_surface[4 * (size_t)l_edges[i].second]);
		const uint32_t l_corner = (uint32_t)(m_places.size() / 3);
		std::array<double, 3> l_sum = {};
		// More of them can fit once some others have joined.
		for (bool l_hasMore = true; l_hasMore;)
		{
			l_hasMore = false;
			for (size_t j = i; j < l_edges.size(); j++)
			{
				const std::array<double, 3>& n = l_normals[j];
				const double l_size = std::sqrt(l_sum[0] * l_sum[0] + l_sum[1] * l_sum[1] + l_sum[2] * l_sum[2]);
				const bool l_isSmooth = l_size < 1e-6 || n[0] * l_sum[0] + n[1] * l_sum[1] + n[2] * l_sum[2] > SMOOTH_LIMIT * l_size;
				if (l_isDone[j] || (int)(0.5f * m_surface[4 * (size_t)l_edges[j].second]) != l_object || !l_isSmooth)
				{
					continue;
				}
				l_isDone[j] = true;
				l_hasMore = true;
				l_setCorner(l_edges[j], l_corner);
				for (int k = 0; k < 3; k++)
				{
					l_sum[k] += n[k];
				}
			}
		}
		const double l_size = std::sqrt(l_sum[0] * l_sum[0] + l_sum[1] * l_sum[1] + l_sum[2] * l_sum[2]);
		for (int k = 0; k < 3; k++)
		{
			m_normals.push_back(l_size > 1e-6 ? (float)(l_sum[k] / l_size) : k == 1 ? 1.0f : 0.0f);
		}
		m_places.insert(m_places.end(), l_place.begin(), l_place.end());
		m_cornerObjects.push_back((uint16_t)(l_object - 1));
	}
}

// THE FILE

template<typename T>
static void append(std::vector<unsigned char>& p_file, const T& p_value)
{
	const unsigned char* l_bytes = reinterpret_cast<const unsigned char*>(&p_value);
	p_file.insert(p_file.end(), l_bytes, l_bytes + sizeof(T));
}

// The two triangles of a quad, with their corners counterclockwise when seen from outside.
std::array<uint32_t, 6> MeshExporter::getTriangles(size_t p_edge) const
{
	std::array<uint32_t, 4> l_quad;
	std::copy_n(m_quads.begin() + 4 * p_edge, 4, l_quad.begin());
	// The corners go around the axis. If the start of the edge is outside, the surface faces the other way.
	if (m_items[4 * p_edge + 3] < 3.5f)
	{
		std::swap(l_quad[1], l_quad[3]);
	}
	const float* l_normal = &m_surface[4 * p_edge + 1];
	const auto l_rate = [&](int a, int b, int c) {
		const float* A = &m_places[3 * (size_t)l_quad[a]], * B = &m_places[3 * (size_t)l_quad[b]], * C = &m_places[3 * (size_t)l_quad[c]];
		const float u[3] = { B[0] - A[0], B[1] - A[1], B[2] - A[2] }, v[3] = { C[0] - A[0], C[1] - A[1], C[2] - A[2] };
		const float n[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
		const float l_size = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
		return l_size > 0.0f ? (n[0] * l_normal[0] + n[1] * l_normal[1] + n[2] * l_normal[2]) / l_size : -1.0f;
	};
	// The fold should be where the surface has it.
	if (std::min(l_rate(0, 1, 2), l_rate(0, 2, 3)) >= std::min(l_rate(1, 2, 3), l_rate(1, 3, 0)))
	{
		return { l_quad[0], l_quad[1], l_quad[2], l_quad[0], l_quad[2], l_quad[3] };
	}
	return { l_quad[1], l_quad[2], l_quad[3], l_quad[1], l_quad[3], l_quad[0] };
}

void MeshExporter::startWriting()
{
	// These aren't needed anymore, and the file can be big.
	release(m_blocks, m_blockNumbers, m_turnedSides);
	m_edges.shrink_to_fit();
	m_next = 0;
	const size_t l_quadCount = m_edges.size(), l_cornerCount = m_places.size() / 3;
	for (size_t i = 0; i < l_quadCount; i++)
	{
		m_objects[(size_t)(0.5f * m_surface[4 * i]) - 1].m_quadCount++;
	}
	if (m_settings.m_format == MeshSettings::Format::STL)
	{
		m_file.reserve(84 + 100 * l_quadCount);
		m_file.resize(80, ' ');
		const std::string l_title = "Made with ProcSDF";
		std::copy(l_title.begin(), l_title.end(), m_file.begin());
		append(m_file, (uint32_t)(2 * l_quadCount));
		m_stage = Stage::WRITING_TRIANGLES;
		return;
	}

	// Sort everything by object.
	for (MeshObject& l_object : m_objects)
	{
		std::fill(std::begin(l_object.m_min), std::end(l_object.m_min), 1e30f);
		std::fill(std::begin(l_object.m_max), std::end(l_object.m_max), -1e30f);
	}
	for (size_t i = 0; i < l_cornerCount; i++)
	{
		MeshObject& l_object = m_objects[m_cornerObjects[i]];
		l_object.m_cornerCount++;
		for (int j = 0; j < 3; j++)
		{
			float& l_place = m_places[3 * i + j];
			l_place = (float)(m_corner[j] + m_cell * l_place);
			l_object.m_min[j] = std::min(l_object.m_min[j], l_place);
			l_object.m_max[j] = std::max(l_object.m_max[j], l_place);
		}
	}
	std::vector<uint32_t> l_nextCorners;
	uint32_t l_firstCorner = 0, l_firstColor = 0, l_firstQuad = 0;
	for (MeshObject& l_object : m_objects)
	{
		l_object.m_firstCorner = l_firstCorner;
		l_object.m_firstColor = l_firstColor;
		l_object.m_firstQuad = l_firstQuad;
		l_firstColor += m_materials[l_object.m_material].hasPattern() ? l_object.m_cornerCount : 0;
		l_nextCorners.push_back(l_firstCorner);
		l_firstCorner += l_object.m_cornerCount;
		l_firstQuad += l_object.m_quadCount;
	}
	m_order.resize(l_cornerCount);
	for (size_t i = 0; i < l_cornerCount; i++)
	{
		m_order[i] = l_nextCorners[m_cornerObjects[i]]++;
	}

	const size_t l_dataSize = 24 * l_cornerCount + 24 * l_quadCount + 12 * m_colorCorners.size();
	std::string l_description = describeScene(l_dataSize, l_cornerCount, m_colorCorners.size());
	l_description.resize((l_description.size() + 3) / 4 * 4, ' ');
	m_fileStart = 20 + l_description.size() + 8;
	m_file.reserve(m_fileStart + l_dataSize);
	const uint32_t l_words[5] = { 0x46546C67, 2, (uint32_t)(m_fileStart + l_dataSize), (uint32_t)l_description.size(), 0x4E4F534A };
	for (uint32_t l_word : l_words)
	{
		append(m_file, l_word);
	}
	m_file.insert(m_file.end(), l_description.begin(), l_description.end());
	append(m_file, (uint32_t)l_dataSize);
	append(m_file, (uint32_t)0x004E4942);
	m_file.resize(m_fileStart + l_dataSize);
	m_stage = Stage::WRITING_CORNERS;
}

// The part of a GLB file that says what is in it.
std::string MeshExporter::describeScene(size_t p_dataSize, size_t p_cornerCount, size_t p_colorCount) const
{
	Json::Value l_root;
	l_root["asset"]["version"] = "2.0";
	l_root["asset"]["generator"] = "ProcSDF";
	l_root["scene"] = 0;
	l_root["buffers"][0]["byteLength"] = (Json::UInt64)p_dataSize;
	const auto l_addView = [&](size_t p_offset, size_t p_length, int p_target) {
		Json::Value l_view;
		l_view["buffer"] = 0;
		l_view["byteOffset"] = (Json::UInt64)p_offset;
		l_view["byteLength"] = (Json::UInt64)p_length;
		l_view["target"] = p_target;
		l_root["bufferViews"].append(l_view);
	};
	const int l_arrayBuffer = 34962, l_elementBuffer = 34963, l_float = 5126, l_unsignedInt = 5125;
	l_addView(0, 12 * p_cornerCount, l_arrayBuffer);
	l_addView(12 * p_cornerCount, 12 * p_cornerCount, l_arrayBuffer);
	l_addView(24 * p_cornerCount, p_dataSize - 24 * p_cornerCount - 12 * p_colorCount, l_elementBuffer);
	if (p_colorCount > 0)
	{
		l_addView(p_dataSize - 12 * p_colorCount, 12 * p_colorCount, l_arrayBuffer);
	}

	const auto l_addAccessor = [&](int p_view, size_t p_offset, size_t p_count, const char* p_type, int p_componentType) -> Json::Value& {
		Json::Value l_accessor;
		l_accessor["bufferView"] = p_view;
		l_accessor["byteOffset"] = (Json::UInt64)p_offset;
		l_accessor["count"] = (Json::UInt64)p_count;
		l_accessor["type"] = p_type;
		l_accessor["componentType"] = p_componentType;
		return l_root["accessors"].append(l_accessor);
	};
	std::vector<int> l_materialNumbers(m_materials.size(), -1);
	bool l_hasExtension[3] = {};
	const char* const l_extensions[3] = { "KHR_materials_transmission", "KHR_materials_ior", "KHR_materials_emissive_strength" };
	for (const MeshObject& l_object : m_objects)
	{
		if (l_object.m_quadCount == 0)
		{
			continue;
		}
		int& l_materialNumber = l_materialNumbers[l_object.m_material];
		if (l_materialNumber < 0)
		{
			const MeshMaterial& l_source = m_materials[l_object.m_material];
			Json::Value l_material;
			l_material["name"] = l_source.m_name;
			Json::Value& l_surface = l_material["pbrMetallicRoughness"];
			const bool l_isLight = l_source.m_kind == MaterialKind::LIGHT || l_source.m_kind == MaterialKind::GLOW;
			for (int i = 0; i < 3; i++)
			{
				l_surface["baseColorFactor"].append(l_isLight ? 0.0f : l_source.m_color[i]);
			}
			l_surface["baseColorFactor"].append(1.0f);
			l_surface["metallicFactor"] = l_source.m_kind == MaterialKind::METAL ? 1.0f : 0.0f;
			l_surface["roughnessFactor"] = std::min(l_source.m_roughness, 1.0f);
			if (l_source.m_kind == MaterialKind::GLASS)
			{
				l_material["extensions"][l_extensions[0]]["transmissionFactor"] = 1.0f;
				l_material["extensions"][l_extensions[1]]["ior"] = std::max(l_source.m_ior, 1.0f);
				l_hasExtension[0] = l_hasExtension[1] = true;
			}
			if (l_isLight)
			{
				for (int i = 0; i < 3; i++)
				{
					l_material["emissiveFactor"].append(l_source.m_color[i] * std::min(l_source.m_energy, 1.0f));
				}
				if (l_source.m_energy > 1.0f)
				{
					l_material["extensions"][l_extensions[2]]["emissiveStrength"] = l_source.m_energy;
					l_hasExtension[2] = true;
				}
			}
			l_materialNumber = (int)l_root["materials"].size();
			l_root["materials"].append(l_material);
		}

		const int l_firstAccessor = (int)l_root["accessors"].size();
		Json::Value& l_places = l_addAccessor(0, 12 * (size_t)l_object.m_firstCorner, l_object.m_cornerCount, "VEC3", l_float);
		for (int i = 0; i < 3; i++)
		{
			l_places["min"].append(l_object.m_min[i]);
			l_places["max"].append(l_object.m_max[i]);
		}
		l_addAccessor(1, 12 * (size_t)l_object.m_firstCorner, l_object.m_cornerCount, "VEC3", l_float);
		l_addAccessor(2, 24 * (size_t)l_object.m_firstQuad, 6 * (size_t)l_object.m_quadCount, "SCALAR", l_unsignedInt);

		Json::Value l_primitive;
		if (m_materials[l_object.m_material].hasPattern())
		{
			l_addAccessor(3, 12 * (size_t)l_object.m_firstColor, l_object.m_cornerCount, "VEC3", l_float);
			l_primitive["attributes"]["COLOR_0"] = l_firstAccessor + 3;
		}
		l_primitive["attributes"]["POSITION"] = l_firstAccessor;
		l_primitive["attributes"]["NORMAL"] = l_firstAccessor + 1;
		l_primitive["indices"] = l_firstAccessor + 2;
		l_primitive["material"] = l_materialNumber;
		Json::Value l_mesh;
		l_mesh["name"] = l_object.m_name;
		l_mesh["primitives"].append(l_primitive);
		const int l_number = (int)l_root["nodes"].size();
		l_root["meshes"].append(l_mesh);
		Json::Value l_node;
		l_node["name"] = l_object.m_name;
		l_node["mesh"] = l_number;
		l_root["nodes"].append(l_node);
		l_root["scenes"][0]["nodes"].append(l_number);
	}
	for (int i = 0; i < 3; i++)
	{
		if (l_hasExtension[i])
		{
			l_root["extensionsUsed"].append(l_extensions[i]);
		}
	}
	Json::StreamWriterBuilder l_builder;
	l_builder["indentation"] = "";
	return Json::writeString(l_builder, l_root);
}

// How many corners or triangles to write before looking at the clock again.
static const size_t WRITING_STEP = 4096;

// Only for GLB. The corners of STL files are a part of their triangles.
void MeshExporter::writeCorners()
{
	const size_t l_end = std::min(m_next + WRITING_STEP, m_order.size());
	for (; m_next < l_end; m_next++)
	{
		std::memcpy(&m_file[m_fileStart + 12 * (size_t)m_order[m_next]], &m_places[3 * m_next], 12);
		std::memcpy(&m_file[m_fileStart + 12 * (m_order.size() + m_order[m_next])], &m_normals[3 * m_next], 12);
		const MeshObject& l_object = m_objects[m_cornerObjects[m_next]];
		if (m_materials[l_object.m_material].hasPattern())
		{
			const size_t l_color = l_object.m_firstColor + m_order[m_next] - l_object.m_firstCorner;
			std::memcpy(&m_file[m_file.size() - 12 * (m_colorCorners.size() - l_color)], &m_colors[3 * m_next], 12);
		}
	}
	if (m_next == m_order.size())
	{
		m_next = 0;
		m_stage = Stage::WRITING_TRIANGLES;
	}
}

void MeshExporter::writeTriangles()
{
	const bool l_isSTL = m_settings.m_format == MeshSettings::Format::STL;
	const float l_scale = m_settings.m_size / std::max({ m_highest[0] - m_lowest[0], m_highest[1] - m_lowest[1], m_highest[2] - m_lowest[2] });
	const size_t l_end = std::min(m_next + WRITING_STEP, m_edges.size());
	for (; m_next < l_end; m_next++)
	{
		const std::array<uint32_t, 6> l_corners = getTriangles(m_next);
		if (!l_isSTL)
		{
			MeshObject& l_object = m_objects[(size_t)(0.5f * m_surface[4 * m_next]) - 1];
			std::array<uint32_t, 6> l_numbers;
			for (int i = 0; i < 6; i++)
			{
				l_numbers[i] = m_order[l_corners[i]] - l_object.m_firstCorner;
			}
			std::memcpy(&m_file[m_fileStart + 24 * (m_order.size() + l_object.m_firstQuad++)], l_numbers.data(), 24);
			continue;
		}
		for (int i = 0; i < 6; i += 3)
		{
			// Printers have z upwards. The model stands on their bed, in the middle.
			float l_places[3][3];
			for (int j = 0; j < 3; j++)
			{
				const float* l_place = &m_places[3 * (size_t)l_corners[i + j]];
				l_places[j][0] = l_scale * (l_place[0] - 0.5f * (m_lowest[0] + m_highest[0]));
				l_places[j][1] = -l_scale * (l_place[2] - 0.5f * (m_lowest[2] + m_highest[2]));
				l_places[j][2] = l_scale * (l_place[1] - m_lowest[1]);
			}
			float u[3], v[3];
			for (int j = 0; j < 3; j++)
			{
				u[j] = l_places[1][j] - l_places[0][j];
				v[j] = l_places[2][j] - l_places[0][j];
			}
			float n[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
			const float l_size = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
			for (float& l_number : n)
			{
				l_number = l_size > 0.0f ? l_number / l_size : 0.0f;
			}
			append(m_file, n);
			append(m_file, l_places);
			append(m_file, (uint16_t)0);
		}
	}
	if (m_next == m_edges.size())
	{
		save();
	}
}

void MeshExporter::save()
{
	std::string l_message;
	const bool l_isSTL = m_settings.m_format == MeshSettings::Format::STL;
	if (l_isSTL)
	{
		const float l_scale = m_settings.m_size / std::max({ m_highest[0] - m_lowest[0], m_highest[1] - m_lowest[1], m_highest[2] - m_lowest[2] });
		const auto l_getSize = [&](int p_axis) { return std::to_string((int)std::ceil(l_scale * (m_highest[p_axis] - m_lowest[p_axis]) - 0.01f)); };
		l_message = "The model is " + l_getSize(0) + " by " + l_getSize(2) + " by " + l_getSize(1) + " millimeters.";
	}
	else
	{
		l_message = "The model has " + std::to_string(2 * m_edges.size()) + " triangles.";
	}
	if (m_isCut)
	{
		l_message += " The scene goes on forever, so it only has the part around what the camera looks at.";
	}

	const auto l_lost = std::count_if(m_objects.begin(), m_objects.end(), [](const MeshObject& p_object) { return p_object.m_quadCount == 0; });
	if (m_isMissingParts)
	{
		l_message += " Parts that are too thin for this level of detail are missing.";
	}
	if (l_lost > 0)
	{
		l_message += (l_lost == 1 ? " One object isn't in it, because it is" : " " + std::to_string(l_lost) + " objects aren't in it, because they are")
			+ std::string(" inside of another one or too thin for this level of detail.");
	}

	const std::vector<unsigned char> l_file = std::move(m_file);
	cancel();
	const std::string& l_extension = l_isSTL ? file_extension::STL : file_extension::GLB;
	if (OS::saveFile("model" + l_extension, l_extension, l_file))
	{
		GUI::getSingleton()->notify(l_message);
	}
}
