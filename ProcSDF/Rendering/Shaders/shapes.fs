R""(
// SHAPES
// How far a position is from the surface of a shape. Inside of it that is negative.
// A distance may be too short but never too long, or rays go through the surface.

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

float RoundBox(in vec3 position, in vec3 size, in float corner)
{
    // The corners can't be rounder than half of the shortest side.
    corner = min(corner, 0.5*min(size.x, min(size.y, size.z)));
    return Box(position, size - 2.0*corner) - corner;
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

float Cylinder(in vec3 position, in vec3 start, in vec3 end, in float radius)
{
    vec3 ba = end - start;
    vec3 pa = position - start;
    float baba = max(dot(ba, ba), 1e-8);
    float paba = dot(pa, ba);
    float x = length(pa*baba - ba*paba) - radius*baba;
    float y = abs(paba - baba*0.5) - baba*0.5;
    float x2 = x*x;
    float y2 = y*y*baba;
    float d = max(x, y) < 0.0 ? -min(x2, y2) : (x > 0.0 ? x2 : 0.0) + (y > 0.0 ? y2 : 0.0);
    return sign(d)*sqrt(abs(d))/baba;
}

float Capsule(in vec3 position, in vec3 start, in vec3 end, in float radius)
{
    vec3 pa = position - start;
    vec3 ba = end - start;
    float h = clamp(dot(pa, ba)/max(dot(ba, ba), 1e-8), 0.0, 1.0);
    return length(pa - ba*h) - radius;
}

// The tip is at the origin and the base below it.
float Cone(in vec3 position, in float radius, in float height)
{
    vec2 q = vec2(max(radius, 0.001), -max(height, 0.001));
    vec2 w = vec2(length(position.xz), position.y);
    vec2 a = w - q*clamp(dot(w, q)/dot(q, q), 0.0, 1.0);
    vec2 b = w - q*vec2(clamp(w.x/q.x, 0.0, 1.0), 1.0);
    float d = min(dot(a, a), dot(b, b));
    float s = max(-(w.x*q.y - w.y*q.x), -(w.y - q.y));
    return sqrt(d)*sign(s);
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
