R""(
// SHAPES
// How far a position is from the surface of a shape. Inside of it that is negative.
// A distance may be too short but never too long, or rays go through the surface.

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
)""
