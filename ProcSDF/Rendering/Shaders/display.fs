R""(
// The picture without noise, which can be smaller than its texture and than the display.
uniform sampler2D u_preview;
uniform vec2 u_preview_size;
// The average of the samples so far. It is light, or already colors for the screen if u_is_average_developed.
uniform highp sampler2D u_average;
uniform bool u_is_average_developed;
uniform float u_average_share;
uniform float u_exposure;
uniform vec2 u_display_size;

out vec4 FragColor;

void main()
{
    vec2 texture_size = vec2(textureSize(u_preview, 0));
    vec2 position = clamp(gl_FragCoord.xy/u_display_size*u_preview_size, vec2(0.5), u_preview_size - 0.5);
    vec3 color = texture(u_preview, position/texture_size).rgb;
    if(u_average_share > 0.0)
    {
        vec3 average = texelFetch(u_average, ivec2(gl_FragCoord.xy), 0).rgb;
        color = mix(color, u_is_average_developed ? average : develop(u_exposure*average), u_average_share);
    }
    FragColor = vec4(color, 1.0);
}
)""
