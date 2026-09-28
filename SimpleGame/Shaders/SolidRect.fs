#version 330 compatibility
in vec4 v_Color;
in vec2 v_UV;
flat in float v_Material;
flat in int v_TextureSlot;
uniform sampler2D u_Textures[4];
uniform float u_Time;
layout(location = 0) out vec4 FragColor;

float hash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float noise(vec2 p)
{
    vec2 cell = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + vec2(1, 0)), f.x),
               mix(hash(cell + vec2(0, 1)), hash(cell + vec2(1, 1)), f.x),
               f.y);
}

void main()
{
    if (v_Material < -2.5)
    {
        // Animated shallow water: waves, highlights and a soft shore.
        vec2 uv = v_UV;
        float waves = sin(uv.x * 24.0 + uv.y * 12.0 - u_Time * 2.8);
        waves += sin(uv.y * 32.0 - uv.x * 8.0 + u_Time * 1.9) * 0.5;
        float light = smoothstep(0.85, 1.4, waves);
        vec3 water = mix(vec3(0.08, 0.23, 0.25), vec3(0.18, 0.43, 0.43), waves * 0.25 + 0.5);
        FragColor = vec4(water + light * vec3(0.2, 0.3, 0.26), 0.87) * v_Color;
        return;
    }

    if (v_Material < -1.5)
    {
        // UVs remain attached to the object; only the shader animates the flame.
        float height = 1.0 - v_UV.y;
        float turbulence = noise(vec2(v_UV.x * 6.0, height * 5.0 - u_Time * 3.5));
        float center = 0.5 + sin(height * 8.0 - u_Time * 4.0) * height * 0.09;
        float width = (1.0 - height) * 0.34 + turbulence * 0.12;
        float edge = abs(v_UV.x - center);
        float alpha = (1.0 - smoothstep(width * 0.65, width + 0.03, edge));
        alpha *= smoothstep(0.0, 0.1, height) * (1.0 - smoothstep(0.7 + turbulence * 0.2, 1.0, height));
        vec3 flame = mix(vec3(1.0, 0.28, 0.03), vec3(1.0, 0.93, 0.48), (1.0 - height) * (1.0 - edge));
        FragColor = vec4(flame, alpha) * v_Color;
        return;
    }

    vec2 uv = v_UV;

    if (v_Material >= 0.0)
    {
        vec2 tile = (fract(uv) * 63.0 + 0.5) / 64.0;
        uv = vec2((v_Material + tile.x) / 6.0, tile.y);
    }

    // Constant sampler indices are portable in GLSL 3.30. Preserve submission order.
    vec4 sampled;
    if (v_TextureSlot == 0)
        sampled = texture(u_Textures[0], uv);
    else if (v_TextureSlot == 1)
        sampled = texture(u_Textures[1], uv);
    else if (v_TextureSlot == 2)
        sampled = texture(u_Textures[2], uv);
    else
        sampled = texture(u_Textures[3], uv);
    FragColor = sampled * v_Color;
}
