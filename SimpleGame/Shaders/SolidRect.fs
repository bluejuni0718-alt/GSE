#version 330 compatibility
in vec4 v_Color;
in vec2 v_UV;
flat in float v_Material;
uniform sampler2D u_Texture;
layout(location = 0) out vec4 FragColor;

void main()
{
    vec2 uv = v_UV;

    if (v_Material >= 0.0)
    {
        // Inset within each atlas cell to prevent filtering across materials.
        vec2 tile = (fract(uv) * 63.0 + 0.5) / 64.0;
        uv = vec2((v_Material + tile.x) / 6.0, tile.y);
    }

    FragColor = texture(u_Texture, uv) * v_Color;
}
