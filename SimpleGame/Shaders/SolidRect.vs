#version 330 compatibility
layout(location = 0) in vec2 a_Position;
layout(location = 1) in vec4 a_Color;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in float a_Material;
layout(location = 4) in float a_TextureSlot;
uniform vec2 u_Viewport;
uniform vec2 u_Offset;
flat out int v_TextureSlot;
out vec4 v_Color;
out vec2 v_UV;
flat out float v_Material;

void main()
{
    vec2 position = a_Position + u_Offset;
    v_TextureSlot = int(a_TextureSlot);
    gl_Position =
        vec4(position.x / u_Viewport.x * 2.0 - 1.0, 1.0 - position.y / u_Viewport.y * 2.0, 0.0, 1.0);
    v_Color = a_Color;
    v_UV = a_UV;
    v_Material = a_Material;
}
