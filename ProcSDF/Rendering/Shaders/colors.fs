R""(
// COLORS
// Colors that people pick are made for screens (sRGB). Light only adds up in linear numbers.

vec3 to_linear(in vec3 color)
{
    color = max(color, 0.0);
    return mix(color/12.92, pow((color + 0.055)/1.055, vec3(2.4)), step(0.04045, color));
}

vec3 to_screen(in vec3 light)
{
    light = max(light, 0.0);
    return mix(light*12.92, 1.055*pow(light, vec3(1.0/2.4)) - 0.055, step(0.0031308, light));
}

// Turns light into a color for the screen, like film does. A screen can only show light up to 1, so the bright part
// gets squeezed. All three numbers shrink together, because squeezing each on its own would make colors pale. Only
// what is far too bright turns white.
vec3 develop(in vec3 light)
{
    const float SQUEEZED_FROM = 0.6;
    float peak = max(light.r, max(light.g, light.b));
    if(peak <= SQUEEZED_FROM)
    {
        return to_screen(light);
    }
    float room = 1.0 - SQUEEZED_FROM;
    float shown = 1.0 - room*room/(peak - SQUEEZED_FROM + room);
    float whiteness = 1.0 - 1.0/(1.0 + 0.04*(peak - shown)*(peak - shown));
    return to_screen(mix(light*(shown/peak), vec3(shown), whiteness));
}
)""
