R""(
// The normal of an object at a point on its surface, and how far the start of the ray is from that object.
// This is one loop because compilers copy the whole scene to every place that asks for a distance.
// It starts at a uniform, which is never below 0, so that they don't unroll it into five copies either.
void look_at_hit(in vec3 position, in vec3 ray_origin, in int object_index, out vec3 normal, out float origin_distance)
{
    normal = vec3(0.0);
    origin_distance = 0.0;
    for(int i = min(u_sample, 0); i < 5; i++)
    {
        // Four corners of a cube that make a tetrahedron, and then the start of the ray.
        vec3 corner = vec3(i == 0 || i == 3 ? 1.0 : -1.0, i == 1 || i == 3 ? 1.0 : -1.0, i == 2 || i == 3 ? 1.0 : -1.0);
        float dist = get_distance_from(i < 4 ? position + 0.0005*corner : ray_origin, object_index);
        if(i < 4)
        {
            normal += corner*dist;
        }
        else
        {
            origin_distance = dist;
        }
    }
    normal = normalize(normal);
}

vec3 ray_march(in vec3 ray_origin, in vec3 ray_direction, in int depth)
{
    float total_distance_traveled = 0.0;
    int NUMBER_OF_STEPS = u_r_Number_of_steps;
    const float MINIMUM_HIT_DISTANCE = 0.001;
    float MAXIMUM_TRACE_DISTANCE = float(u_r_Maximum_Trace_Distance);
    vec3 output_color = vec3(1.0);
    
   while(depth >= 0)
   {
        bool break_loop = false;
        if(depth == 0)
        {
            //output_color *= 0.0;
            if(DEBUG && DEBUG_DEPTH)
            {
                return DEBUG_DEPTH_COL;
            }
            break;
        }
        int i;
        for (i = 0; i < NUMBER_OF_STEPS; ++i)
        {
            vec3 current_position = ray_origin + total_distance_traveled * ray_direction;

            closest_object_info closest = get_closest_object_info(current_position);

            if (closest.closest_distance < MINIMUM_HIT_DISTANCE)
            {
                bool is_mat_light = is_light(closest.object_index);
                
                if(is_mat_light)
                {
                    output_color *= get_color(closest.object_index);
                    break_loop = true;
                    break;
                }
                
                vec3 normal;
                float prev_dist;
                look_at_hit(current_position, ray_origin, closest.object_index, normal, prev_dist);

                bool is_front_face = (prev_dist > 0.0);
                if(abs(prev_dist)<MINIMUM_HIT_DISTANCE)
                {
                    is_front_face = !is_front_face;
                }

                scatter_info info = get_target_ray(current_position, closest.object_index, normal, ray_direction, is_front_face);
                output_color *= info.attenuation;
                vec3 target = info.scattered_ray;
                
                if(!info.is_scattered)
                {
                    output_color = vec3(0.0, 0.0, 0.0);
                    break_loop = true;
                    break;
                }

                ray_origin = current_position;
                ray_direction = target;
                break;
            }

            if (total_distance_traveled > MAXIMUM_TRACE_DISTANCE)
            {
                vec3 unit_direction = normalize(ray_direction);
                float t = 0.5*(unit_direction.y + 1.0);
                output_color *= t*u_r_horizon_top_color + (1.0-t)*u_r_horizon_bottom_color;
                if(DEBUG && DEBUG_MAX_TRACE)
                {
                    return DEBUG_MAX_TRACE_COL;
                }
                break_loop = true;
                break;
            }
            total_distance_traveled += closest.closest_distance;
        }

        if(i == NUMBER_OF_STEPS && DEBUG && DEBUG_STEPS_END)
        {
            return DEBUG_STEPS_END_COL;
        }

        if(break_loop)
        {
            break;
        }
        depth--;
   }

    return output_color;
}

void main()
{
    // The shorter side always shows the same, so that nothing gets cut off on a phone.
    vec2 v_size = 2.0*u_viewport_size/min(u_viewport_size.x, u_viewport_size.y);

    // Starting from different random numbers every time is what makes it worth averaging the samples.
    random_val = random2(gl_FragCoord.xy + float(u_sample)*vec2(0.618034, 0.754878));
    vec2 uv = (floor(gl_FragCoord.xy) + random_val)/u_viewport_size;
    random_val = random2(random_val);

    vec3 ray_direction = u_camera_rotation*vec3((uv - 0.5)*v_size, -u_focal_length);
    vec3 output_color = ray_march(u_camera_origin, ray_direction, u_r_Max_Depth);

    // One sample that isn't a number would spoil the average for good.
    if(any(isnan(output_color)) || any(isinf(output_color)))
    {
        output_color = vec3(0.0);
    }
    FragColor = vec4(output_color, 1.0);
}
)""
