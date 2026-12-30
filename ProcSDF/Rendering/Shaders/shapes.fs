R""(
// SHAPES
// How far a position is from the surface of a shape. Inside of it that is negative.
// A distance may be too short but never too long, or rays go through the surface.
// Some of them don't get their parameters but numbers that Node::getUniforms makes out of those.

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
float RoundBox(in vec3 position, in vec3 inside, in float corner)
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
)""
