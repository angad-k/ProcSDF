R""(
// SHAPES
// How far a position is from the surface of a shape. Inside of it that is negative.
// A distance may be too short but never too long, or rays go through the surface.
// Some of them don't get their parameters but numbers that Node::getUniforms makes out of those.

// Made by TextAtlas: distances to the edges of letters, in pixels. Every text has a strip of this many rows.
uniform highp sampler2D u_texts;
const float TEXT_STRIP_HEIGHT = 160.0;

float Sphere(in vec3 position, in float radius)
{
    return length(position) - radius;
}

float Box(in vec3 position, in vec3 size)
{
    vec3 dist = abs(position) - 0.5*size;
    return length(max(dist, 0.0)) + min(max(dist.x, max(dist.y, dist.z)), 0.0);
}

// Inside is the box that the corners are around.
float RoundBox(in vec3 position, in float corner, in vec3 inside)
{
    return Box(position, inside) - corner;
}

float BoxFrame(in vec3 position, in vec3 size, in float thickness)
{
    position = abs(position) - 0.5*size;
    vec3 dist = abs(position + 0.5*thickness) - 0.5*thickness;
    return min(min(
        length(max(vec3(position.x, dist.y, dist.z), 0.0)) + min(max(position.x, max(dist.y, dist.z)), 0.0),
        length(max(vec3(dist.x, position.y, dist.z), 0.0)) + min(max(dist.x, max(position.y, dist.z)), 0.0)),
        length(max(vec3(dist.x, dist.y, position.z), 0.0)) + min(max(dist.x, max(dist.y, position.z)), 0.0));
}

// The size is the radius and how far it goes from the middle to both ends.
float Cylinder(in vec3 position, in vec3 middle, in vec3 axis, in vec2 size)
{
    position -= middle;
    float along = dot(position, axis);
    vec2 dist = vec2(length(position - along*axis), abs(along)) - size;
    return min(max(dist.x, dist.y), 0.0) + length(max(dist, 0.0));
}

float Capsule(in vec3 position, in vec3 middle, in vec3 axis, in vec2 size)
{
    position -= middle;
    float along = clamp(dot(position, axis), -size.y, size.y);
    return length(position - along*axis) - size.x;
}

// The tip is at the origin and the base below it. The size is the radius, the height and 1 divided by the square of how
// long the side is.
float Cone(in vec3 position, in vec3 size)
{
    vec2 place = vec2(length(position.xz), -position.y);
    vec2 to_side = place - size.xy*clamp(dot(place, size.xy)*size.z, 0.0, 1.0);
    vec2 to_base = place - vec2(min(place.x, size.x), size.y);
    float dist = sqrt(min(dot(to_side, to_side), dot(to_base, to_base)));
    return max(place.x*size.y - place.y*size.x, to_base.y) < 0.0 ? -dist : dist;
}

float Torus(in vec3 position, in float radius, in float tube)
{
    return length(vec2(length(position.xz) - radius, position.y)) - tube;
}

// How much the four pixels around a place between the middle two of them count, for a curve without any kinks.
vec4 get_smooth_weights(in float part)
{
    float rest = 1.0 - part;
    return vec4(rest*rest*rest, 4.0 - 6.0*part*part + 3.0*part*part*part, 4.0 - 6.0*rest*rest + 3.0*rest*rest*rest, part*part*part)/6.0;
}

float get_text_distance(in vec2 pixel, in float inner_edge)
{
    float dist = textureLod(u_texts, pixel/vec2(textureSize(u_texts, 0)), 0.0).r;
    if(dist > 2.0 || dist < -inner_edge - 2.0)
    {
        return dist;
    }
    // Light shows the smallest kink, so this has to be smoother where the surface is.
    pixel -= 0.5;
    ivec2 first = ivec2(floor(pixel)) - 1;
    vec4 across = get_smooth_weights(fract(pixel.x));
    vec4 up = get_smooth_weights(fract(pixel.y));
    dist = 0.0;
    for(int y = 0; y < 4; y++)
    {
        dist += up[y]*dot(across, vec4(
            texelFetch(u_texts, first + ivec2(0, y), 0).r, texelFetch(u_texts, first + ivec2(1, y), 0).r,
            texelFetch(u_texts, first + ivec2(2, y), 0).r, texelFetch(u_texts, first + ivec2(3, y), 0).r));
    }
    return dist;
}

// Gives a flat shape a depth. The corners get rounded by adding that much to the shape, so it has to be smaller before.
float extrude(in float dist, in float z, in float depth, in float corner)
{
    vec2 edge = vec2(dist, abs(z) - 0.5*depth) + corner;
    return min(max(edge.x, edge.y), 0.0) + length(max(edge, 0.0)) - corner;
}

// The place is the first row of the strip, the width of the text in pixels and how many pixels its letters are high.
float Text(in vec3 position, in vec3 place, in float size, in float depth, in float corner)
{
    float pixel = max(size, 0.001)/place.z;
    vec2 flat_position = position.xy/pixel;
    vec2 half_strip = 0.5*vec2(place.y, TEXT_STRIP_HEIGHT);
    vec2 nearest = clamp(flat_position, 2.0 - half_strip, half_strip - 2.0);
    corner = min(corner, 0.5*depth);
    float dist = get_text_distance(nearest + half_strip + vec2(0.0, place.x), corner/pixel);
    if(nearest != flat_position)
    {
        // Outside of the strip it is at least this far to anything inside of it.
        dist = length(vec3(flat_position - nearest, max(dist, 0.0)));
    }
    return extrude(dist*pixel, position.z, depth, corner);
}
)""
