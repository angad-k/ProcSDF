R""(
// DRAWING
// Follows light backwards: from the camera to a surface, from there to what shines on it, and on to the next surface.
//
// Compilers copy the whole scene to every place that asks for a distance, which takes them seconds in a big scene. So
// everything happens in one loop that asks once per turn, and the mode says what the answer is for. The loop also uses
// mix(no, yes, condition) a lot, because every ? : in it costs the compiler of Direct3D some milliseconds.
const int MARCHING = 0; // follows a ray to the next surface
const int PROBING = 1; // looks around from a point on that surface
const int SHADOWING = 2; // finds out what is between that point and a lamp

// The first probes find out where the surface faces. Those with numbers from here on are for how big a lamp is,
const int SIZE_PROBES = 4;
// and these are for how much is around the point.
const int OPENNESS_PROBES = 7;
const int PROBES_END = 12;

// Everything that shines is a lamp: first the objects, then the sun. The preview only looks at the first few objects.
const int SUN = LIGHTS + 1;
const int PREVIEW_LIGHTS = 4;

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

    // What the ray met, or 0 for the ground and the sky.
    int object = 0;
    vec3 normal = vec3(0.0);
    float openness = 1.0;
    // The object with a custom material that the ray is in, or 0.
    int inside = 0;

    int lamp = SUN;
    vec3 lamp_light = vec3(0.0);
    float lamp_size = sun_size;
    float visibility = 1.0;
    // For lamps that are objects.
    bool is_shaded = false;
    vec3 lamp_slope = vec3(0.0);
    float lamp_distance = 0.0;
    float lamp_growth = 0.0;
    // For glass in front of a lamp.
    int last_medium = 0;
    float last_glass_distance = 0.0;
    float last_stride = 1.0;
    float glass_way = 0.0;

    // The ray after this one.
    bool has_next = false;
    vec3 next_direction = direction;
    int next_inside = 0;

    // These are only here because lamps after the first one need them again.
    vec3 arrival = direction;
    vec3 arrival_weight = weight;
    vec3 facing = vec3(0.0);
    vec3 scattered = vec3(0.0);
    vec3 from_front = vec3(0.0);
    float along = 0.0;
    float spread = 0.0;
    float ratio = 0.0;
    float blurred = 0.0;

    // It starts at a number that is only known later, so that compilers don't write out all the turns.
    for(int turn = min(u_sample, 0); turn < MAXIMUM_TURNS; turn++)
    {
        // Nothing has to be more precise than a pixel, or than the numbers are this far from the middle of the world.
        float close = max(0.25*pixel_size*(travelled_before + mix(travelled, 0.0, mode == SHADOWING)), 2e-6*(1.0 + length(origin)));
        vec3 position = origin + travelled*direction;
        // Four corners of a cube that make a tetrahedron.
        vec3 corner = 2.0*vec3(equal(ivec3(probe), ivec3(0, 1, 2))) - 1.0 + 2.0*float(probe == 3);
        float part = float(probe - OPENNESS_PROBES + 1)/float(PROBES_END - OPENNESS_PROBES);
        float height = 0.2*(travelled_before + travelled)*part*part;
        if(mode == PROBING)
        {
            vec3 way = mix(close*corner, height*normal, bvec3(probe >= OPENNESS_PROBES));
            if(HAS_LIGHT && probe >= SIZE_PROBES && probe < OPENNESS_PROBES)
            {
                float angle = 2.0943951*float(probe);
                way = lamp_distance*turn_to(vec3(cos(angle), sin(angle), 0.0), -normalize(lamp_slope));
            }
            position += way;
        }

        surroundings_info around = get_surroundings(position, inside, lamp);
        bool is_at_glass = HAS_GLASS && around.glass_distance < around.solid_distance;
        float dist = min(around.solid_distance, around.glass_distance);
        // Whether everything about a point is known, and whether nothing is left to do there.
        bool is_ready = false;
        bool is_done = false;
        int tinted_by = 0;
        float tinted_way = 0.0;

        if(mode == MARCHING)
        {
            steps++;
            bool is_last_step = steps >= int(u_quality_steps);
            // A ray that just started is still close to the surface that it comes from, which doesn't count.
            bool is_close = dist < min(close, 0.25*travelled) || (is_last_step && dist < 8.0*close);
            bool has_arrived = is_close || is_last_step || travelled + dist >= end;
            travelled = mix(travelled + dist, end, has_arrived && !is_close);
            if(has_arrived)
            {
                mode = PROBING;
                object = int(is_close)*(is_at_glass ? around.glass_index : around.solid_index);
                normal = vec3(0.0, float(!is_close), 0.0);
                openness = 1.0;
                // The ground needs no probes, except for how much is around it.
                probe = int(!is_close && !HAS_LIGHT)*(u_is_preview ? OPENNESS_PROBES : PROBES_END);
                is_ready = !is_close && (probe == PROBES_END || end >= u_quality_distance);
                tinted_by = around.medium;
                tinted_way = travelled;
                if(HAS_LIGHT)
                {
                    // The preview goes through all lamps, the other picture picks one of the objects for every surface.
                    lamp = u_is_preview ? 1 : 1 + int(get_random_pair().x*float(LIGHTS));
                    is_shaded = false;
                    lamp_slope = vec3(0.0);
                    lamp_distance = 0.0;
                    lamp_growth = 0.0;
                }
                if(u_picked_pixel.z > 0.5)
                {
                    light = vec3(float(object & 255), float(object >> 8), 0.0)/255.0;
                    break;
                }
                if(is_last_step && !is_close && u_debug_steps > 0.5)
                {
                    light = vec3(0.0, 0.0, 1.0);
                    break;
                }
            }
        }
        else if(mode == PROBING)
        {
            if(probe < SIZE_PROBES)
            {
                float outside = mix(1.0, -1.0, (is_at_glass && around.medium == around.glass_index) || (HAS_CUSTOM && inside != 0));
                normal += corner*(outside*dist*float(object != 0 && !is_shaded));
                lamp_slope += corner*around.lamp_distance;
                lamp_distance += 0.25*around.lamp_distance;
            }
            else if(HAS_LIGHT && probe < OPENNESS_PROBES)
            {
                lamp_growth += (around.lamp_distance - lamp_distance)/3.0;
            }
            else
            {
                dist = min(dist, mix(3e+38, position.y - u_ground_height, u_ground_show > 0.5));
                openness *= 1.0 - 0.35*clamp(1.0 - dist/height, 0.0, 1.0);
            }

            probe++;
            if(probe == SIZE_PROBES)
            {
                normal = normalize(normal);
                probe += int(lamp == SUN || !HAS_LIGHT)*(OPENNESS_PROBES - SIZE_PROBES);
            }
            probe += int(probe == OPENNESS_PROBES && (!u_is_preview || is_shaded))*(PROBES_END - OPENNESS_PROBES);
            is_ready = probe == PROBES_END;
        }
        else
        {
            // The preview finds out how much of the lamp can be seen past what is in the way, from 1 for all of it to -1
            // for nothing (after Sebastian Aaltonen and Inigo Quilez). Otherwise this is a ray to one place on the lamp.
            float wide = lamp_size*travelled;
            float seen = mix(1.0 - 2.0*float(around.solid_distance < min(close, 0.25*travelled)), around.solid_distance/max(wide, 1e-9), u_is_preview);
            visibility = max(min(visibility, mix(seen, 1.0, HAS_LIGHT && around.solid_distance == around.lamp_distance)), -1.0);
            float stride = mix(around.solid_distance, max(abs(around.solid_distance), 0.3*wide), u_is_preview);
            if(HAS_GLASS)
            {
                // Glass lets sunlight through and gives it its color. Real glass also bends it towards the middle of its
                // shadow, so less of it arrives from where it goes in at an angle.
                stride = min(stride, max(around.glass_distance, 2.0*close));
                float straight = clamp((last_glass_distance + around.glass_distance)/last_stride, 0.0, 1.0);
                lamp_light *= mix(1.0, mix(0.3, 1.3, straight*straight), around.medium != 0 && last_medium == 0 && steps > 0);
                tinted_by = last_medium*int(around.medium == 0);
                tinted_way = glass_way;
                glass_way = (glass_way + stride)*float(around.medium != 0);
                last_medium = around.medium;
                last_glass_distance = around.glass_distance;
                last_stride = stride;
            }
            travelled += stride;
            steps++;
            is_done = visibility <= -1.0 || travelled > end || steps >= int(u_quality_steps);
        }

        if(HAS_GLASS && tinted_by != 0)
        {
            vec3 tint = get_tint(tinted_by, tinted_way);
            weight *= mix(tint, vec3(1.0), bvec3(mode == SHADOWING));
            lamp_light *= mix(vec3(1.0), tint, bvec3(mode == SHADOWING));
        }

        if(is_ready)
        {
            // First of all, where the lamp is and how big it looks from here.
            vec3 to_lamp = sun_direction;
            lamp_size = sun_size;
            lamp_light = sun_light;
            float lamp_end = u_quality_distance;
            if(HAS_LIGHT && lamp != SUN)
            {
                // An object is taken for a ball whose distance grows just as much to the sides.
                to_lamp = -normalize(lamp_slope);
                lamp_distance = max(lamp_distance, close);
                float growth = max(lamp_growth, 0.001*lamp_distance);
                lamp_size = clamp(1.0 - lamp_distance/max(0.5*(lamp_distance*lamp_distance/growth - growth), lamp_distance), 0.001, 1.0);
                lamp_light = lamp_size*lamp_size*get_shine(get_material(get_lamp_object(lamp)));
                lamp_end = 0.9*lamp_distance;
            }
)"" /* Visual Studio takes at most 16380 bytes in one piece. */ R""(
            if(!is_shaded)
            {
                material_info made_of = get_material(object);
                bool is_lost = object == 0 && end >= u_quality_distance;
                if(HAS_LIGHT && made_of.kind == LIGHT)
                {
                    light += weight*get_shine(made_of);
                    break;
                }
                if(object == 0)
                {
                    // The ground disappears in the haze at the horizon.
                    float haze = mix(exp(HAZE*direction.y), 1.0, is_lost);
                    light += weight*haze*get_far_light(direction, sun_width*float(is_lost), float(is_lost));
                    weight *= 1.0 - haze;
                }
                if(is_lost)
                {
                    light = mix(light, vec3(0.0, 1.0, 0.0), u_debug_distance);
                    break;
                }

                is_shaded = HAS_LIGHT;
                arrival = direction;
                arrival_weight = weight;
                origin += travelled*direction;
                travelled_before += travelled;
                bool is_front = dot(normal, direction) < 0.0;
                facing = mix(-normal, normal, bvec3(is_front));

                // What gets scattered, and what is reflected when seen from the front and along the surface.
                bool is_ground = made_of.kind == GROUND;
                bool is_metal = made_of.kind == METAL;
                bool is_glass = HAS_GLASS && made_of.kind == GLASS;
                float shine = made_of.roughness;
                vec3 color = made_of.color;
                if(HAS_PATTERN)
                {
                    color = clamp(get_pattern(object, origin, color), 0.0, 1.0);
                }
                color = to_linear(color);
                ratio = float(is_glass)*mix(made_of.ior, 1.0/made_of.ior, is_front);
                scattered = color*float(!is_metal && !is_glass);
                from_front = mix(vec3(0.04*float(made_of.kind == SHINY) + shine*shine*float(is_ground)), color, bvec3(is_metal));
                along = mix(float(made_of.kind != MATTE && made_of.kind != CUSTOM), sqrt(shine), is_ground);
                spread = mix(made_of.roughness*made_of.roughness, 0.1*(1.0 - shine), is_ground);

                vec3 ambient = get_sky_light(facing);
                vec2 chance = get_random_pair();
                vec3 facet = facing;
                if(spread > 0.0005 && !u_is_preview)
                {
                    facet = get_facet(facing, -direction, spread, get_random_pair());
                }
                vec3 reflected = get_reflection(-dot(facet, direction), from_front, along, ratio);
                vec3 mirrored = reflect(direction, facet);
                vec3 bent = refract(direction, facet, ratio);
                float strongest = get_strongest(reflected);
                bool goes_through = is_glass;
                bool has_own_ray = false;
                if(HAS_CUSTOM && made_of.kind == CUSTOM)
                {
                    random_val = get_random_pair();
                    last_in_hemisphere = vec3(0.0);
                    scatter_info info = get_custom_scatter(object, origin, normal, direction*ray_length, is_front);
                    // The code can give the ray as a direction, or as a point that it goes to.
                    float difference = min(distance(info.scattered_ray, last_in_hemisphere), distance(info.scattered_ray, origin + last_in_hemisphere));
                    has_own_ray = info.is_scattered && (last_in_hemisphere == vec3(0.0) || difference > 0.001*(1.0 + length(origin)));
                    scattered = to_linear(info.attenuation)*float(info.is_scattered);
                    next_direction = info.scattered_ray;
                }

                if(HAS_CUSTOM && has_own_ray)
                {
                    ray_length = max(length(next_direction), 1e-9);
                    next_direction /= ray_length;
                    goes_through = dot(next_direction, facing) < 0.0;
                    weight *= scattered;
                    scattered = vec3(0.0);
                }
                else if(u_is_preview)
                {
                    // Something like the average of all rays, and then one ray for the mirror image or for what is behind
                    // the glass, where most of the light goes. Nothing goes through where all of it is reflected, and
                    // numbers aren't precise enough to find exactly 1 there.
                    goes_through = is_glass && strongest < 0.999;
                    bool is_front_of_glass = goes_through && is_front;
                    light += weight*ambient*mix(scattered*(1.0 - reflected)*openness/(1.0 - scattered*(1.0 - openness)), reflected, bvec3(goes_through && !is_front));
                    next_direction = mix(mirrored, bent, bvec3(goes_through));
                    // One ray can't show a blurred reflection, so that fades into what a blurred one looks like.
                    blurred = smoothstep(0.02, 0.4, spread)*float(!is_glass || (goes_through && !is_front));
                    sun_width = max(sun_width, spread)*float(is_glass && sun_width > 0.0);
                    vec3 further = weight*mix(reflected, 1.0 - reflected, bvec3(goes_through));
                    if(is_front_of_glass || blurred > 0.0)
                    {
                        light += mix(further*blurred*openness, weight*reflected, bvec3(is_front_of_glass))
                            *get_far_light(mix(next_direction, mirrored, bvec3(is_front_of_glass)), sun_width*float(!is_front_of_glass), 1.0);
                    }
                    weight = further*(1.0 - blurred);
                }
                else
                {
                    float share = mix(strongest/max(strongest + get_strongest(scattered*(1.0 - reflected)), 1e-6), strongest, is_glass);
                    bool is_mirrored = chance.x < share;
                    blur = max(blur, spread);
                    goes_through = is_glass && !is_mirrored;
                    if(is_mirrored || is_glass)
                    {
                        next_direction = mix(mirrored, bent, bvec3(goes_through));
                        weight *= mix(reflected/max(share, 1e-6), vec3(1.0), bvec3(goes_through));
                        sun_width = mix(0.0, max(sun_width, spread*float(goes_through)), sun_width > 0.0 && is_glass && (goes_through || !is_front));
                    }
                    else
                    {
                        next_direction = random_in_hemisphere(facing, origin);
                        weight *= scattered*(1.0 - reflected)/(1.0 - share);
                        blur = 0.6;
                        sun_width = 0.0;
                        if(HAS_LIGHT && dot(facing, to_lamp) > -lamp_size)
                        {
                            // Half of these rays go to the lamp, because by chance they would rarely find it. They count for
                            // as much less as they are more likely now.
                            vec2 place = get_random_pair();
                            float wide = min(1.1*lamp_size + 0.02, 1.0);
                            float edge = sqrt(1.0 - wide*wide);
                            float cosine = mix(1.0, edge, place.x);
                            float angle = 2.0*PI*place.y;
                            vec3 at_lamp = turn_to(vec3(sqrt(1.0 - cosine*cosine)*vec2(cos(angle), sin(angle)), cosine), to_lamp);
                            next_direction = mix(next_direction, at_lamp, bvec3(chance.x - share < 0.5*(1.0 - share)));
                            float by_chance = max(dot(next_direction, facing), 0.0)/PI;
                            float by_lamp = 0.5/(PI*(1.0 - edge))*step(edge, dot(next_direction, to_lamp));
                            weight *= by_chance/max(0.5*(by_chance + by_lamp), 1e-6);
                        }
                    }
                    // Light that a rough surface sends into itself bounces off it once more.
                    float side = dot(next_direction, facing);
                    next_direction -= 2.0*side*float((side < 0.0) != goes_through)*facing;
                    // Rays that hardly matter anymore stop at random, and the others count for them.
                    float survival = mix(1.0, min(2.0*get_strongest(weight), 1.0), bounces > 3);
                    weight *= float(chance.y < survival)/max(survival, 1e-6);
                }

                // After a few reflections, neighboring pixels see very different places. With one ray per pixel that looks like
                // noise, for instance in glass that light can't leave, so the preview gives up earlier.
                bounces += 1 + 2*int(u_is_preview && !goes_through);
                has_next = get_strongest(weight) > mix(0.0001, 0.01, u_is_preview);
                if(has_next && bounces > int(u_quality_bounces))
                {
                    // Something like what it would have found, because darkness would stand out: the light from all sides,
                    // after about as many more surfaces as there were so far.
                    light = mix(light + weight*weight*all_light, vec3(1.0, 0.0, 0.0), u_debug_bounces);
                    has_next = false;
                }
                next_inside = object*int(HAS_CUSTOM && made_of.kind == CUSTOM && goes_through == is_front);

                if(HAS_LIGHT && !u_is_preview)
                {
                    lamp = SUN;
                    to_lamp = sun_direction;
                    lamp_size = sun_size;
                    lamp_light = sun_light;
                    lamp_end = u_quality_distance;
                }
            }

            // How much of the lamp's light this surface sends to where the ray came from, if nothing is in the way.
            vec2 chance = get_random_pair();
            float angle = 2.0*PI*chance.y;
            direction = mix(normalize(turn_to(vec3(lamp_size*sqrt(chance.x)*vec2(cos(angle), sin(angle)), 1.0), to_lamp)), to_lamp, bvec3(u_is_preview));
            float to_side = dot(facing, direction);
            // It can also be partly behind the surface.
            float to_part = 0.25*(max(to_side, -lamp_size) + lamp_size)*(max(to_side, -lamp_size) + lamp_size)/lamp_size;
            to_side = mix(max(to_side, 0.0), to_part, u_is_preview && to_side < lamp_size)*float(ratio <= 1.0);
            vec3 reflected = get_reflection(dot(normalize(to_lamp - arrival), to_lamp), from_front, along, ratio);
            float highlight = get_highlight(facing, -arrival, max(spread, blur), to_lamp, lamp_size)*float(to_side > 0.0);
            highlight *= mix(1.0, blurred, HAS_LIGHT && lamp != SUN && ratio == 0.0);
            lamp_light *= arrival_weight*(scattered*(1.0 - reflected)*to_side + reflected*highlight);

            mode = SHADOWING;
            inside = 0;
            end = lamp_end;
            travelled = 2.0*close/max(to_side, 0.05);
            steps = 0;
            visibility = 1.0;
            last_medium = 0;
            glass_way = 0.0;
            is_done = get_strongest(lamp_light) <= 0.002;
        }

        if(is_done)
        {
            light += lamp_light*(0.25*(1.0 + visibility)*(1.0 + visibility)*(2.0 - visibility));
            steps = 0;
            if(HAS_LIGHT && lamp < SUN)
            {
                lamp = lamp >= PREVIEW_LIGHTS ? SUN : lamp + 1;
                mode = PROBING;
                probe = int(lamp == SUN)*(PROBES_END - 1);
                travelled = 0.0;
                lamp_slope = vec3(0.0);
                lamp_distance = 0.0;
                lamp_growth = 0.0;
            }
            else
            {
                if(!has_next)
                {
                    break;
                }
                // It starts a bit beside the surface, or it could meet the same one again right away.
                origin += 2.0*close*mix(-1.0, 1.0, dot(next_direction, facing) > 0.0)*facing;
                mode = MARCHING;
                direction = next_direction;
                travelled = 0.0;
                inside = next_inside;
                end = get_end(origin, direction);
            }
        }
    }
    return light;
}

void main()
{
    set_up_light();
    vec2 pixel = mix(floor(gl_FragCoord.xy) + get_random_pair(), u_picked_pixel.xy, bvec2(u_picked_pixel.z > 0.5));
    vec3 light = get_light(u_camera_origin, get_camera_ray(pixel));

    // One sample that isn't a number would spoil the average for good.
    bool is_broken = any(isnan(light));
    is_broken = any(isinf(light)) || is_broken;
    light = mix(light, vec3(0.0), bvec3(is_broken));
    FragColor = vec4(mix(light, develop(u_camera_exposure*light), bvec3(u_is_developed)), 1.0);
}
)""
