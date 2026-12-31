R""(
// LIGHT
// What the sky, the sun and the ground send out, and what surfaces do with it.

// How bright the sun and objects that shine are next to the sky when all of them have a strength of 1.
const float SUN_POWER = 1.7;
const float LIGHT_POWER = 5.0;
// How much of the light of a lamp the preview adds for all the ways that it takes around corners.
const float BOUNCED_LIGHT = 0.2;
// The limit for light that gets to the camera over several surfaces, next to white.
const float BRIGHTEST = 4.0;
// How fast the ground gets clear below the horizon.
const float HAZE = 20.0;
// Surfaces that are smoother than this count as mirrors.
const float SMOOTH = 0.0005;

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
vec3 get_shine(in vec3 color, in float energy)
{
    return LIGHT_POWER*energy*to_linear(color);
}

// Turns the material of a wall into the one of a window where there is one, and gives the light that comes out of it.
// Pixel is how wide the pixel is there.
vec3 add_windows(in windows_info windows, in float pixel, inout material_info made_of)
{
    vec3 side = abs(windows.outside - windows.position);
    bool is_across = side.x > side.z;
    vec3 place = windows.position;
    vec2 size = max(windows.size.xy, 1e-3);
    vec2 at = vec2(is_across ? place.z : place.x, place.y)/size;
    vec2 window = floor(at);
    at -= window;
    // Far away many of them are in one pixel, and that gets the average.
    vec2 soft = max(vec2(pixel)/size, 1e-4);
    vec2 inside = clamp((0.5 - abs(at - 0.5) - 0.5*windows.size.z)/soft + 0.5, 0.0, 1.0);
    float is_far = smoothstep(0.4, 1.2, max(soft.x, soft.y));
    float glass = mix(inside.x*inside.y, (1.0 - windows.size.z)*(1.0 - windows.size.z), is_far)*float(side.y < 0.7*(side.x + side.z));

    // Walls that face the same way have other lights when they aren't in the same place.
    float wall = floor(0.73*(is_across ? place.x : place.z) + 0.137);
    uint number = hash(uvec4(uvec3(ivec3(window, wall)), uint(windows.other.x) + 7919u*uint(is_across)));
    vec4 chance;
    for(int i = 0; i < 4; i++)
    {
        chance[i] = to_fraction(number);
        number = hash(number);
    }
    float is_lit = float(fract(chance.x + windows.lit.z*float(chance.w < 0.3)) < windows.lit.x);
    // Lamps are at the ceiling, some have their curtains closed, and here and there someone watches television.
    float bright = (0.25 + 1.1*chance.y*chance.y)*(0.55 + 0.7*at.y)*mix(1.0, 0.45, step(0.72, chance.z)*step(at.x, 0.55));
    vec3 light = mix(to_linear(windows.light), vec3(0.35, 0.6, 1.0), 0.75*step(0.93, fract(17.0*chance.y)));
    light = mix(is_lit*bright*light, 0.55*windows.lit.x*to_linear(windows.light), is_far);

    made_of.color = mix(made_of.color, vec3(0.13, 0.15, 0.18), glass);
    made_of.roughness = mix(windows.other.y, 0.04, glass);
    // The mirror image in a window is faint, but the preview would need as long for it as for all the rest.
    made_of.kind = !u_is_preview && (glass > 0.5 || windows.other.y < 0.5) ? SHINY : MATTE;
    return 0.5*LIGHT_POWER*windows.lit.y*glass*light;
}

// How much of the light gets through the haze on some way.
float get_clearness(in vec3 origin, in vec3 direction, in float way)
{
    float thickness = 0.01*u_fog_amount;
    if(u_fog_height > 0.0)
    {
        float start = max((origin.y - u_ground_height)/u_fog_height, -20.0);
        float climb = clamp(way*direction.y/u_fog_height, -40.0, 40.0);
        thickness *= exp(-start)*(abs(climb) < 1e-3 ? 1.0 : (1.0 - exp(-climb))/climb);
    }
    return exp(-min(thickness*way, 80.0));
}

// The light that the haze sends here from this direction, where it is so thick that nothing gets through.
vec3 get_haze(in vec3 direction)
{
    float glow = max(dot(direction, sun_direction), 0.0);
    glow *= glow;
    return to_linear(u_fog_color) + sun_light*(0.12*glow*glow + 0.25*pow(glow, 16.0));
}

// How far a ray goes until the haze hides whatever comes after that.
float get_end_of_sight(in vec3 origin, in vec3 direction)
{
    // Next to nothing is left of the light after this much haze.
    float most = 6.0;
    float thickness = max(0.01*u_fog_amount, 1e-6);
    if(u_fog_height > 0.0)
    {
        thickness *= exp(-max((origin.y - u_ground_height)/u_fog_height, -20.0));
        float climb = direction.y/u_fog_height;
        // Less than that is left above when a ray goes up.
        float left = 1.0 - most*climb/thickness;
        if(abs(climb) > 1e-5)
        {
            return left > 0.0 ? -log(left)/climb : 3e+38;
        }
    }
    return most/thickness;
}

// Whether the ray that get_end was last asked about ends at the ground.
bool is_ground_next = false;

// How far a ray can go before it meets the ground, or else leaves the scene.
float get_end(in vec3 origin, in vec3 direction)
{
    bool is_above = u_ground_show > 0.5 && direction.y < 0.0 && origin.y > u_ground_height;
    float ground = mix(3e+38, (u_ground_height - origin.y)/direction.y, is_above);
    float end = u_quality_distance;
    if(HAS_FOG)
    {
        end = min(end, get_end_of_sight(origin, direction));
    }
    is_ground_next = ground < end;
    return min(end, ground);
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
float get_highlight(in vec3 normal, in vec3 to_viewer, in float spread, in vec3 to_lamp)
{
    float cosine = max(dot(normal, to_lamp), 0.0);
    float to_eye = max(dot(normal, to_viewer), 0.0);
    float to_middle = max(dot(normal, normalize(to_lamp + to_viewer)), 0.0);
    float lobe = spread/(to_middle*to_middle*(spread*spread - 1.0) + 1.0);
    return 0.5*cosine*lobe*lobe/max(mix(2.0*cosine*to_eye, cosine + to_eye, spread), 1e-4);
}

// How likely it is that get_facet makes a ray go in this direction.
float get_facet_density(in vec3 normal, in vec3 to_viewer, in float spread, in vec3 direction)
{
    float to_eye = max(dot(normal, to_viewer), 0.0);
    float to_middle = max(dot(normal, normalize(direction + to_viewer)), 0.0);
    // For a perfect mirror this could be 0/0.
    spread = max(spread, SMOOTH);
    float square = spread*spread;
    float lobe = spread/(to_middle*to_middle*(square - 1.0) + 1.0);
    return lobe*lobe/(2.0*PI*(to_eye + sqrt(square + (1.0 - square)*to_eye*to_eye)));
}

// How likely a surface sends light on in a direction, when it does so like chalk and like a mirror with these chances.
float get_likelihood(in vec2 chances, in vec3 normal, in vec3 to_viewer, in float spread, in vec3 direction)
{
    return dot(chances, vec2(max(dot(normal, direction), 0.0), get_facet_density(normal, to_viewer, spread, direction)));
}

#if LIGHTS > 0
// LAMPS
// Objects that shine are lamps. Nobody knows their shape here, but the box around them. A place gets light from the sides
// of the box that face it. For all of this the place is given as seen from the middle of the box.

// How much of everything around a place the side of a box covers that is across x. The nearest corner of the box is this
// far away from the place along every axis, and the furthest one that far.
float get_side(in vec3 nearest, in vec3 furthest)
{
    float height = max(nearest.x, 1e-6);
    vec4 a = vec4(nearest.yy, furthest.yy);
    vec4 b = vec4(nearest.z, furthest.z, nearest.z, furthest.z);
    vec4 angles = atan(a*b/(height*sqrt(a*a + b*b + height*height)));
    return max(angles.x - angles.y - angles.z + angles.w, 0.0)*step(0.0, nearest.x);
}

// The same for the sides across x, y and z.
vec3 get_sides(in vec3 place, in vec3 reach)
{
    vec3 nearest = abs(place) - reach;
    vec3 furthest = abs(place) + reach;
    return vec3(get_side(nearest, furthest), get_side(nearest.yzx, furthest.yzx), get_side(nearest.zxy, furthest.zxy));
}

// How far it is to the sides in this direction. The furthest one that faces the place is where a ray goes into the box.
vec3 get_ways(in vec3 place, in vec3 reach, in vec3 direction)
{
    return (abs(place) - reach)/max(-direction*sign(place), vec3(1e-6));
}

// A place on one of the sides. The bigger a side looks, the more likely it is.
vec3 get_place_on_box(in vec3 place, in vec3 reach, in vec3 sides, in float pick, in vec2 chance)
{
    vec2 below = step(vec2(pick*(sides.x + sides.y + sides.z)), vec2(sides.x, sides.x + sides.y));
    vec3 side = vec3(below.x, below.y - below.x, 1.0 - below.y);
    vec3 found = side.x*vec3(0.0, chance) + side.y*vec3(chance.y, 0.0, chance.x) + side.z*vec3(chance, 0.0);
    return mix(2.0*found - 1.0, sign(place), side)*reach;
}

// How likely that function makes a ray go in this direction, times how much all sides together cover.
float get_box_density(in vec3 place, in vec3 reach, in vec3 sides, in vec3 direction)
{
    vec3 ways = get_ways(place, reach, direction);
    float way = max(ways.x, max(ways.y, ways.z));
    vec3 density = sides/max(4.0*reach.yzx*reach.zxy*(abs(place) - reach), vec3(1e-9));
    return dot(vec3(equal(ways, vec3(way))), density)*way*way*way;
}

// Roughly how bright a lamp is, for picking one.
float get_brightness(in lamp_info lamp)
{
    return lamp.energy*dot(lamp.color, lamp.color);
}

// Picks one of the lamps by chance, rather one that gives a lot of light to a position. What is left of the random number
// is as good as a new one. all_lamps is how much light they give together.
int pick_lamp(in vec3 position, inout float pick, out float all_lamps)
{
    int picked = 1;
    all_lamps = 0.0;
    for(int lamp = 1; lamp <= LIGHTS; lamp++)
    {
        lamp_info shining = get_lamp(get_lamp_object(lamp));
        float brightness = get_brightness(shining)*dot(get_sides(position - shining.center, shining.reach), vec3(1.0));
        all_lamps += brightness;
        float left = pick*all_lamps;
        bool is_picked = left < brightness;
        pick = mix((left - brightness)/max(all_lamps - brightness, 1e-9), left/max(brightness, 1e-9), is_picked);
        picked += (lamp - picked)*int(is_picked);
    }
    return picked;
}

// The light of the lamps that haze sends to the camera from the way of a ray. Things in between don't count.
vec3 get_halos(in vec3 origin, in vec3 direction, in float way)
{
    vec3 light = vec3(0.0);
    for(int lamp = 1; lamp <= LIGHTS; lamp++)
    {
        lamp_info shining = get_lamp(get_lamp_object(lamp));
        vec3 to_lamp = shining.center - origin;
        float closest = dot(to_lamp, direction);
        vec3 sides = shining.reach.yzx*shining.reach.zxy;
        float area = sides.x + sides.y + sides.z;
        float beside = sqrt(max(dot(to_lamp, to_lamp) - closest*closest, 0.0) + 0.5*area);
        // Rows that never end would light up everything.
        float seen = step(area, 1e4)*(atan((way - closest)/beside) + atan(closest/beside))/beside;
        light += area*seen*get_clearness(origin, direction, clamp(closest, 0.0, way))*get_shine(shining.color, shining.energy);
    }
    return 0.0015*u_fog_amount*light;
}
#endif

float get_strongest(in vec3 color)
{
    return max(color.r, max(color.g, color.b));
}

// Light that gets here over several surfaces can't be brighter than a few times white. Only some of the rays would find
// it, and leave dots.
vec3 get_limited(in vec3 light, in int bounces)
{
    return light*mix(min(BRIGHTEST/max(u_camera_exposure*get_strongest(light), 1e-6), 1.0), 1.0, bounces < 2);
}
)""
