R""(
// OPERATIONS
// They make one distance out of the distances to what is wired into their inputs.

// How much closer a surface gets where two of them melt together. 0 where they are more than blend apart. The second
// number of blend is 0.25 divided by the first one.
float get_melting(in float difference, in vec2 blend)
{
    float overlap = max(blend.x - abs(difference), 0.0);
    return overlap*overlap*blend.y;
}

float Union(in float dist1, in float dist2, in vec2 blend)
{
    return min(dist1, dist2) - get_melting(dist1 - dist2, blend);
}

float Subtraction(in float dist1, in float dist2, in vec2 blend)
{
    return max(dist1, -dist2) + get_melting(dist1 + dist2, blend);
}

float Intersection(in float dist1, in float dist2, in vec2 blend)
{
    return max(dist1, dist2) + get_melting(dist1 - dist2, blend);
}

float Round(in float dist, in float radius)
{
    return dist - radius;
}

float Onion(in float dist, in float thickness)
{
    return abs(dist) - 0.5*thickness;
}
)""
