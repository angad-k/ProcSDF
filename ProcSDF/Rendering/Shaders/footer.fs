R""(
// DRAWING
// Follows light backwards: from the camera to a surface, from there to the sun, and on to the next surface.
//
// Compilers copy the whole scene to every place that asks for a distance, which takes them seconds in a big scene. So
// everything happens in one loop that asks once per turn, and the mode says what the answer is for.
const int MARCHING = 0; // follows a ray to the next surface
const int PROBING = 1; // looks around from a point on that surface
const int SHADOWING = 2; // finds out what is between that point and the sun

const int NORMAL_PROBES = 4;
const int OCCLUSION_PROBES = 5;
// So that nothing can keep a graphics card busy for too long.
const int MAXIMUM_TURNS = 3000;

vec3 get_light(in vec3 origin, in vec3 direction)
{
    float pixel_size = 2.0/(min(u_viewport_size.x, u_viewport_size.y)*u_camera_focal);
    // Custom materials get rays with the length that they came with.
    float ray_length = length(direction);
    direction /= ray_length;

    vec3 light = vec3(0.0);
    // How much of the light from further on makes it to the camera.
    vec3 weight = vec3(1.0);
    // How wide the sun looks to this ray. 0 when its light was already added at the last surface.
    float sun_width = sun_size;
    // How much the surfaces so far have scattered the light. The next one then scatters it at least as much, or a few
    // rays would find the sun by chance and leave dots that are far too bright.
    float blur = 0.0;

    int mode = MARCHING;
    int steps = 0;
    int bounces = 0;
    int probe = 0;
    float travelled = 0.0;
    float travelled_before = 0.0;
    float end = get_end(origin, direction);
    // The object with a custom material that the ray is in, or 0.
    int inside = 0;

    int object = 0;
    material_info made_of = material_info(MATTE, vec3(0.0), 0.0, 1.0, 0.0);
    vec3 point = origin;
    vec3 normal = vec3(0.0);
    float openness = 1.0;

    vec3 sunlight = vec3(0.0);
    float visibility = 1.0;
    int last_medium = 0;
    float last_glass_distance = 0.0;
    float stride = 0.0;
    float glass_way = 0.0;

    bool has_next = false;
    vec3 next_origin = origin;
    vec3 next_direction = direction;
    int next_inside = 0;

    // It starts at a number that is only known later, so that compilers don't write out all the turns.
    for(int turn = min(u_sample, 0); turn < MAXIMUM_TURNS; turn++)
    {
        // Nothing has to be more precise than a pixel, or than the numbers are this far from the middle of the world.
        float close = max(0.25*pixel_size*(travelled_before + (mode == MARCHING ? travelled : 0.0)), 2e-6*(1.0 + length(origin)));
        vec3 position = origin + travelled*direction;
        float height = 0.0;
        // Four corners of a cube that make a tetrahedron.
        vec3 corner = vec3(probe == 0 || probe == 3 ? 1.0 : -1.0, probe == 1 || probe == 3 ? 1.0 : -1.0, probe == 2 || probe == 3 ? 1.0 : -1.0);
        if(mode == PROBING)
        {
            float part = float(probe - NORMAL_PROBES + 1)/float(OCCLUSION_PROBES);
            height = 0.2*travelled_before*part*part;
            position = point + (probe < NORMAL_PROBES ? close*corner : height*normal);
        }

        surroundings_info around = get_surroundings(position, inside);
        bool is_at_glass = HAS_GLASS && around.glass_distance < around.solid_distance;
        bool is_known = false;
        bool goes_on = false;

        if(mode == MARCHING)
        {
            float dist = is_at_glass ? around.glass_distance : around.solid_distance;
            steps++;
            bool is_last_step = steps >= int(u_quality_steps);
            // A ray that just started is still close to the surface that it comes from, which doesn't count.
            bool has_arrived = dist < min(close, 0.25*travelled) || (is_last_step && dist < 8.0*close);
            if(!has_arrived && !is_last_step && travelled + dist < end)
            {
                travelled += dist;
            }
            else
            {
                if(!has_arrived && is_last_step && u_debug_steps > 0.5)
                {
                    return vec3(0.0, 0.0, 1.0);
                }
                object = !has_arrived ? 0 : is_at_glass ? around.glass_index : around.solid_index;
                travelled = has_arrived ? travelled + dist : end;
                if(HAS_GLASS && around.medium != 0)
                {
                    weight *= get_tint(around.medium, travelled);
                }
                if(!has_arrived && end >= u_quality_distance)
                {
                    if(u_debug_distance > 0.5)
                    {
                        return vec3(0.0, 1.0, 0.0);
                    }
                    light += weight*get_sky(direction, sun_width);
                    break;
                }

                point = origin + travelled*direction;
                travelled_before += travelled;
                made_of = get_material(object);
                if(made_of.kind == LIGHT)
                {
                    light += weight*LIGHT_POWER*made_of.energy*to_linear(made_of.color);
                    break;
                }
                mode = PROBING;
                probe = 0;
                normal = vec3(0.0);
                openness = 1.0;
                if(made_of.kind == GROUND)
                {
                    // It disappears in the haze at the horizon.
                    float haze = exp(30.0*direction.y);
                    light += weight*haze*get_sky(direction, 0.0);
                    weight *= 1.0 - haze;
                    normal = vec3(0.0, 1.0, 0.0);
                    probe = NORMAL_PROBES;
                    is_known = !u_is_preview;
                }
            }
        }
        else if(mode == PROBING)
        {
            if(probe < NORMAL_PROBES)
            {
                normal += corner*(is_at_glass
                    ? around.glass_distance*(around.medium == around.glass_index ? -1.0 : 1.0)
                    : around.solid_distance*(inside != 0 ? -1.0 : 1.0));
                if(probe == NORMAL_PROBES - 1)
                {
                    normal = normalize(normal);
                    is_known = !u_is_preview || made_of.kind == METAL || made_of.kind == GLASS;
                }
            }
            else
            {
                float dist = min(around.solid_distance, around.glass_distance);
                if(u_ground_show > 0.5)
                {
                    dist = min(dist, position.y - u_ground_height);
                }
                openness *= 1.0 - 0.35*clamp(1.0 - dist/height, 0.0, 1.0);
                is_known = probe == NORMAL_PROBES + OCCLUSION_PROBES - 1;
            }
            probe++;
        }
        else
        {
            if(u_is_preview)
            {
                // How much of the sun can be seen past what is in the way, from 1 for all of it to -1 for nothing
                // (after Sebastian Aaltonen and Inigo Quilez).
                visibility = min(visibility, around.solid_distance/max(sun_size*travelled, 1e-9));
            }
            else if(around.solid_distance < min(close, 0.25*travelled))
            {
                visibility = -1.0;
            }
            float last_stride = stride;
            stride = u_is_preview ? max(abs(around.solid_distance), 0.3*sun_size*travelled) : around.solid_distance;
            if(HAS_GLASS)
            {
                // Glass lets sunlight through and gives it its color. Real glass also bends it towards the middle of
                // its shadow, so less of it arrives from where it goes in at an angle.
                stride = min(stride, max(around.glass_distance, 2.0*close));
                if(around.medium != 0)
                {
                    if(last_medium == 0 && travelled > 0.0)
                    {
                        float straight = clamp((last_glass_distance + around.glass_distance)/last_stride, 0.0, 1.0);
                        sunlight *= mix(0.3, 1.3, straight*straight);
                    }
                    glass_way += stride;
                }
                else if(last_medium != 0)
                {
                    sunlight *= get_tint(last_medium, glass_way);
                    glass_way = 0.0;
                }
                last_medium = around.medium;
                last_glass_distance = around.glass_distance;
            }
            travelled += stride;
            steps++;
            if(visibility <= -1.0 || travelled > end || steps >= int(u_quality_steps))
            {
                visibility = max(visibility, -1.0);
                light += sunlight*0.25*(1.0 + visibility)*(1.0 + visibility)*(2.0 - visibility);
                goes_on = true;
            }
        }

        if(is_known)
        {
            // Everything about this point is known, so now it is clear what light does here.
            bool is_front = dot(normal, direction) < 0.0;
            vec3 facing = is_front ? normal : -normal;
            vec3 color = to_linear(made_of.color);
            bool is_glass = HAS_GLASS && made_of.kind == GLASS;
            float ratio = is_front ? 1.0/made_of.ior : made_of.ior;
            float spread = made_of.roughness*made_of.roughness;
            // What gets scattered, and what is reflected when seen from the front and along the surface.
            vec3 scattered = made_of.kind == METAL || is_glass ? vec3(0.0) : color;
            vec3 from_front = made_of.kind == METAL ? color : made_of.kind == SHINY ? vec3(0.04) : vec3(0.0);
            float along = made_of.kind == MATTE ? 0.0 : 1.0;
            bool has_own_ray = false;
            if(made_of.kind == GROUND)
            {
                from_front = vec3(made_of.roughness*made_of.roughness);
                along = sqrt(made_of.roughness);
                spread = 0.1*(1.0 - made_of.roughness);
            }
            if(HAS_CUSTOM && made_of.kind == CUSTOM)
            {
                random_val = get_random_pair();
                last_in_hemisphere = vec3(0.0);
                scatter_info info = get_custom_scatter(object, point, normal, direction*ray_length, is_front);
                scattered = info.is_scattered ? to_linear(info.attenuation) : vec3(0.0);
                along = 0.0;
                // The code can give the ray as a direction, or as a point that it goes to.
                float difference = min(distance(info.scattered_ray, last_in_hemisphere), distance(info.scattered_ray, point + last_in_hemisphere));
                has_own_ray = info.is_scattered && (last_in_hemisphere == vec3(0.0) || difference > 0.001*(1.0 + length(point)));
                next_direction = info.scattered_ray;
            }

            bool goes_through = false;
            bool is_out = false;
            if(has_own_ray)
            {
                weight *= scattered;
                ray_length = length(next_direction);
                next_direction /= max(ray_length, 1e-9);
                goes_through = dot(next_direction, facing) < 0.0;
                sunlight = vec3(0.0);
            }
            else
            {
                // The sun first, because the weight changes for the next ray.
                sunlight = vec3(0.0);
                float to_sun = dot(facing, sun_direction);
                if(to_sun > 0.0 && (is_front || !is_glass))
                {
                    float cosine = dot(normalize(sun_direction - direction), sun_direction);
                    vec3 reflected = is_glass ? vec3(get_glass_reflection(cosine, ratio)) : get_reflection(cosine, from_front, along);
                    sunlight = weight*sun_light*(scattered*(1.0 - reflected)*to_sun + reflected*get_highlight(facing, -direction, max(spread, blur)));
                }

                vec3 facet = u_is_preview || spread < 0.0005 ? facing : get_facet(facing, -direction, spread, get_random_pair());
                float cosine = clamp(-dot(facet, direction), 0.0, 1.0);
                vec3 reflected = is_glass ? vec3(get_glass_reflection(cosine, ratio)) : get_reflection(cosine, from_front, along);
                if(u_is_preview)
                {
                    light += weight*scattered*(1.0 - reflected)*get_sky_light(facing)*openness/(1.0 - scattered*(1.0 - openness));
                    vec3 mirrored = reflect(direction, facing);
                    goes_through = is_glass && reflected.x < 1.0;
                    if(goes_through)
                    {
                        // There is only one ray, and most of the light goes through.
                        light += weight*reflected*(is_front ? get_backdrop(mirrored, 0.0) : get_sky_light(facing));
                        weight *= 1.0 - reflected;
                    }
                    else
                    {
                        weight *= reflected;
                    }
                    next_direction = goes_through ? refract(direction, facing, ratio) : mirrored;
                    // One ray can't show a blurred reflection, so that fades into what a blurred one looks like.
                    float blurred = is_glass && (is_front || !goes_through) ? 0.0 : smoothstep(0.02, 0.4, spread);
                    light += weight*blurred*openness*get_backdrop(next_direction, goes_through && sun_width > 0.0 ? max(sun_width, spread) : 0.0);
                    weight *= 1.0 - blurred;
                    sun_width = is_glass && (goes_through || !is_front) ? sun_width : 0.0;
                }
                else
                {
                    vec2 chance = get_random_pair();
                    float strongest = get_strongest(reflected);
                    float share = is_glass ? reflected.x : strongest/max(strongest + get_strongest(scattered*(1.0 - reflected)), 1e-6);
                    if(chance.x < share)
                    {
                        next_direction = reflect(direction, facet);
                        weight *= reflected/share;
                        blur = max(blur, spread);
                        sun_width = is_glass && !is_front ? sun_width : 0.0;
                    }
                    else if(is_glass)
                    {
                        next_direction = refract(direction, facet, ratio);
                        goes_through = true;
                        blur = max(blur, spread);
                        sun_width = sun_width > 0.0 ? max(sun_width, spread) : 0.0;
                    }
                    else
                    {
                        next_direction = random_in_hemisphere(facing, point);
                        weight *= scattered*(1.0 - reflected)/(1.0 - share);
                        blur = 0.6;
                        sun_width = 0.0;
                    }
                    // Light that a rough surface sends into itself bounces off it once more.
                    float side = dot(next_direction, facing);
                    if((side < 0.0) != goes_through)
                    {
                        next_direction -= 2.0*side*facing;
                    }
                    if(bounces > 3)
                    {
                        // Rays that hardly matter anymore stop at random, and the others count for them.
                        float survival = min(2.0*get_strongest(weight), 1.0);
                        is_out = chance.y >= survival;
                        weight /= max(survival, 1e-6);
                    }
                }
                ray_length = 1.0;
            }

            bounces++;
            if(!is_out && bounces > int(u_quality_bounces))
            {
                if(u_debug_bounces > 0.5)
                {
                    return vec3(1.0, 0.0, 0.0);
                }
                // Something like what it would have found, because darkness would stand out.
                light += weight*0.5*get_sky_light(facing);
                is_out = true;
            }
            has_next = !is_out && get_strongest(weight) > (u_is_preview ? 0.01 : 0.0001);
            float offset = 2.0*close;
            next_origin = point + (goes_through ? -offset : offset)*facing;
            next_inside = made_of.kind == CUSTOM && goes_through == is_front ? object : 0;

            goes_on = true;
            if(get_strongest(sunlight) > 0.002)
            {
                goes_on = false;
                mode = SHADOWING;
                inside = 0;
                origin = point + offset*facing;
                vec2 chance = get_random_pair();
                float angle = 2.0*PI*chance.y;
                direction = u_is_preview ? sun_direction : normalize(turn_to(vec3(sun_size*sqrt(chance.x)*vec2(cos(angle), sin(angle)), 1.0), sun_direction));
                end = u_quality_distance;
                travelled = 0.0;
                steps = 0;
                visibility = 1.0;
                last_medium = 0;
                glass_way = 0.0;
            }
        }

        if(goes_on)
        {
            if(!has_next)
            {
                break;
            }
            mode = MARCHING;
            origin = next_origin;
            direction = next_direction;
            inside = next_inside;
            end = get_end(origin, direction);
            travelled = 0.0;
            steps = 0;
        }
    }
    return light;
}

void main()
{
    set_up_light();
    vec2 pixel = floor(gl_FragCoord.xy) + get_random_pair();
    vec3 light = get_light(u_camera_origin, get_camera_ray(pixel));

    // One sample that isn't a number would spoil the average for good.
    if(any(isnan(light)) || any(isinf(light)))
    {
        light = vec3(0.0);
    }
    FragColor = vec4(u_is_developed ? develop(u_camera_exposure*light) : light, 1.0);
}
)""
