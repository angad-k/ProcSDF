R""(
// PREAMBLE

uniform vec3 u_camera_origin;
uniform mat3 u_camera_rotation;
uniform vec2 u_viewport_size;

// How many samples this pixel already has. Every pass adds one, and the average is what you see.
uniform int u_sample;
// Draws a picture without noise instead, for while something moves. Nothing is random then.
#ifdef ONLY_PREVIEW
const bool u_is_preview = true;
#else
uniform bool u_is_preview;
#endif
// Whether to write colors for the screen instead of light.
uniform bool u_is_developed;
// While z is 1, this place in the picture is the only one that counts, and the color says which object is there.
uniform vec3 u_picked_pixel;

out vec4 FragColor;

// Where a ray starts that goes through this place in the picture, in pixels from the bottom left corner, is
// u_camera_origin. This is where it goes, with a length that isn't 1.
vec3 get_camera_ray(in vec2 pixel)
{
    // The shorter side always shows the same, so that nothing gets cut off on a phone.
    return u_camera_rotation*vec3((2.0*pixel - u_viewport_size)/min(u_viewport_size.x, u_viewport_size.y), -u_camera_focal);
}

// END OF PREAMBLE

// RANDOMIZATION CODE

// Turns a number into another one that has nothing to do with it (PCG by Melissa O'Neill).
uint hash( uint x ) {
    x = x*747796405u + 2891336453u;
    x = ((x >> ((x >> 28u) + 4u)) ^ x)*277803737u;
    return (x >> 22u) ^ x;
}

uint hash( uvec2 v ) { return hash( v.x + hash(v.y)            ); }
uint hash( uvec3 v ) { return hash( v.x + hash(v.yz)           ); }
uint hash( uvec4 v ) { return hash( v.x + hash(v.yzw)          ); }

// From 0 up to 1, but never 1 itself.
float to_fraction( uint x ) { return float(x >> 8u)/16777216.0; }

// Where a ray goes that is looking for the next surface. 0 when that is not what a distance is for.
vec3 ray_direction = vec3(0.0);

// The same number always gives the same answer.
float random( float x ) { return to_fraction(hash(floatBitsToUint(x))); }
float random( vec2  v ) { return to_fraction(hash(floatBitsToUint(v))); }
float random( vec3  v ) { return to_fraction(hash(floatBitsToUint(v))); }
float random( vec4  v ) { return to_fraction(hash(floatBitsToUint(v))); }

// Pairs of random numbers for this sample. All samples together spread them evenly, so the picture gets smooth much
// sooner than by pure chance.
uniform vec2 u_random_pairs[64];
int random_pairs_used = 0;

vec2 get_random_pair()
{
    // Every pixel shifts them by a different amount (PCG by Mark Jarzynski and Marc Olano).
    uvec2 x = uvec2(gl_FragCoord.xy) + uint(random_pairs_used)*uvec2(36969u, 18000u);
    x = x*1664525u + 1013904223u;
    x.x += x.y*1664525u;
    x.y += x.x*1664525u;
    x ^= x >> 16u;
    x.x += x.y*1664525u;
    x.y += x.x*1664525u;
    x ^= x >> 16u;
    vec2 pair = u_random_pairs[random_pairs_used & 63];
    random_pairs_used++;
    return mix(fract(pair + vec2(to_fraction(x.x), to_fraction(x.y))), vec2(0.5), bvec2(u_is_preview));
}
// Another one for every surface that light bounces off.
vec2 random_val = vec2(0.5);

// END OF RANDOMIZATION CODE

// UTILS

const float PI = 3.14159265;

// Turns a direction so that what was z goes along an axis. Doing it again brings it back.
vec3 turn_to(in vec3 direction, in vec3 axis)
{
    vec3 middle = axis + vec3(0.0, 0.0, 1.000001);
    return middle*(dot(middle, direction)/middle.z) - direction;
}

vec2 random2(in vec2 uv)
{
    uint x = hash(floatBitsToUint(uv));
    return vec2(to_fraction(x), to_fraction(hash(x)));
}

vec3 random3(in vec2 uv)
{
    uint x = hash(floatBitsToUint(uv));
    uint y = hash(x);
    return vec3(to_fraction(x), to_fraction(y), to_fraction(hash(y)));
}

vec3 random_in_unit_sphere(in vec2 uv)
{
    if(u_is_preview && uv == random_val)
    {
        // The middle of all that it could be.
        return vec3(0.0);
    }
    vec3 chance = random3(uv);
    float z = 2.0*chance.x - 1.0;
    float angle = 2.0*PI*chance.y;
    return pow(chance.z, 1.0/3.0)*vec3(sqrt(1.0 - z*z)*vec2(cos(angle), sin(angle)), z);
}

// Remembers what the function below said last. A material that uses it is like chalk, so it gets sunlight.
vec3 last_in_hemisphere = vec3(0.0);

// Where a surface like chalk sends light: anywhere, but rather straight up than along the surface.
vec3 random_in_hemisphere(in vec3 normal, in vec3 intersection) {
    vec2 chance = get_random_pair();
    float angle = 2.0*PI*chance.y;
    float radius = sqrt(chance.x);
    last_in_hemisphere = u_is_preview ? normal : turn_to(vec3(radius*vec2(cos(angle), sin(angle)), sqrt(1.0 - chance.x)), normal);
    return last_in_hemisphere;
}

// GLSL ES doesn't allow a function to have the name of a built-in one, so these start with sdf_.
vec3 sdf_reflect(in vec3 v, in vec3 normal) {
    return v - 2.0*dot(v,normal)*normal;
}

vec3 sdf_refract(in vec3 v, in vec3 n, in float etai_over_etat) {
    float cos_theta = min(dot(-v, n), 1.0);
    vec3 r_out_perp =  etai_over_etat * (v + cos_theta*n);
    float r_out_perp_length = length(r_out_perp);
    vec3 r_out_parallel = -sqrt(abs(1.0 - r_out_perp_length*r_out_perp_length)) * n;
    return r_out_perp + r_out_parallel;
}

float reflectance(float cosine, float ref_idx)
{
    // Use Schlick's approximation for reflectance.
    float r0 = (1.0-ref_idx) / (1.0+ref_idx);
    r0 = r0*r0;
    return r0 + (1.0-r0)*pow((1.0 - cosine),5.0);
}

// END OF UTILS

// STRUCTS

struct closest_object_info
{
    // Negative inside of the object.
    float closest_distance;
    int object_index;
};

// What a custom material does with light that comes in.
struct scatter_info
{
    vec3 scattered_ray;
    bool is_scattered;
    vec3 attenuation;
};

struct material_info
{
    int kind;
    vec3 color;
    float roughness;
    // How much glass bends light.
    float ior;
    // How bright a light is.
    float energy;
};

// For a wall with windows.
struct windows_info
{
    // Where this is on the wall before that got moved or twisted, and where a place a bit further out is.
    vec3 position;
    vec3 outside;
    vec3 light;
    // How far they are apart, and how much wall is in between.
    vec3 size;
    // How many have light, how bright that is, and the shift.
    vec3 lit;
    // The seed, and how rough the wall is.
    vec2 other;
};

// All that a ray has to know about a position.
struct surroundings_info
{
    // Rays end at solid objects, so those distances are negative inside.
    float solid_distance;
    int solid_index;
    // Rays go through glass, so this is the distance to the closest surface of it from either side.
    float glass_distance;
    int glass_index;
    // The glass that the position is in, or 0.
    int medium;
};

// An object that shines, with the box that it fits into.
struct lamp_info
{
    vec3 center;
    // Half of the size of the box.
    vec3 reach;
    // How much of the box one sees it fill, from 0 to 1. Below 0 for a ball.
    float fill;
    vec3 color;
    float energy;
};
// END OF STRUCTS
)""
