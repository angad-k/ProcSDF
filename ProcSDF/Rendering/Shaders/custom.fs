R""(
// FOR CODE THAT PEOPLE WRITE
// The same shapes and operations as above, but with the numbers that their nodes show.

float RoundBox(in vec3 position, in vec3 size, in float corner)
{
    corner = min(corner, 0.5*min(size.x, min(size.y, size.z)));
    return Box(position, size - 2.0*corner) - corner;
}

float Cylinder(in vec3 position, in vec3 start, in vec3 end, in float radius)
{
    float size = max(length(end - start), 1e-4);
    return Cylinder(position, 0.5*(start + end), (end - start)/size, vec2(radius, 0.5*size));
}

float Capsule(in vec3 position, in vec3 start, in vec3 end, in float radius)
{
    float size = max(length(end - start), 1e-4);
    return Capsule(position, 0.5*(start + end), (end - start)/size, vec2(radius, 0.5*size));
}

float Cone(in vec3 position, in float radius, in float height)
{
    return Cone(position, vec3(radius, height, 1.0/max(radius*radius + height*height, 1e-6)));
}

float Union(in float first, in float second, in float blend)
{
    return Union(first, second, vec2(max(blend, 1e-6), 0.25/max(blend, 1e-6)));
}

float Subtraction(in float first, in float second, in float blend)
{
    return Subtraction(first, second, vec2(max(blend, 1e-6), 0.25/max(blend, 1e-6)));
}

float Intersection(in float first, in float second, in float blend)
{
    return Intersection(first, second, vec2(max(blend, 1e-6), 0.25/max(blend, 1e-6)));
}

// These take degrees.
vec3 Rotation_X(in vec3 position, in float angle)
{
    return Rotation_X(position, vec2(cos(radians(angle)), sin(radians(angle))));
}

vec3 Rotation_Y(in vec3 position, in float angle)
{
    return Rotation_Y(position, vec2(cos(radians(angle)), sin(radians(angle))));
}

vec3 Rotation_Z(in vec3 position, in float angle)
{
    return Rotation_Z(position, vec2(cos(radians(angle)), sin(radians(angle))));
}
)""
