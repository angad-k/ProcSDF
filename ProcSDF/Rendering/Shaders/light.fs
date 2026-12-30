R""(
// LIGHT
// What the sky, the sun and the ground send out, and what surfaces do with it.

// How bright the sun and objects that shine are next to the sky when all of them have a strength of 1.
const float SUN_POWER = 1.7;
const float LIGHT_POWER = 5.0;
// How fast the ground gets clear below the horizon.
const float HAZE = 20.0;

// In linear numbers.
vec3 sky_top = vec3(0.0);
vec3 sky_bottom = vec3(0.0);
vec3 ground_color = vec3(0.0);
vec3 sun_light = vec3(0.0);
vec3 sun_direction = vec3(0.0, 1.0, 0.0);
// How far its edge is from its middle, as an angle.
float sun_size = 0.0;
// The average from all sides.
vec3 all_light = vec3(0.0);

// What a matte white surface gets from the sky and the ground when nothing is in front of it.
vec3 get_sky_light(in vec3 normal)
{
    // How much of the top color such a surface sees, fitted to get_far_light.
    float top = 0.284 + normal.y*(0.409 + 0.119*normal.y);
    float above = mix(1.0, 0.5 + 0.5*normal.y, u_ground_show);
    // The ground is brighter next to the side that faces the sun.
    float sunny = max(sun_direction.y, 0.0)*(0.5 + 0.5*dot(normal, sun_direction));
    vec3 ground = ground_color*(mix(sky_bottom, sky_top, 0.812) + sun_light*sunny);
    return top*sky_top + (above - top)*sky_bottom + (1.0 - above)*ground;
}

void set_up_light()
{
    sky_top = u_sky_strength*to_linear(u_sky_top);
    sky_bottom = u_sky_strength*to_linear(u_sky_bottom);
    ground_color = to_linear(u_ground_color);
    sun_direction = vec3(u_sun_height.x*u_sun_direction.y, u_sun_height.y, u_sun_height.x*u_sun_direction.x);
    sun_size = max(radians(u_sun_size), 0.003);
    // It sets behind the ground.
    sun_light = SUN_POWER*u_sun_strength*to_linear(u_sun_color)*mix(1.0, smoothstep(-0.04, 0.04, sun_direction.y), u_ground_show);
    all_light = get_sky_light(vec3(0.0));
}

// What a ray sees that doesn't meet anything. The sun is as wide as sun_width, or missing when that is 0. has_ground is 1
// if the ground can be seen below the horizon.
vec3 get_far_light(in vec3 direction, in float sun_width, in float has_ground)
{
    vec3 sky = mix(sky_bottom, sky_top, smoothstep(-0.2, 0.9, direction.y));
    // It sends out the same light in total whatever its width, but there is a limit to how bright it gets.
    float cosine = dot(direction, sun_direction);
    float area = max(sun_width*sun_width, 1e-6);
    float disc = step(1e-6, sun_width)*exp(2.0*(cosine - 1.0)/area)/max(area, 0.02);
    float glow = max(cosine, 0.0);
    glow *= glow*glow*glow;
    glow = 0.1*glow*glow*glow + 0.25*pow(glow, 40.0);
    vec3 ground = ground_color*(mix(sky_bottom, sky_top, 0.812) + sun_light*max(sun_direction.y, 0.0));
    float clear = has_ground*u_ground_show*(1.0 - exp(HAZE*min(direction.y, 0.0)));
    return mix(sky + sun_light*(glow + disc), ground, clear);
}

// What an object sends out that shines.
vec3 get_shine(in material_info made_of)
{
    return LIGHT_POWER*made_of.energy*to_linear(made_of.color);
}

// How far a ray can go before it meets the ground, or else leaves the scene.
float get_end(in vec3 origin, in vec3 direction)
{
    bool is_above = u_ground_show > 0.5 && direction.y < 0.0 && origin.y > u_ground_height;
    return min(u_quality_distance, mix(3e+38, (u_ground_height - origin.y)/direction.y, is_above));
}

// What is left of white light after some way through glass. After two units it has the color that someone picked.
// Thick glass gets darker more slowly than in nature, or the big things that people build would be black.
vec3 get_tint(in int object_index, in float way)
{
    return pow(clamp(to_linear(get_color(object_index)), 0.002, 1.0), vec3(0.5*way/(1.0 + 0.15*way)));
}

// How much light a surface reflects when it arrives at an angle with this cosine. from_front is how much it is straight
// from the front, and along how much it is along the surface. ratio is how much glass bends light, or 0 for other things.
vec3 get_reflection(in float cosine, in vec3 from_front, in float along, in float ratio)
{
    cosine = clamp(cosine, 1e-4, 1.0);
    float slant = 1.0 - cosine;
    float slant2 = slant*slant;
    vec3 reflected = from_front + (along - from_front)*(slant2*slant2*slant);
    if(HAS_GLASS)
    {
        // Where light can't get out of glass at all, inner is 0 and this gives 1.
        float inner = sqrt(max(1.0 - ratio*ratio*(1.0 - cosine*cosine), 0.0));
        vec2 waves = vec2(ratio*cosine - inner, cosine - ratio*inner)/vec2(ratio*cosine + inner, cosine + ratio*inner);
        reflected = mix(reflected, vec3(0.5*dot(waves, waves)), bvec3(ratio > 0.0));
    }
    return reflected;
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

// How bright the reflection of something that shines is on such a surface.
float get_highlight(in vec3 normal, in vec3 to_viewer, in float spread, in vec3 to_lamp, in float lamp_size)
{
    // The lamp isn't a point, which makes its reflection wider too.
    spread = min(sqrt(spread*spread + 0.25*lamp_size*lamp_size) + 0.01, 1.0);
    float cosine = max(dot(normal, to_lamp), 0.0);
    float to_eye = max(dot(normal, to_viewer), 0.0);
    float to_middle = max(dot(normal, normalize(to_lamp + to_viewer)), 0.0);
    float lobe = spread/(to_middle*to_middle*(spread*spread - 1.0) + 1.0);
    return 0.5*cosine*lobe*lobe/max(mix(2.0*cosine*to_eye, cosine + to_eye, spread), 1e-4);
}

float get_strongest(in vec3 color)
{
    return max(color.r, max(color.g, color.b));
}
)""
