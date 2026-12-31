R""(
// TRANSFORMS
// To move a shape, they move the position that it gets looked up at the other way around.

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

// With the next ones the shape is in several places. They get asked for the closest ones along every axis, one after the
// other: places is how many of them are needed, which is only 1 most of the time, and place counts them from 0.
// See getEffort for that, and getTransformUniforms for the other numbers.

vec3 Repeat(in vec3 position, in vec3 place, in vec3 places, in vec3 center, in vec3 spacing, in vec3 last)
{
    // Copies are counted from the middle of a row to the last one on both sides. An even number of them has a gap in the
    // middle, so those are in between.
    vec3 middle = fract(last);
    vec3 first = round((position - center)/spacing - 0.5*(places - 1.0) - middle) + middle;
    first = clamp(first, -last, max(last - places + 1.0, -last));
    return position - spacing*min(first + place, last);
}

// The shape is on one side of the mirror, which is 1 or -1. That is 0 for an axis without a mirror.
vec3 Mirror(in vec3 position, in vec3 place, in vec3 places, in vec3 side, in vec3 offset)
{
    return mix(position, side*abs(position)*(1.0 - 2.0*place), abs(side)) - offset;
}

// The last ones also change the distance that comes back.
struct shape_lookup
{
    vec3 position;
    // The distance from there is multiplied by squeeze. That doesn't count for the first part of it, up to before, and
    // with a curve it gets squeezed more and more after that.
    float squeeze;
    float before;
    float curve;
    // Whatever is found there is at least this far away.
    float least;
};

// The first of the copies that Repeat looks at.
vec3 get_first_copy(in vec3 position, in vec3 places, in vec3 center, in vec3 spacing, in vec3 last)
{
    vec3 middle = fract(last);
    vec3 first = round((position - center)/spacing - 0.5*(places - 1.0) - middle) + middle;
    return clamp(first, -last, max(last - places + 1.0, -last));
}

// The same as Repeat, but chance leaves out some of the copies, moves them and turns them. chance has how many are missing,
// how far they turn and the seed.
shape_lookup RepeatVaried(in vec3 position, in vec3 place, in vec3 places, in vec3 center, in vec3 spacing, in vec3 last, in vec3 room, in vec3 shuffle, in vec3 chance)
{
    vec3 copy = min(get_first_copy(position, places, center, spacing, last) + place, last);
    // Between copies of an even number are halves.
    uvec3 key = uvec3(ivec3(round(2.0*copy)));
    uint number = hash(key.x*1597334673u + key.y*3812015801u + key.z*2798796415u + uint(chance.z)*1979697957u);
    float missing = to_fraction(number);
    // Every part of a number is as random as all of it, and this happens too often to make a new one each time.
    uint other = hash(number);
    vec4 moved = vec4(uvec4(other, other >> 8u, other >> 16u, other >> 24u) & 255u)/127.5 - 1.0;
    position -= spacing*copy + shuffle*moved.xyz + center;
    position = Rotation_Y(position, vec2(cos(chance.y*moved.w), sin(chance.y*moved.w))) + center;
    return shape_lookup(position, 1.0, 0.0, 0.0, missing < chance.x ? 1e20 : -1e20);
}

// How far it is at least to the copies that RepeatVaried didn't look at. Those that it did may all be missing.
// For a ray this is how far it can go in its direction. Without one that is 0, and it counts for all directions.
float get_way_to_others(in vec3 position, in vec3 direction, in vec3 places, in vec3 center, in vec3 spacing, in vec3 last, in vec3 room, in vec3 shuffle, in vec3 chance)
{
    vec3 first = get_first_copy(position, places, center, spacing, last);
    vec3 before = max(position - center - spacing*(first - 1.0) - room, 0.01*spacing) + 1e20*step(first - 0.75, -last);
    vec3 after = max(spacing*(first + places) - position + center - room, 0.01*spacing) + 1e20*step(last, first + places - 0.25);
    // All of them are at the same place along an axis without copies.
    vec3 alone = step(last, vec3(0.25));
    vec3 outside = alone*max(abs(position - center) - room, 0.0);
    if(direction == vec3(0.0))
    {
        vec3 way = min(before, after);
        float closest = min(way.x, min(way.y, way.z));
        return closest > 1e19 ? closest : length(vec4(outside, closest));
    }
    vec3 way = min(before/max(-direction, 1e-6), after/max(direction, 1e-6));
    vec3 to_row = outside/max(-direction*sign(position - center), 1e-6);
    return max(min(way.x, min(way.y, way.z)), max(to_row.x, max(to_row.y, to_row.z)));
}

// How far away something is that was found at some distance from the position of a lookup.
float get_lookup_distance(in shape_lookup lookup, in float dist)
{
    float rest = max(abs(dist) - lookup.before, 0.0);
    dist = sign(dist)*(abs(dist) - rest + lookup.squeeze*rest/(1.0 + lookup.curve*rest));
    return max(dist, lookup.least);
}

// How far outside of something we are, given how far that is in two directions. There is no limit on the inside.
float get_distance_outside(in vec2 outside)
{
    return max(outside.x, outside.y) > 0.0 ? length(max(outside, 0.0)) : -1e20;
}

// The factor is 1 divided by the size, and the size without its sign.
shape_lookup Scale(in vec3 position, in vec2 factor)
{
    return shape_lookup(position*factor.x, factor.y, 0.0, 0.0, -1e20);
}

// The shape stays in a cylinder: room is its radius, the height of its middle, and how far it reaches up and down.
shape_lookup Twist(in vec3 position, in float turn, in vec3 room)
{
    // The further away from the axis, the more slanted everything gets, and that brings it closer.
    float radius = length(position.xz);
    float slant = abs(turn)*min(radius, room.x);
    return shape_lookup(Rotation_Y(position, vec2(cos(turn*position.y), sin(turn*position.y))), 2.0/(slant + sqrt(slant*slant + 4.0)), 0.0, 0.0,
        get_distance_outside(vec2(radius - room.x, abs(position.y - room.y) - room.z)));
}

// Center and reach are a box that the shape fits into: where its middle is, and how far it goes to every side.
// The middle line of a bend is a part of a circle. Arc has 1 divided by the radius of that, half the length of the part,
// and 1 or -1 for up or down. After it everything goes straight on, in the direction of arm and moved by arm_offset.
shape_lookup Bend(in vec3 position, in vec3 place, in vec3 places, in vec3 center, in vec3 reach, in vec3 arc, in vec2 arm, in vec2 arm_offset)
{
    // Both halves are alike, so this only has to know the right one, bent upwards. After the one on our side comes the
    // other one, which is on the other way around the center of the circle.
    bool is_other_half = place.x > 0.5;
    float side = (position.x < 0.0) != is_other_half ? -1.0 : 1.0;
    vec2 at = vec2(side*position.x, arc.z*position.y);
    vec2 to_center = vec2(arc.x*at.x, 1.0 - arc.x*at.y);
    // Everything between the middle line and the center gets squeezed together.
    float squeeze = length(to_center);
    float depth = (2.0*at.y - arc.x*dot(at, at))/(1.0 + squeeze);
    float along = atan(to_center.x, to_center.y)/arc.x;
    vec2 straight = is_other_half || along > arc.y
        ? vec2(dot(at, arm), arm.x*at.y - arm.y*at.x) + arm_offset
        : vec2(along, depth);

    // There can be a hole around the center, and there is no room for what would be behind it.
    float least = max(straight.y - 1.0/arc.x, get_distance_outside(vec2(depth - arc.z*center.y - reach.y, abs(position.z - center.z) - reach.z)));
    if(is_other_half)
    {
        // It is either behind the gap between the two ends, or it comes over to our side after the bend.
        least = max(least, min(to_center.y < 0.0 ? abs(at.x) : squeeze/arc.x, arc.y - straight.x));
    }
    return shape_lookup(vec3(side*straight.x, arc.z*straight.y, position.z), min(squeeze, 1.0), max(-depth, 0.0), arc.x, least);
}
)""