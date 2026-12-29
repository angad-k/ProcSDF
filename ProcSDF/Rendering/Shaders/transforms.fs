R""(
// TRANSFORMS
// To move a shape, they move the position that it gets looked up at the other way around.
//
// The ones with m_changesDistance also say what that does to the distance that comes back: it is multiplied by scale,
// and it can't be more than limit.

vec3 Translation(in vec3 position, in vec3 offset)
{
    return position - offset;
}

// Angles come as their cosine and sine.
vec3 Rotation_X(in vec3 position, in vec2 angle)
{
    return vec3(position.x, angle.x*position.y + angle.y*position.z, angle.x*position.z - angle.y*position.y);
}

vec3 Rotation_Y(in vec3 position, in vec2 angle)
{
    return vec3(angle.x*position.x - angle.y*position.z, position.y, angle.y*position.x + angle.x*position.z);
}

vec3 Rotation_Z(in vec3 position, in vec2 angle)
{
    return vec3(angle.x*position.x + angle.y*position.y, angle.x*position.y - angle.y*position.x, position.z);
}

vec3 Scale(in vec3 position, inout float scale, inout float limit, in float factor)
{
    // Nothing can be drawn at size 0, and dividing by it would ruin the picture.
    factor = abs(factor) < 0.001 ? 0.001 : factor;
    scale *= abs(factor);
    return position/factor;
}
)""
