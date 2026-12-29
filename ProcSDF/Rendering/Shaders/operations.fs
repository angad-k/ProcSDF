R""(
// OPERATIONS
// They make one distance out of the distances to what is wired into their inputs.

// How much closer a surface gets where two of them melt together. 0 where they are more than blend apart.
float get_melting(in float difference, in float blend)
{
    float h = max(blend - abs(difference), 0.0)/max(blend, 1e-6);
    return h*h*blend*0.25;
}

float Union(in float dist1, in float dist2, in float blend)
{
    return min(dist1, dist2) - get_melting(dist1 - dist2, blend);
}

float Subtraction(in float dist1, in float dist2, in float blend)
{
    return max(dist1, -dist2) + get_melting(dist1 + dist2, blend);
}

float Intersection(in float dist1, in float dist2, in float blend)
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
