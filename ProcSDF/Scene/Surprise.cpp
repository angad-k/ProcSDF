#include "Scene/Surprise.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "Common/History.h"
#include "Common/ProjectSaver.h"
#include "Common/Timeline.h"
#include "Scene/Scene.h"

static std::mt19937& getRandom()
{
	static std::mt19937 s_random(std::random_device{}());
	return s_random;
}

static float between(float p_min, float p_max)
{
	return std::uniform_real_distribution<float>(p_min, p_max)(getRandom());
}

static int between(int p_min, int p_max)
{
	return std::uniform_int_distribution<int>(p_min, p_max)(getRandom());
}

static bool isLucky(float p_chance)
{
	return between(0.0f, 1.0f) < p_chance;
}

template <typename T>
static const T& pick(const std::vector<T>& p_options)
{
	return p_options[between(0, (int)p_options.size() - 1)];
}

// COLORS

// Colors that go well together, as 0xRRGGBB.
struct Palette
{
	unsigned int m_skyTop;
	unsigned int m_skyBottom;
	unsigned int m_sun;
	unsigned int m_ground;
	std::vector<unsigned int> m_colors;
	// Dark scenes get lamps.
	bool m_isNight = false;
};

static const std::vector<Palette>& getPalettes()
{
	static const std::vector<Palette> s_palettes = {
		{ 0x7FB8FF, 0xFFE3EE, 0xFFF1DC, 0xF7D9E6, { 0xFF6B9D, 0xFFC857, 0x4ECDC4, 0x5DA9FF, 0xB084FF } }, // candy
		{ 0x4A4E9E, 0xFFB38A, 0xFFC27A, 0xE8A583, { 0xFF7A59, 0xFFD166, 0xEF476F, 0x7B5EA7, 0xF9F1E7 } }, // sunset
		{ 0x3F9BD8, 0xD8F6F2, 0xFFFBEA, 0xCDEBE6, { 0x118AB2, 0x06D6A0, 0x073B4C, 0xFFD166, 0xF4F9F9 } }, // ocean
		{ 0x9BCBE8, 0xF3F5DC, 0xFFF3CC, 0xC9D8A6, { 0x588157, 0xA3B18A, 0xE9C46A, 0xBC6C25, 0xF2E8CF } }, // garden
		{ 0xA9A4E8, 0xFCE4F4, 0xFFEEDD, 0xE4D5F2, { 0x9B5DE5, 0xF15BB5, 0xFEE440, 0x00BBF9, 0x00F5D4 } }, // party
		{ 0xBFD9E6, 0xFFFFFF, 0xFFFFFF, 0xEDF2F4, { 0xEF233C, 0x2B2D42, 0x8D99AE, 0xEDF2F4, 0xD90429 } }, // poster
		{ 0xF6BD60, 0xFFF3DD, 0xFFE2B0, 0xE9C99B, { 0xE07A5F, 0x3D405B, 0x81B29A, 0xF2CC8F, 0xF4F1DE } }, // desert
		{ 0x9CD3F0, 0xE9FBFF, 0xFFFFFF, 0xDDF2FA, { 0x48CAE4, 0x90E0EF, 0x0077B6, 0xFFFFFF, 0xFFAFCC } }, // ice
		{ 0x151038, 0x3B2A6B, 0x8C9EFF, 0x2A2150, { 0xFF4D9D, 0x00E5FF, 0xFFD23F, 0x7C4DFF, 0x3DFFB0 }, true }, // neon
		{ 0x0B1B2E, 0x1F4E5F, 0x9FD8FF, 0x16324A, { 0xFF9F1C, 0x2EC4B6, 0xE71D36, 0xFDFFFC, 0x57A9FF }, true }, // harbor
	};
	return s_palettes;
}

static void setColor(Parameter& p_parameter, unsigned int p_color)
{
	for (int i = 0; i < 3; i++)
	{
		p_parameter.m_numbers[i] = Number((float)((p_color >> (16 - 8 * i)) & 255) / 255.0f);
	}
}

// BUILDING BLOCKS

static void move(Number& p_number, Motion::Kind p_kind, float p_from, float p_to, int p_repeats = 1, float p_offset = 0.0f)
{
	p_number.m_motion.m_kind = p_kind;
	p_number.m_motion.m_from = p_from;
	p_number.m_motion.m_to = p_to;
	p_number.m_motion.m_repeats = p_repeats;
	p_number.m_motion.m_offset = p_offset;
}

// Puts a scene together, on a ground that is at height 0.
class Builder
{
private:
	std::unique_ptr<Scene> m_scene = std::make_unique<Scene>();
	Palette m_palette = pick(getPalettes());
	std::vector<unsigned int> m_colors;
	size_t m_nextColor = 0;
public:
	Builder()
	{
		m_colors = m_palette.m_colors;
		std::shuffle(m_colors.begin(), m_colors.end(), getRandom());
	}

	Node* add(const std::string& p_type, const std::vector<Node*>& p_inputs = {})
	{
		Node* l_node = m_scene->addNode(findNodeType(p_type));
		for (size_t i = 0; i < p_inputs.size(); i++)
		{
			m_scene->connect(p_inputs[i], l_node, (int)i);
		}
		return l_node;
	}

	static Number& get(Node* p_node, const std::string& p_key, int p_index = 0)
	{
		return findParameter(p_node->m_parameters, p_key)->m_numbers[p_index];
	}

	static Node* set(Node* p_node, const std::string& p_key, float p_value)
	{
		get(p_node, p_key).m_value = p_value;
		return p_node;
	}

	static Node* set(Node* p_node, const std::string& p_key, float p_x, float p_y, float p_z)
	{
		get(p_node, p_key, 0).m_value = p_x;
		get(p_node, p_key, 1).m_value = p_y;
		get(p_node, p_key, 2).m_value = p_z;
		return p_node;
	}

	void setSetting(const std::string& p_group, const std::string& p_key, float p_value)
	{
		m_scene->getSetting(p_group, p_key).m_numbers[0] = Number(p_value);
	}

	Node* moveTo(Node* p_shape, float p_x, float p_y, float p_z)
	{
		return set(add("Translation", { p_shape }), "offset", p_x, p_y, p_z);
	}

	Node* turn(Node* p_shape, char p_axis, float p_degrees)
	{
		return set(add(std::string("Rotation_") + p_axis, { p_shape }), "angle", p_degrees);
	}

	Node* spin(Node* p_shape, char p_axis, int p_repeats = 1, float p_offset = 0.0f)
	{
		Node* l_turn = turn(p_shape, p_axis, 0.0f);
		move(get(l_turn, "angle"), Motion::Kind::SPIN, 0.0f, isLucky(0.5f) ? 360.0f : -360.0f, p_repeats, p_offset);
		return l_turn;
	}

	Node* melt(const std::vector<Node*>& p_shapes, float p_blend)
	{
		Node* l_result = p_shapes[0];
		for (size_t i = 1; i < p_shapes.size(); i++)
		{
			l_result = set(add("Union", { l_result, p_shapes[i] }), "blend", p_blend);
		}
		return l_result;
	}

	unsigned int getNextColor()
	{
		return m_colors[m_nextColor++ % m_colors.size()];
	}

	Material* addMaterial(const std::string& p_type)
	{
		Material* l_material = m_scene->addMaterial(findMaterialType(p_type));
		setColor(l_material->getColor(), getNextColor());
		return l_material;
	}

	// Mostly candy, with some glass and metal.
	Material* addAnyMaterial()
	{
		const float l_dice = between(0.0f, 1.0f);
		Material* l_material = addMaterial(l_dice < 0.55f ? "Shiny" : l_dice < 0.75f ? "Dielectric" : l_dice < 0.9f ? "Metal" : "Diffuse");
		if (l_material->is(MaterialKind::METAL))
		{
			findParameter(l_material->m_parameters, "roughness")->m_numbers[0].m_value = between(0.02f, 0.25f);
		}
		return l_material;
	}

	void show(Node* p_shape, const Material* p_material)
	{
		add("Object node", { p_shape })->m_materialID = p_material->m_ID;
	}

	bool isNight() const
	{
		return m_palette.m_isNight;
	}

	// Gives it light and a ground, places the nodes and opens it. The camera looks at a point at some height, and shows
	// everything that isn't further from there than the size.
	void open(float p_size, float p_height, float p_pitch = 14.0f)
	{
		setColor(m_scene->getSetting("sky", "top"), m_palette.m_skyTop);
		setColor(m_scene->getSetting("sky", "bottom"), m_palette.m_skyBottom);
		setColor(m_scene->getSetting("sun", "color"), m_palette.m_sun);
		setSetting("sun", "direction", between(-70.0f, 70.0f));
		setSetting("sun", "height", between(28.0f, 58.0f));
		if (m_palette.m_isNight)
		{
			setSetting("sun", "strength", 0.75f);
			setSetting("sky", "strength", 1.8f);
		}
		setSetting("ground", "show", 1.0f);
		setSetting("ground", "height", 0.0f);
		setSetting("ground", "shine", isLucky(0.5f) ? between(0.1f, 0.4f) : 0.0f);
		setColor(m_scene->getSetting("ground", "color"), m_palette.m_ground);

		const float FOCAL_LENGTH = 2.0f;
		setSetting("camera", "focal", FOCAL_LENGTH);
		Camera& l_camera = m_scene->m_camera;
		// The ground and the light around it need some room too.
		l_camera.m_distance = 1.35f * p_size * FOCAL_LENGTH;
		l_camera.m_yaw = between(-25.0f, 25.0f);
		l_camera.m_pitch = p_pitch;
		float l_rotation[9];
		l_camera.getRotation(l_rotation);
		const float l_target[3] = { 0.0f, p_height, 0.0f };
		for (int i = 0; i < 3; i++)
		{
			l_camera.m_origin[i] = l_target[i] + l_rotation[6 + i] * l_camera.m_distance;
		}
		m_scene->arrangeNodes();
		History::getSingleton()->finishChange();
		Timeline::setLength(between(5.0f, 9.0f));
		ProjectSaver::openScene(m_scene.release());
	}
};

// THE KINDS OF SCENES

// Blobs that float up and down and melt into each other, with a few solid balls between them.
static void makeBlobs(Builder& p_builder)
{
	const auto l_addBall = [&](float p_radius, float p_spread) {
		const float l_angle = between(0.0f, 6.28f), l_distance = p_spread * std::sqrt(between(0.1f, 1.0f));
		Node* l_ball = Builder::set(p_builder.add("Sphere"), "radius", p_radius);
		const float l_height = between(p_radius + 0.15f, 1.9f);
		Node* l_moved = p_builder.moveTo(l_ball, l_distance * std::cos(l_angle), l_height, l_distance * std::sin(l_angle));
		const float l_swing = between(0.12f, 0.35f);
		move(Builder::get(l_moved, "offset", 1), Motion::Kind::SWING, l_height - l_swing * 0.5f, l_height + l_swing, 1, between(0.0f, 1.0f));
		return l_moved;
	};
	std::vector<Node*> l_blobs;
	for (int i = between(3, 5); i > 0; i--)
	{
		l_blobs.push_back(l_addBall(between(0.4f, 0.8f), 1.1f));
	}
	p_builder.show(p_builder.melt(l_blobs, between(0.35f, 0.7f)), p_builder.addMaterial(isLucky(0.7f) ? "Dielectric" : "Shiny"));
	for (int i = between(2, 4); i > 0; i--)
	{
		p_builder.show(l_addBall(between(0.2f, 0.42f), 1.7f), p_builder.addMaterial(isLucky(0.75f) ? "Shiny" : "Metal"));
	}
	p_builder.open(1.9f, 1.05f);
}

// Rings that turn around each other, with something in the middle.
static void makeGyroscope(Builder& p_builder)
{
	const int l_count = between(2, 4);
	for (int i = 0; i < l_count; i++)
	{
		const float l_radius = 0.65f + 0.28f * i;
		Node* l_ring = Builder::set(Builder::set(p_builder.add("Torus"), "radius", l_radius), "tube", between(0.05f, 0.1f));
		Node* l_turned = p_builder.spin(p_builder.turn(l_ring, 'X', between(20.0f, 90.0f)), i % 2 ? 'Z' : 'X', between(1, 2), between(0.0f, 1.0f));
		p_builder.show(p_builder.moveTo(l_turned, 0.0f, 1.55f, 0.0f), p_builder.addMaterial(isLucky(0.5f) ? "Metal" : "Shiny"));
	}
	Node* l_core = Builder::set(p_builder.add("Sphere"), "radius", 0.38f);
	p_builder.show(p_builder.moveTo(l_core, 0.0f, 1.55f, 0.0f), p_builder.addMaterial(p_builder.isNight() || isLucky(0.4f) ? "Light" : "Shiny"));
	p_builder.open(0.65f + 0.28f * (l_count - 1) + 0.15f, 1.5f, 10.0f);
}

// A cube with balls cut out of its sides, so that you can see what is inside.
static void makeCarvedCube(Builder& p_builder)
{
	const float l_size = between(1.3f, 1.6f);
	Node* l_cube = Builder::set(Builder::set(p_builder.add("RoundBox"), "size", l_size, l_size, l_size), "corner", between(0.05f, 0.2f));
	Node* l_hole = Builder::set(p_builder.add("Sphere"), "radius", l_size * 0.64f);
	Node* l_carved = Builder::set(p_builder.add("Subtraction", { l_cube, l_hole }), "blend", between(0.02f, 0.12f));
	Node* l_turned = p_builder.spin(p_builder.turn(l_carved, 'X', between(0.0f, 1.0f) < 0.5f ? 0.0f : 35.0f), 'Y');
	const float l_height = isLucky(0.5f) ? 1.35f : 1.2f;
	p_builder.show(p_builder.moveTo(l_turned, 0.0f, l_height, 0.0f), p_builder.addMaterial(isLucky(0.7f) ? "Shiny" : "Metal"));

	Node* l_core = Builder::set(p_builder.add("Sphere"), "radius", l_size * 0.3f);
	move(Builder::get(l_core, "radius"), Motion::Kind::SWING, l_size * 0.22f, l_size * 0.36f, 2);
	p_builder.show(p_builder.moveTo(l_core, 0.0f, l_height, 0.0f), p_builder.addMaterial(p_builder.isNight() ? "Light" : isLucky(0.5f) ? "Dielectric" : "Shiny"));
	p_builder.open(l_size, l_height, 18.0f);
}

// Layers like the ones of an onion, cut open.
static void makeLayers(Builder& p_builder)
{
	const int l_count = between(3, 5);
	for (int i = 0; i < l_count; i++)
	{
		const float l_radius = 1.05f * (1.0f - (float)i / l_count) + 0.12f;
		Node* l_ball = Builder::set(p_builder.add("Sphere"), "radius", l_radius);
		Node* l_cut = Builder::set(p_builder.add("Box"), "size", 3.0f, 3.0f, 3.0f);
		// Every layer is cut a bit further back than the one inside of it.
		const float l_step = 0.16f * (l_count - 1 - i);
		Node* l_open = i == l_count - 1 ? l_ball : p_builder.add("Subtraction", { l_ball, p_builder.moveTo(l_cut, 1.5f - l_step, 1.5f - l_step, 1.5f - l_step) });
		p_builder.show(p_builder.moveTo(p_builder.turn(l_open, 'Y', -20.0f), 0.0f, 1.2f, 0.0f), p_builder.addMaterial(isLucky(0.8f) ? "Shiny" : "Diffuse"));
	}
	p_builder.open(1.35f, 1.15f, 24.0f);
}

// A planet with rings and a few moons.
static void makePlanet(Builder& p_builder)
{
	const float l_height = 1.6f, l_tilt = between(12.0f, 32.0f);
	Node* l_planet = Builder::set(p_builder.add("Sphere"), "radius", 0.8f);
	p_builder.show(p_builder.moveTo(l_planet, 0.0f, l_height, 0.0f), p_builder.addAnyMaterial());
	for (int i = between(1, 2); i > 0; i--)
	{
		Node* l_ring = Builder::set(Builder::set(p_builder.add("Torus"), "radius", 1.0f + 0.22f * i), "tube", between(0.03f, 0.07f));
		p_builder.show(p_builder.moveTo(p_builder.turn(l_ring, 'Z', l_tilt), 0.0f, l_height, 0.0f), p_builder.addMaterial("Metal"));
	}
	for (int i = between(1, 3); i > 0; i--)
	{
		Node* l_moon = Builder::set(p_builder.add("Sphere"), "radius", between(0.1f, 0.2f));
		Node* l_orbit = p_builder.spin(p_builder.moveTo(l_moon, 1.5f + 0.25f * i, 0.0f, 0.0f), 'Y', between(1, 2), between(0.0f, 1.0f));
		p_builder.show(p_builder.moveTo(p_builder.turn(l_orbit, 'Z', l_tilt * between(-1.0f, 1.0f)), 0.0f, l_height, 0.0f), p_builder.addMaterial(p_builder.isNight() ? "Light" : "Shiny"));
	}
	p_builder.open(2.0f, 1.5f, 12.0f);
}

// Different shapes on top of each other.
static void makeTotem(Builder& p_builder)
{
	float l_height = 0.0f;
	const int l_count = between(3, 5);
	for (int i = 0; i < l_count; i++)
	{
		const float l_size = between(0.45f, 0.62f) * (1.15f - 0.13f * i);
		Node* l_shape = nullptr;
		switch (between(0, 4))
		{
		case 0: l_shape = Builder::set(p_builder.add("Sphere"), "radius", l_size); break;
		case 1: l_shape = Builder::set(Builder::set(p_builder.add("RoundBox"), "size", l_size * 1.8f, l_size * 1.8f, l_size * 1.8f), "corner", 0.12f); break;
		case 2: l_shape = Builder::set(Builder::set(p_builder.add("Torus"), "radius", l_size * 0.8f), "tube", l_size * 0.45f); break;
		case 3: l_shape = Builder::set(Builder::set(p_builder.add("BoxFrame"), "size", l_size * 1.8f, l_size * 1.8f, l_size * 1.8f), "thickness", 0.14f); break;
		default: l_shape = Builder::set(Builder::set(Builder::set(p_builder.add("Cylinder"), "start", 0.0f, -l_size * 0.6f, 0.0f), "end", 0.0f, l_size * 0.6f, 0.0f), "radius", l_size); break;
		}
		const float l_half = l_shape->m_type->m_name == "Torus" ? l_size * 0.45f : l_shape->m_type->m_name == "Cylinder" ? l_size * 0.6f : l_shape->m_type->m_name == "Sphere" ? l_size : l_size * 0.9f;
		p_builder.show(p_builder.moveTo(p_builder.spin(l_shape, 'Y', between(1, 2)), 0.0f, l_height + l_half, 0.0f), p_builder.addAnyMaterial());
		l_height += 2.0f * l_half + 0.03f;
	}
	p_builder.open(0.5f * l_height + 0.35f, 0.5f * l_height, 12.0f);
}

void Surprise::makeScene()
{
	typedef void (*Recipe)(Builder&);
	static const std::vector<Recipe> s_recipes = { makeBlobs, makeGyroscope, makeCarvedCube, makeLayers, makePlanet, makeTotem };
	static size_t s_last = s_recipes.size();
	size_t l_next = s_last;
	// Never the same kind twice in a row.
	while (l_next == s_last)
	{
		l_next = between(0, (int)s_recipes.size() - 1);
	}
	s_last = l_next;
	Builder l_builder;
	s_recipes[l_next](l_builder);
	History::getSingleton()->keep();
}

// REMIXING

// Changes a number a bit, also while it moves.
static void vary(Parameter& p_parameter, Number& p_number, float p_amount)
{
	const float l_factor = between(1.0f - p_amount, 1.0f + p_amount);
	const auto l_change = [&](float p_value) {
		const float l_value = p_value * l_factor;
		return p_parameter.hasLimits() ? std::min(std::max(l_value, p_parameter.m_min), p_parameter.m_max) : l_value;
	};
	p_number.m_value = l_change(p_number.m_value);
	if (p_number.isMoving() && p_number.m_motion.m_kind != Motion::Kind::SPIN)
	{
		p_number.m_motion.m_from = l_change(p_number.m_motion.m_from);
		p_number.m_motion.m_to = l_change(p_number.m_motion.m_to);
	}
}

void Surprise::remixScene()
{
	const Scene& l_current = *Scene::getSingleton();
	std::unique_ptr<Scene> l_scene(ProjectSaver::fromJson(ProjectSaver::toJson(l_current)));
	l_scene->m_camera = l_current.m_camera;

	for (Node* l_node : l_scene->m_nodes)
	{
		for (Parameter& l_parameter : l_node->m_parameters)
		{
			if (l_parameter.m_type == Parameter::Type::ANGLE && !l_parameter.isMoving() && isLucky(0.5f))
			{
				l_parameter.m_numbers[0].m_value += between(-20.0f, 20.0f);
				continue;
			}
			// Sizes and distances keep their proportions, or most scenes would fall apart.
			const bool l_isSize = l_parameter.m_type == Parameter::Type::NUMBER || l_parameter.m_type == Parameter::Type::VECTOR;
			if (l_isSize && isLucky(0.6f))
			{
				for (Number& l_number : l_parameter.m_numbers)
				{
					vary(l_parameter, l_number, 0.18f);
				}
			}
		}
	}

	const Palette& l_palette = pick(getPalettes());
	std::vector<unsigned int> l_colors = l_palette.m_colors;
	std::shuffle(l_colors.begin(), l_colors.end(), getRandom());
	for (size_t i = 0; i < l_scene->m_materials.size(); i++)
	{
		setColor(l_scene->m_materials[i]->getColor(), l_colors[i % l_colors.size()]);
	}
	setColor(l_scene->getSetting("sky", "top"), l_palette.m_skyTop);
	setColor(l_scene->getSetting("sky", "bottom"), l_palette.m_skyBottom);
	setColor(l_scene->getSetting("sun", "color"), l_palette.m_sun);
	setColor(l_scene->getSetting("ground", "color"), l_palette.m_ground);
	l_scene->getSetting("sun", "direction").m_numbers[0].m_value = between(-70.0f, 70.0f);
	History::getSingleton()->finishChange();
	ProjectSaver::openScene(l_scene.release());
	History::getSingleton()->keep();
}
