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
const int WAITING = 3; // goes on with the next lamp

// The first probes find out where the surface faces. Those with numbers from here on are for how much is around it.
const int OPENNESS_PROBES = 4;
const int PROBES_END = 9;

// Everything that shines is a lamp: first the objects, then the sun. The preview only looks at the first few objects.
const int SUN = LIGHTS + 1;
const int PREVIEW_LIGHTS = 6;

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

#if LIGHTS > 0
    int lamp = SUN;
#endif
    vec3 lamp_light = vec3(0.0);
    float lamp_size = sun_size;
    float visibility = 1.0;
#if LIGHTS > 0
    // For lamps that are objects. A surface is shaded when only the light of more lamps is missing.
    bool is_shaded = false;
    int lamp_object = 0;
    // How much light all of them give to the last surface.
    float all_lamps = 0.0;
    // How likely that surface was to send the ray where it goes. It already got the light of the lamps, so if the ray
    // meets one by chance, that only counts in part. 0 if it counts in full, and -1 if it doesn't count.
    float likely = 0.0;
#endif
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
            position += mix(close*corner, height*normal, bvec3(probe >= OPENNESS_PROBES));
        }

        bool has_lamps = true;
#if LIGHTS > 0
        has_lamps = !u_is_preview || mode != MARCHING || likely == 0.0;
#endif
        // The preview also uses the distances for how soft shadows are.
        ray_direction = mix(vec3(0.0), direction, bvec3(mode == MARCHING || (mode == SHADOWING && !u_is_preview)));
        surroundings_info around = get_surroundings(position, inside, has_lamps);
        bool is_at_glass = HAS_GLASS && around.glass_distance < around.solid_distance;
        float dist = min(around.solid_distance, around.glass_distance);
        // Whether everything about a point is known, and whether nothing is left to do there.
        bool is_ready = false;
#if LIGHTS > 0
        is_ready = mode == WAITING;
#endif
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
                probe = int(!is_close)*(u_is_preview ? OPENNESS_PROBES : PROBES_END);
                is_ready = !is_close && (probe == PROBES_END || !is_ground_next);
                tinted_by = around.medium;
                tinted_way = travelled;
#if LIGHTS > 0
                lamp = 1;
                is_shaded = false;
#endif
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
            if(probe < OPENNESS_PROBES)
            {
                float outside = mix(1.0, -1.0, (is_at_glass && around.medium == around.glass_index) || (HAS_CUSTOM && inside != 0));
                normal += corner*(outside*dist);
            }
            else
            {
                dist = min(dist, mix(3e+38, position.y - u_ground_height, u_ground_show > 0.5));
                openness *= 1.0 - 0.35*clamp(1.0 - dist/height, 0.0, 1.0);
            }

            probe++;
            if(probe == OPENNESS_PROBES)
            {
                normal = normalize(normal);
                probe = u_is_preview ? OPENNESS_PROBES : PROBES_END;
            }
            is_ready = probe == PROBES_END;
        }
#if LIGHTS > 0
        else if(mode == SHADOWING)
#else
        else
#endif
        {
            // The preview finds out how much of the lamp can be seen past what is in the way, from 1 for all of it to -1
            // for nothing (after Sebastian Aaltonen and Inigo Quilez). Otherwise this is a ray to one place on the lamp.
            bool is_blocked = around.solid_distance < min(close, 0.25*travelled);
            float wide = lamp_size*travelled;
#if LIGHTS > 0
            // What is as far away as the lamp could also be behind it.
            wide = min(wide, max(end - travelled, close));
#endif
            visibility = max(min(visibility, mix(1.0 - 2.0*float(is_blocked), around.solid_distance/max(wide, 1e-9), u_is_preview)), -1.0);
            float stride = mix(around.solid_distance, max(abs(around.solid_distance), 0.3*wide), u_is_preview);
            int before = last_medium;
            tinted_way = glass_way;
            if(HAS_GLASS)
            {
                // Glass lets sunlight through and gives it its color. Real glass also bends it towards the middle of its
                // shadow, so less of it arrives from where it goes in at an angle.
                stride = min(stride, max(around.glass_distance, 2.0*close));
                float straight = clamp((last_glass_distance + around.glass_distance)/last_stride, 0.0, 1.0);
                lamp_light *= mix(1.0, mix(0.3, 1.3, straight*straight), around.medium != 0 && last_medium == 0 && steps > 0);
                glass_way = (glass_way + stride)*float(around.medium != 0);
                last_medium = around.medium;
                last_glass_distance = around.glass_distance;
                last_stride = stride;
            }
            travelled += stride;
            steps++;
            is_done = visibility <= -1.0 || travelled > end || steps >= int(u_quality_steps);
            tinted_by = before*int(around.medium == 0 || is_done);
#if LIGHTS > 0
            if(is_done && lamp != SUN && !u_is_preview)
            {
                // It only counts if this is where the ray ended.
                visibility = mix(-1.0, 1.0, is_blocked && around.solid_index == lamp_object);
            }
#endif
        }

        if(HAS_GLASS && tinted_by != 0)
        {
            vec3 tint = get_tint(tinted_by, tinted_way);
            weight *= mix(tint, vec3(1.0), bvec3(mode == SHADOWING));
            lamp_light *= mix(vec3(1.0), tint, bvec3(mode == SHADOWING));
        }

        if(is_ready)
        {
#if LIGHTS > 0
            // How likely this surface sends light on like chalk and like a mirror, apart from the direction.
            vec2 chances = vec2(0.0);
            if(!is_shaded)
#endif
            {
                material_info made_of = get_material(object);
                bool is_lost = object == 0 && !is_ground_next;
                if(HAS_FOG)
                {
                    float clearness = get_clearness(origin, direction, travelled);
                    light += get_limited(weight*(1.0 - clearness)*get_haze(direction), bounces);
#if LIGHTS > 0
                    if(bounces == 0)
                    {
                        light += weight*get_halos(origin, direction, travelled);
                    }
#endif
                    weight *= clearness;
                }
                if(HAS_GLOW && made_of.kind == GLOW)
                {
                    // Surfaces that aren't mirrors don't get any of it. Only some of their rays would find it.
                    light += get_limited(weight*get_shine(made_of.color, made_of.energy), bounces)*float(blur < 0.5);
                    break;
                }
#if LIGHTS > 0
                if(made_of.kind == LIGHT)
                {
                    // The more likely it was that the last surface looked for light in this direction anyway, the less this
                    // counts (the balance heuristic by Eric Veach).
                    lamp_info shining = get_lamp(object);
                    vec3 place = origin - shining.center;
                    float planned = get_brightness(shining)*get_box_density(place, shining.reach, get_sides(place, shining.reach), direction)/max(all_lamps, 1e-9);
                    float share = mix(max(likely, 0.0)/max(max(likely, 0.0) + planned, 1e-9), 1.0, likely == 0.0);
                    // It stays as bright as it is behind a piece of glass, which has two surfaces.
                    light += get_limited(weight*share*get_shine(made_of.color, made_of.energy), bounces - int(likely == 0.0));
                    break;
                }
#endif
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

#if LIGHTS > 0
                is_shaded = true;
#endif
                arrival = direction;
                arrival_weight = weight;
                origin += travelled*direction;
                travelled_before += travelled;
                bool is_front = dot(normal, direction) < 0.0;
                facing = mix(-normal, normal, bvec3(is_front));

                if(HAS_WINDOWS && made_of.kind == WINDOWS)
                {
                    light += get_limited(weight*add_windows(get_windows(object, origin, facing), 1.5*pixel_size*travelled_before, made_of), bounces);
                }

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
#if LIGHTS > 0
                if(!u_is_preview)
                {
                    spread = max(spread, blur);
                }
#endif

)"" /* Visual Studio takes at most 16380 bytes in one piece. */ R""(
                vec3 ambient = get_sky_light(facing);
                vec2 chance = get_random_pair();
                vec3 facet = facing;
                if(spread > SMOOTH && !u_is_preview)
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
#if LIGHTS > 0
                    likely = 0.0;
#endif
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
#if LIGHTS > 0
                    // Lamps get a soft highlight instead, and then the ray looks past them.
                    likely = float(spread > 0.02 && !goes_through);
#endif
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
                    }
                    // Light that a rough surface sends into itself bounces off it once more.
                    float side = dot(next_direction, facing);
                    next_direction -= 2.0*side*float((side < 0.0) != goes_through)*facing;
#if LIGHTS > 0
                    // Glass lets the light of lamps through already, see above. So behind it a lamp only counts if nothing
                    // but glass and mirrors was in between.
                    chances = vec2((1.0 - share)*float(!is_glass)/PI, share*float(spread > SMOOTH));
                    likely = mix(get_likelihood(chances, facing, -direction, spread, next_direction)*float(spread > SMOOTH || !is_mirrored),
                        -float(likely != 0.0), is_glass && (goes_through || !is_front));
#endif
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
            }

            // Where the lamp is, how big it looks from here and how bright it is.
            vec2 chance = get_random_pair();
            float angle = 2.0*PI*chance.y;
            vec3 to_lamp = sun_direction;
            lamp_size = sun_size;
            lamp_light = sun_light;
            direction = mix(normalize(turn_to(vec3(lamp_size*sqrt(chance.x)*vec2(cos(angle), sin(angle)), 1.0), to_lamp)), to_lamp, bvec3(u_is_preview));
            end = u_quality_distance;
#if LIGHTS > 0
            if(lamp != SUN)
            {
                // The preview goes through the lamps one by one, the other picture picks one of them.
                float pick = get_random_pair().x;
                int picked = lamp;
                if(LIGHTS > 1 && !u_is_preview)
                {
                    picked = pick_lamp(origin, pick, all_lamps);
                }
                lamp_object = get_lamp_object(picked);
                lamp_info shining = get_lamp(lamp_object);
                vec3 place = origin - shining.center;
                vec3 sides = get_sides(place, shining.reach);
                float covered = sides.x + sides.y + sides.z;
                lamp_light = get_shine(shining.color, shining.energy);
                if(u_is_preview)
                {
                    // A disc that covers as much as its sides, or inside of the box one all around.
                    bool is_inside = all(lessThan(abs(place), shining.reach));
                    float part = mix(min(covered/(2.0*PI), 1.0), 1.0, is_inside);
                    float ball = length(shining.reach.yzx*shining.reach.zxy*normalize(place))/dot(place, place);
                    lamp_size = sqrt(clamp(mix(part*(2.0 - part)*shining.fill, ball, shining.fill < 0.0), 1e-6, 1.0));
                    lamp_light *= lamp_size*lamp_size;
                    to_lamp = normalize(mix(0.5*clamp(place, -shining.reach, shining.reach) - place, facing, bvec3(is_inside)));
                    direction = to_lamp;
                    vec3 ways = get_ways(place, shining.reach, direction);
                    end = 0.95*max(ways.x, max(ways.y, ways.z));
                    // Its light also gets around once more, from everything that it shines on.
                    light += arrival_weight*scattered*BOUNCED_LIGHT*openness*lamp_light;
                }
                else
                {
                    // A ray to a random place on its box. It counts for as much less as such rays are likely.
                    vec3 way = get_place_on_box(place, shining.reach, sides, pick, chance) - place;
                    direction = normalize(way);
                    to_lamp = direction;
                    end = length(way) + 2.0*length(shining.reach);
                    all_lamps = mix(all_lamps, get_brightness(shining)*covered, LIGHTS == 1);
                    float planned = get_brightness(shining)*get_box_density(place, shining.reach, sides, direction)/max(all_lamps, 1e-9);
                    lamp_light *= float(covered > 0.0)/(PI*max(planned + get_likelihood(chances, facing, -arrival, spread, direction), 1e-9));
                }
            }
#endif

            // How much of the lamp's light this surface sends to where the ray came from, if nothing is in the way.
            float to_side = dot(facing, direction);
            // It can also be partly behind the surface.
            float to_part = 0.25*(max(to_side, -lamp_size) + lamp_size)*(max(to_side, -lamp_size) + lamp_size)/lamp_size;
            to_side = mix(max(to_side, 0.0), to_part, u_is_preview && to_side < lamp_size)*float(ratio <= 1.0);
            vec3 reflected = get_reflection(dot(normalize(to_lamp - arrival), to_lamp), from_front, along, ratio);
            // A lamp that isn't a point makes its reflection wider too.
            float wide = max(spread, blur);
            wide = min(sqrt(wide*wide + 0.25*lamp_size*lamp_size) + 0.01, 1.0);
            float shown = 1.0;
#if LIGHTS > 0
            if(lamp != SUN)
            {
                // The next ray sees the lamp in a clear mirror image already.
                shown = mix(float(spread > SMOOTH), mix(1.0, likely, ratio == 0.0), u_is_preview);
                wide = mix(max(spread, SMOOTH), wide, u_is_preview);
            }
#endif
            float highlight = shown*get_highlight(facing, -arrival, wide, to_lamp)*float(to_side > 0.0);
            lamp_light *= arrival_weight*(scattered*(1.0 - reflected)*to_side + reflected*highlight);

            mode = SHADOWING;
            inside = 0;
            travelled = 2.0*close/max(to_side, 0.05);
            steps = 0;
            visibility = 1.0;
            last_medium = 0;
            glass_way = 0.0;
            is_done = get_strongest(lamp_light) <= 0.002;
#if LIGHTS > 0
            if(!u_is_preview)
            {
                // Faint light isn't worth a ray every time, so the rays that look for it count for the others too.
                float needed = min(10.0*u_camera_exposure*get_strongest(lamp_light), 1.0);
                is_done = get_random_pair().x >= needed;
                lamp_light *= float(!is_done)/max(needed, 1e-6);
            }
#endif
        }

        if(is_done)
        {
            lamp_light *= 0.25*(1.0 + visibility)*(1.0 + visibility)*(2.0 - visibility);
#if LIGHTS > 0
            lamp_light = get_limited(lamp_light, bounces);
            bool was_sun = lamp == SUN;
            lamp = u_is_preview && lamp < min(LIGHTS, PREVIEW_LIGHTS) ? lamp + 1 : SUN;
            bool has_more_lamps = !was_sun && (lamp != SUN || u_sun_strength > 0.0);
#endif
            light += lamp_light;
            steps = 0;
#if LIGHTS > 0
            if(has_more_lamps)
            {
                mode = WAITING;
                travelled = 0.0;
            }
            else
#endif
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
