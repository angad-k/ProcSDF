R""(
uniform highp sampler2D u_average;
// The average can be smaller than its texture and than the display.
uniform ivec2 u_average_size;
uniform vec2 u_display_size;

out vec4 FragColor;

vec3 get_pixel(in ivec2 position)
{
    return texelFetch(u_average, clamp(position, ivec2(0), u_average_size - 1), 0).rgb;
}

void main()
{
    // Blends the four nearest pixels here, because not every GPU can do it for textures this precise.
    vec2 position = gl_FragCoord.xy/u_display_size*vec2(u_average_size) - 0.5;
    ivec2 corner = ivec2(floor(position));
    vec2 weight = position - floor(position);
    vec3 bottom = mix(get_pixel(corner), get_pixel(corner + ivec2(1, 0)), weight.x);
    vec3 top = mix(get_pixel(corner + ivec2(0, 1)), get_pixel(corner + ivec2(1, 1)), weight.x);
    FragColor = vec4(mix(bottom, top, weight.y), 1.0);
}
)""
