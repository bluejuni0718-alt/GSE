#version 330 compatibility
layout(location = 0) in vec2 a_Position;
layout(location = 1) in vec4 a_Color;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in float a_Material;
uniform vec2 u_Viewport;
out vec4 v_Color;
out vec2 v_UV;
flat out float v_Material;

void main()
{
    gl_Position =
        vec4(a_Position.x / u_Viewport.x * 2.0 - 1.0, 1.0 - a_Position.y / u_Viewport.y * 2.0, 0.0, 1.0);
    v_Color = a_Color;
    v_UV = a_UV;
    v_Material = a_Material;
}
