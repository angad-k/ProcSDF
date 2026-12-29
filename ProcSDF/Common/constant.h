#pragma once
#include <string>
#include <vector>

#include "ImGUI/imgui.h"

namespace shader_generation {
	// Goes in front of every shader: GLSL wants the version on the very first line.
#ifdef __EMSCRIPTEN__
	const char* const VERSION = "#version 300 es\nprecision highp float;\nprecision highp int;\n";
#else
	const char* const VERSION = "#version 330 core\n";
#endif

	// Each $ in these templates is filled in by ShaderGenerator, from left to right.
	const std::string SWITCH_STATEMENT = "switch(object_index)\n{\n$}\n";
	const std::string CASE_LABEL = "case $:\n";
	namespace object_function {
		const std::string FUNCTION_TEMPLATE = "\nfloat $(vec3 position)\n{\n$}\n";
		const std::string INPUT_POSITION = "vec3 position_$ = position;\n";
		const std::string INPUT_SCALE = "float scale_$ = 1.0;\n";
		const std::string TRANSLATION = "position_$ -= $;\n";
		const std::string ROTATION = "position_$ = rotate_$(position_$, $);\n";
		const std::string SCALING = "position_$ /= $;\nscale_$ *= abs($);\n";
		const std::string CUSTOM_TRANSFORM = "position_$ = $;\n";
		const std::string INPUT_DISTANCE = "float distance_$ = $(position_$);\n";
		const std::string INPUT_DISTANCE_SCALED = "float distance_$ = $(position_$) * scale_$;\n";
		const std::string RETURN = "return $;\n";
	}

	namespace closest_object_info {
		const std::string FUNCTION_TEMPLATE = "\nclosest_object_info get_closest_object_info(vec3 position)\n{\nclosest_object_info closest = closest_object_info(3e+38, 1);\nfloat dist;\n$return closest;\n}\n";
		const std::string OBJECT_COMPARISON = "dist = object_$(position);\nif(dist <= closest.closest_distance) closest = closest_object_info(dist, $);\n";
	}

	namespace uniform {
		const std::string UNIFORM_FLOAT = "uniform float $;\n";
		const std::string UNIFORM_VEC3 = "uniform vec3 $;\n";
		const std::string UNIFORM_VEC2 = "uniform vec2 $;\n";
	}

	namespace get_distance_from {
		const std::string FUNCTION_TEMPLATE = "\nfloat get_distance_from(vec3 position, int object_index)\n{\nfloat d = 0.0;\n$return d;\n}\n";
		const std::string CASE_STATEMENT = "d = $;\nbreak;\n";
	}

	namespace is_light {
		const std::string FUNCTION_TEMPLATE = "\nbool is_light(int object_index)\n{\nbool res = false;\n$return res;\n}\n";
		const std::string CASE_STATEMENT = "res = $;\nbreak;\n";
	}

	namespace target_ray {
		const std::string FUNCTION_TEMPLATE = "\nscatter_info get_target_ray(vec3 position, int object_index, vec3 normal, vec3 r_in, bool is_front_face)\n{\nscatter_info target = scatter_info(vec3(0.0), true, vec3(1.0));\n$return target;\n}\n";
		const std::string CASE_STATEMENT = "target = $;\nbreak;\n";
	}

	namespace scatter_calls {
		const std::string DIFFUSE = "diffuse_scatter(position, normal, object_index)";
		const std::string METTALIC = "metallic_scatter(position, normal, object_index, r_in, $)";
		const std::string DIELECTRIC = "dielectric_scatter(position, normal, object_index, r_in, is_front_face, $)";
		const std::string CUSTOM = "$_scatter(position, normal, r_in, is_front_face, $)";
		const std::string LIGHT = "scatter_info(vec3(0.0), true, vec3(0.0))"; //light's scatter will never be used.
	}

	namespace get_color {
		const std::string FUNCTION_TEMPLATE = "\nvec3 get_color(int object_index)\n{\nvec3 color = vec3(1.0, 0.0, 0.0);\n$return color;\n}\n";
		const std::string CASE_STATEMENT = "color = $;\nbreak;\n";
	}
}

namespace save_project {
	// Files from before there was a version number count as version 1.
	const std::string VERSION = "version";
	const int CURRENT_VERSION = 2;

	namespace world_settings {
		const std::string WORLD_SETTINGS = "worldSettings";
		const std::string CAMERA_ORIGIN = "cameraOrigin";
		const std::string CAMERA_YAW = "cameraYaw";
		const std::string CAMERA_PITCH = "cameraPitch";
		const std::string CAMERA_DISTANCE = "cameraDistance";
		const std::string CAMERA_FOCAL_LENGTH = "focalLength";
		const std::string TOP_COLOR = "horizonTopColor";
		const std::string BOTTOM_COLOR = "horizonBottomColor";
	}
	namespace render_settings {
		const std::string RENDER_SETTINGS = "renderSettings";
		const std::string RENDER_VALUES = "renderValues";
		const std::string RENDER_DEBUG_VALUES = "renderDebugValues";
		const std::string RENDER_DEBUG_COLORS = "renderDebugColor";
	}
	namespace node_graph_settings {
		const std::string NODE_GRAPH_SETTINGS = "nodeGraphSettings";
		const std::string NODE_ID = "nodeID";
		const std::string NODE_LINK = "nodeLink";
		const std::string NODE_NAME = "nodeName";
		const std::string POSITION = "position";
		const std::string INPUT_IDS = "inputIDs";
		const std::string OUTPUT_IDS = "outputIDS";
		const std::string INPUT_FLOAT3 = "inputFloat3";
		const std::string INPUT_FLOAT = "inputFloat";
		const std::string FILE_NAME = "fileName";
		const std::string MATERIAL_ID = "materialID";
		const std::string CUSTOM_FILE_CONTENT = "customFileContent";
	}

	namespace material_settings {
		const std::string MATERIAL_SETTINGS = "materialSettings";
		const std::string NAME = "name";
		const std::string COLOR = "color";
		const std::string MATERIAL_TYPE = "materialType";
		const std::string INPUT_FLOAT3 = "inputFloat3";
		const std::string INPUT_FLOAT = "inputFloat";
		const std::string MATERIAL_ID = "materialID";
		const std::string FILE_NAME = "fileName";
		const std::string CUSTOM_NAME = "customName";
		const std::string CUSTOM_FILE_CONTENT = "customFileContent";
	}
}

namespace node_name {
	const std::string FINAL_NODE = "Final node";
	const std::string OBJECT_NODE = "Object node";
	const std::string INTERSECTION_NODE = "Intersection";
	const std::string UNION_NODE = "Union";
	const std::string SUBTRACTION_NODE = "Subtraction";
	const std::string ROUND_NODE = "Round";
	const std::string ONION_NODE = "Onion";
	const std::string SPHERE_NODE = "Sphere";
	const std::string BOX_NODE = "Box";
	const std::string TORUS_NODE = "Torus";
	const std::string BOX_FRAME_NODE = "BoxFrame";
	const std::string ROUND_BOX_NODE = "RoundBox";
	const std::string CONE_NODE = "Cone";
	const std::string CAPSULE_NODE = "Capsule";
	const std::string CYLINDER_NODE = "Cylinder";
	const std::string TRANSLATION_NODE = "Translation";
	const std::string ROTATIONX_NODE = "Rotation_X";
	const std::string ROTATIONY_NODE = "Rotation_Y";
	const std::string ROTATIONZ_NODE = "Rotation_Z";
	const std::string SCALING_NODE = "Scale";
}

namespace material_type {
	const std::string DIFFUSE = "Diffuse";
	const std::string METAL = "Metal";
	const std::string DIELECTRIC = "Dielectric";
	const std::string CUSTOM = "Custom";
	const std::string LIGHT = "Light";
}

namespace imgui_colors {
	const int BLACK = IM_COL32(0, 0, 0, 255);
	const int RED = IM_COL32(255, 50, 50, 255);
	const int GREEN = IM_COL32(80, 190, 50, 255);
	const int BLUE = IM_COL32(50, 50, 255, 255);
	const int PURPLE = IM_COL32(160, 32, 240, 255);
	const int ORANGE = IM_COL32(255, 115, 29, 255);
	const int CYAN = IM_COL32(55, 170, 156, 255);
	const int GREY = IM_COL32(57, 62, 70, 255);
	const int HIGHLIGHT = IM_COL32(128, 19, 65, 255);
	const int TRANFSFORM = ORANGE;
	const int PRIMITIVE = RED;
	const int FINAL = GREEN;
	const int OPERATION = BLUE;
	const int OBJECT = PURPLE;
	const int CUSTOM_NODE = CYAN;
}

namespace file_extension {
	const std::string PNG = ".png";
	const std::string PROCSDF = ".procsdf";
	const std::string GLSL = ".glsl";
}
