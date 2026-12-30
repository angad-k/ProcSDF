R""(
// LIGHT
// What the sky, the sun and the ground send out, and what surfaces do with it.

// How bright the sun and lights are next to the sky when all of them have a strength of 1.
const float SUN_POWER = 1.7;
const float LIGHT_POWER = 5.0;

// In linear numbers.
vec3 sky_top = vec3(0.0);
vec3 sky_bottom = vec3(0.0);
vec3 ground_color = vec3(0.0);
vec3 sun_light = vec3(0.0);
vec3 sun_direction = vec3(0.0, 1.0, 0.0);
// How far its edge is from its middle, as an angle.
float sun_size = 0.0;

void set_up_light()
{
    sky_top = u_sky_strength*to_linear(u_sky_top);
    sky_bottom = u_sky_strength*to_linear(u_sky_bottom);
    ground_color = to_linear(u_ground_color);
    sun_direction = vec3(u_sun_height.x*u_sun_direction.y, u_sun_height.y, u_sun_height.x*u_sun_direction.x);
    sun_size = max(radians(u_sun_size), 0.003);
    sun_light = SUN_POWER*u_sun_strength*to_linear(u_sun_color);
    if(u_ground_show > 0.5)
    {
        // It sets behind the ground.
        sun_light *= smoothstep(-0.04, 0.04, sun_direction.y);
    }
}

// What a ray sees that doesn't meet anything. The sun is as wide as sun_width, or missing when that is 0.
vec3 get_sky(in vec3 direction, in float sun_width)
{
    vec3 light = mix(sky_bottom, sky_top, 0.5*direction.y + 0.5);
    float cosine = dot(direction, sun_direction);
    float glow = max(cosine, 0.0);
    light += sun_light*(0.1*pow(glow, 10.0) + 0.25*pow(glow, 150.0));
    if(sun_width > 0.0)
    {
        // It sends out the same light in total whatever its width, but there is a limit to how bright it gets.
        float area = sun_width*sun_width;
        light += sun_light*exp(2.0*(cosine - 1.0)/area)/max(area, 0.02);
    }
    return light;
}

// What a matte white surface gets from the sky and the ground when nothing is in front of it.
vec3 get_sky_light(in vec3 normal)
{
    vec3 middle = 0.5*(sky_top + sky_bottom);
    vec3 slope = 0.5*(sky_top - sky_bottom);
    if(u_ground_show < 0.5)
    {
        return middle + slope*(0.667*normal.y);
    }
    // The ground is the lower half. Next to the side that faces the sun it is in the sun too.
    float above = 0.5 + 0.5*normal.y;
    float sunny = max(sun_direction.y, 0.0)*(0.5 + 0.5*dot(normal, sun_direction));
    vec3 ground = ground_color*(middle + slope*0.667 + sun_light*sunny);
    return mix(ground, middle + slope*(0.42 + 0.25*normal.y), above);
}

// What a ray sees when there is nothing but sky and ground.
vec3 get_backdrop(in vec3 direction, in float sun_width)
{
    if(u_ground_show < 0.5 || direction.y >= 0.0)
    {
        return get_sky(direction, sun_width);
    }
    vec3 ground = ground_color*(0.5*(sky_top + sky_bottom) + 0.333*(sky_top - sky_bottom) + sun_light*max(sun_direction.y, 0.0));
    return mix(ground, get_sky(direction, 0.0), exp(30.0*direction.y));
}

// How far a ray can go before it meets the ground, or else leaves the scene.
float get_end(in vec3 origin, in vec3 direction)
{
    if(u_ground_show > 0.5 && direction.y < 0.0 && origin.y > u_ground_height)
    {
        return min((u_ground_height - origin.y)/direction.y, u_quality_distance);
    }
    return u_quality_distance;
}

// What is left of white light after some way through glass. After two units it has the color that someone picked.
// Thick glass gets darker more slowly than in nature, or the big things that people build would be black.
vec3 get_tint(in int object_index, in float way)
{
    return pow(clamp(to_linear(get_color(object_index)), 0.002, 1.0), vec3(0.5*way/(1.0 + 0.15*way)));
}

// How much of the light a surface of glass reflects. The rest goes through it.
float get_glass_reflection(in float cosine, in float ratio)
{
    float inner = 1.0 - ratio*ratio*(1.0 - cosine*cosine);
    if(inner <= 0.0)
    {
        return 1.0;
    }
    inner = sqrt(inner);
    vec2 waves = vec2(ratio*cosine - inner, cosine - ratio*inner)/vec2(ratio*cosine + inner, cosine + ratio*inner);
    return 0.5*dot(waves, waves);
}

// The same for everything else, between what it reflects when seen from the front and along the surface.
vec3 get_reflection(in float cosine, in vec3 from_front, in float along)
{
    return from_front + (along - from_front)*pow(1.0 - clamp(cosine, 0.0, 1.0), 5.0);
}

// A rough surface is made of tiny mirrors. This is the normal of one that can be seen from where the viewer is (GGX,
// chosen as described by Jonathan Dupuy and Anis Benyoub).
vec3 get_facet(in vec3 normal, in vec3 to_viewer, in float spread, in vec2 chance)
{
    vec3 viewer = turn_to(to_viewer, normal);
    viewer = normalize(vec3(spread*viewer.xy, viewer.z));
    float angle = 2.0*PI*chance.x;
    float z = (1.0 - chance.y)*(1.0 + viewer.z) - viewer.z;
    vec3 facet = vec3(sqrt(max(1.0 - z*z, 0.0))*vec2(cos(angle), sin(angle)), z) + viewer;
    return turn_to(normalize(vec3(spread*facet.xy, max(facet.z, 1e-4))), normal);
}

// How bright the reflection of the sun is on such a surface.
float get_highlight(in vec3 normal, in vec3 to_viewer, in float spread)
{
    // The sun isn't a point, which makes its reflection wider too.
    spread = min(sqrt(spread*spread + 0.25*sun_size*sun_size) + 0.01, 1.0);
    float to_sun = max(dot(normal, sun_direction), 0.0);
    float to_eye = max(dot(normal, to_viewer), 0.0);
    float to_middle = max(dot(normal, normalize(sun_direction + to_viewer)), 0.0);
    float lobe = spread/(to_middle*to_middle*(spread*spread - 1.0) + 1.0);
    return 0.5*to_sun*lobe*lobe/max(mix(2.0*to_sun*to_eye, to_sun + to_eye, spread), 1e-4);
}

float get_strongest(in vec3 color)
{
    return max(color.r, max(color.g, color.b));
}
)""
