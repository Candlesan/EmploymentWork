
cbuffer RADIALBLUR_CONSTANT_BUFFER : register(b4)
{
    float blur_radius;
    int blur_sampling_count;
    float2 blur_center;
    float blur_mask_radius;
    float3 blur_dummy;
}

float4 CulcRadialBlur(Texture2D scene_map, SamplerState state, float2 uv)
{
    float2 scene_map_size;
    scene_map.GetDimensions(scene_map_size.x, scene_map_size.y);
    
    float4 color = scene_map.Sample(state, uv);

     [branch]
    if (blur_radius >= 0.01f)
    {

        float4 result_color = color;

        float2 blur_vector = (blur_center - uv);
        blur_vector *= (blur_radius / scene_map_size.xy) / blur_sampling_count;
        for (int index = 1; index < blur_sampling_count; ++index)
        {
            result_color += scene_map.Sample(state, uv + blur_vector * index);
        }

        //  Žw’è‚Ì”ÍˆÍ“à‚Í“K‰ž—Ê‚ð•Ï‚¦‚é
        float mask_radius = blur_mask_radius / min(scene_map_size.x, scene_map_size.y);
        float mask_value = saturate(length(uv - blur_center) / mask_radius);
        return lerp(color, result_color / blur_sampling_count, mask_value);
    }

    return color;
}