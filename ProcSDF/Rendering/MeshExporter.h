#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include "Common/gl.h"
#include "Common/parameter.h"
#include "Scene/Material.h"

struct MeshSettings
{
	enum class Format
	{
		STL, // for 3D printing: everything is one solid
		GLB // for Blender and games: every object is a mesh with a material
	};
	enum class Detail
	{
		LOW,
		MEDIUM,
		HIGH
	};

	Format m_format = Format::STL;
	Detail m_detail = Detail::MEDIUM;
	// How long the longest side of the print is, in millimeters. Only for STL.
	float m_size = 100.0f;
};

// Turns the scene into triangles and saves them as a file. The graphics card measures distances around the surface, on a
// grid of cells, and the rest happens here. All of that is spread over many frames.
//
// Every cell that the surface goes through gets one corner of the mesh for each piece of surface in it (dual contouring).
// Where the surface has a sharp edge in a cell, the corner goes on that edge.
class MeshExporter
{
private:
	static MeshExporter* s_meshExporter;

	enum class Stage
	{
		IDLE,
		WAITING, // for the shader of the newest scene
		COMPILING,
		FINDING_BOUNDS,
		FINDING_BLOCKS,
		MEASURING_BLOCKS,
		FINDING_THIN_PARTS,
		MEASURING_EDGES,
		SEPARATING,
		PLACING_CORNERS,
		MEASURING_COLORS,
		WRITING_CORNERS,
		WRITING_TRIANGLES
	};

	// What the shader can be asked about, with the numbers from mesh.fs.
	enum class ItemKind
	{
		BLOCKS,
		EDGES,
		COLORS
	};

	// 8 by 8 by 8 cells that the surface goes through.
	struct Block
	{
		std::array<int, 3> m_place;
		// Which of its 9 by 9 by 9 points are inside of something, one bit for each.
		std::array<uint64_t, 12> m_inside = {};
		// Where its edges start in the list of all edges.
		uint32_t m_firstEdge = 0;
		uint32_t m_edgeCount = 0;

		bool isInside(int p_x, int p_y, int p_z) const
		{
			const int l_point = p_x + 9 * (p_y + 9 * p_z);
			return (m_inside[l_point / 64] >> (l_point % 64)) & 1;
		}
	};
	struct MeshMaterial
	{
		int m_ID = -1;
		std::string m_name;
		MaterialKind m_kind = MaterialKind::MATTE;
		float m_color[3] = {};
		float m_roughness = 0.0f;
		float m_ior = 1.0f;
		float m_energy = 0.0f;
		bool hasPattern() const
		{
			return m_kind == MaterialKind::PATTERN;
		}
	};
	struct MeshObject
	{
		std::string m_name;
		int m_material = 0;
		uint32_t m_firstCorner = 0;
		uint32_t m_cornerCount = 0;
		// Only counts the corners of objects with a pattern.
		uint32_t m_firstColor = 0;
		uint32_t m_firstQuad = 0;
		uint32_t m_quadCount = 0;
		float m_min[3] = {};
		float m_max[3] = {};
	};
	// Which piece of surface goes through each of the 12 edges of a cell, or -1.
	typedef std::array<int8_t, 12> Pieces;

	MeshSettings m_settings;
	Stage m_stage = Stage::IDLE;
	float m_progress = 0.0f;
	// How far the current stage is, in whatever it works on.
	size_t m_next = 0;

	// The scene at the moment when the export started.
	std::vector<Uniform> m_uniforms;
	// Where the texts were in the TextAtlas. It can change when someone types.
	std::vector<std::pair<Uniform, std::string>> m_texts;
	std::vector<MeshObject> m_objects;
	std::vector<MeshMaterial> m_materials;
	// The box around all objects, as far as that is known, and what the camera looked at.
	std::array<double, 3> m_boxMin, m_boxMax, m_target;
	double m_cameraDistance = 1.0;

	std::string m_shader;
	GLuint m_program = 0;
	bool m_isLinked = false;
	int m_framesCompiling = 0;
	GLuint m_VAO = 0;
	GLuint m_itemTexture = 0;
	GLuint m_answerTexture = 0;
	GLuint m_framebuffer = 0;
	bool m_canDrawFloats = true;
	std::vector<float> m_answers;
	std::vector<unsigned char> m_answerBytes;
	// How many distances the GPU can work out without making the page sluggish.
	double m_budget = 0.0;
	// How many it did the last time, and how many of them per second.
	double m_lastWork = 0.0;
	double m_lastSpeed = 0.0;

	// The part of the scene to look at, and the part of that which has something in it.
	std::array<double, 3> m_limitMin, m_limitMax, m_min, m_max;
	// Axes along which nobody knows yet where the scene ends.
	std::array<bool, 3> m_isOpen;
	bool m_isCut = false;
	int m_round = 0;
	// How far away to look for shapes that nobody knows the size of, or 0 once that is clear. The camera distance is 1.
	double m_searchReach = 0.0;

	std::array<double, 3> m_corner;
	int m_cells = 0;
	bool m_isRefined = false;
	double m_cell = 1.0;
	double m_step = 1.0;
	double m_nudge = 0.02;
	std::array<int, 3> m_blockCounts;
	// Items for the shader, four numbers for each.
	std::vector<float> m_items;
	std::vector<float> m_distances;
	// Blocks around places where something could be too thin for the grid, and whether that is so anywhere.
	std::vector<float> m_thinItems;
	bool m_isMissingParts = false;

	// For every place in the grid the number of its block, or one of the constants in the .cpp file.
	std::vector<int> m_blockNumbers;
	std::vector<Block> m_blocks;
	// The edges of cells that go through the surface. Each of them becomes a quad between the four cells around it.
	std::vector<uint16_t> m_edges;
	// What the shader says about every edge: twice the number of the object and how far along the edge the surface is, and
	// where the surface faces.
	std::vector<float> m_surface;
	std::vector<uint32_t> m_quads;
	// Cells where the surface goes the other way through some of their sides.
	std::unordered_map<int64_t, int> m_turnedSides;
	// Three numbers for each corner. Places are still counted in cells.
	std::vector<float> m_places;
	std::vector<float> m_normals;
	std::vector<uint16_t> m_cornerObjects;
	// Only if there are patterns: the color of every corner, and the numbers of the corners that have one.
	std::vector<float> m_colors;
	std::vector<uint32_t> m_colorCorners;
	std::array<float, 3> m_lowest, m_highest;
	// The place of every corner and quad once they are sorted by object.
	std::vector<uint32_t> m_order;
	std::vector<unsigned char> m_file;
	size_t m_fileStart = 0;

	void readScene();
	void startCompiling();
	void compile();
	void findLimits(double p_searchReach);
	void findBounds();
	void startGrid();
	void findBlocks();
	void measureBlocks();
	bool isLostPart(const float* p_distances, const std::array<int, 3>& p_point) const;
	void findThinParts();
	void startEdges();
	void measureEdges();
	void separate();
	void placeCorners();
	void placeCorner(const std::array<int, 3>& p_cell, const Pieces& p_pieces, int p_piece, std::vector<std::array<float, 3>>& p_others);
	void startColors();
	void measureColors();
	void startWriting();
	void writeCorners();
	void writeTriangles();
	void save();
	void step();
	void fail(const std::string& p_message);

	int getBatch(size_t p_itemCount, ItemKind p_kind) const;
	const float* measure(const float* p_items, int p_count, ItemKind p_kind);
	void requestBlock(const std::array<int, 3>& p_place);
	int getCorners(const std::array<int, 3>& p_cell) const;
	int getTurnedSides(const std::array<int, 3>& p_cell) const;
	int64_t getKey(const std::array<int, 3>& p_cell) const;
	uint32_t findEdge(const std::array<int, 3>& p_point, int p_axis) const;
	static Pieces getPieces(int p_corners, int p_turnedSides);
	std::array<uint32_t, 6> getTriangles(size_t p_edge) const;
	std::string describeScene(size_t p_dataSize, size_t p_cornerCount, size_t p_colorCount) const;

	MeshExporter() = default;
public:
	static MeshExporter* getSingleton() {
		if (!s_meshExporter)
		{
			s_meshExporter = new MeshExporter();
		}
		return s_meshExporter;
	}

	// Exports the scene as it is right now. Does nothing while another export is busy.
	void start(const MeshSettings& p_settings);
	// Does as much as fits in one frame. Saves the file and shows a message in the end.
	void update();
	void cancel();
	bool isBusy() const
	{
		return m_stage != Stage::IDLE;
	}
	// From 0 to 1.
	float getProgress() const
	{
		return m_progress;
	}
};
