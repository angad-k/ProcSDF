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

// The ones with m_lookups also change the distance that comes back, or they look for the shape in several places and
// keep the shortest distance. getLookupUniforms works out the numbers that they get.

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

// How far away something is that was found at some distance from the position of a lookup.
float get_lookup_distance(in shape_lookup lookup, in float dist)
{
    float rest = max(abs(dist) - lookup.before, 0.0);
    dist = sign(dist)*(abs(dist) - rest + lookup.squeeze*rest/(1.0 + lookup.curve*rest));
    return max(dist, lookup.least);
}

// The places are in rows along x, the rows in layers along y and the layers behind each other along z. Each of them
// starts with what is closest, so there is no need to go on in a direction once something is too far away.
// Returns false when nothing is left.
bool go_to_next_place(inout vec3 next, in vec3 places, in bool is_close)
{
    bvec3 is_left = lessThan(next + 1.5, places);
    bool is_in_row = is_left.x && is_close;
    bool is_in_layer = is_left.y && (is_close || next.x > 0.5);
    bool is_behind = is_left.z && (is_close || next.x + next.y > 0.5);
    next = is_in_row ? next + vec3(1.0, 0.0, 0.0) : is_in_layer ? vec3(0.0, next.y + 1.0, next.z) : vec3(0.0, 0.0, next.z + 1.0);
    return is_in_row || is_in_layer || is_behind;
}

// How far outside of something we are, given how far that is in two directions. There is no limit on the inside.
float get_distance_outside(in vec2 outside)
{
    return max(outside.x, outside.y) > 0.0 ? length(max(outside, 0.0)) : -1e20;
}

vec3 get_lookup_side(in vec3 value)
{
    return mix(vec3(-1.0), vec3(1.0), greaterThanEqual(value, vec3(0.0)));
}

shape_lookup Scale(in vec3 position, in float factor)
{
    return shape_lookup(position/factor, abs(factor), 0.0, 0.0, -1e20);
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

// The ones below get a box that the shape fits into: its center, and how far it reaches to every side.

// The middle line of a bend is a part of a circle. Arc has 1 divided by the radius of that, half the length of the part,
// and 1 or -1 for up or down. After it everything goes straight on, in the direction of arm and moved by arm_offset.
shape_lookup Bend(in vec3 position, in vec3 next, in vec3 places, in vec3 center, in vec3 reach, in vec3 arc, in vec2 arm, in vec2 arm_offset)
{
    // Both halves are alike, so this only has to know the right one, bent upwards. After the one on our side comes the
    // other one, which is on the other way around the center of the circle.
    bool is_other_half = next.x > 0.5;
    float side = (position.x < 0.0) != is_other_half ? -1.0 : 1.0;
    vec2 place = vec2(side*position.x, arc.z*position.y);
    vec2 to_center = vec2(arc.x*place.x, 1.0 - arc.x*place.y);
    // Everything between the middle line and the center gets squeezed together.
    float squeeze = length(to_center);
    float depth = (2.0*place.y - arc.x*dot(place, place))/(1.0 + squeeze);
    float along = atan(to_center.x, to_center.y)/arc.x;
    vec2 straight = is_other_half || along > arc.y
        ? vec2(dot(place, arm), arm.x*place.y - arm.y*place.x) + arm_offset
        : vec2(along, depth);

    // There can be a hole around the center, and there is no room for what would be behind it.
    float least = max(straight.y - 1.0/arc.x, get_distance_outside(vec2(depth - arc.z*center.y - reach.y, abs(position.z - center.z) - reach.z)));
    if(is_other_half)
    {
        // It is either behind the gap between the two ends, or it comes over to our side after the bend.
        least = max(least, min(to_center.y < 0.0 ? abs(place.x) : squeeze/arc.x, arc.y - straight.x));
    }
    return shape_lookup(vec3(side*straight.x, arc.z*straight.y, position.z), min(squeeze, 1.0), max(-depth, 0.0), arc.x, least);
}

shape_lookup Repeat(in vec3 position, in vec3 next, in vec3 places, in vec3 center, in vec3 reach, in vec3 spacing)
{
    // Copies are counted from the middle of the row. An even number of them has a gap there, so those are in between.
    vec3 last = 0.5*places - 0.5;
    vec3 middle = fract(last);
    vec3 place = (position - center)/spacing;
    vec3 closest = clamp(round(place - middle) + middle, -last, last);

    // After the closest copy come the ones on both sides of it in turns, until one side has no more.
    vec3 on_both_sides = last - abs(closest);
    vec3 is_first_side = mod(next, 2.0);
    vec3 in_turns = (is_first_side - 0.5)*(next + is_first_side)*get_lookup_side(place - closest);
    vec3 on_one_side = (on_both_sides - next)*get_lookup_side(closest);
    vec3 steps = mix(in_turns, on_one_side, step(2.0*on_both_sides + 0.5, next));
    return shape_lookup(position - spacing*(closest + steps), 1.0, 0.0, 0.0, -1e20);
}

shape_lookup Mirror(in vec3 position, in vec3 next, in vec3 places, in vec3 center, in vec3 reach, in vec3 offset)
{
    // The mirror image comes before the shape if it is on our side.
    vec3 side = mix(vec3(1.0), get_lookup_side(position*(center + offset)), places - 1.0);
    return shape_lookup(position*side*(1.0 - 2.0*next) - offset, 1.0, 0.0, 0.0, -1e20);
}
)""
