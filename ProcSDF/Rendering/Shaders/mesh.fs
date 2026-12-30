R""(
// Finds out for MeshExporter how far away things are and where exactly their surface is. All places are counted in cells
// of its grid.

// What to look at, for as many items as there are. This many pixels belong to each of them.
uniform highp sampler2D u_mesh_items;
uniform int u_mesh_pixels;
// Items are blocks of 8 by 8 by 8 cells, edges of cells that go through the surface, or places on an object with a
// pattern. These are the numbers for that.
uniform int u_mesh_kind;
const int MESH_BLOCKS = 0;
const int MESH_EDGES = 1;
const int MESH_COLORS = 2;
// How many cells there are between two points of a block.
uniform float u_mesh_step;
uniform vec3 u_mesh_corner;
uniform float u_mesh_cell;
// Everything outside of this box gets cut off.
uniform vec3 u_mesh_min;
uniform vec3 u_mesh_max;
// How far to go from the surface to see which way it faces.
uniform float u_mesh_nudge;
// Which of the four numbers to write as bytes, or -1 for all of them as they are.
uniform int u_mesh_part;

const int MESH_WIDTH = 512;
const int MESH_HALVINGS = 13;

void main()
{
    int pixel = int(gl_FragCoord.y)*MESH_WIDTH + int(gl_FragCoord.x);
    int number = pixel/u_mesh_pixels;
    int first_point = 4*(pixel - number*u_mesh_pixels);
    vec4 item = texelFetch(u_mesh_items, ivec2(number % MESH_WIDTH, number/MESH_WIDTH), 0);

    bool has_edges = u_mesh_kind == MESH_EDGES;
    // For edges, w is the axis, and 4 more if the start is inside.
    bool starts_inside = item.w > 3.5;
    float axis_number = starts_inside ? item.w - 4.0 : item.w;
    vec3 axis = vec3(axis_number < 0.5, axis_number > 0.5 && axis_number < 1.5, axis_number > 1.5);
    float from = 0.0;
    float to = 1.0;
    vec3 normal = vec3(0.0);
    int object_index = 1;
    vec4 result = vec4(0.0);

    // There is only one place that looks for the closest object, because compilers copy the whole scene for every one.
    int rounds = has_edges ? MESH_HALVINGS + 4 : u_mesh_kind == MESH_BLOCKS ? 4 : 0;
    for(int i = min(u_sample, 0); i < rounds; i++)
    {
        vec3 place;
        vec3 way = vec3(0.0);
        float middle = 0.5*(from + to);
        if(has_edges)
        {
            // First closer and closer to the surface, and then to the four corners of a tetrahedron around it.
            int corner = i - MESH_HALVINGS;
            if(corner >= 0)
            {
                way = corner == 0 ? vec3(1.0, 1.0, 1.0) : corner == 1 ? vec3(1.0, -1.0, -1.0) : corner == 2 ? vec3(-1.0, 1.0, -1.0) : vec3(-1.0, -1.0, 1.0);
            }
            place = item.xyz + middle*axis + u_mesh_nudge*way;
        }
        else
        {
            int point = first_point + i;
            place = u_mesh_step*(8.0*item.xyz + vec3(point % 9, (point/9) % 9, point/81));
        }

        vec3 position = u_mesh_corner + u_mesh_cell*place;
        closest_object_info closest = get_closest_object_info(position);
        vec3 outside = max(u_mesh_min - position, position - u_mesh_max);
        float dist = max(closest.closest_distance, max(outside.x, max(outside.y, outside.z)));

        if(!has_edges)
        {
            result = mix(result, vec4(dist), equal(ivec4(i), ivec4(0, 1, 2, 3)));
        }
        else if(i < MESH_HALVINGS)
        {
            object_index = closest.object_index;
            if((dist < 0.0) == starts_inside)
            {
                from = middle;
            }
            else
            {
                to = middle;
            }
        }
        else
        {
            normal += way*dist;
        }
    }
    if(has_edges)
    {
        float size = length(normal);
        result = vec4(2.0*float(object_index) + 0.5*(from + to), size > 0.0 ? normal/size : vec3(0.0));
    }

    if(HAS_PATTERN && u_mesh_kind == MESH_COLORS)
    {
        int pattern_object = int(item.w + 0.5);
        vec3 color = get_pattern(pattern_object, u_mesh_corner + u_mesh_cell*item.xyz, get_color(pattern_object));
        result = vec4(to_linear(clamp(color, 0.0, 1.0)), 1.0);
    }

    if(u_mesh_part >= 0)
    {
        uint bits = floatBitsToUint(u_mesh_part == 0 ? result.x : u_mesh_part == 1 ? result.y : u_mesh_part == 2 ? result.z : result.w);
        FragColor = vec4(uvec4(bits, bits >> 8u, bits >> 16u, bits >> 24u) & 255u)/255.0;
    }
    else
    {
        FragColor = result;
    }
}
)""
